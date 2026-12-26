// The Math node: Sum, Difference, Multiply, Divide, Log, Absolute or Sine ("op") of its inputs
// ("values", lettered a, b, c… for wires). With no answer (dividing by zero) it holds its last.
// src/model/nodes/MathNode.cpp.

import type { ParamDef, Settings } from "../params.ts";
import { readShape } from "./lfo.ts";
import { unitParam, type NodeDef } from "./node-def.ts";

const LETTERS = "abcdefgh";
const INPUT_LIMIT = 10;

function identityOf(op: unknown): number {
    return op === "multiply" || op === "divide" ? 1 : 0;
}

function valuesOf(settings: Settings): number[] {
    return Array.isArray(settings.values) ? settings.values.map(Number) : [];
}

/** A lettered input: index 0 is "a". A wire's value replaces it as it is. */
function inputParam(index: number): ParamDef {
    return {
        name: LETTERS[index],
        low: -INPUT_LIMIT,
        high: INPUT_LIMIT,
        passThrough: true,
        get: (settings) => valuesOf(settings)[index] ?? identityOf(settings.op),
        set: (settings, value) => {
            const values = valuesOf(settings);
            while (values.length <= index)
                values.push(identityOf(settings.op));

            values[index] = value;
            settings.values = values;
        },
    };
}

const INPUTS = [...LETTERS].map((_, index) => inputParam(index));
const CURVE: ParamDef = { name: "curve", low: 0, high: 1 };
const TURNS: ParamDef = { name: "turns", low: 0, high: 16 };
const PHASE = unitParam("phase");

/** Log and Sine have an input and their settings, Absolute one input, the others one per value. */
function paramsOfOp(settings: Settings): ParamDef[] {
    if (settings.op === "log")
        return [INPUTS[0], CURVE];

    if (settings.op === "absolute")
        return [INPUTS[0]];

    if (settings.op === "sine")
        return [INPUTS[0], TURNS, PHASE];

    const count = Math.min(Math.max(valuesOf(settings).length, 1), LETTERS.length);
    return INPUTS.slice(0, count);
}

/** Log's curve: `x` (0 to 1) bent towards the top. `curve` 0 is a straight line. */
export function bendLogCurve(x: number, curve: number): number {
    const clamped = Math.min(Math.max(x, 0), 1);
    const k = Math.pow(1000, Math.min(Math.max(curve, 0), 1)) - 1;
    if (k < 1e-6)
        return clamped;

    return Math.log1p(k * clamped) / Math.log1p(k);
}

/** A Sine LFO's wave at `a` turns times Turns. */
function sineOfTurns(settings: Settings, a: number): number {
    const x = a * Number(settings.turns ?? 1) + Number(settings.phase ?? 0);
    return readShape("sine", x - Math.floor(x));
}

/** The operation's answer, or null where it has none (the node then holds its last). */
export function answerMath(settings: Settings): number | null {
    const values = valuesOf(settings);
    const a = values[0] ?? identityOf(settings.op);
    const b = values[1] ?? identityOf(settings.op);
    const answer = computeOp(settings, values, a, b);
    const isNumber = answer !== null && Number.isFinite(answer) && values.every(Number.isFinite);

    return isNumber ? answer : null;
}

function computeOp(settings: Settings, values: number[], a: number, b: number): number | null {
    switch (settings.op) {
        case "difference":
            return a - b;
        case "multiply":
            return values.reduce((product, value) => product * value, 1);
        case "divide":
            return b === 0 ? null : a / b;
        case "log":
            return a < 0 ? null : bendLogCurve(a, Number(settings.curve ?? 0));
        case "absolute":
            return Math.abs(a);
        case "sine":
            return sineOfTurns(settings, a);
        default:
            return values.reduce((sum, value) => sum + value, 0);
    }
}

export const mathNode: NodeDef = {
    type: "math",
    params: paramsOfOp,
    signal: (settings, inputs, id) => answerMath(settings) ?? inputs.previous.get(id) ?? 0,
};
