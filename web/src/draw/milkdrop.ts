// The Milkdrop preset node: Butterchurn draws the preset into the canvas's own WebGL 2 context,
// and the frame is then copied into the node's texture, for its inputs and effects to follow.

import butterchurnModule, {
    type Butterchurn, type ButterchurnVisualizer, type PresetShader,
} from "butterchurn";
import type { Target } from "./gl.ts";

// Butterchurn is CommonJS exporting `{ default: Butterchurn }`. In an ES module package esbuild
// hands over that whole object as the default import, so unwrap it if it's there.
const butterchurn: Butterchurn =
    "default" in butterchurnModule ? (butterchurnModule.default as Butterchurn) : butterchurnModule;

// What projectM draws with when a preset's composite shader won't compile: the frame as it is.
// (A warp shader that won't compile is dropped: Butterchurn's empty one is projectM's default.)
const PLAIN_COMPOSITE = "shader_body { ret = texture(sampler_main, uv).rgb; }";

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
                private readonly name: string, onReady: () => void) {
        this.gl = gl;
        // No audio context: the player hands Butterchurn its samples each frame, so nothing
        // audio starts before the visitor clicks.
        this.visualizer = butterchurn.createVisualizer(null, canvas, {
            width: canvas.width,
            height: canvas.height,
            pixelRatio: 1,
        });

        void preset.then((json) => {
            quietenLookupsWhile(gl, () => this.visualizer.loadPreset(json, 0));
            this.replaceBrokenShaders();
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

    /** Swaps each of the preset's shaders that didn't link for projectM's fallback, so a shader
     *  the browser can't compile never blacks out the frame. Zebra (projectM) does the same. */
    private replaceBrokenShaders(): void {
        const { warpShader, compShader } = this.visualizer.renderer;
        if (!this.isLinked(warpShader))
            this.replaceShader(warpShader, "", "warp");

        if (!this.isLinked(compShader))
            this.replaceShader(compShader, PLAIN_COMPOSITE, "composite");
    }

    private isLinked(shader: PresetShader): boolean {
        return this.gl.getProgramParameter(shader.shaderProgram, this.gl.LINK_STATUS) as boolean;
    }

    private replaceShader(shader: PresetShader, code: string, kind: string): void {
        shader.updateShader(code);
        console.warn(`Zebra player: ${this.name} is drawn without its ${kind} shader, which ` +
            "didn't compile.");
    }
}

/** Runs `load` with WebGL's lookups into programs that didn't link answering "none" quietly:
 *  Butterchurn looks up a shader's inputs straight after linking it, before the player can
 *  swap a broken one, and each lookup would print an error. */
function quietenLookupsWhile(gl: WebGL2RenderingContext, load: () => void): void {
    const { getUniformLocation, getAttribLocation } = gl;
    const isLinked = (program: WebGLProgram) => gl.getProgramParameter(program, gl.LINK_STATUS);
    gl.getUniformLocation = (program, name) =>
        isLinked(program) ? getUniformLocation.call(gl, program, name) : null;
    gl.getAttribLocation = (program, name) =>
        isLinked(program) ? getAttribLocation.call(gl, program, name) : -1;

    try {
        load();
    } finally {
        // The context's own methods come back from its prototype.
        delete (gl as Partial<WebGL2RenderingContext>).getUniformLocation;
        delete (gl as Partial<WebGL2RenderingContext>).getAttribLocation;
    }
}

function clearToBlack(gl: WebGL2RenderingContext, target: Target): void {
    gl.bindFramebuffer(gl.FRAMEBUFFER, target.framebuffer);
    gl.clearColor(0, 0, 0, 1);
    gl.clear(gl.COLOR_BUFFER_BIT);
}
