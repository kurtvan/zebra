// The Colour key effect: makes a range of colours transparent (or, inverted, keeps only it),
// picked by hue, saturation and brightness. src/model/nodes/ColourKeyNode.cpp.

import type { Settings } from "../params.ts";
import { unitParam, type EffectPass, type NodeDef } from "./node-def.ts";

/** A setting from the show file, or its default: the app's ColourKeyParams. */
function setting(settings: Settings, name: string, fallback: number): number {
    return Number(settings[name] ?? fallback);
}

/** param = (hue, hue width, softness, unused), more = (saturation min, max, brightness min, max). */
function passOfColourKey(settings: Settings): EffectPass {
    const more = [
        setting(settings, "softness", 0.05), 0,
        setting(settings, "saturationMin", 0.25), setting(settings, "saturationMax", 1),
        setting(settings, "brightnessMin", 0.15), setting(settings, "brightnessMax", 1),
    ];
    const invert = setting(settings, "invert", 0) >= 0.5; // true in the file; 0 or 1 once wired
    return [setting(settings, "hue", 1 / 3), setting(settings, "hueWidth", 0.2), invert, more];
}

export const colourKeyNode: NodeDef = {
    type: "colourKey",
    params: [
        unitParam("hue"), unitParam("hueWidth"),
        unitParam("saturationMin"), unitParam("saturationMax"),
        unitParam("brightnessMin"), unitParam("brightnessMax"),
        unitParam("softness"),
        { ...unitParam("invert"), kind: "checkbox", get: (settings) => setting(settings, "invert", 0) },
    ],
    effect: {
        cutsPicture: true,
        glsl: `
            color = clamp(color, 0.0, 1.0);
            vec4 k = vec4(0.0, -1.0 / 3.0, 2.0 / 3.0, -1.0);
            vec4 p = mix(vec4(color.bg, k.wz), vec4(color.gb, k.xy), step(color.b, color.g));
            vec4 q = mix(vec4(p.xyw, color.r), vec4(color.r, p.yzx), step(p.x, color.r));
            float chroma = q.x - min(q.w, q.y);
            float hue = abs(q.z + (q.w - q.y) / (6.0 * chroma + 1e-10));
            float hueGap = min(abs(hue - param.x), 1.0 - abs(hue - param.x));
            vec3 value = vec3(hueGap, chroma / (q.x + 1e-10), q.x);
            vec3 low = vec3(-1.0, more.x, more.z);
            vec3 high = vec3(param.y * 0.5, more.y, more.w);
            float edge = param.z;
            vec3 inside = edge > 0.0
                ? smoothstep(low - edge, low, value) * (1.0 - smoothstep(high, high + edge, value))
                : step(low, value) * step(value, high);
            float keyed = inside.x * inside.y * inside.z;
            alpha *= flag ? keyed : 1.0 - keyed;`,
        pass: passOfColourKey,
    },
};
