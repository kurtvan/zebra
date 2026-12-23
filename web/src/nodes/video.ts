// The Video source: a file from "source" ({ type: "file", path }), placed by "fit". Its speed
// is a setting wires can move. draw/video.ts plays it. src/model/nodes/VideoSourceNode.cpp.

import type { NodeDef } from "./node-def.ts";

export const videoNode: NodeDef = {
    type: "videoSource",
    label: "Video source",
    params: [{ name: "speed", low: 0.1, high: 4, logarithmic: true }],
};
