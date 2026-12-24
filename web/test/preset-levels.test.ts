// Tests what a preset hears as bass, mid and treb where silence and sound meet
// (src/draw/preset-levels.ts), with Butterchurn's own analysis, frame after frame at 60 a second.
// Run: npm test.

import assert from "node:assert/strict";
import { createRequire } from "node:module";
import { test } from "node:test";
import type { ButterchurnVisualizer } from "butterchurn";
import { PointerSound } from "../src/audio/pointer-sound.ts";
import { SAMPLE_COUNT } from "../src/audio/sound.ts";
import { SteadyBeat } from "../src/audio/steady-beat.ts";
import { readSilenceAsOne } from "../src/draw/preset-levels.ts";

const FPS = 60;
const SMALLEST_JUMP = 0.05; // In one frame.

/** What an ear can be given: the pointer's sound while it sweeps across the window, or rests. */
type Sound = "beat" | "silence" | "sweep" | "rest";

type Renderer = ButterchurnVisualizer["renderer"]
    & { audio: { updateAudio(mono: Uint8Array, left: Uint8Array, right: Uint8Array): void } };

/** A Butterchurn that hears but draws nothing: its WebGL and page do nothing. */
function makeRenderer(): Renderer {
    const doNothing = () => ({});
    const isConstant = (name: string | symbol) => /^[A-Z_0-9]+$/.test(String(name));
    const context = new Proxy({}, { get: (_, name) => isConstant(name) ? 1 : doNothing });
    const canvas = { getContext: () => context };
    const page = { window: globalThis, Image: class {}, document: { createElement: () => canvas } };
    Object.assign(globalThis, page);

    const butterchurn = createRequire(import.meta.url)("butterchurn").default;
    const size = { width: 64, height: 64, pixelRatio: 1 };
    return butterchurn.createVisualizer(null, canvas, size).renderer;
}

/** A preset's ears, and what they've read. */
class Ears {
    readonly renderer = makeRenderer();
    private frame = 0;
    private readonly beat = new SteadyBeat(120);
    private readonly pointer = new PointerSound();
    private readonly silence = new Uint8Array(SAMPLE_COUNT).fill(128);

    /** Every frame's six levels over `seconds` of `sound`. */
    hear(sound: Sound, seconds: number): number[][] {
        const { audio, audioLevels } = this.renderer;
        return Array.from({ length: seconds * FPS }, () => {
            const samples = this.readSamples(sound, this.frame / FPS);
            audio.updateAudio(samples, samples, samples);
            audioLevels.updateAudioLevels(FPS, this.frame++);
            return [...audioLevels.val, ...audioLevels.att];
        });
    }

    private readSamples(sound: Sound, now: number): Uint8Array {
        if (sound === "silence")
            return this.silence;
        if (sound === "beat")
            return this.beat.readSamples(now);

        if (sound === "sweep") // One window length a second.
            this.pointer.noteMove({ x: now, y: 0.5, height: 0.5, milliseconds: now * 1000 });
        return this.pointer.readSamples(now);
    }
}

function makeEars(): Ears {
    const ears = new Ears();
    readSilenceAsOne(ears.renderer.audioLevels);
    return ears;
}

function findLoudest(frames: number[][]): number {
    return Math.max(...frames.flat());
}

function findLargestStep(frames: number[][]): number {
    const steps = frames.slice(1).flatMap((levels, i) =>
        levels.map((level, band) => Math.abs(level - frames[i][band])));
    return Math.max(...steps);
}

test("silence reads 1 from before the first frame, for good", () => {
    const ears = makeEars();
    const { val, att } = ears.renderer.audioLevels;

    assert.deepEqual([...val, ...att], [1, 1, 1, 1, 1, 1], "a preset's init equations read them");
    assert.ok(ears.hear("silence", 40).flat().every((level) => level === 1));
});

test("the first sound after silence doesn't jump", () => {
    const ears = makeEars();
    ears.hear("silence", 30);
    const [first, , , usual] = Array.from({ length: 4 }, () => findLoudest(ears.hear("beat", 5)));

    assert.ok(first < usual * 1.5, `reads up to ${first}, and later ${usual}`); // projectM: 250.
});

test("when sound stops, the levels ease from 0 to 1 and stay there", () => {
    const ears = makeEars();
    ears.hear("beat", 20);
    const [firstSecond, rest] = [ears.hear("silence", 1), ears.hear("silence", 90)];

    assert.equal(firstSecond.at(-1)![0], 0, "a gap in the music reads 0");
    assert.ok(findLargestStep(rest) < SMALLEST_JUMP, `jumps by ${findLargestStep(rest)}`);
    assert.ok(rest.slice(5 * FPS).flat().every((level) => level === 1));
});

test("sound comes back from a pause as loud as it left", () => {
    const ears = makeEars();
    ears.hear("beat", 20);
    const before = findLoudest(ears.hear("beat", 5));
    ears.hear("silence", 30);
    const after = findLoudest(ears.hear("beat", 5));

    assert.ok(after < before * 1.5, `${after} after the pause, ${before} before`);
});

test("short sounds between long pauses don't grow louder", () => {
    for (const [sound, pause] of [["beat", "silence"], ["sweep", "rest"]] as const) {
        const ears = makeEars();
        const peaks = Array.from({ length: 10 }, () => {
            const peak = findLoudest(ears.hear(sound, 0.5));
            ears.hear(pause, 10);
            return peak;
        });

        assert.ok(peaks.at(-1)! < peaks[1] * 1.3, `${sound}: ${peaks}`);
    }
});

test("steady sound is heard as Butterchurn hears it", () => {
    const [ours, plain] = [makeEars(), new Ears()];
    ours.hear("beat", 20);
    plain.hear("beat", 20);
    const expected = plain.hear("beat", 5).flat();

    ours.hear("beat", 5).flat().forEach((level, i) =>
        assert.ok(Math.abs(level - expected[i]) < 0.01, `${level}, not ${expected[i]}`));
});
