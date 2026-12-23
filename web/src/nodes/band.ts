// The Band: lets one frequency range of the sound through, for an Envelope to follow.
// Settings: src/model/nodes/BandNode.cpp.

import type { ParamDef, Settings } from "../params.ts";
import type { NodeDef } from "./node-def.ts";

/** Moving one end past the other pushes it along, so the range never turns inside out. */
function rangeParam(name: "low" | "high"): ParamDef {
    return {
        name,
        low: 20,
        high: 20000,
        logarithmic: true,
        set: (settings, value) => {
            settings[name] = value;
            if (name === "low")
                settings.high = Math.max(Number(settings.high ?? 20000), value);
            else
                settings.low = Math.min(Number(settings.low ?? 20), value);
        },
    };
}

export const bandNode: NodeDef = {
    type: "band",
    label: "Band",
    params: [rangeParam("low"), rangeParam("high")],
};
