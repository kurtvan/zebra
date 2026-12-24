// Every node type the player supports, by its show-file name. A type not here is still read,
// named in the player's list of unsupported nodes, and drawn as transparent black.

import { audioInNode } from "./audio-in.ts";
import { bandNode } from "./band.ts";
import { colourKeyNode } from "./colour-key.ts";
import { constantNode } from "./constant.ts";
import { contrastNode } from "./contrast.ts";
import { envelopeNode } from "./envelope.ts";
import { imageNode } from "./image.ts";
import { invertNode } from "./invert.ts";
import { isfShaderNode } from "./isf-shader.ts";
import { lfoNode } from "./lfo.ts";
import { lumaGateNode } from "./luma-gate.ts";
import { mathNode } from "./math.ts";
import { milkdropNode } from "./milkdrop.ts";
import type { NodeDef } from "./node-def.ts";
import { opacityNode } from "./opacity.ts";
import { saturationNode } from "./saturation.ts";
import { videoNode } from "./video.ts";
import { viewportNode } from "./viewport.ts";

const SUPPORTED: NodeDef[] = [
    milkdropNode, imageNode, videoNode, isfShaderNode,
    contrastNode, saturationNode, opacityNode, lumaGateNode, invertNode,
    colourKeyNode,
    viewportNode,
    lfoNode, constantNode, mathNode,
    audioInNode, bandNode, envelopeNode,
];

const BY_TYPE = new Map<string, NodeDef>();
for (const def of SUPPORTED) {
    for (const type of [def.type, ...(def.formerTypes ?? [])])
        BY_TYPE.set(type, def);
}

/** The definition for a show file's node type, or undefined if the player can't run it. */
export function findNodeDef(type: string): NodeDef | undefined {
    return BY_TYPE.get(type);
}
