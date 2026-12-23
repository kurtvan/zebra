// The Milkdrop node: Butterchurn draws the preset into the canvas's own WebGL 2 context, and
// the chain (chain.ts) then copies that picture out to run the effects over it.

import butterchurnModule, { type Butterchurn, type ButterchurnVisualizer } from "butterchurn";

// Butterchurn is CommonJS exporting `{ default: Butterchurn }`. In an ES module package esbuild
// hands over that whole object as the default import, so unwrap it if it's there.
const butterchurn: Butterchurn =
    "default" in butterchurnModule ? (butterchurnModule.default as Butterchurn) : butterchurnModule;

/** One running preset, drawn at the canvas's size in pixels. */
export class MilkdropNode {
    private readonly visualizer: ButterchurnVisualizer;

    /** `canvas` must already have its WebGL 2 context: Butterchurn reuses it. */
    constructor(canvas: HTMLCanvasElement, preset: object) {
        // No audio context: the player hands Butterchurn its samples each frame, so nothing
        // audio starts before the visitor clicks.
        this.visualizer = butterchurn.createVisualizer(null, canvas, {
            width: canvas.width,
            height: canvas.height,
            pixelRatio: 1,
        });
        this.visualizer.loadPreset(preset, 0);
    }

    resize(width: number, height: number): void {
        this.visualizer.setRendererSize(width, height);
    }

    /** Draws one frame `elapsed` seconds after the last, hearing `samples`. */
    drawFrame(elapsed: number, samples: Uint8Array): void {
        this.visualizer.render({
            elapsedTime: elapsed,
            // Mono for now: both sides hear the same.
            audioLevels: {
                timeByteArray: samples,
                timeByteArrayL: samples,
                timeByteArrayR: samples,
            },
        });
    }
}
