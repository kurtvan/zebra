// The Opacity effect: how strongly a picture goes into what it's wired to.
// src/model/nodes/OpacityNode.cpp.

import { unitParam, type NodeDef } from "./node-def.ts";

export const opacityNode: NodeDef = {
    type: "opacity",
    formerTypes: ["mix"],
    params: [unitParam("opacity")],
    effect: {
        cutsPicture: true,
        glsl: "alpha *= param.x;",
        pass: (settings) => [Number(settings.opacity ?? 1), 0, false],
    },
};
