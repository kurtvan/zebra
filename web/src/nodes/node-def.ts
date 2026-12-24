// What the player knows about one node type: its show-file name, the settings wires can move,
// and what it does each frame. One file per type in nodes/, as in the app's src/model/nodes/.

import type { ParamDef, Settings } from "../params.ts";

/** What Number outputs are computed from each frame (the app's SignalInputs). */
export interface SignalInputs {
    seconds: number; //!< The player's clock. There's no MIDI clock on a page.
    levels: Map<string, number>; //!< Each Envelope's level this frame, 0 to 1, by node id.
    previous: Map<string, number>; //!< Every Number output's value last frame, by node id.
}

/** What an effect's step reads, as the app's EffectPass: param.x, param.y, flag, and for an
 *  effect with more settings (Colour key) param.z, param.w, then more.xyzw. */
export type EffectPass = [number, number, boolean, number[]?];

/** An effect: one step of the effect chain's shader, as the app's NodeDef::shader. */
export interface EffectStep {
    /** GLSL that may change `color` (vec3) and `alpha`, reading `param` (vec4), `more` (vec4),
     *  `flag` (bool) and `lumaWeights`. Copied word for word from the app's node. */
    glsl: string;
    pass: (settings: Settings) => EffectPass;
    /** It lowers `alpha`: at the end of a scene, the page shows through what it cuts. */
    cutsPicture?: true;
}

/** One node type the player supports. */
export interface NodeDef {
    type: string; //!< The show file's "type": "lumaGate".
    formerTypes?: string[]; //!< Older names still found in show files ("mix" for Opacity).
    params: ParamDef[] | ((settings: Settings) => ParamDef[]);
    signal?: (settings: Settings, inputs: SignalInputs, id: string) => number;
    effect?: EffectStep;
    /** The picture or sound inputs the player draws, by name; a wire into any other is named
     *  unsupported. Missing: every input. */
    drawnInputs?: string[];
    inputName?: (input: number | string | undefined) => string; //!< A wire's input, by name.
}

/** `def`'s wireable settings for a node with these settings. */
export function paramsOf(def: NodeDef, settings: Settings): ParamDef[] {
    return typeof def.params === "function" ? def.params(settings) : def.params;
}

/** A setting on a linear 0–1 slider: most effect settings. */
export function unitParam(name: string): ParamDef {
    return { name, low: 0, high: 1 };
}
