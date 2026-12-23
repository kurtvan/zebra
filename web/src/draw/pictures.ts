// Draws the scene's pictures each frame, from the Viewport back: each picture node draws into
// its own texture, and each run of effects after it is one shader pass that blends the result
// into what it's wired to (a preset's "on top" input, or the canvas). As src/engine/LaneDraw.cpp
// and VideoChain.cpp in the app.

import type { PlayerNode, SceneGraph } from "../graph.ts";
import type { Settings } from "../params.ts";
import { linkProgram, Target } from "./gl.ts";
import { ImagePicture } from "./image.ts";
import { MilkdropPicture, presetJsonUrl } from "./milkdrop.ts";
import type { Picture } from "./picture.ts";
import { VideoPicture } from "./video.ts";

/** What a frame needs beyond each node's settings. */
export interface PictureFrame {
    elapsed: number; //!< Seconds since the last frame.
    samples: Uint8Array; //!< The sound a preset hears.
    settingsOf: (entry: PlayerNode) => Settings; //!< Each node's settings, moved by its wires.
}

/** Places an Image or a Video on the canvas by its fit: fill crops, fit adds black bars. */
const FIT_SHADER = `#version 300 es
precision highp float;
uniform sampler2D uPicture;
uniform vec2 uScale;
in vec2 vUv;
out vec4 fragColor;
void main()
{
    vec2 uv = 0.5 + (vUv - 0.5) * uScale;
    bool inside = all(greaterThanEqual(uv, vec2(0.0))) && all(lessThanEqual(uv, vec2(1.0)));
    fragColor = inside ? texture(uPicture, uv) : vec4(0.0, 0.0, 0.0, 1.0);
}`;

/** A chain of effects in one pass: each effect's step from its node, in order. */
function chainShader(steps: string[]): string {
    const count = Math.max(steps.length, 1);
    const body = steps.map((glsl, i) =>
        `    { vec2 param = uParam[${i}]; bool flag = uFlag[${i}];\n${glsl}\n    }`);

    return `#version 300 es
precision highp float;
uniform sampler2D uPicture;
uniform vec2 uParam[${count}];
uniform bool uFlag[${count}];
in vec2 vUv;
out vec4 fragColor;
void main()
{
    const vec3 lumaWeights = vec3(0.299, 0.587, 0.114);
    vec3 color = texture(uPicture, vUv).rgb;
    float alpha = 1.0;
${body.join("\n")}
    fragColor = vec4(clamp(color, 0.0, 1.0), alpha);
}`;
}

/** The scene's picture nodes and the passes between them. */
export class PictureDrawing {
    private readonly gl: WebGL2RenderingContext;
    private readonly graph: SceneGraph;
    private readonly presets = new Map<string, MilkdropPicture>();
    private readonly pictures = new Map<string, Picture>();
    private readonly targets = new Map<string, Target>();
    private readonly chainPrograms = new Map<string, WebGLProgram>();
    private readonly fitProgram: WebGLProgram;
    private readonly emptyVertices: WebGLVertexArrayObject;
    private drawnThisFrame = new Set<string>();

    /** Starts loading every picture node's file, from `folder`. `onReady` runs as each loads. */
    constructor(canvas: HTMLCanvasElement, gl: WebGL2RenderingContext, graph: SceneGraph,
                folder: URL, onReady: () => void) {
        this.gl = gl;
        this.graph = graph;
        this.fitProgram = linkProgram(gl, FIT_SHADER);
        this.emptyVertices = gl.createVertexArray()!;

        for (const entry of graph.nodes.values())
            this.loadPicture(canvas, entry, folder, onReady);
    }

    resize(width: number, height: number): void {
        for (const preset of this.presets.values())
            preset.resize(width, height);
    }

    /** Draws the Viewport's picture into the canvas. */
    drawFrame(frame: PictureFrame): void {
        const gl = this.gl;
        this.drawnThisFrame = new Set();

        const viewport = [...this.graph.nodes.values()].find((e) => e.def.type === "viewport");
        const shown = viewport && this.graph.nodeInto(viewport.node.id, 0);

        gl.bindFramebuffer(gl.FRAMEBUFFER, null);
        gl.viewport(0, 0, gl.drawingBufferWidth, gl.drawingBufferHeight);
        gl.clearColor(0, 0, 0, 1);
        gl.clear(gl.COLOR_BUFFER_BIT);
        this.drawBranch(shown, null, frame);
    }

    private loadPicture(canvas: HTMLCanvasElement, entry: PlayerNode, folder: URL,
                        onReady: () => void): void {
        const { node, def } = entry;
        const gl = this.gl;
        const fileUrl = (path: unknown) => new URL(String(path ?? ""), folder);

        if (def.type === "milkdropPreset") {
            const json = fetch(presetJsonUrl(fileUrl(node.path))).then((r) => r.json());
            this.presets.set(node.id, new MilkdropPicture(canvas, gl, json));
        }

        if (def.type === "image")
            this.pictures.set(node.id, new ImagePicture(gl, fileUrl(node.path).href, onReady));

        if (def.type === "videoSource") {
            const source = node.source as Settings | undefined;
            this.pictures.set(node.id, new VideoPicture(gl, fileUrl(source?.path).href, node));
        }
    }

    /** Draws the picture `first` gives, through any effects before it, blended into `into`
     *  (null: the canvas). A branch from a node the player can't run draws nothing. */
    private drawBranch(first: PlayerNode | undefined, into: Target | null,
                       frame: PictureFrame): void {
        const effects: PlayerNode[] = [];
        let start = first;
        while (start?.def.effect) {
            effects.unshift(start);
            start = this.graph.nodeInto(start.node.id, 0);
        }

        const picture = start && this.drawPicture(start, frame);
        if (picture)
            this.runChain(picture, effects, into, frame);
    }

    /** The node's picture this frame, in its own texture; null if it has none. */
    private drawPicture(entry: PlayerNode, frame: PictureFrame): Target | null {
        const id = entry.node.id;
        const target = this.targetFor(id);
        if (this.drawnThisFrame.has(id))
            return target;

        this.drawnThisFrame.add(id);
        const preset = this.presets.get(id);
        if (preset) {
            preset.drawInto(target, frame.elapsed, frame.samples);
            this.drawOnTopInputs(id, target, frame);
            return target;
        }

        const picture = this.pictures.get(id);
        picture?.refresh(frame.settingsOf(entry));
        if (!picture?.texture)
            return null;

        this.fitPicture(picture, String(entry.node.fit ?? "fill"), target);
        return target;
    }

    /** A preset's "on top" inputs, over its frame. Its other inputs need a patched Butterchurn. */
    private drawOnTopInputs(id: string, target: Target, frame: PictureFrame): void {
        for (const wire of this.graph.wiresInto(id)) {
            const isOnTop = wire.input === "onTop" || wire.input === 2;
            if (isOnTop)
                this.drawBranch(this.graph.nodes.get(wire.from), target, frame);
        }
    }

    private targetFor(id: string): Target {
        const target = this.targets.get(id) ?? new Target(this.gl);
        target.resize(this.gl.drawingBufferWidth, this.gl.drawingBufferHeight);
        this.targets.set(id, target);
        return target;
    }

    private fitPicture(picture: Picture, fit: string, target: Target): void {
        const gl = this.gl;
        const pictureAspect = picture.width / picture.height;
        const canvasAspect = target.width / target.height;
        const wider = pictureAspect > canvasAspect;
        let scale = [1, 1];
        if (fit === "fill")
            scale = wider ? [canvasAspect / pictureAspect, 1] : [1, pictureAspect / canvasAspect];
        if (fit === "fit")
            scale = wider ? [1, pictureAspect / canvasAspect] : [canvasAspect / pictureAspect, 1];

        this.startPass(this.fitProgram, picture.texture!, target, false);
        gl.uniform2fv(gl.getUniformLocation(this.fitProgram, "uScale"), scale);
        this.finishPass();
    }

    /** One pass: the effects' steps over `picture`, blended into `into` by its alpha. */
    private runChain(picture: Target, effects: PlayerNode[], into: Target | null,
                     frame: PictureFrame): void {
        const gl = this.gl;
        const program = this.chainProgramFor(effects);
        const params: number[] = [];
        const flags: number[] = [];

        for (const entry of effects) {
            const [x, y, flag] = entry.def.effect!.pass(frame.settingsOf(entry));
            params.push(x, y);
            flags.push(flag ? 1 : 0);
        }

        this.startPass(program, picture.texture!, into, true);
        if (effects.length > 0) {
            gl.uniform2fv(gl.getUniformLocation(program, "uParam"), params);
            gl.uniform1iv(gl.getUniformLocation(program, "uFlag"), flags);
        }
        this.finishPass();
    }

    private chainProgramFor(effects: PlayerNode[]): WebGLProgram {
        const key = effects.map((entry) => entry.def.type).join(" ");
        const program = this.chainPrograms.get(key)
            ?? linkProgram(this.gl, chainShader(effects.map((entry) => entry.def.effect!.glsl)));

        this.chainPrograms.set(key, program);
        return program;
    }

    private startPass(program: WebGLProgram, texture: WebGLTexture, into: Target | null,
                      blend: boolean): void {
        const gl = this.gl;
        gl.bindFramebuffer(gl.FRAMEBUFFER, into?.framebuffer ?? null);
        gl.viewport(0, 0, gl.drawingBufferWidth, gl.drawingBufferHeight);
        gl.useProgram(program);
        gl.bindVertexArray(this.emptyVertices);

        // Butterchurn leaves its sampler objects bound, which would override our textures'
        // filtering (a mipmapped sampler makes a picture read black). It rebinds its own.
        gl.bindSampler(0, null);
        gl.activeTexture(gl.TEXTURE0);
        gl.bindTexture(gl.TEXTURE_2D, texture);
        gl.uniform1i(gl.getUniformLocation(program, "uPicture"), 0);

        if (!blend) {
            gl.disable(gl.BLEND);
            return;
        }

        // Colour over what's there; its alpha stays as it was (the app's Composite).
        gl.enable(gl.BLEND);
        gl.blendFuncSeparate(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA, gl.ZERO, gl.ONE);
    }

    private finishPass(): void {
        const gl = this.gl;
        gl.drawArrays(gl.TRIANGLES, 0, 3);
        gl.disable(gl.BLEND);
        gl.bindVertexArray(null); // Butterchurn draws with the default vertex array.
    }
}
