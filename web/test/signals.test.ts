// Number wires: the app's Modulate on known values, and each Number node's value from the
// fixture's graph.

import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { test } from "node:test";
import { parseIsf } from "../src/isf/header.ts";
import { contrastNode } from "../src/nodes/contrast.ts";
import { answerMath } from "../src/nodes/math.ts";
import type { SignalInputs } from "../src/nodes/node-def.ts";
import { modulate, type ParamDef } from "../src/params.ts";
import { evaluateSignals, moveSettings, writeSetting } from "../src/signals.ts";
import { readFixtureGraph } from "./fixture.ts";

const near = (actual: number, expected: number) =>
    assert.ok(Math.abs(actual - expected) < 1e-6, `${actual} is not ${expected}`);

const opacity: ParamDef = { name: "opacity", low: 0, high: 1 };

test("a linear setting moves by (signal - 0.5) × depth of its range, clamped", () => {
    near(modulate(opacity, 0.5, 1, 1), 1);
    near(modulate(opacity, 0.5, 1, 0), 0);
    near(modulate(opacity, 0.5, 0.5, 1), 0.75);
    near(modulate(opacity, 0.9, 1, 1), 1);
    near(modulate(opacity, 0.3, 1, 0.5), 0.3);
});

test("a logarithmic setting moves evenly by ratio, from its format's floor", () => {
    const contrast = contrastNode.params as ParamDef[];
    // 1 sits halfway along 0.01–100; a quarter of the track further is 10.
    near(modulate(contrast[0], 1, 0.5, 1), 10);
    near(modulate(contrast[0], 1, 0.5, 0), 0.1);
    near(modulate(contrast[0], 1, 1, 0), 0); // The bottom of the track is `low`.
});

test("a pass-through setting takes the wire's value as it is", () => {
    near(modulate({ name: "a", low: -10, high: 10, passThrough: true }, 1, 0.5, 42), 42);
});

test("each Number node's value, moving the settings wired from it", () => {
    const graph = readFixtureGraph("clock-scene");
    const inputs: SignalInputs = {
        seconds: 1, // A quarter of the LFO's 4 s cycle: the sine's top.
        levels: new Map([["envelope-1", 0.5]]),
        previous: new Map(),
    };
    const signals = evaluateSignals(graph, inputs);

    near(signals.get("lfo-1")!, 1);
    near(signals.get("envelope-1")!, 0.5);
    near(signals.get("math-1")!, 0.25); // Multiply: the envelope (a) × 0.5.
    near(signals.get("constant-1")!, 1); // Its value is a pass-through: the LFO's.

    const opacityNode = graph.nodes.get("opacity-1")!;
    near(Number(moveSettings(graph, opacityNode, signals).opacity), 0.25);
    const contrastNode = graph.nodes.get("contrast-1")!;
    assert.ok(Number(moveSettings(graph, contrastNode, signals).contrast) > 1.2);
    assert.equal(contrastNode.node.contrast, 1.2, "the scene's own settings stay as they are");
});

test("Math holds its last answer when it has none", () => {
    assert.equal(answerMath({ op: "divide", values: [1, 0] }), null);
    near(answerMath({ op: "log", values: [0.5], curve: 0 })!, 0.5);
    near(answerMath({ op: "sum", values: [0.25, 0.5, 1] })!, 1.75);
    near(answerMath({ op: "difference", values: [0.25, 1] })!, -0.75);
    near(answerMath({ op: "absolute", values: [-3] })!, 3);
});

test("Math's Sine counts turns, as a Sine LFO does", () => {
    const at = (a: number, turns = 1, phase = 0) =>
        answerMath({ op: "sine", values: [a], turns, phase })!;

    near(at(0), 0.5);
    near(at(0.25), 1);
    near(at(0.5), 0.5);
    near(at(0.75), 0);
    near(at(-0.25), 0);
    near(at(1.25), 1);
    near(at(0, 1, 0.25), 1);
    near(at(1, 3, 0.1), at(0, 3, 0.1));
});

test("a page sets a setting's own value, which a wire still moves around", () => {
    const graph = readFixtureGraph("clock-scene");
    const contrast = graph.nodes.get("contrast-1")!;
    const saturation = graph.nodes.get("saturation-1")!;

    assert.ok(writeSetting(graph, "saturation-1", "saturation", 9));
    assert.equal(saturation.node.saturation, 2); // The slider's end.
    assert.ok(writeSetting(graph, "contrast-1", "contrast", 1));
    near(moveSettings(graph, contrast, new Map([["lfo-1", 0.5]])).contrast as number, 1);
    assert.ok(!writeSetting(graph, "saturation-1", "sparkle", 1));
    assert.ok(!writeSetting(graph, "nobody", "saturation", 1));
});

test("a page sets an ISF input by its name", async () => {
    const graph = readFixtureGraph("isf-trails-scene");
    const isf = graph.nodes.get("isf-1")!;
    const source = readFileSync(
        new URL(`fixtures/isf-trails-scene/${isf.node.path}`, import.meta.url), "utf8");
    isf.node.isf = parseIsf(source); // As scene.ts does at load.

    assert.ok(writeSetting(graph, "isf-1", "fade", 0.5));
    assert.deepEqual(isf.node.values, { fade: 0.5 });
});
