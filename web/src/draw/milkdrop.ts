// The Milkdrop preset node: Butterchurn draws the preset into the canvas's own WebGL 2 context,
// and the frame is then copied into the node's texture, for its inputs and effects to follow.

import butterchurnModule, { type Butterchurn, type ButterchurnVisualizer } from "butterchurn";
import type { Target } from "./gl.ts";

// Butterchurn is CommonJS exporting `{ default: Butterchurn }`. In an ES module package esbuild
// hands over that whole object as the default import, so unwrap it if it's there.
const butterchurn: Butterchurn =
    "default" in butterchurnModule ? (butterchurnModule.default as Butterchurn) : butterchurnModule;

/** The preset's Butterchurn JSON, which the pack step writes beside its .milk file. */
export function presetJsonUrl(milkUrl: URL): URL {
    return new URL(milkUrl.href.replace(/\.milk$/i, ".json"));
}

/** One running preset, drawn at the canvas's size in pixels. */
export class MilkdropPicture {
    private readonly visualizer: ButterchurnVisualizer;
    private readonly gl: WebGL2RenderingContext;
    private loaded = false;

    /** `canvas` must already have its WebGL 2 context: Butterchurn reuses it. `onReady` runs
     *  once the preset has loaded; until then it draws black. */
    constructor(canvas: HTMLCanvasElement, gl: WebGL2RenderingContext, preset: Promise<object>,
                onReady: () => void) {
        this.gl = gl;
        // No audio context: the player hands Butterchurn its samples each frame, so nothing
        // audio starts before the visitor clicks.
        this.visualizer = butterchurn.createVisualizer(null, canvas, {
            width: canvas.width,
            height: canvas.height,
            pixelRatio: 1,
        });

        void preset.then((json) => {
            this.visualizer.loadPreset(json, 0);
            this.loaded = true;
            onReady();
        });
    }

    resize(width: number, height: number): void {
        this.visualizer.setRendererSize(width, height);
    }

    /** Draws one frame `elapsed` seconds after the last, hearing `samples`, into `target`. */
    drawInto(target: Target, elapsed: number, samples: Uint8Array): void {
        const gl = this.gl;
        if (!this.loaded) {
            clearToBlack(gl, target);
            return;
        }

        gl.bindFramebuffer(gl.FRAMEBUFFER, null);
        gl.bindVertexArray(null); // Butterchurn draws with the default vertex array.
        this.visualizer.render({
            elapsedTime: elapsed,
            // Mono for now: both sides hear the same.
            audioLevels: { timeByteArray: samples, timeByteArrayL: samples, timeByteArrayR: samples },
        });

        // The canvas has no alpha, so blit (which may change format) rather than copy.
        gl.bindFramebuffer(gl.READ_FRAMEBUFFER, null);
        gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, target.framebuffer);
        const { width, height } = target;
        gl.blitFramebuffer(0, 0, width, height, 0, 0, width, height, gl.COLOR_BUFFER_BIT, gl.NEAREST);
    }
}

function clearToBlack(gl: WebGL2RenderingContext, target: Target): void {
    gl.bindFramebuffer(gl.FRAMEBUFFER, target.framebuffer);
    gl.clearColor(0, 0, 0, 1);
    gl.clear(gl.COLOR_BUFFER_BIT);
}
