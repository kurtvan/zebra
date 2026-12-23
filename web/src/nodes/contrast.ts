// The Contrast node's shader step, for the chain (chain.ts) to run on the preset's picture.

/**
 * Copied from the app: `def.shader` in src/model/nodes/ContrastNode.cpp, run inside the effect
 * chain of src/engine/VideoChain.cpp (`color` is the pixel, `param.x` the Contrast setting).
 * Keep the two in step until the shaders move to shaders/ (#450).
 */
export const CONTRAST_STEP = "color = (color - 0.5) * param.x + 0.5;";
