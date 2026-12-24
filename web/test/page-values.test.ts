// The values a page sets, over each version of a scene: PageValues against the fixtures' graphs.

import assert from "node:assert/strict";
import { test } from "node:test";
import { SceneGraph } from "../src/graph.ts";
import { PageValues } from "../src/page-values.ts";
import { readFixture, readFixtureGraph } from "./fixture.ts";

test("the page's latest values go over each version's own, within the slider's ends", () => {
    const values = new PageValues();
    values.remember("saturation-1", "saturation", 0.5);
    values.remember("saturation-1", "saturation", 9);

    for (const graph of [readFixtureGraph("clock-scene"), readFixtureGraph("clock-scene")]) {
        assert.deepEqual(values.writeInto(graph), []);
        assert.equal(graph.nodes.get("saturation-1")!.node.saturation, 2);
    }
});

test("a value for a node this version hasn't got is handed back, and kept for one that has", () => {
    const values = new PageValues();
    values.remember("saturation-1", "saturation", 0);
    const scene = readFixture("clock-scene");
    scene.graph.nodes = scene.graph.nodes.filter((node) => node.id !== "saturation-1");
    const refused = [{ nodeId: "saturation-1", setting: "saturation", value: 0 }];

    assert.deepEqual(values.writeInto(new SceneGraph(scene)), refused);
    const graph = readFixtureGraph("clock-scene");
    assert.deepEqual(values.writeInto(graph), []);
    assert.equal(graph.nodes.get("saturation-1")!.node.saturation, 0);
});

test("values that push each other end up as the page left them", () => {
    const values = new PageValues();
    values.remember("band-1", "low", 300);
    values.remember("band-1", "high", 200); // Pushes low down to it.
    values.remember("band-1", "low", 5000); // And this pushes high up.
    const graph = readFixtureGraph("clock-scene");
    values.writeInto(graph);

    const { low, high } = graph.nodes.get("band-1")!.node;
    assert.deepEqual([low, high], [5000, 5000]);
});

test("a value that isn't a number leaves the last good one", () => {
    const values = new PageValues();
    values.remember("saturation-1", "saturation", 0.5);
    values.remember("saturation-1", "saturation", NaN);
    const graph = readFixtureGraph("clock-scene");
    values.writeInto(graph);

    assert.equal(graph.nodes.get("saturation-1")!.node.saturation, 0.5);
});
