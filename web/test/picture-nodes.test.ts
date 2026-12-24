// The picture effects: each step's GLSL against the app's NodeDef::shader, and the settings as
// their passes carry them to the effect chain's shader (draw/pictures.ts), as NodeDef::pass does.

import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { test } from "node:test";
import { findNodeDef } from "../src/nodes/index.ts";
import { readFixtureGraph } from "./fixture.ts";

const EFFECTS = ["contrast", "saturation", "lumaGate", "opacity", "invert", "colourKey"];

/** The GLSL of `type`'s def.shader in src/model/nodes/<Type>Node.cpp: a raw string or a plain
 *  one. */
function appShader(type: string): string {
    const file = `${type[0]!.toUpperCase()}${type.slice(1)}Node.cpp`;
    const source = readFileSync(new URL(`../../src/model/nodes/${file}`, import.meta.url), "utf8");
    const found =
        /def\.shader\s*=\s*(?:R"GLSL\(([\s\S]*?)\)GLSL"|"((?:[^"\\]|\\.)*)")/.exec(source);
    assert.ok(found, `no def.shader in ${file}`);
    return found[1] ?? found[2]!;
}

test("every effect's step is the app's shader word for word", () => {
    for (const type of EFFECTS)
        assert.equal(findNodeDef(type)?.effect?.glsl, appShader(type), type);
});

test("the Invert and Colour key fixtures run every node they hold", () => {
    for (const [name, effect] of [["invert-scene", "invert-1"], ["colour-key-scene", "key-1"]]) {
        const graph = readFixtureGraph(name!);

        assert.deepEqual(graph.unsupported, [], name);
        assert.equal(graph.nodeInto("viewport", 0)?.node.id, effect, name);
    }
});

test("Invert's pass carries its amount, fully inverting when the file has none", () => {
    const invert = findNodeDef("invert")!.effect!;

    assert.deepEqual(invert.pass({ amount: 0.25 }), [0.25, 0, false]);
    assert.deepEqual(invert.pass({}), [1, 0, false]);
});

test("Colour key's pass carries every setting, in the app's order, keying green by default", () => {
    const key = findNodeDef("colourKey")!.effect!;
    const settings = {
        hue: 0.9, hueWidth: 0.3, saturationMin: 0.1, saturationMax: 0.8,
        brightnessMin: 0.2, brightnessMax: 0.7, softness: 0.4, invert: true,
    };

    assert.deepEqual(key.pass(settings), [0.9, 0.3, true, [0.4, 0, 0.1, 0.8, 0.2, 0.7]]);
    assert.deepEqual(key.pass({}), [1 / 3, 0.2, false, [0.05, 0, 0.25, 1, 0.15, 1]]);
    assert.equal(key.pass({ invert: 1 })[2], true, "a wire into Invert writes 1");
    assert.equal(key.pass({ invert: 0 })[2], false);
});
