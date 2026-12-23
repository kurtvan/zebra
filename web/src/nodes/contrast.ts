// The Contrast effect: src/model/nodes/ContrastNode.cpp. Keep the step in step with the app
// until the shaders move to shaders/ (#450).

import type { NodeDef } from "./node-def.ts";

export const contrastNode: NodeDef = {
    type: "contrast",
    label: "Contrast",
    params: [
        {
            name: "contrast",
            low: 0,
            high: 100,
            logarithmic: true,
            floor: (shown) => (shown < 10 ? 0.01 : 1), // Its format: "%.2f" below 10, else "%.0f".
        },
    ],
    effect: {
        glsl: "color = (color - 0.5) * param.x + 0.5;",
        pass: (settings) => [Number(settings.contrast ?? 1), 0, false],
    },
};
