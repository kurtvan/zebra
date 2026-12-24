// Converts a Milkdrop .milk preset file to Butterchurn's JSON, for build.mjs and pack.mjs. Runs at
// build or pack time only: none of the converter reaches the page. The conversion itself is in
// milk-to-json.mjs, which Zebra's export runs too.

import { readFile, writeFile } from "node:fs/promises";
import { convertMilkText } from "./milk-to-json.mjs";

export { convertMilkText };

/** Writes `milkFile` as Butterchurn JSON to `jsonFile`. */
export async function convertMilkFile(milkFile, jsonFile) {
    const preset = await convertMilkText(await readFile(milkFile, "utf8"));
    await writeFile(jsonFile, JSON.stringify(preset));
}
