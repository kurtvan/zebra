// Converts a Milkdrop preset's text to Butterchurn's JSON, with the fixes Zebra's presets need.
// Pure (no Node APIs), so the same code runs in Node (presets.mjs) and, bundled by
// converter-bundle.mjs, inside Zebra's own export, in JavaScriptCore.

import converter from "milkdrop-preset-converter";
import { groupOperatorChains } from "./hlsl-groups.mjs";

// Where projectM (Zebra) and Butterchurn start a value a preset leaves out at different places,
// projectM's wins. Only motion vectors differ: Butterchurn draws them unless told not to.
const PROJECTM_DEFAULTS = { mv_a: 0 };

// A texture the preset declares, as the converter writes it: without "uniform", which GLSL
// needs (and Butterchurn looks for, to bind the texture).
const BARE_SAMPLER = /^(\s*)(sampler[23]D\s+sampler_\w+\s*;)/gm;

// A shader line in a .milk file: warp_12=`float3 crisp = tex2D(sampler_main, uv);
const SHADER_LINE = /^(warp|comp)_(\d+)=`?(.*)$/;

/** A .milk file's text as Butterchurn's preset object. */
export async function convertMilkText(milkText) {
    const preset = await converter.convertPreset(bracketShaders(milkText));
    preset.warp = declareSamplersUniform(preset.warp);
    preset.comp = declareSamplersUniform(preset.comp);
    preset.baseVals = { ...PROJECTM_DEFAULTS, ...preset.baseVals };
    return preset;
}

/** The .milk text with its warp and comp shaders bracketed for the converter (hlsl-groups). */
function bracketShaders(milkText) {
    const lines = milkText.split(/\r?\n/);
    for (const kind of ["warp", "comp"]) {
        const shaderLines = findShaderLines(lines, kind);
        const code = shaderLines.map((line) => line.code).join("\n");
        const bracketed = groupOperatorChains(code).split("\n");

        shaderLines.forEach((line, i) => {
            lines[line.index] = `${kind}_${line.number}=\`${bracketed[i]}`;
        });
    }
    return lines.join("\n");
}

/** The converted GLSL with each of the preset's own textures declared uniform. */
function declareSamplersUniform(glsl) {
    return glsl.replace(BARE_SAMPLER, "$1uniform $2");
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
