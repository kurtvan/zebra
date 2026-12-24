// Preset conversion: the brackets that work around the converter's operator-chain bug, and the
// fixture preset converting to GLSL that keeps its operators and declares its texture.

import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { createRequire } from "node:module";
import { test } from "node:test";
import { groupOperatorChains } from "../scripts/hlsl-groups.mjs";
import { convertMilkText } from "../scripts/presets.mjs";

const chainsMilk = readFileSync(
    new URL("fixtures/shader-preset-scene/media/presets/chains.milk", import.meta.url), "utf8");

test("brackets each chain one operator at a time, by precedence", () => {
    assert.equal(groupOperatorChains("ret = a*b*c;"), "ret = (a*b)*c;");
    assert.equal(groupOperatorChains("x = a + b*c*d - -e;"), "x = (a + ((b*c)*d)) - -e;");
    assert.equal(groupOperatorChains("return f(a/b/c, d)[i+j+k];"), "return f((a/b)/c, d)[(i+j)+k];");
    assert.equal(groupOperatorChains("y = c ? a-b-d : e;"), "y = c ? (a-b)-d : e;");
});

test("leaves single operators, comments and line breaks as they are", () => {
    const code = "float2 d = uv - 0.5; // a*b*c\nret = (float3)d.x;";
    assert.equal(groupOperatorChains(code), code);
});

test("writes out GetBlur calls, which are chains themselves, but not in comments", () => {
    assert.equal(groupOperatorChains("b = GetBlur2(uv*2);"),
        "b = ((tex2D(sampler_blur2,uv*2).xyz*scale2)+bias2);");
    assert.equal(groupOperatorChains("// GetBlur1( is slow\nb = 1;"), "// GetBlur1( is slow\nb = 1;");
});

test("the converter on its own breaks a chain into a boolean and", async () => {
    const converter = createRequire(import.meta.url)("milkdrop-preset-converter");
    const preset = await converter.convertPreset(chainsMilk);

    assert.match(preset.warp, /bvec\d \(.*&&/);
});

test("the bracketed preset keeps its operators and declares its texture uniform", async () => {
    const preset = await convertMilkText(chainsMilk);

    assert.doesNotMatch(preset.warp, /&&/);
    assert.doesNotMatch(preset.comp, /&&/);
    assert.match(preset.warp, /^uniform sampler2D sampler_clouds2;/m);
    assert.equal(preset.baseVals.mv_a, 0, "projectM's default for motion vectors");
});
