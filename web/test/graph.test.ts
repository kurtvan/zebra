// The scene reader against the fixture exports: which nodes it keeps, which it names, and how
// it finds the wires between them.

import assert from "node:assert/strict";
import { test } from "node:test";
import { SceneGraph } from "../src/graph.ts";
import type { ExportedScene } from "../src/scene.ts";
import { readFixture, readFixtureGraph } from "./fixture.ts";

test("keeps every supported node feeding the Viewport, the Viewport first", () => {
    const graph = readFixtureGraph("clock-scene");
    const kept = [...graph.nodes.keys()];

    assert.equal(kept[0], "viewport");
    assert.deepEqual(kept.slice().sort(), [
        "audio-1", "band-1", "constant-1", "contrast-1", "envelope-1", "gate-1", "image-1",
        "lfo-1", "math-1", "milkdrop-1", "opacity-1", "saturation-1", "viewport",
    ]);
});

test("names the nodes it can't run, and still walks back through them", () => {
    const graph = readFixtureGraph("clock-scene");

    assert.deepEqual(graph.unsupported, ['drawField "draw-field-1"']);
    assert.ok(graph.nodes.has("constant-1"), "the Constant feeding the Draw field is kept");
});

test("finds the node wired into an input, and the wire into a setting", () => {
    const graph = readFixtureGraph("clock-scene");
    const onTop = graph.wiresInto("milkdrop-1").filter((wire) => wire.input === "onTop");

    assert.equal(graph.nodeInto("viewport", 0)?.node.id, "contrast-1");
    assert.equal(graph.nodeInto("opacity-1", 0)?.node.id, "gate-1");
    assert.deepEqual(onTop.map((wire) => wire.from), ["draw-field-1", "opacity-1"]);
    assert.equal(graph.wireIntoParam("opacity-1", "opacity")?.from, "math-1");
    assert.equal(graph.wireIntoParam("opacity-1", "missing"), undefined);
});

test("skips nodes that don't feed the Viewport", () => {
    const scene: ExportedScene = structuredClone(readFixture("video-scene"));
    scene.graph.nodes.push({ id: "lfo-9", type: "lfo" }, { id: "isf-1", type: "isfShader" });
    scene.graph.wires.push({ from: "lfo-9", to: "isf-1", param: "amount" });
    const graph = new SceneGraph(scene);

    assert.deepEqual([...graph.nodes.keys()].sort(), ["contrast-1", "lfo-1", "video-1", "viewport"]);
    assert.deepEqual(graph.unsupported, []);
});

test("the page shows through only a scene whose last effects cut its picture", () => {
    assert.ok(readFixtureGraph("cut-out-scene").showsPage(), "a gate, then a Contrast");
    assert.ok(!readFixtureGraph("clock-scene").showsPage(), "no cutting effect");
    assert.ok(!readFixtureGraph("photo-chain-scene").showsPage(), "a gate, but before the preset");
});

test("reads the show file's former type names", () => {
    const scene: ExportedScene = {
        version: 1, name: "old names", tempo: 0,
        graph: {
            nodes: [{ id: "viewport", type: "viewport" }, { id: "mix-1", type: "mix" }],
            wires: [{ from: "mix-1", to: "viewport", input: 0 }],
        },
    };

    assert.equal(new SceneGraph(scene).nodes.get("mix-1")?.def.type, "opacity");
});

test("names a preset input the player doesn't draw, by name or number", () => {
    const scene: ExportedScene = structuredClone(readFixture("photo-chain-scene"));
    scene.graph.wires.push({ from: "gate-1", to: "milkdrop-1", input: 1 },
        { from: "gate-1", to: "milkdrop-1", input: "texture", texture: "noise" });
    const graph = new SceneGraph(scene);

    assert.deepEqual(graph.unsupported, [
        'milkdropPreset "milkdrop-1" input beforeComposite',
        'milkdropPreset "milkdrop-1" input texture',
    ]);
    assert.deepEqual(new SceneGraph(readFixture("photo-chain-scene")).unsupported, [],
        "feedback, on top and audio are drawn");
});
