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

test("writes to an input go to a copy, from the first write on", async () => {
    const { warp, comp } = await convertFixture("write-whole");

    assert.match(warp, /^    vec4 own_qg = _qg;$/m);
    assert.match(warp, /float before = float\( q25 \);\n    \(own_qg\.x = float \(1\)\);/);
    assert.match(warp, /ret = .*own_qg\.x/);
    assert.match(warp, /main_shader_sentinel\(vec2 uv, vec2 uv_orig\) \{/, "uv_orig as a parameter");
    assert.match(comp, /\(own_qa = vec4\(.*own_qa\.z/s, "q3 is a part of _qa");
    assert.match(comp, /float own_time = time;/);
});

test("copies an input when only a part of it is written", async () => {
    const { warp, comp } = await convertFixture("write-part");

    assert.match(warp, /\(own_texsize\)\.xy = \(\(texsize\)\.zw \* vec2 \(3\)\)/);
    assert.match(warp, /uv \+ \(own_texsize\)\.xy/);
    assert.match(comp, /own_qa\.y\).*\(own_aspect\)\.x/);
});

test("changes and steps the copy, and a loop reads the input above the write", async () => {
    const { warp, comp } = await convertFixture("write-compound");

    assert.match(warp, /\(own_qa\.x \*= 0\.5.*\(own_qa\.y \+= own_qa\.x\)/s);
    assert.match(comp, /\(own_qa\.x\+\+\)/);
    assert.match(comp, /vec3 \(bass\).*\n\s*\(own_bass = float \(1\)\);/);
});

test("keeps a function's writes to that function", async () => {
    const { warp, comp } = await convertFixture("write-in-function");

    assert.match(warp, /float double_q1\(\) \{\n    vec4 own_qa = _qa;/);
    assert.match(warp, /vec4 main_shader_sentinel\(vec2 uv\) \{\n    vec3 ret;.*\bq1\b/s);
    assert.match(comp, /float read_q1\(\) \{\n    return q1;/);
    assert.match(comp, /own_qa\.x \+ read_q1\(\)/);
});

test("copies nothing a shader only reads, compares or declares itself", async () => {
    const { comp } = await convertComposite("shader_body {", "float bass = 0; bass = q1;",
        "if (q2 == 1 || time >= 2) bass += texsize.x;", "ret = bass;", "}");

    assert.doesNotMatch(comp, /own_/);
});

test("draws motion vectors only when the preset asks for them", async () => {
    const readAlpha = async (line: string) => {
        const text = `[preset00]\nMILKDROP_PRESET_VERSION=201\n${line}`;
        return (await convertMilkText(text) as { baseVals: { mv_a: number } }).baseVals.mv_a;
    };

    assert.equal(await readAlpha("mv_a=1.000"), 1);
    assert.equal(await readAlpha("mv_a=0.5"), 0.5);
    assert.equal(await readAlpha("mv_x=12"), 0, "left out: hidden, as in projectM");
});
