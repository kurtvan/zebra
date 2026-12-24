// Tests what the preset converter makes of equations with values nothing is done with
// (scripts/equation-fixes.mjs): every string must be code Butterchurn can load, and still do what
// the preset says.
// Run: npm test.

import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { test } from "node:test";
import { findBrokenEquations } from "../scripts/equation-fixes.mjs";
import { convertMilkText } from "../scripts/presets.mjs";

type Code = Record<string, string>;
type Preset = Code & { shapes: Code[]; waves: Code[] };

async function convertFrame(equations: string): Promise<string> {
    const preset = await convertMilkText(`[preset00]\nper_frame_1=${equations}`) as Preset;
    return preset.frame_eqs_str;
}

test("a bare value ends its line in every block of a preset", async () => {
    const file = new URL("shaders/bare-expressions.milk", import.meta.url);
    const preset = await convertMilkText(readFileSync(file, "utf8")) as Preset;
    const [wave] = preset.waves;
    const [shape] = preset.shapes;

    assert.deepEqual(findBrokenEquations(preset), []);
    assert.equal(preset.init_eqs_str,
        "a['q2'] = 0; a['q3'] = 0; a['q4'] = 0; a['q1']=1; a['q1'];");
    assert.match(preset.pixel_eqs_str, /; -a\['x'\];$/);
    assert.equal(wave.init_eqs_str, "a['t1'] = 0; a['t1']=1; a['t1'];");
    assert.equal(wave.frame_eqs_str, "a['t1'];");
    assert.equal(wave.point_eqs_str, "a['x']=a['sample']; a['sample'];");
    assert.equal(shape.init_eqs_str.trim(), "a['t1'];");
    assert.match(shape.frame_eqs_str, /^a\['ang'\]; .*; Math\.sin\(a\['ang'\]\);$/);
});

test("a bare value doesn't swallow what follows it", async () => {
    // Without the semicolon these two parse, as a call of a number.
    const code = await convertFrame("sin(x); if(x, y = 5, y = 6); loop(3, x; if(1, z = z + 1, 0))");
    const run = new Function("a", `${code} return a;`);

    assert.deepEqual(run({ x: 1, y: 0, z: 0 }), { x: 1, y: 5, z: 3 });
});

test("a branch of several statements gives its last value", async () => {
    const code = await convertFrame("x = if(1, y; z = 2; z, 0)");
    const run = new Function("a", `${code} return a;`);

    assert.deepEqual(run({ x: 0, y: 1, z: 0 }), { x: 2, y: 1, z: 2 });
});

test("equations that need nothing stay as the converter wrote them", async () => {
    assert.equal(await convertFrame("x = 1; y = -x;"), "a['x']=1; a['y']=-a['x'];");
    assert.equal(await convertFrame("// x"), "");
});

test("names the equations that don't parse", () => {
    const preset = { frame_eqs_str: "a['x']=1;", waves: [{ init_eqs_str: "a['t']" }] };
    const [broken, ...others] = findBrokenEquations(preset);

    assert.equal(broken.name, "wave 0 init");
    assert.match(broken.reason, /return/);
    assert.equal(others.length, 0);
});
