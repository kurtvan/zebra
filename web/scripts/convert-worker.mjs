// One worker thread of check-shaders.mjs: converts .milk files to Butterchurn's JSON as they're
// posted to it, and catches what the HLSL parser says about a shader it can't read, and which
// equations Butterchurn couldn't load.

import { readFile } from "node:fs/promises";
import { parentPort } from "node:worker_threads";
import { findBrokenEquations } from "./equation-fixes.mjs";
import { convertMilkText } from "./presets.mjs";

// The HLSL parser prints its errors to the console: "filename.hlsl(97) : Undeclared identifier".
const parserErrors = [];
console.log = (text) => parserErrors.push(String(text).replace(/^filename\.hlsl/, ""));

parentPort.on("message", async (file) => parentPort.postMessage(await convertFile(file)));

async function convertFile(file) {
    parserErrors.length = 0;
    try {
        const preset = await convertMilkText(await readFile(file, "utf8"));
        const { warp, comp } = preset;
        const brokenEquations = findBrokenEquations(preset);
        return { file, warp, comp, parserErrors: [...parserErrors], brokenEquations };
    } catch (error) {
        return { file, error: String(error?.message ?? error) };
    }
}
