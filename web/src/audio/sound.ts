// What the preset and the Envelopes hear each frame. Every source (the stand-in beat, the mic,
// a track) gives the same two things: a short window of 8-bit samples, as Butterchurn reads them
// from an analyser, and the sound since the last frame as floats, for the Envelopes.

/** Samples per frame for the preset: Butterchurn's FFT size. */
export const SAMPLE_COUNT = 1024;

/** The most float samples one frame can read: a frame of about 1/6 s at 48 kHz. A longer
 *  stall loses the oldest, as the player's step is capped anyway. */
export const LONGEST_FRAME_SAMPLES = 8192;

/** What a scene hears before the visitor picks the mic or a track: the stand-in beat, or their
 *  pointer's motion (silent while it rests). */
export type SoundChoice = "beat" | "pointer";

/** A sound the preset can follow. */
export interface SoundSource {
    /** The latest samples, 0 to 255 with 128 as silence. `seconds` is the player's clock. */
    readSamples(seconds: number): Uint8Array;
    /** The newest `count` samples, -1 to 1, at most LONGEST_FRAME_SAMPLES: the sound since the
     *  last frame, for the Envelopes. Full precision, so near-silence reads near 0. */
    readFloats(seconds: number, count: number): Float32Array;
    /** Lets go of what the source holds open (the mic, a playing track), when it is swapped. */
    stop?(): void;
    /** Drops input gathered while the player wasn't drawing (a pointer flicked during a pause),
     *  so it doesn't all play at once when drawing restarts. */
    forgetMoves?(): void;
    readonly sampleRate: number; //!< Samples a second.
}
