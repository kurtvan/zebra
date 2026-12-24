// Repairs the JavaScript milkdrop-preset-converter writes for a preset's equations. It ends only
// assignments, ifs and loops with a semicolon, so a line that's just a value (`t`, or a formula
// left over from commenting out half a line) runs into what follows it. Runs in JavaScriptCore too.

// Each of these is the body of a function Butterchurn makes: once for the preset, a shape or a
// wave, then per frame, per pixel, and per point of a wave.
const EQUATIONS = ["init_eqs_str", "frame_eqs_str", "pixel_eqs_str", "point_eqs_str"];

// Code no semicolon belongs after: a finished statement, or one that goes on (`a['q1'] = 0`,
// `return a['q1']`).
const NEEDS_NO_END = /(^|[;{}=\s]|\breturn)$/;

/** Repairs every equation of the converted `preset`, in place. */
export function repairEquations(preset) {
    for (const { owner, key } of listEquations(preset))
        owner[key] = endStatements(owner[key]);
}

/** What the browser says is wrong with each of the preset's equations that Butterchurn couldn't
 *  load: { name, reason }. The code is parsed, not run. */
export function findBrokenEquations(preset) {
    const broken = [];
    for (const { owner, key, name } of listEquations(preset)) {
        try {
            new Function("a", `${owner[key]} return a;`); // As Butterchurn's loadPreset does.
        } catch (error) {
            broken.push({ name, reason: error.message });
        }
    }
    return broken;
}

function listEquations(preset) {
    const { shapes = [], waves = [] } = preset;
    const owners = [{ owner: preset, name: "" },
        ...shapes.map((owner, i) => ({ owner, name: `shape ${i} ` })),
        ...waves.map((owner, i) => ({ owner, name: `wave ${i} ` }))];

    return owners.flatMap(({ owner, name }) => EQUATIONS
        .filter((key) => owner[key])
        .map((key) => ({ owner, key, name: name + key.replace("_eqs_str", "") })));
}

/** Ends each statement of `code` with a semicolon. The converter puts a space between statements,
 *  and elsewhere only round an = and inside brackets. */
function endStatements(code) {
    const open = []; // The brackets around the current character.
    let ended = "";
    for (let i = 0; i < code.length; ++i) {
        const character = code[i];
        const insideStatement = open.length > 0 && open[open.length - 1] !== "{";
        if (character === " " && !insideStatement && code[i + 1] !== "=")
            ended += missingEnd(ended);

        if ("([{".includes(character))
            open.push(character);
        else if (")]}".includes(character))
            open.pop();
        ended += character;
    }
    return ended + missingEnd(ended);
}

function missingEnd(code) {
    return NEEDS_NO_END.test(code.slice(-" return".length)) ? "" : ";";
}
