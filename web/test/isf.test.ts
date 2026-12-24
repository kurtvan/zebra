// The ISF shader node against the fixture shaders: the header read as the app reads it, the
// GLSL rewritten for WebGL 2, pass sizes, and the inputs a wire can move.

import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { test } from "node:test";
import { parseIsf, translateIsf } from "../src/isf/header.ts";
import { evaluateSize, passSize, sizeVariables } from "../src/isf/size.ts";
import { isfShaderNode } from "../src/nodes/isf-shader.ts";
import { paramsOf } from "../src/nodes/node-def.ts";
import { modulate } from "../src/params.ts";

function readShader(fixture: string, file: string) {
    const url = new URL(`fixtures/${fixture}/media/shaders/${file}`, import.meta.url);
    return parseIsf(readFileSync(url, "utf8"));
}

test("reads a filter's inputs, defaults and ranges", () => {
    const shader = readShader("isf-scene", "invert.fs");

    assert.deepEqual(shader.inputs.map((input) => [input.name, input.type]),
        [["inputImage", "image"], ["amount", "float"]]);
    assert.deepEqual(shader.inputs[1].max, [1]);
    assert.equal(shader.passes.length, 0);
});

test("rewrites the GLSL 1 spellings and declares every input", () => {
    const glsl = translateIsf(readShader("isf-scene", "invert.fs"));

    assert.match(glsl, /^#version 300 es/);
    assert.match(glsl, /uniform sampler2D inputImage;\nuniform float amount;/);
    assert.match(glsl, /texture\(inputImage, isf_FragNormCoord\)/);
    assert.doesNotMatch(glsl, /texture2D|vv_FragNormCoord|gl_FragColor/);
});

test("reads passes, and sizes them from $WIDTH and inputs", () => {
    const shader = readShader("isf-trails-scene", "trails.fs");
    const [trails] = shader.passes;
    const variables = sizeVariables(shader.inputs, {}, 320, 180);

    assert.deepEqual([trails.target, trails.persistent, trails.floatTarget], ["trails", true, true]);
    assert.deepEqual(passSize(trails, variables), [160, 90]);
    assert.deepEqual(passSize(shader.passes[1], variables), [320, 180]);
    assert.equal(evaluateSize("$fade * 100", variables), 95);
    assert.equal(evaluateSize("$WIDTH / 2 + -(4)", variables), 156);
    assert.equal(evaluateSize("$WIDTH / 0", variables), null);
});

test("each float, bool and long input is a setting a wire moves", () => {
    const shader = readShader("isf-scene", "invert.fs");
    const node = { id: "isf-1", type: "isfShader", isf: shader, values: { amount: 0.25 } };
    const [amount] = paramsOf(isfShaderNode, node);

    assert.equal(amount.name, "amount");
    assert.equal(amount.get!(node), 0.25);
    assert.equal(modulate(amount, 0.25, 1, 1), 0.75);

    const moved = { ...node };
    amount.set!(moved, 0.75);
    assert.deepEqual(moved.values, { amount: 0.75 });
    assert.deepEqual(node.values, { amount: 0.25 }, "the scene's own settings stay as they were");
});
