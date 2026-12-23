// The Constant: a field with one number everywhere, for field nodes. The player draws no field
// nodes yet, so it only keeps its value. src/model/nodes/ConstantNode.cpp.

import type { NodeDef } from "./node-def.ts";

export const constantNode: NodeDef = {
    type: "constant",
    label: "Constant",
    params: [{ name: "value", low: -10, high: 10, passThrough: true }],
    signal: (settings) => Number(settings.value ?? 0),
};
