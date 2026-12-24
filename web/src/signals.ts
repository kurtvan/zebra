// Number wires, each frame: every Number node's value, then each node's settings moved by the
// wires into them. As the app's EvaluateSignals and ModulatedNode (src/model/nodes/NodeDef.cpp).

import { signalKeyOf, type PlayerNode, type SceneGraph } from "./graph.ts";
import { paramsOf, type SignalInputs } from "./nodes/node-def.ts";
import { depthOf, modulate, readParam, writeParam, type Settings } from "./params.ts";

/** Every Number output's value this frame, by signal key. */
export type Signals = Map<string, number>;

/**
 * Every Number node's value this frame. A node whose settings another moves runs after that
 * one, so it sees this frame's value.
 */
export function evaluateSignals(graph: SceneGraph, inputs: SignalInputs): Signals {
    const values: Signals = new Map();
    const started = new Set<string>(); // A loop (the app refuses those) stops here.

    const evaluate = (entry: PlayerNode) => {
        const id = entry.node.id;
        if (!entry.def.signal || started.has(id))
            return;

        started.add(id);
        for (const wire of graph.wiresInto(id)) {
            const upstream = graph.nodes.get(wire.from);
            if (upstream)
                evaluate(upstream);
        }

        const settings = moveSettings(graph, entry, values);
        values.set(id, entry.def.signal(settings, inputs, id));
    };

    for (const entry of graph.nodes.values())
        evaluate(entry);

    return values;
}

/**
 * The node's settings this frame: each wired setting moved around its own value by the wire's
 * signal. A wire whose signal has no value (from a node the player can't run) moves nothing.
 */
export function moveSettings(graph: SceneGraph, entry: PlayerNode, signals: Signals): Settings {
    const { node, def } = entry;
    const settings: Settings = { ...node };

    for (const param of paramsOf(def, node)) {
        const wire = graph.wireIntoParam(node.id, param.name);
        const signal = wire ? signals.get(signalKeyOf(wire)) : undefined;
        if (signal === undefined)
            continue;

        const moved = modulate(param, readParam(param, node), depthOf(node, param), signal);
        writeParam(param, settings, moved);
    }

    return settings;
}

/**
 * Sets a node's own setting, the one wires move around, within its slider's ends. False if the
 * scene draws no such node, it has no such setting, or the value isn't a number.
 */
export function writeSetting(graph: SceneGraph, nodeId: string, setting: string,
                             value: number): boolean {
    const entry = graph.nodes.get(nodeId);
    if (!entry || !Number.isFinite(value))
        return false;

    const param = paramsOf(entry.def, entry.node).find((param) => param.name === setting);
    if (!param)
        return false;

    const clamped = Math.min(Math.max(value, param.low), param.high);
    writeParam(param, entry.node, param.passThrough ? value : clamped);
    return true;
}

/** Each node's settings this frame, moved once and kept for the rest of the frame. */
export function settingsForFrame(graph: SceneGraph, signals: Signals): (entry: PlayerNode) => Settings {
    const moved = new Map<string, Settings>();

    return (entry) => {
        const id = entry.node.id;
        const settings = moved.get(id) ?? moveSettings(graph, entry, signals);
        moved.set(id, settings);
        return settings;
    };
}
