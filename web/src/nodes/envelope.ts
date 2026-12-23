// The Envelope: how loud the sound wired in is, from 0 to 1. Settings from
// src/model/nodes/EnvelopeNode.cpp.

import type { ParamDef } from "../params.ts";
import type { NodeDef } from "./node-def.ts";

const logParam = (name: string, low: number, high: number): ParamDef =>
    ({ name, low, high, logarithmic: true });

export const envelopeNode: NodeDef = {
    type: "envelope",
    label: "Envelope",
    params: [
        logParam("attack", 0.001, 1),
        logParam("release", 0.01, 5),
        logParam("gain", 0.1, 20),
        { name: "threshold", low: 0, high: 0.99 },
    ],
    signal: (_settings, inputs, id) => inputs.levels.get(id) ?? 0,
};
