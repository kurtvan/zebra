// Reads the few things the shader fixes (hlsl-fixes.mjs, hlsl-groups.mjs, glsl-fixes.mjs) need to
// know about shader text without parsing it whole.

const COMMENT = /\/\/[^\n]*|\/\*[\s\S]*?\*\//g;
const DIRECTIVE = /^[ \t]*#[^\n]*/gm;

/** `text` cut at its commas, but not at those inside brackets; each part trimmed. */
export function splitAtCommas(text) {
    const parts = [""];
    let depth = 0;
    for (const character of text) {
        depth += "([{".includes(character) ? 1 : ")]}".includes(character) ? -1 : 0;
        if (character === "," && depth === 0)
            parts.push("");
        else
            parts[parts.length - 1] += character;
    }
    return parts.map((part) => part.trim());
}

/** The names declared int anywhere in `hlsl`: variables, loop counters and parameters. */
export function listIntNames(hlsl) {
    const declarations = hlsl.replace(COMMENT, "").matchAll(/\bu?int\s+([^;(){}]*)/g);
    return new Set([...declarations].flatMap(([, declarators]) => readDeclaredNames(declarators)));
}

/** The names in `a = 1, b`, up to a part with a type of its own: `a, float b` is a function's
 *  parameters, and b is no int. */
function readDeclaredNames(declarators) {
    const parts = splitAtCommas(declarators);
    const nextType = parts.findIndex((part) => /^\w+\s+\w/.test(part));
    const ownParts = nextType < 0 ? parts : parts.slice(0, nextType);
    return ownParts.map((part) => part.match(/^\w*/)[0]);
}

/** The ints `hlsl` declares above its shader_body, in order: { name, value }, `value` as written
 *  or undefined. One that starts at more than whole-number arithmetic is left out. */
export function listGlobalInts(hlsl) {
    const [header] = hlsl.replace(COMMENT, "").split(/\bshader_body\b/);
    const found = [];

    for (const statement of removeBlocks(header.replace(DIRECTIVE, "")).split(";")) {
        const declarators = statement.match(/^\s*(?:(?:static|const|uniform)\s+)*int\s+(.*)$/s)?.[1];
        for (const declarator of declarators ? splitAtCommas(declarators) : []) {
            const [, name, value] = declarator.match(/^(\w+)(?:\s*=\s*([-+*()\d\s]+))?$/) ?? [];
            if (name)
                found.push({ name, value: value?.trim() });
        }
    }
    return found;
}

/** `text` without its { } blocks: only what stands outside every function. A block ends the
 *  statement it belongs to. */
function removeBlocks(text) {
    let depth = 0;
    let outside = "";
    for (const character of text) {
        depth += character === "{" ? 1 : 0;
        if (depth === 0)
            outside += character;

        if (character === "}" && --depth === 0)
            outside += ";";
    }
    return outside;
}
