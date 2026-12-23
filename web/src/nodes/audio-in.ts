// The Audio In: the sound coming in. On a page that's whatever the player hears (the steady
// beat, the mic or the track), whatever its "source". src/model/nodes/AudioInNode.cpp.

import type { NodeDef } from "./node-def.ts";

export const audioInNode: NodeDef = { type: "audioIn", label: "Audio In", params: [] };
