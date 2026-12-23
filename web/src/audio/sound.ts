// What the preset hears each frame. Every source (the stand-in beat, the mic, a track) gives
// the same thing: a short window of samples, as Butterchurn reads them from an analyser.

/** Samples per frame: Butterchurn's FFT size. */
export const SAMPLE_COUNT = 1024;

/** A sound the preset can follow. */
export interface SoundSource {
    /** The latest samples, 0 to 255 with 128 as silence. `seconds` is the player's clock. */
    readSamples(seconds: number): Uint8Array;
    /** Lets go of what the source holds open (the mic, a playing track), when it is swapped. */
    stop?(): void;
    readonly sampleRate: number; //!< Samples a second.
}

/** The last `count` of `samples`, as -1 to 1: the sound since the last frame, for Envelopes. */
export function takeNewestSamples(samples: Uint8Array, count: number): Float32Array {
    const newest = samples.subarray(Math.max(0, samples.length - count));
    return Float32Array.from(newest, (sample) => (sample - 128) / 128);
}
