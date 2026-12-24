// The Milkdrop preset: its "path" is a .milk file, and the pack step puts Butterchurn's .json
// beside it. draw/milkdrop.ts runs it. src/model/nodes/MilkdropPresetNode.cpp.

import type { NodeDef } from "./node-def.ts";

/** The preset's inputs, in the app's order: a wire names one or gives its number. */
const INPUT_NAMES = ["feedback", "beforeComposite", "onTop", "texture", "audio"];

/** The name of the preset input a wire goes into: "onTop" for "onTop" or 2. */
export function presetInputName(input: number | string | undefined): string {
    return typeof input === "number" ? INPUT_NAMES[input] ?? String(input) : String(input);
}

export const milkdropNode: NodeDef = {
    type: "milkdropPreset",
    formerTypes: ["preset"],
    params: [],
    // The sound is the player's own: every preset hears it, wired or not.
    drawnInputs: ["feedback", "onTop", "audio"],
    inputName: presetInputName,
};
