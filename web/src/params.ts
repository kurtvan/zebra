// The settings a Number wire can move, and how a wire moves them: the app's ParamDef and
// Modulate (src/model/nodes/NodeDef.cpp), so a scene moves the same in the page as in Zebra.

import type { SceneNode } from "./scene.ts";

/** A node's settings for one frame: the show file's fields, some moved by wires. */
export type Settings = Record<string, unknown>;

/** One wireable setting, as its node's ParamDef in the app declares it. */
export interface ParamDef {
    name: string; //!< Its field in the show file, and the `param` of a wire into it.
    low: number;
    high: number;
    logarithmic?: boolean;
    /** A checkbox takes the signal outright (on from 0.5); a choice picks along its options. */
    kind?: "checkbox" | "choice";
    /** A wire's value replaces the setting as it is: no depth, no clamp (a math input). */
    passThrough?: boolean;
    /** Where a logarithmic track's ratio spacing starts, for a slider showing `shown`: the
     *  smallest step of its format when `low` is below it (SliderFloor). Missing: `low`. */
    floor?: (shown: number) => number;
    get?: (settings: Settings) => number; //!< Missing: the field called `name`.
    set?: (settings: Settings, value: number) => void; //!< Missing: sets that field.
}

/** The setting's value in `settings`. */
export function readParam(def: ParamDef, settings: Settings): number {
    return def.get ? def.get(settings) : Number(settings[def.name] ?? def.low);
}

/** Sets the setting in `settings`. */
export function writeParam(def: ParamDef, settings: Settings, value: number): void {
    if (def.set)
        def.set(settings, value);
    else
        settings[def.name] = value;
}

/** How far a wire into `def` moves it: the node's depth for it, 1 if not set. */
export function depthOf(node: SceneNode, def: ParamDef): number {
    return node.depths?.[def.name] ?? 1;
}

/**
 * The setting moved by `signal` around its own value `slider`: along the slider's track by
 * (signal - 0.5) * depth of the track, clamped to the ends. A logarithmic track moves evenly by
 * ratio. A pass-through setting takes the signal as it is; a checkbox or choice, as in the app.
 */
export function modulate(def: ParamDef, slider: number, depth: number, signal: number): number {
    if (def.passThrough)
        return signal;

    if (def.kind === "checkbox")
        return signal >= 0.5 ? def.high : def.low;

    if (def.kind === "choice")
        return def.low + Math.round(Math.min(Math.max(signal || 0, 0), 1) * (def.high - def.low));

    const move = (signal - 0.5) * depth;
    const movesAlongLogTrack = def.logarithmic && move !== 0;
    if (movesAlongLogTrack)
        return valueAtPosition(def, sliderPosition(def, slider, slider) + move, slider);

    const value = slider + move * (def.high - def.low);
    return Math.min(Math.max(value, def.low), def.high);
}

/** Where `value` sits along the slider, 0 to 1, while it shows `shown`. */
export function sliderPosition(def: ParamDef, value: number, shown: number): number {
    if (!def.logarithmic)
        return Math.min(Math.max((value - def.low) / (def.high - def.low), 0), 1);

    const floor = def.floor?.(shown) ?? def.low;
    if (value <= floor)
        return 0;

    if (value >= def.high)
        return 1;

    return Math.log(value / floor) / Math.log(def.high / floor);
}

/** The value at `position` (0 to 1) along the slider: sliderPosition backwards. */
export function valueAtPosition(def: ParamDef, position: number, shown: number): number {
    if (position <= 0)
        return def.low;

    if (position >= 1)
        return def.high;

    if (!def.logarithmic)
        return def.low + position * (def.high - def.low);

    const floor = def.floor?.(shown) ?? def.low;
    return floor * Math.pow(def.high / floor, position);
}
