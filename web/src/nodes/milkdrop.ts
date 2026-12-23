// The Milkdrop preset: its "path" is a .milk file, and the pack step puts Butterchurn's .json
// beside it. draw/milkdrop.ts runs it. src/model/nodes/MilkdropPresetNode.cpp.

import type { NodeDef } from "./node-def.ts";

export const milkdropNode: NodeDef = {
    type: "milkdropPreset",
    formerTypes: ["preset"],
    label: "Milkdrop preset",
    params: [],
};
