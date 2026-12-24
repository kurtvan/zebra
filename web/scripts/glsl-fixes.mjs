// Repairs the GLSL milkdrop-preset-converter writes, so it means in Butterchurn what the preset's
// HLSL means in projectM (Zebra). The converter puts the whole preset in one function,
// main_shader_sentinel, which can't see what Butterchurn works out in main(), and it writes some
// globals in ways only desktop GLSL accepts. Used by milk-to-json.mjs, so it runs in Zebra too:
// no lookbehind in patterns, which JavaScriptCore on macOS 12 doesn't know.

import { listGlobalInts, splitAtCommas } from "./shader-text.mjs";

const SIGNATURE = "vec4 main_shader_sentinel(vec2 uv) {";
const CALL = "main_shader_sentinel(uv)";

// A texture the preset declares, as the converter writes it: without "uniform", which GLSL
// needs (and Butterchurn looks for, to bind the texture).
const BARE_SAMPLER = /^(\s*)(sampler[23]D\s+sampler_\w+\s*;)/gm;

// What projectM gives a preset at each pixel beside uv, worked out in Butterchurn's main().
// `rad` and `ang` aren't Butterchurn's own variables of those names: its rad is half of
// projectM's, its ang is measured from another axis, and both ignore the picture's shape.
const FROM_CENTRE = "((uv_orig * 2.0 - 1.0) * aspect.xy)";
const ANGLE = `atan(${FROM_CENTRE}.y, ${FROM_CENTRE}.x)`;
const PIXEL_INPUTS = {
    warp: [
        { type: "float", name: "rad", value: `length(${FROM_CENTRE})` },
        { type: "float", name: "ang", value: ANGLE },
    ],
    comp: [
        // 1 in the corners, and 0 to 2 pi: projectM's composite differs from its warp here.
        { type: "float", name: "rad", value: `(length(${FROM_CENTRE}) / length(aspect.xy))` },
        { type: "float", name: "ang", value: `mod(${ANGLE} + 6.2831853, 6.2831853)` },
        { type: "vec3", name: "hue_shader", value: "hue_shader" },
    ],
};

const DECLARATION = /^\s*(?:float|bool|u?int|[biu]?vec[234]|mat[234](?:x[234])?)\s+(.*);\s*$/;
const TYPE_NAME = /^(?:float|bool|u?int|[biu]?vec[234]|mat[234](?:x[234])?|true|false)$/;

/** The converted `glsl` of a `kind` ("warp" or "comp") shader, repaired. `hlsl` is the source it
 *  came from. */
export function repairGlsl(glsl, kind, hlsl) {
    const start = glsl.indexOf(SIGNATURE);
    if (start < 0)
        return glsl; // No shader, or one the converter couldn't read.

    let header = glsl.slice(0, start).replace(BARE_SAMPLER, "$1uniform $2");
    let body = glsl.slice(start);

    if (kind === "comp" && !listVisibleNames(header, body).has("uv_orig"))
        body = body.replace(/\buv_orig\b/g, "uv"); // One and the same in projectM's composite.

    body = passPixelInputs(header, body, PIXEL_INPUTS[kind]);
    [header, body] = initialiseGlobalsInBody(header, body);
    return restoreGlobalInts(header, hlsl) + body;
}

/** Hands main_shader_sentinel each of `inputs` it uses and doesn't declare itself. */
function passPixelInputs(header, body, inputs) {
    const declared = listVisibleNames(header, body);
    const passed = inputs.filter(({ name }) => usesName(body, name) && !declared.has(name));
    if (passed.length === 0)
        return body;

    const parameters = passed.map(({ type, name }) => `${type} ${name}`).join(", ");
    const values = passed.map(({ value }) => value).join(", ");
    return body
        .replace(SIGNATURE, `vec4 main_shader_sentinel(vec2 uv, ${parameters}) {`)
        .replace(CALL, `main_shader_sentinel(uv, ${values})`);
}

/** WebGL's GLSL starts a global only at a constant, so one that starts at anything else
 *  (`float2 pix = texsize.zw;`) gets its value first thing in the body instead. */
function initialiseGlobalsInBody(header, body) {
    const assignments = [];
    const lines = header.split("\n").map((line) => {
        const declarators = line.startsWith(" ") ? null : line.match(DECLARATION)?.[1];
        if (!declarators)
            return line;

        const kept = splitAtCommas(declarators).map((declarator) => {
            const [, name, size, value] = declarator.match(/^(\w+)\s*(\[.*?\])?\s*=\s*(.*)$/s) ?? [];
            if (!name || isConstant(value))
                return declarator;

            assignments.push(`    ${name} = ${value};\n`);
            return name + (size ?? "");
        });
        return line.replace(declarators, () => kept.join(", "));
    });

    if (assignments.length === 0)
        return [header, body];

    const bodyStart = body.indexOf("{\n") + 2;
    const repairedBody = body.slice(0, bodyStart) + assignments.join("") + body.slice(bodyStart);
    return [lines.join("\n"), repairedBody];
}

/** Whether `expression` names no variable, only numbers, types and functions. */
function isConstant(expression) {
    const withoutParts = expression.replace(/\.\s*[A-Za-z_]\w*/g, ""); // The .xy of a value.
    const names = withoutParts.matchAll(/\b([A-Za-z_]\w*)(\s*\()?/g);
    return [...names].every(([, name, call]) => call || TYPE_NAME.test(name));
}

/** The converter takes every line that starts with "in" for one of its shader inputs, and drops
 *  the preset's global ints with them: this puts them back. */
function restoreGlobalInts(header, hlsl) {
    const declared = listDeclaredNames(header);
    const missing = listGlobalInts(hlsl).filter(({ name }) => !declared.has(name));
    return missing.map(({ name, value }) => `int ${name}${value ? ` = ${value}` : ""};\n`).join("")
        + header;
}

/** The variables declared where the preset's function sees them: its own and the globals, but not
 *  those inside the helper functions above it, which the converter indents. */
function listVisibleNames(header, body) {
    const globals = header.split("\n").filter((line) => !line.startsWith(" ")).join("\n");
    return listDeclaredNames(`${globals}\n${body}`);
}

/** The variables `glsl` declares, each declaration on its own line as the converter writes it. */
function listDeclaredNames(glsl) {
    const names = glsl.split("\n").flatMap((line) => {
        const declarators = line.match(DECLARATION)?.[1];
        return declarators ? splitAtCommas(declarators).map((text) => text.match(/^\w*/)[0]) : [];
    });
    return new Set(names);
}

function usesName(glsl, name) {
    return new RegExp(`(^|[^\\w.])${name}\\b`).test(glsl);
}
