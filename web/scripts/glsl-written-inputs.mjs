// Lets a preset's shader write to what it's given to read (`q25 = 1;`), as projectM (Zebra) does:
// projectM gives each function that writes to an input a variable of its own in the input's place.
// WebGL refuses the write, and the shader with it. Part of glsl-fixes.mjs.
//
// Where projectM and the page's GLSL meet, projectM's rules hold: a function's writes are its own
// (another function still reads the input), they're forgotten at the next pixel, and what stands
// above the first write goes on reading the input, even in a loop. One thing differs: projectM's
// variable starts with nothing in it, so what's read but never written (q2 once q1 is written, or
// `q1 += 1`) is whatever the graphics card left there. Here it starts at the input's value.

import { listVisibleNames, matchWrites, splitAtCommas } from "./shader-text.mjs";

/** What a shader reads and Butterchurn provides as uniforms, by type. */
const INPUTS = [
    ...["a", "b", "c", "d", "e", "f", "g", "h"].map(describeQVector),
    ...["texsize", "aspect", "rand_frame", "rand_preset", "roam_cos", "roam_sin", "slow_roam_cos",
        "slow_roam_sin", "texsize_noise_lq", "texsize_noise_lq_lite", "texsize_noise_mq",
        "texsize_noise_hq", "texsize_noisevol_lq", "texsize_noisevol_hq",
    ].map((name) => ({ type: "vec4", name })),
    ...["time", "frame", "fps", "bass", "mid", "treb", "vol", "bass_att", "mid_att", "treb_att",
        "vol_att", "blur1_min", "blur1_max", "blur2_min", "blur2_max", "blur3_min", "blur3_max",
    ].map((name) => ({ type: "float", name })),
];

// A function as the converter writes it: its parameters, and its statements, indented.
const FUNCTION = /^(\w+ \w+\((.*)\) \{\n)((?: .*\n|\n)*)(?=\})/gm;

/** `glsl` with a copy of each input in every function that writes to it. */
export function copyWrittenInputs(glsl) {
    return glsl.replace(FUNCTION, (whole, signature, parameters, statements) => {
        const declared = listVisibleNames(glsl, statements);
        for (const parameter of splitAtCommas(parameters))
            declared.add(parameter.split(" ").pop());

        const isInput = ({ name, parts = [] }) => ![name, ...parts].some((n) => declared.has(n));
        return signature + INPUTS.filter(isInput).reduce(copyIfWritten, statements);
    });
}

/** Four q variables are the parts of one input: _qa holds q1 to q4. */
function describeQVector(letter, index) {
    const parts = [1, 2, 3, 4].map((part) => `q${index * 4 + part}`);
    return { type: "vec4", name: `_q${letter}`, parts };
}

/** A function's `statements`, using a copy of `input` from their first write to it on. */
function copyIfWritten(statements, input) {
    const { type, name, parts = [] } = input;
    const writes = matchWrites([name, ...parts].join("|"));
    const firstWrite = writes.exec(statements);
    if (!firstWrite)
        return statements;

    const start = firstWrite.index + firstWrite[1].length;
    const valueStart = firstWrite.index + firstWrite[0].length;
    const valueEnd = findAssignmentEnd(statements, valueStart);
    const value = statements.slice(valueStart, valueEnd);
    const useCopy = (text) => replaceInput(text, input, nameCopy(statements, name));

    // The first write's value reads the input, even when a loop runs it again, as in projectM.
    return `    ${type} ${nameCopy(statements, name)} = ${name};\n`
        + statements.slice(0, start)
        + useCopy(statements.slice(start, valueStart))
        + (value.search(writes) < 0 ? value : useCopy(value)) // q1 = q2 = 1 writes there too.
        + useCopy(statements.slice(valueEnd));
}

function nameCopy(statements, name) {
    let copy = `own_${name.replace(/^_/, "")}`;
    while (statements.includes(copy))
        copy += "x";

    return copy;
}

/** Where the assignment ends whose = is at `from`: the converter puts brackets round each. */
function findAssignmentEnd(text, from) {
    let depth = 0;
    for (let i = from; i < text.length; ++i) {
        depth += text[i] === "(" ? 1 : text[i] === ")" ? -1 : 0;
        if (depth < 0)
            return i;
    }
    return text.length;
}

function replaceInput(text, { name, parts = [] }, copy) {
    const names = new RegExp(`(^|[^\\w.])(${[name, ...parts].join("|")})\\b`, "g");
    return text.replace(names, (whole, before, found) => {
        const part = parts.indexOf(found);
        return before + copy + (part < 0 ? "" : `.${"xyzw"[part]}`);
    });
}
