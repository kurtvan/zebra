// The sound side: a Band lets its range through, and an Envelope follows what it hears.

import assert from "node:assert/strict";
import { test } from "node:test";
import { LevelMeters } from "../src/levels.ts";
import { BandFilter } from "../src/nodes/band.ts";
import { EnvelopeFollower } from "../src/nodes/envelope.ts";
import { readFixtureGraph } from "./fixture.ts";

const RATE = 44100;

function tone(hertz: number, seconds: number): Float32Array {
    return Float32Array.from({ length: seconds * RATE }, (_, i) => Math.sin(2 * Math.PI * hertz * i / RATE));
}

function loudest(samples: Float32Array): number {
    return samples.slice(samples.length / 2).reduce((most, x) => Math.max(most, Math.abs(x)), 0);
}

test("a bass Band lets 60 Hz through and cuts 5 kHz", () => {
    const bass = { low: 20, high: 250 };

    assert.ok(loudest(new BandFilter().filter(tone(60, 0.5), bass, RATE)) > 0.8);
    assert.ok(loudest(new BandFilter().filter(tone(5000, 0.5), bass, RATE)) < 0.01);
});

test("an Envelope rises with sound and falls in silence", () => {
    const follower = new EnvelopeFollower();
    const settings = { attack: 0.01, release: 0.25, gain: 1, threshold: 0, autoLevel: false };

    assert.ok(follower.follow(tone(60, 0.2), settings, RATE) > 0.9);
    assert.ok(follower.follow(new Float32Array(RATE), settings, RATE) < 0.05);
});

test("the fixture's Envelope hears the bass through its Band, a frame at a time", () => {
    const graph = readFixtureGraph("clock-scene");
    const meters = new LevelMeters();
    const settingsOf = (entry: { node: object }) => entry.node as Record<string, unknown>;
    const measure = (samples: Float32Array) => {
        let level = 0;
        for (let at = 0; at < samples.length; at += 735) // 60 frames a second.
            level = meters.measure(graph, { samples: samples.subarray(at, at + 735), sampleRate: RATE, settingsOf }).get("envelope-1")!;
        return level;
    };

    assert.ok(measure(tone(60, 0.5)) > 0.9, "bass is loud");
    assert.ok(measure(tone(5000, 1)) < 0.05, "treble is cut");
});
