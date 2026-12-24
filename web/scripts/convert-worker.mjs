// One worker thread of check-shaders.mjs: converts .milk files to Butterchurn's JSON as they're
// posted to it, and catches what the HLSL parser says about a shader it can't read.

import { readFile } from "node:fs/promises";
import { parentPort } from "node:worker_threads";
import { convertMilkText } from "./presets.mjs";

// The HLSL parser prints its errors to the console: "filename.hlsl(97) : Undeclared identifier".
const parserErrors = [];
console.log = (text) => parserErrors.push(String(text).replace(/^filename\.hlsl/, ""));

parentPort.on("message", async (file) => parentPort.postMessage(await convertFile(file)));

async function convertFile(file) {
    parserErrors.length = 0;
    try {
        const { warp, comp } = await convertMilkText(await readFile(file, "utf8"));
        return { file, warp, comp, parserErrors: [...parserErrors] };
    } catch (error) {
        return { file, error: String(error?.message ?? error) };
    }
}
