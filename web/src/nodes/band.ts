// The Band: lets one frequency range of the sound through, for an Envelope to follow. A
// high-pass at "low", then a low-pass at "high", each two Butterworth biquads, as the app's
// src/engine/BandFilter.cpp. Settings: src/model/nodes/BandNode.cpp.

import type { ParamDef, Settings } from "../params.ts";
import type { NodeDef } from "./node-def.ts";

/** Moving one end past the other pushes it along, so the range never turns inside out. */
function rangeParam(name: "low" | "high"): ParamDef {
    return {
        name,
        low: 20,
        high: 20000,
        logarithmic: true,
        set: (settings, value) => {
            settings[name] = value;
            if (name === "low")
                settings.high = Math.max(Number(settings.high ?? 20000), value);
            else
                settings.low = Math.min(Number(settings.low ?? 20), value);
        },
    };
}

export const bandNode: NodeDef = {
    type: "band",
    params: [rangeParam("low"), rangeParam("high")],
};

type Biquad = [number, number, number, number, number]; // b0, b1, b2, a1, a2

/** The Audio EQ Cookbook's Butterworth biquad (Q = 1/√2) at `hertz`. */
function designBiquad(hertz: number, highPass: boolean, sampleRate: number): Biquad {
    const nyquist = sampleRate / 2;
    const w0 = (2 * Math.PI * Math.min(Math.max(hertz, 1), 0.9 * nyquist)) / sampleRate;
    const c = Math.cos(w0);
    const alpha = Math.sin(w0) / Math.SQRT2;
    const a0 = 1 + alpha;
    const b0 = (highPass ? 1 + c : 1 - c) / 2 / a0;
    const b1 = (highPass ? -(1 + c) : 1 - c) / a0;

    return [b0, b1, b0, (-2 * c) / a0, (1 - alpha) / a0];
}

/** One Band's filter. Keeps its state, so sound fed a frame at a time runs on smoothly. */
export class BandFilter {
    private stages: Biquad[] = [];
    private state: number[][] = [];
    private range = "";

    /** Filters `samples` (mono, -1 to 1) with the band in `settings`. */
    filter(samples: Float32Array, settings: Settings, sampleRate: number): Float32Array {
        this.design(Number(settings.low ?? 20), Number(settings.high ?? 20000), sampleRate);
        const out = new Float32Array(samples.length);

        for (let i = 0; i < samples.length; ++i)
            out[i] = this.filterSample(samples[i]);

        return out;
    }

    private filterSample(sample: number): number {
        let x = sample;
        for (let s = 0; s < this.stages.length; ++s) {
            const k = this.stages[s]; // b0, b1, b2, a1, a2
            const z = this.state[s];
            const y = k[0] * x + z[0];
            z[0] = k[1] * x - k[3] * y + z[1];
            z[1] = k[2] * x - k[4] * y;
            x = y;
        }

        return x;
    }

    private design(low: number, high: number, sampleRate: number): void {
        const range = `${low} ${high} ${sampleRate}`;
        if (range === this.range)
            return;

        // The low-pass only where the top end is below what the rate can hold.
        const lowPass = high < 0.45 * sampleRate;
        const highPassStage = designBiquad(low, true, sampleRate);
        const lowPassStage = designBiquad(high, false, sampleRate);
        this.stages = lowPass
            ? [highPassStage, highPassStage, lowPassStage, lowPassStage]
            : [highPassStage, highPassStage];

        if (this.state.length !== this.stages.length)
            this.state = this.stages.map(() => [0, 0]);

        this.range = range;
    }
}
