// The Image: a still picture from "path", placed by "fit" (fill, fit or stretch).
// draw/image.ts draws it. src/model/nodes/ImageNode.cpp.

import type { NodeDef } from "./node-def.ts";

export const imageNode: NodeDef = { type: "image", label: "Image", params: [] };
