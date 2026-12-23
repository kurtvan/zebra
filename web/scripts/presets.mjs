// Converts a Milkdrop .milk preset to Butterchurn's JSON, for build.mjs and pack.mjs. Runs at
// build or pack time only: none of the converter reaches the page.

import { readFile, writeFile } from "node:fs/promises";
import { createRequire } from "node:module";
import { groupOperatorChains } from "./hlsl-groups.mjs";

// Where projectM (Zebra) and Butterchurn start a value a preset leaves out at different places,
// projectM's wins. Only motion vectors differ: Butterchurn draws them unless told not to.
const PROJECTM_DEFAULTS = { mv_a: 0 };

// A texture the preset declares, as the converter writes it: without "uniform", which GLSL
// needs (and Butterchurn looks for, to bind the texture).
const BARE_SAMPLER = /^(\s*)(sampler[23]D\s+sampler_\w+\s*;)/gm;

// A shader line in a .milk file: warp_12=`float3 crisp = tex2D(sampler_main, uv);
const SHADER_LINE = /^(warp|comp)_(\d+)=`?(.*)$/;

const converter = createRequire(import.meta.url)("milkdrop-preset-converter");

/** Writes `milkFile` as Butterchurn JSON to `jsonFile`. */
export async function convertMilkFile(milkFile, jsonFile) {
    const preset = await convertMilkText(await readFile(milkFile, "utf8"));
    await writeFile(jsonFile, JSON.stringify(preset));
}

/** A .milk file's text as Butterchurn's preset object. */
export async function convertMilkText(milkText) {
    const preset = await converter.convertPreset(bracketShaders(milkText));
    preset.warp = declareSamplersUniform(preset.warp);
    preset.comp = declareSamplersUniform(preset.comp);
    preset.baseVals = { ...PROJECTM_DEFAULTS, ...preset.baseVals };
    return preset;
}

/** The .milk text with its warp and comp shaders bracketed for the converter (hlsl-groups). */
export function bracketShaders(milkText) {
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
export function declareSamplersUniform(glsl) {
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
