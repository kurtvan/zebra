// The shader repairs, one test per cause, on the presets in test/shaders/. That they compile in a
// browser is npm run verify's to check; these check that they still say what the preset says.

import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { test } from "node:test";
import { groupOperatorChains } from "../scripts/hlsl-groups.mjs";
import { convertMilkText } from "../scripts/presets.mjs";

interface Shaders { warp: string; comp: string; }

function convertFixture(name: string): Promise<Shaders> {
    const file = new URL(`shaders/${name}.milk`, import.meta.url);
    return convertMilkText(readFileSync(file, "utf8")) as Promise<Shaders>;
}

function convertComposite(...lines: string[]): Promise<Shaders> {
    const code = lines.map((line, i) => `comp_${i + 1}=\`${line}`).join("\n");
    return convertMilkText(`[preset00]\nMILKDROP_PRESET_VERSION=201\n${code}`) as Promise<Shaders>;
}

test("hands the preset's function rad, ang and hue_shader, as projectM measures them", async () => {
    const { warp, comp } = await convertFixture("pixel-inputs");

    assert.match(warp, /main_shader_sentinel\(vec2 uv, float rad, float ang\) \{/);
    assert.match(warp, /main_shader_sentinel\(uv, length\(.*aspect\.xy\)\), atan\(.*\)\);/);
    assert.match(comp, /main_shader_sentinel\(vec2 uv, float rad, float ang, vec3 hue_shader\) \{/);
    assert.match(comp, /length\(.*\) \/ length\(aspect\.xy\)/, "1 in the corners");
    assert.match(comp, /texture\(sampler_main, \(uv \+ swirl\)\)/, "uv_orig is uv in a composite");
});

test("leaves a preset's own rad alone", async () => {
    const { comp } = await convertComposite("shader_body {", "float d = q1, rad = max(q1, q2);",
        "ret = rad*d;", "}");

    assert.match(comp, /main_shader_sentinel\(vec2 uv\) \{/);
    assert.match(comp, /main_shader_sentinel\(uv\);/);
});

test("passes rad on when only a helper function has a rad of its own", async () => {
    const { comp } = await convertComposite("float twice(float x) {", "float rad = x*2;",
        "return rad;", "}", "shader_body {", "ret = twice(q1)*rad;", "}");

    assert.match(comp, /main_shader_sentinel\(vec2 uv, float rad\) \{/);
});

test("reads % between floats as fmod, and between ints as it is", async () => {
    assert.equal(groupOperatorChains("x = time % 2;"), "x = fmod(time , 2);");
    assert.equal(groupOperatorChains("x = a*b % 2 + c;"), "x = fmod((a*b) , 2) + c;");
    assert.equal(groupOperatorChains("x = a*b%c%d;"), "x = fmod(fmod((a*b),c),d);");
    assert.equal(groupOperatorChains("int n = 5, m; x = (n+1) % m;"), "int n = 5, m; x = (n+1) % m;");
    assert.equal(groupOperatorChains("x = (int)time % 2;"), "x = (int)time % 2;");
    assert.equal(groupOperatorChains("float f(int a, float b) { return float(a)%2; }"),
        "float f(int a, float b) { return fmod(float(a),2); }");

    const { warp, comp } = await convertFixture("float-remainder");
    assert.match(warp, /mod\(frame, float \(3\)\) == float \(0\)/);
    assert.match(comp, /step % 2/);
});

test("gives a global that starts at a changing value its value in the body, in order", async () => {
    const { warp, comp } = await convertFixture("global-values");

    assert.match(warp, /^vec2 pixel, twice;$/m);
    assert.match(warp, /\{\n    pixel = vec2\(.*\);\n    twice = vec2\(.*\);\n/);
    assert.match(comp, /^float bright = float\( 1\.500000 \);$/m, "a constant stays where it is");
    assert.match(comp, /^float glow;$/m);
});

test("keeps the ints a preset declares above shader_body", async () => {
    const { warp, comp } = await convertFixture("global-ints");

    assert.match(warp, /^int steps = 3;$/m);
    assert.match(comp, /^int i;\nint count;$/m);
});

test("writes out a macro that names a declared texture", async () => {
    const { warp } = await convertFixture("name-macro");

    assert.match(warp, /^uniform sampler2D sampler_ruin;$/m);
    assert.match(warp, /texture\(sampler_ruin, uv\)/);
});

test("reads the noise volume's long name as Butterchurn's noise volume", async () => {
    const { warp } = await convertFixture("noise-volume");

    assert.match(warp, /texture\(sampler_noisevol_hq, vec3\(uv/);
    assert.doesNotMatch(warp, /sampler2D/);
});
