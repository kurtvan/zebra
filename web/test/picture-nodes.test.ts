// The picture effects' settings as their passes carry them to the effect chain's shader
// (draw/pictures.ts), the way each node's NodeDef::pass does in the app.

import assert from "node:assert/strict";
import { test } from "node:test";
import { findNodeDef } from "../src/nodes/index.ts";
import { readFixtureGraph } from "./fixture.ts";

test("the Invert fixture runs every node it holds", () => {
    const graph = readFixtureGraph("invert-scene");

    assert.deepEqual(graph.unsupported, []);
    assert.equal(graph.nodeInto("viewport", 0)?.node.id, "invert-1");
});

test("Invert's pass carries its amount, fully inverting when the file has none", () => {
    const invert = findNodeDef("invert")!.effect!;

    assert.deepEqual(invert.pass({ amount: 0.25 }), [0.25, 0, false]);
    assert.deepEqual(invert.pass({}), [1, 0, false]);
});
