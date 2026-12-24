// The Envelope: how loud the sound wired in is, from 0 to 1. Settings from
// src/model/nodes/EnvelopeNode.cpp, the follower from src/engine/EnvelopeFollower.cpp.

import type { ParamDef, Settings } from "../params.ts";
import type { NodeDef } from "./node-def.ts";

const AUTO_LEVEL_SECONDS = 3; // How fast the loudest level it remembers fades.
const AUTO_LEVEL_FLOOR = 0.01; // Sound quieter than this (about -40 dB) isn't raised to 1.

const logParam = (name: string, low: number, high: number): ParamDef =>
    ({ name, low, high, logarithmic: true });

export const envelopeNode: NodeDef = {
    type: "envelope",
    params: [
        logParam("attack", 0.001, 1),
        logParam("release", 0.01, 5),
        logParam("gain", 0.1, 20),
        { name: "threshold", low: 0, high: 0.99 },
    ],
    signal: (_settings, inputs, id) => inputs.levels.get(id) ?? 0,
};

/** How far a one-pole filter moves toward its target each sample, for `seconds`. */
function stepFor(seconds: number, sampleRate: number): number {
    return 1 - Math.exp(-1 / (Math.max(seconds, 1e-4) * sampleRate));
}

/** One Envelope's level, followed a frame of sound at a time. */
export class EnvelopeFollower {
    private envelope = 0;
    private reference = AUTO_LEVEL_FLOOR;
    private level = 0;

    /** Follows `samples` (mono, -1 to 1) and returns the level after them, 0 to 1. */
    follow(samples: Float32Array, settings: Settings, sampleRate: number): number {
        if (samples.length === 0)
            return this.level;

        this.followAmplitude(samples, settings, sampleRate);

        const autoLevel = settings.autoLevel !== false;
        const gain = Number(settings.gain ?? 1);
        const raised = autoLevel ? this.envelope / this.reference : this.envelope * gain;
        const level = Math.min(Math.max(raised, 0), 1);
        const threshold = Math.min(Math.max(Number(settings.threshold ?? 0), 0), 0.99);

        this.level = level < threshold ? 0 : (level - threshold) / (1 - threshold);
        return this.level;
    }

    private followAmplitude(samples: Float32Array, settings: Settings, sampleRate: number): void {
        const attack = stepFor(Number(settings.attack ?? 0.01), sampleRate);
        const release = stepFor(Number(settings.release ?? 0.25), sampleRate);
        const fade = Math.exp(-1 / (AUTO_LEVEL_SECONDS * sampleRate));

        for (const sample of samples) {
            const amplitude = Math.abs(sample);
            const rising = amplitude > this.envelope;
            this.envelope += (amplitude - this.envelope) * (rising ? attack : release);
            this.reference = Math.max(this.envelope, this.reference * fade, AUTO_LEVEL_FLOOR);
        }
    }
}
