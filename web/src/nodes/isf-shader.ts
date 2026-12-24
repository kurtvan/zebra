// The ISF shader: a .fs file ("path") drawn at the canvas size divided by "resolution", its inputs'
// values in "values". Each float, bool and long-with-VALUES input is a setting a wire can move,
// as src/model/nodes/IsfShaderNode.cpp. scene.ts reads the file at load into "isf" (the player's
// own field); draw/isf.ts draws it.

import type { IsfInput, IsfShader } from "../isf/header.ts";
import type { ParamDef, Settings } from "../params.ts";
import type { NodeDef } from "./node-def.ts";

type Values = Record<string, number | number[]>;

function valuesOf(settings: Settings): Values {
    return (settings.values ?? {}) as Values;
}

/** The input's own value (its first number), else its DEFAULT, else zero: IsfValue. */
function valueOf(settings: Settings, input: IsfInput): number {
    const value = valuesOf(settings)[input.name];
    return value === undefined ? input.defaultValue[0] ?? 0 : [value].flat()[0];
}

function writeValue(settings: Settings, input: IsfInput, value: number): void {
    settings.values = { ...valuesOf(settings), [input.name]: value };
}

function floatParam(input: IsfInput): ParamDef {
    const low = input.min[0] ?? 0;
    const high = input.max[0] ?? 1;
    return {
        name: input.name, low, high: high > low ? high : low + 1,
        get: (settings) => valueOf(settings, input),
        set: (settings, value) => writeValue(settings, input, value),
    };
}

function boolParam(input: IsfInput): ParamDef {
    return {
        name: input.name, low: 0, high: 1, kind: "checkbox",
        get: (settings) => valueOf(settings, input),
        set: (settings, value) => writeValue(settings, input, value >= 0.5 ? 1 : 0),
    };
}

/** A long: a choice of its VALUES, by index along them. */
function choiceParam(input: IsfInput): ParamDef {
    const last = input.values.length - 1;
    return {
        name: input.name, low: 0, high: last, kind: "choice",
        get: (settings) => Math.max(input.values.indexOf(Math.round(valueOf(settings, input))), 0),
        set: (settings, index) =>
            writeValue(settings, input, input.values[Math.min(Math.max(Math.round(index), 0), last)]),
    };
}

/** A wireable setting per float, bool and long-with-VALUES input. (Events aren't wired yet.) */
function paramsOfShader(settings: Settings): ParamDef[] {
    const shader = settings.isf as IsfShader | undefined;
    return (shader?.inputs ?? []).flatMap((input) => {
        if (input.type === "float")
            return [floatParam(input)];
        if (input.type === "bool")
            return [boolParam(input)];
        return input.type === "long" && input.values.length ? [choiceParam(input)] : [];
    });
}

export const isfShaderNode: NodeDef = {
    type: "isfShader",
    params: paramsOfShader,
};
