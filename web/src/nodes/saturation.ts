// The Saturation effect: src/model/nodes/SaturationNode.cpp.

import type { NodeDef } from "./node-def.ts";

export const saturationNode: NodeDef = {
    type: "saturation",
    label: "Saturation",
    params: [{ name: "saturation", low: 0, high: 2 }],
    effect: {
        glsl: "color = mix(vec3(dot(color, lumaWeights)), color, param.x);",
        pass: (settings) => [Number(settings.saturation ?? 1), 0, false],
    },
};
