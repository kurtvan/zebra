// Converts a Milkdrop preset's text to Butterchurn's JSON, with the fixes Zebra's presets need.
// Pure (no Node APIs), so the same code runs in Node (presets.mjs) and, bundled by
// app-files.mjs, inside Zebra's own export, in JavaScriptCore.

import converter from "milkdrop-preset-converter";
import { repairEquations } from "./equation-fixes.mjs";
import { repairGlsl } from "./glsl-fixes.mjs";
import { prepareHlsl } from "./hlsl-fixes.mjs";

// How visible motion vectors are is the one value that projectM (Zebra) and Butterchurn start at
// different places when a preset leaves it out: projectM hides them, Butterchurn draws them. The
// converter leaves it out too, when the preset sets it to Butterchurn's 1.
const MOTION_VECTORS_LINE = /^mv_a\s*=/i;

// A shader line in a .milk file: warp_12=`float3 crisp = tex2D(sampler_main, uv);
const SHADER_LINE = /^(warp|comp)_(\d+)=`?(.*)$/;

/** A .milk file's text as Butterchurn's preset object. */
export async function convertMilkText(milkText) {
    const lines = milkText.split(/\r?\n/);
    const warpHlsl = prepareShader(lines, "warp");
    const compHlsl = prepareShader(lines, "comp");

    const preset = await converter.convertPreset(lines.join("\n"));
    repairEquations(preset);
    preset.warp = repairGlsl(preset.warp, "warp", warpHlsl);
    preset.comp = repairGlsl(preset.comp, "comp", compHlsl);
    preset.baseVals.mv_a ??= lines.some((line) => MOTION_VECTORS_LINE.test(line)) ? 1 : 0;
    return preset;
}

/** Rewrites one of the preset's shaders in `lines` the way the converter needs it (hlsl-fixes),
 *  and returns it whole. */
function prepareShader(lines, kind) {
    const shaderLines = findShaderLines(lines, kind);
    const hlsl = prepareHlsl(shaderLines.map((line) => line.code).join("\n"));
    const prepared = hlsl.split("\n");

    shaderLines.forEach((line, i) => {
        lines[line.index] = `${kind}_${line.number}=\`${prepared[i]}`;
    });
    return hlsl;
}

/** The lines of one shader, in the order of their numbers. */
function findShaderLines(lines, kind) {
    const found = [];
    lines.forEach((text, index) => {
        const match = text.match(SHADER_LINE);
        if (match?.[1] === kind)
            found.push({ index, number: Number(match[2]), code: match[3] });
    });
    return found.sort((a, b) => a.number - b.number);
}
