// Rewrites a preset's HLSL where milkdrop-preset-converter reads it differently from projectM
// (Zebra), without changing what it means. hlsl-groups.mjs does the operators; this does the
// names. Every fix keeps the line count: milk-to-json.mjs puts the lines back in the preset.

import { groupOperatorChains } from "./hlsl-groups.mjs";

const COMMENT = /\/\/[^\n]*|\/\*[\s\S]*?\*\//;

// `#define sampler_pic sampler_ruin`: one name standing for another.
const NAME_MACRO = /^[ \t]*#define[ \t]+(\w+)[ \t]+([A-Za-z_]\w*)[ \t]*(?=\/\/|\r?$)/gm;

/** `hlsl` as the converter needs it. */
export function prepareHlsl(hlsl) {
    return groupOperatorChains(useBuiltInNoise(expandDeclaredNames(hlsl)));
}

/** Writes out each name macro that's used to declare something: the converter puts brackets
 *  round a macro's text, and `sampler2D (sampler_ruin);` declares nothing. */
function expandDeclaredNames(hlsl) {
    let text = hlsl;
    for (const [definition, name, meaning] of hlsl.matchAll(NAME_MACRO)) {
        const isDeclared = new RegExp(`\\b(?:sampler(?:2D|3D)?|float\\d?|int)\\s+${name}\\b`).test(text);
        if (isDeclared)
            text = replaceName(text.replace(definition, ""), name, meaning);
    }
    return text;
}

/** Reads sampler_fw_noise... as sampler_noise...: the same noise, filtered and wrapped, which is
 *  what the plain name means already and the only one Butterchurn has. The preset's own
 *  declaration goes, as the converter would make a flat texture of a noise volume. */
function useBuiltInNoise(hlsl) {
    return hlsl
        .replace(/^([ \t]*)sampler(?:2D|3D)?\s+sampler_fw_noise\w*\s*;/gm, "$1")
        .replace(/\bsampler_fw_noise/g, "sampler_noise");
}

function replaceName(hlsl, name, meaning) {
    const commentOrName = new RegExp(`${COMMENT.source}|\\b${name}\\b`, "g");
    return hlsl.replace(commentOrName, (match) => (match === name ? meaning : match));
}
