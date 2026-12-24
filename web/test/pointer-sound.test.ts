// Pointer sound: a still pointer is silence, speed is a bass hum that fades after the pointer
// stops, a sharp change of direction is treble, and the pointer's height tilts the balance.

import assert from "node:assert/strict";
import { test } from "node:test";
import { PointerSound, type PointerMove } from "../src/audio/pointer-sound.ts";
import { BandFilter } from "../src/nodes/band.ts";

const RATE = 44100;
const FRAME_SECONDS = 1 / 60;
const BASS = { low: 20, high: 250 };
const TREBLE = { low: 4000, high: 16000 };

/** A frame's sound since the last, read as the player does: the 8-bit window, then the floats. */
function readFrame(sound: PointerSound, seconds: number): Float32Array {
    sound.readSamples(seconds);
    return sound.readFloats(seconds, Math.round(FRAME_SECONDS * RATE));
}

/** Moves the pointer a step each frame for `frames` frames, from `start`; `stepAt(frame)` gives
 *  each step. Returns every frame's sound, end to end. */
function movePointer(sound: PointerSound, frames: number, stepAt: (frame: number) => number[],
                     start = 0, height = 0.5): Float32Array {
    const heard = new Float32Array(frames * Math.round(FRAME_SECONDS * RATE));
    let [x, y] = [0.5, 0.3];
    for (let frame = 0; frame < frames; ++frame) {
        const [dx, dy] = stepAt(frame);
        [x, y] = [x + dx, y + dy];
        const seconds = start + (frame + 1) * FRAME_SECONDS;
        const move: PointerMove = { x, y, height, milliseconds: seconds * 1000 };
        sound.noteMove(move);
        heard.set(readFrame(sound, seconds), frame * Math.round(FRAME_SECONDS * RATE));
    }
    return heard;
}

/** The last of `frames` frames' sound after `start`, with the pointer resting. */
function readStillFrames(sound: PointerSound, start: number, frames: number): Float32Array {
    let heard = new Float32Array(0);
    for (let frame = 1; frame <= frames; ++frame)
        heard = readFrame(sound, start + frame * FRAME_SECONDS);
    return heard;
}

function loudest(samples: Float32Array): number {
    return samples.reduce((most, x) => Math.max(most, Math.abs(x)), 0);
}

function loudestIn(samples: Float32Array, band: { low: number; high: number }): number {
    const filtered = new BandFilter().filter(samples, band, RATE);
    return loudest(filtered.subarray(filtered.length / 2));
}

/** One window length a second, straight across: an ordinary sweep. */
const sweep = () => [1 / 60, 0];

test("a pointer that never moves is silence", () => {
    const sound = new PointerSound();
    sound.noteMove({ x: 0.5, y: 0.5, height: 0.5, milliseconds: 0 });

    assert.ok(sound.readSamples(1).every((sample) => sample === 128));
    assert.equal(loudest(sound.readFloats(1, 735)), 0);
});

test("a faster pointer makes a louder hum, capped below full scale", () => {
    const slow = loudest(movePointer(new PointerSound(), 30, () => [0.2 / 60, 0]));
    const ordinary = loudest(movePointer(new PointerSound(), 30, sweep));
    const flick = loudest(movePointer(new PointerSound(), 30, () => [10 / 60, 0]));

    assert.ok(slow > 0 && slow < ordinary, `${slow} should be under ${ordinary}`);
    assert.ok(ordinary > 0.1 && ordinary < 0.3, `an ordinary sweep reads ${ordinary}`);
    assert.ok(flick > ordinary && flick <= 0.61, `a flick reads ${flick}`);
});

test("the hum is bass, and fades over about 300 ms once the pointer stops", () => {
    const sound = new PointerSound();
    const moving = movePointer(sound, 30, sweep);
    assert.ok(loudestIn(moving, BASS) > 5 * loudestIn(moving, TREBLE), "a straight sweep is bass");

    const stoppedAt = 30 * FRAME_SECONDS;
    const at300ms = loudest(readStillFrames(sound, stoppedAt, 18));
    const atTwoSeconds = loudest(readStillFrames(sound, stoppedAt + 0.3, 102));
    assert.ok(at300ms > 0.2 * loudest(moving) && at300ms < 0.6 * loudest(moving), `${at300ms}`);
    assert.equal(atTwoSeconds, 0, "silent again two seconds later");
});

test("a sharp change of direction adds treble that a straight sweep doesn't", () => {
    const zigzag = (frame: number) => [frame % 6 < 3 ? 1 / 60 : -1 / 60, 0];
    const straight = loudestIn(movePointer(new PointerSound(), 30, sweep), TREBLE);
    const turning = loudestIn(movePointer(new PointerSound(), 30, zigzag), TREBLE);

    assert.ok(turning > 0.05, `a zigzag's treble reads ${turning}`);
    assert.ok(turning > 10 * straight, `${turning} should be well over ${straight}`);
});

test("the pointer low in the window leans to bass, high to treble", () => {
    const zigzag = (frame: number) => [frame % 6 < 3 ? 1 / 60 : -1 / 60, 0];
    const low = movePointer(new PointerSound(), 30, zigzag, 0, 0);
    const high = movePointer(new PointerSound(), 30, zigzag, 0, 1);

    assert.ok(loudestIn(low, BASS) > loudestIn(high, BASS));
    assert.ok(loudestIn(high, TREBLE) > loudestIn(low, TREBLE));
});

test("sweeping back after a rest is a new gesture, not a sharp turn", () => {
    const sound = new PointerSound();
    movePointer(sound, 20, sweep);
    const back = movePointer(sound, 20, () => [-1 / 60, 0], 1); // A second's rest between.

    assert.ok(loudestIn(back, TREBLE) < 0.01, `${loudestIn(back, TREBLE)} should be near 0`);
});

test("a flick while the player isn't drawing is forgotten when drawing restarts", () => {
    const flickDuringPause = (forget: boolean) => {
        const sound = new PointerSound();
        readFrame(sound, 5); // The last frame before the pause.
        for (const [i, x] of [0.5, 0.6, 0.5].entries()) // Out and straight back, quickly.
            sound.noteMove({ x, y: 0.3, height: 0.5, milliseconds: 5100 + i * 16 });

        if (forget)
            sound.forgetMoves();
        return loudest(readFrame(sound, 5 + FRAME_SECONDS));
    };

    assert.ok(flickDuringPause(false) > 0.1, "without forgetting, the flick bursts");
    assert.equal(flickDuringPause(true), 0);
});
