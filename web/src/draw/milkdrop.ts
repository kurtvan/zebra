// The Milkdrop preset node: Butterchurn draws the preset into the canvas's own WebGL 2 context,
// and the frame is then copied into the node's texture, for its inputs and effects to follow.

import butterchurnModule, {
    type Butterchurn, type ButterchurnVisualizer, type PresetShader,
} from "butterchurn";
import { linkProgram, type Target } from "./gl.ts";

// Butterchurn is CommonJS exporting `{ default: Butterchurn }`. In an ES module package esbuild
// hands over that whole object as the default import, so unwrap it if it's there.
const butterchurn: Butterchurn =
    "default" in butterchurnModule ? (butterchurnModule.default as Butterchurn) : butterchurnModule;

// What projectM draws with when a preset's composite shader won't compile: the frame as it is.
// (A warp shader that won't compile is dropped: Butterchurn's empty one is projectM's default.)
const PLAIN_COMPOSITE = "shader_body { ret = texture(sampler_main, uv).rgb; }";

/** Butterchurn's own test for silence: a band whose long average is under this reads 1. */
const SILENT_LONG_AVERAGE = 0.001;

/** Copies a picture over the whole frame, flipped: Butterchurn keeps its frames top-down. */
const FEEDBACK_SHADER = `#version 300 es
precision highp float;
uniform sampler2D uPicture;
in vec2 vUv;
out vec4 fragColor;
void main()
{
    fragColor = texture(uPicture, vec2(vUv.x, 1.0 - vUv.y));
}`;

/** The preset's Butterchurn JSON, which the pack step writes beside its .milk file. */
export function presetJsonUrl(milkUrl: URL): URL {
    return new URL(milkUrl.href.replace(/\.milk$/i, ".json"));
}

/** What the debug overlay shows of one preset: its own clock, what it hears, and which of its
 *  shaders were swapped for a fallback. */
export interface PresetDebugState {
    name: string;
    loaded: boolean;
    problem?: string; //!< Why it can't be loaded, if it can't: it stays black.
    fallbacks: string[]; //!< "warp", "composite": shaders that didn't compile.
    frame: number;
    time: number;
    fps: number;
    levels: Record<string, number>;
    decay?: number; //!< How much of the last frame survives: a darkening suspect.
    gamma?: number;
}

/** One running preset, drawn at the canvas's size in pixels. */
export class MilkdropPicture {
    private readonly fallbacks: string[] = [];
    private readonly visualizer: ButterchurnVisualizer;
    private readonly gl: WebGL2RenderingContext;
    private readonly feedbackProgram: WebGLProgram;
    private readonly emptyVertices: WebGLVertexArrayObject;
    private loaded = false;
    private problem?: string;

    /** `canvas` must already have its WebGL 2 context: Butterchurn reuses it. `onSettled` runs
     *  once the preset has loaded, or can't be; until it loads it draws black. */
    constructor(canvas: HTMLCanvasElement, gl: WebGL2RenderingContext, preset: Promise<object>,
                private readonly name: string, onSettled: () => void) {
        this.gl = gl;
        this.feedbackProgram = linkProgram(gl, FEEDBACK_SHADER);
        this.emptyVertices = gl.createVertexArray()!;
        // No audio context: the player hands Butterchurn its samples each frame, so nothing
        // audio starts before the visitor clicks.
        this.visualizer = butterchurn.createVisualizer(null, canvas, {
            width: canvas.width,
            height: canvas.height,
            pixelRatio: 1,
        });
        readPresetTexturesAsBlack(this.visualizer);
        readSilenceAsZero(this.visualizer);

        void this.load(preset).then(onSettled);
    }

    /** Why the preset can't be loaded, naming it; undefined while there's nothing wrong. */
    describeProblem(): string | undefined {
        return this.problem && `${this.name} couldn't be loaded: ${this.problem}`;
    }

    resize(width: number, height: number): void {
        this.visualizer.setRendererSize(width, height);
    }

    describe(): PresetDebugState {
        const { frameNum, time, fps, audioLevels, presetEquationRunner } = this.visualizer.renderer;
        const { bass, mid, treb, bass_att, mid_att, treb_att } = audioLevels;
        const variables = presetEquationRunner.mdVSFrame;
        return {
            name: this.name, loaded: this.loaded, problem: this.problem, fallbacks: [...this.fallbacks],
            frame: frameNum, time, fps,
            levels: { bass, mid, treb, bass_att, mid_att, treb_att },
            decay: variables?.decay, gamma: variables?.gammaadj,
        };
    }

    /** Draws one frame `elapsed` seconds after the last, hearing `samples`, into `target`.
     *  `feedback` (straight alpha) is blended into the last frame first, so the warp moves it. */
    drawInto(target: Target, elapsed: number, samples: Uint8Array,
             feedback: WebGLTexture | null = null): void {
        const gl = this.gl;
        if (!this.loaded) {
            clearToBlack(gl, target);
            return;
        }

        if (feedback)
            this.blendFeedback(feedback);

        gl.bindFramebuffer(gl.FRAMEBUFFER, null);
        gl.bindVertexArray(null); // Butterchurn draws with the default vertex array.
        this.visualizer.render({
            elapsedTime: elapsed,
            // Mono for now: both sides hear the same.
            audioLevels: { timeByteArray: samples, timeByteArrayL: samples, timeByteArrayR: samples },
        });

        // The canvas may have no alpha, so blit (which may change format) rather than copy.
        gl.bindFramebuffer(gl.READ_FRAMEBUFFER, null);
        gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, target.framebuffer);
        const { width, height } = target;
        gl.blitFramebuffer(0, 0, width, height, 0, 0, width, height, gl.COLOR_BUFFER_BIT, gl.NEAREST);
        makeOpaque(gl, target);
    }

    /** A preset that can't be fetched, read or loaded stays black, and says why: the rest of the
     *  scene plays on. */
    private async load(preset: Promise<object>): Promise<void> {
        try {
            const json = await preset;
            quietenLookupsWhile(this.gl, () => this.visualizer.loadPreset(json, 0));
            this.replaceBrokenShaders();
            this.loaded = true;
        } catch (error) {
            this.problem = (error as Error).message;
            console.warn(`Zebra player: ${this.describeProblem()}`);
        }
    }

    /** Blends `picture` over the preset's last frame, which Butterchurn warps next: projectM's
     *  feedback layer in Zebra (third_party/patches/0002). Colour by alpha; alpha stays. */
    private blendFeedback(picture: WebGLTexture): void {
        const gl = this.gl;
        const { targetFrameBuffer, texsizeX, texsizeY } = this.visualizer.renderer;
        gl.bindFramebuffer(gl.FRAMEBUFFER, targetFrameBuffer);
        gl.viewport(0, 0, texsizeX, texsizeY);
        gl.useProgram(this.feedbackProgram);
        gl.bindVertexArray(this.emptyVertices);
        gl.bindSampler(0, null);
        gl.activeTexture(gl.TEXTURE0);
        gl.bindTexture(gl.TEXTURE_2D, picture);
        // uPicture reads unit 0, as a sampler does unless told otherwise.
        gl.enable(gl.BLEND);
        gl.blendFuncSeparate(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA, gl.ZERO, gl.ONE);
        gl.drawArrays(gl.TRIANGLES, 0, 3);
        gl.disable(gl.BLEND);
        gl.bindVertexArray(null);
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
        this.fallbacks.push(kind);
        console.warn(`Zebra player: ${this.name} is drawn without its ${kind} shader, which ` +
            "didn't compile.");
    }
}

/** Every texture a preset names (sampler_clouds2, sampler_ruin) reads black, as in Zebra when
 *  it has no texture folder: an export carries no textures. Butterchurn would show its own
 *  cloud picture instead. */
function readPresetTexturesAsBlack(visualizer: ButterchurnVisualizer): void {
    visualizer.renderer.image.getTexture = () => null;
}

/** Has bass, mid and treb (and their _att) read 0 in silence, for good. Butterchurn reads 0
 *  while its long average decays, then about 18 s in, once it falls under 0.001, flips them
 *  to 1 in one frame, and a preset that uses bass jumps in brightness. A silent background
 *  should look like the scene with nothing driving it, so silence stays 0. This differs on
 *  purpose from projectM (Zebra), which reads silence as 1 (Audio/Loudness.cpp). Real sound
 *  never gets near the threshold, so it's heard exactly as before. */
function readSilenceAsZero(visualizer: ButterchurnVisualizer): void {
    const levels = visualizer.renderer.audioLevels;
    const update = levels.updateAudioLevels.bind(levels);
    levels.updateAudioLevels = (fps, frame) => {
        update(fps, frame);
        for (let band = 0; band < 3; ++band) {
            const silent = levels.longAvg[band] < SILENT_LONG_AVERAGE;
            if (silent)
                levels.val[band] = levels.att[band] = 0;
        }
    };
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

/** A preset is solid, whatever alpha its shaders left in a canvas that has one. */
function makeOpaque(gl: WebGL2RenderingContext, target: Target): void {
    gl.bindFramebuffer(gl.FRAMEBUFFER, target.framebuffer);
    gl.colorMask(false, false, false, true);
    gl.clearColor(0, 0, 0, 1);
    gl.clear(gl.COLOR_BUFFER_BIT);
    gl.colorMask(true, true, true, true);
}

function clearToBlack(gl: WebGL2RenderingContext, target: Target): void {
    gl.bindFramebuffer(gl.FRAMEBUFFER, target.framebuffer);
    gl.clearColor(0, 0, 0, 1);
    gl.clear(gl.COLOR_BUFFER_BIT);
}
