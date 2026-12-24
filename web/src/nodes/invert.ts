// The Invert effect: flips the picture's colours (1 - rgb), its alpha kept, mixed in by Amount.
// src/model/nodes/InvertNode.cpp.

import { unitParam, type NodeDef } from "./node-def.ts";

export const invertNode: NodeDef = {
    type: "invert",
    params: [unitParam("amount")],
    effect: {
        glsl: "color = mix(color, 1.0 - clamp(color, 0.0, 1.0), param.x);",
        pass: (settings) => [Number(settings.amount ?? 1), 0, false],
    },
};
