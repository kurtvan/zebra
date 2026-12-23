// The LFO: a number from 0 to 1 that rises and falls in a loop. A page has no MIDI clock, so it
// always runs on its "no clock" cycle, as Zebra does without one. src/model/nodes/LfoNode.cpp.

import type { Settings } from "../params.ts";
import { unitParam, type NodeDef } from "./node-def.ts";

/** The LFO's value at `x` (0 to 1) into its cycle. */
function readShape(shape: unknown, x: number): number {
    switch (shape) {
        case "triangle":
            return x < 0.5 ? 2 * x : 2 - 2 * x;
        case "saw":
            return x;
        case "square":
            return x < 0.5 ? 1 : 0;
        default:
            return 0.5 + 0.5 * Math.sin(2 * Math.PI * x);
    }
}

function readLfo(settings: Settings, seconds: number): number {
    const cycles = seconds / Number(settings.periodSeconds ?? 2);
    const x = cycles + Number(settings.phase ?? 0);
    return readShape(settings.shape, x - Math.floor(x));
}

export const lfoNode: NodeDef = {
    type: "lfo",
    label: "LFO",
    params: [unitParam("phase"), { name: "periodSeconds", low: 0.1, high: 60, logarithmic: true }],
    signal: (settings, inputs) => readLfo(settings, inputs.seconds),
};
