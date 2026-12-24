// The Luma gate effect: cuts dark pixels (or bright ones, inverted).
// src/model/nodes/LumaGateNode.cpp.

import { unitParam, type NodeDef } from "./node-def.ts";

export const lumaGateNode: NodeDef = {
    type: "lumaGate",
    params: [unitParam("threshold"), unitParam("softness")],
    effect: {
        cutsPicture: true,
        glsl: `
            color = clamp(color, 0.0, 1.0);
            float luma = dot(color, lumaWeights);
            float edge = param.y * 0.5;
            float mask = edge > 0.0 ? smoothstep(param.x - edge, param.x + edge, luma) : step(param.x, luma);
            alpha *= flag ? 1.0 - mask : mask;`,
        pass: (settings) => [
            Number(settings.threshold ?? 0),
            Number(settings.softness ?? 0),
            settings.invert === true,
        ],
    },
};
