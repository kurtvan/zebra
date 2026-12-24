// Sound made from the visitor's mouse or finger, so the scene answers them with no permission
// prompt: moving fast is a low hum (bass), a sudden change of direction a burst of noise
// (treble), and the pointer's height tilts the balance. Still pointer, silence.

import { LONGEST_FRAME_SAMPLES, SAMPLE_COUNT, type SoundSource } from "./sound.ts";

const SAMPLE_RATE = 44100; // Butterchurn's band maths assumes this rate.
const BASS_HERTZ = 70;

// Tuned by hand on the demo: an ordinary sweep across the window (about one window a second)
// reads as a third to a half of full, and a quick flick reaches it, so a push is clear but
// leaves room above it.
const FULL_SPEED = 3; //!< Window lengths a second that make the loudest hum.
const BASS_PEAK = 0.6; //!< The hum's loudest sample, -1 to 1.
const NOISE_PEAK = 0.35; //!< The noise's loudest sample: under the hum, as treble is busier.
const ATTACK_SECONDS = 0.03; // Fast enough to feel instant, slow enough not to click.
const RELEASE_SECONDS = 0.3; // A move fades over about a third of a second, like a drum.

const SHORTEST_GAP_MS = 4; // Two moves closer than this (one batch of events) aren't a speed.
const LONGEST_GAP_MS = 100; // A move after a rest starts a new gesture: no speed yet.
const SMALLEST_STEP = 0.002; // Steps shorter than this are jitter: their direction means nothing.
const GENTLEST_TURN = 0.25; // (1 - cos) / 2 of a 60° turn: curves gentler than this are quiet.

/** One pointer position, from a pointermove. */
export interface PointerMove {
    x: number; //!< Across the window, in lengths of its longer side.
    y: number; //!< Down the window, in the same lengths.
    height: number; //!< 0 at the window's bottom, 1 at its top.
    milliseconds: number; //!< The event's time stamp.
}

/** Pointer motion turned into samples, a frame at a time. Fed by noteMove(); see
 *  listenToPointer() for the page's events. */
export class PointerSound implements SoundSource {
    readonly sampleRate = SAMPLE_RATE;
    private readonly samples = new Uint8Array(SAMPLE_COUNT).fill(128);
    private readonly floats = new Float32Array(LONGEST_FRAME_SAMPLES);
    private lastMove?: PointerMove;
    private lastStep?: { x: number; y: number }; //!< The last step long enough to have a direction.
    private fastest = 0; //!< The fastest speed since the last frame, in window lengths a second.
    private sharpestTurn = 0; //!< The sharpest turn since the last frame, 0 to 1.
    private height = 0.5;
    private bass = 0; //!< The hum's level, 0 to 1, smoothed.
    private treble = 0; //!< The noise's level, 0 to 1, smoothed.
    private heardAt?: number; //!< The player's clock at the last frame.
    private noiseState = 0x9e3779b9;

    noteMove(move: PointerMove): void {
        const previous = this.lastMove;
        this.lastMove = move;
        this.height = Math.min(Math.max(move.height, 0), 1);
        if (!previous)
            return;

        const gap = move.milliseconds - previous.milliseconds;
        if (gap > LONGEST_GAP_MS) {
            this.lastStep = undefined; // A new gesture: its first step is no turn.
            return;
        }

        const step = { x: move.x - previous.x, y: move.y - previous.y };
        const distance = Math.hypot(step.x, step.y);
        const speed = distance / (Math.max(gap, SHORTEST_GAP_MS) / 1000);
        this.fastest = Math.max(this.fastest, speed);

        if (distance < SMALLEST_STEP)
            return;

        this.noteTurn(step, speed);
        this.lastStep = step;
    }

    /** Forgets the moves since the last frame, and the gesture they belong to. */
    forgetMoves(): void {
        this.fastest = 0;
        this.sharpestTurn = 0;
        this.lastMove = undefined;
        this.lastStep = undefined;
    }

    readSamples(seconds: number): Uint8Array {
        this.advanceTo(seconds);
        for (let i = 0; i < SAMPLE_COUNT; ++i)
            this.samples[i] = 128 + Math.round(this.sampleAt(seconds + i / SAMPLE_RATE) * 127);

        return this.samples;
    }

    /** The `count` samples up to `seconds`, so frame after frame they join up. */
    readFloats(seconds: number, count: number): Float32Array {
        this.advanceTo(seconds);
        const newest = this.floats.subarray(0, Math.min(count, LONGEST_FRAME_SAMPLES));
        for (let i = 0; i < newest.length; ++i)
            newest[i] = this.sampleAt(seconds - (newest.length - i) / SAMPLE_RATE);

        return newest;
    }

    /** A sharp turn, scaled by speed so a slow wobble stays quiet. */
    private noteTurn(step: { x: number; y: number }, speed: number): void {
        const previous = this.lastStep;
        if (!previous)
            return;

        const lengths = Math.hypot(step.x, step.y) * Math.hypot(previous.x, previous.y);
        const cosine = (step.x * previous.x + step.y * previous.y) / lengths;
        const turn = (1 - cosine) / 2; // 0 straight on, 1 straight back.
        const sharpness = Math.max(0, (turn - GENTLEST_TURN) / (1 - GENTLEST_TURN));
        const turnLevel = sharpness * Math.min(1, speed / FULL_SPEED);
        this.sharpestTurn = Math.max(this.sharpestTurn, turnLevel);
    }

    /** Moves the levels on to this frame, once a frame: the player reads twice per frame. */
    private advanceTo(seconds: number): void {
        if (seconds === this.heardAt)
            return;

        const previous = this.heardAt ?? seconds;
        const elapsed = Math.min(Math.max(seconds - previous, 0), 0.1);
        this.heardAt = seconds;

        const speedLevel = Math.min(1, this.fastest / FULL_SPEED);
        this.bass = followLevel(this.bass, speedLevel, elapsed, ATTACK_SECONDS);
        this.treble = followLevel(this.treble, this.sharpestTurn, elapsed, 0); // A burst: instant.
        this.fastest = 0;
        this.sharpestTurn = 0;
    }

    /** The sound at a moment, -1 to 1. Low in the window leans to the hum, high to the noise. */
    private sampleAt(seconds: number): number {
        const silent = this.bass === 0 && this.treble === 0;
        if (silent)
            return 0;

        const hum = BASS_PEAK * this.bass * (1 - 0.5 * this.height);
        const noise = NOISE_PEAK * this.treble * (0.5 + 0.5 * this.height);
        return hum * Math.sin(2 * Math.PI * BASS_HERTZ * seconds) + noise * this.nextNoise();
    }

    /** White noise, -1 to 1: xorshift, so tests hear the same noise every run. */
    private nextNoise(): number {
        let state = this.noiseState;
        state ^= state << 13;
        state ^= state >>> 17;
        state ^= state << 5;
        this.noiseState = state >>> 0;
        return this.noiseState / 0x80000000 - 1;
    }
}

/** A level eased toward `target`: rising over `attack` seconds, falling over the release.
 *  Below a thousandth it snaps to 0, so a still pointer is true silence. */
function followLevel(level: number, target: number, elapsed: number, attack: number): number {
    const seconds = target > level ? attack : RELEASE_SECONDS;
    const keep = seconds > 0 ? Math.exp(-elapsed / seconds) : 0;
    const next = target + (level - target) * keep;
    return next < 0.001 ? 0 : next;
}

/** Follows the pointer over the whole window (mouse, pen or finger) until stop(). Fingers are
 *  read from touchmove: once a drag scrolls the page, the browser stops sending pointermove. */
export function listenToPointer(): SoundSource {
    const sound = new PointerSound();
    const listening = new AbortController();
    const options = { passive: true, signal: listening.signal };

    const notePointer = (event: PointerEvent) => {
        if (event.pointerType !== "touch")
            sound.noteMove(readMove(event, event.timeStamp));
    };
    const noteTouch = (event: TouchEvent) => {
        const finger = event.touches[0];
        if (finger)
            sound.noteMove(readMove(finger, event.timeStamp));
    };

    window.addEventListener("pointermove", notePointer, options);
    window.addEventListener("touchmove", noteTouch, options);
    return Object.assign(sound, { stop: () => listening.abort() });
}

/** A position in the window, as noteMove() wants it. */
function readMove(point: { clientX: number; clientY: number }, milliseconds: number): PointerMove {
    const longerSide = Math.max(innerWidth, innerHeight, 1);
    return {
        x: point.clientX / longerSide,
        y: point.clientY / longerSide,
        height: 1 - point.clientY / Math.max(innerHeight, 1),
        milliseconds,
    };
}
