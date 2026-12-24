// Converts a Milkdrop .milk preset to Butterchurn's JSON, for build.mjs and pack.mjs. Runs at
// build or pack time only: none of the converter reaches the page.

import { readFile, writeFile } from "node:fs/promises";
import { createRequire } from "node:module";

// Where projectM (Zebra) and Butterchurn start a value a preset leaves out at different places,
// projectM's wins. Only motion vectors differ: Butterchurn draws them unless told not to.
const PROJECTM_DEFAULTS = { mv_a: 0 };

const converter = createRequire(import.meta.url)("milkdrop-preset-converter");

/** Writes `milkFile` as Butterchurn JSON to `jsonFile`. */
export async function convertMilkFile(milkFile, jsonFile) {
    const preset = await converter.convertPreset(await readFile(milkFile, "utf8"));
    preset.baseVals = { ...PROJECTM_DEFAULTS, ...preset.baseVals };
    await writeFile(jsonFile, JSON.stringify(preset));
}
