// The stand-in sound before the visitor clicks: a made-up kick on every beat at the scene's
// tempo, and a softer tick between beats, so presets that follow bass and mids keep moving.
// A tempo of 0 is silence.

import { LONGEST_FRAME_SAMPLES, SAMPLE_COUNT, type SoundSource } from "./sound.ts";

const SAMPLE_RATE = 44100; // Butterchurn's band maths assumes this rate.
const KICK_HERTZ = 80;
const TICK_HERTZ = 900;
const PEAK = 120 / 128; // The loudest sample, a little under full scale.

/** A fixed-tempo beat, computed for each frame: no audio device, so no click is needed. */
export class SteadyBeat implements SoundSource {
    readonly sampleRate = SAMPLE_RATE;
    private readonly samples = new Uint8Array(SAMPLE_COUNT);
    private readonly floats = new Float32Array(LONGEST_FRAME_SAMPLES);
    private readonly secondsPerBeat: number;

    constructor(beatsPerMinute: number) {
        this.secondsPerBeat = beatsPerMinute > 0 ? 60 / beatsPerMinute : 0;
        this.samples.fill(128);
    }

    readSamples(seconds: number): Uint8Array {
        const silent = this.secondsPerBeat === 0;
        if (silent)
            return this.samples;

        for (let i = 0; i < SAMPLE_COUNT; ++i) {
            const level = this.levelAt(seconds + i / SAMPLE_RATE);
            this.samples[i] = 128 + Math.round(level * PEAK * 128);
        }

        return this.samples;
    }

    /** The `count` samples up to `seconds`, so frame after frame they join up. */
    readFloats(seconds: number, count: number): Float32Array {
        const newest = this.floats.subarray(0, Math.min(count, LONGEST_FRAME_SAMPLES));
        if (this.secondsPerBeat === 0)
            return newest; // Never written: all zeros.

        for (let i = 0; i < newest.length; ++i)
            newest[i] = PEAK * this.levelAt(seconds - (newest.length - i) / SAMPLE_RATE);

        return newest;
    }

    /** The beat's level, -1 to 1, at a moment: each sound fades quickly after it starts. */
    private levelAt(seconds: number): number {
        if (seconds < 0)
            return 0; // Before the scene started.

        const sinceBeat = seconds % this.secondsPerBeat;
        const sinceTick = (seconds + this.secondsPerBeat / 2) % this.secondsPerBeat;

        const kick = Math.exp(-sinceBeat * 9) * Math.sin(2 * Math.PI * KICK_HERTZ * sinceBeat);
        const tick = Math.exp(-sinceTick * 30) * Math.sin(2 * Math.PI * TICK_HERTZ * sinceTick);

        return 0.8 * kick + 0.2 * tick;
    }
}
