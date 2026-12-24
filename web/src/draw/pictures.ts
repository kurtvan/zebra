// Draws the scene's pictures each frame, from the Viewport back: each picture node draws into
// its own texture, and each run of effects after it is one shader pass that blends the result
// into what it's wired to (a preset's "on top" input, or the canvas). As src/engine/LaneDraw.cpp
// and VideoChain.cpp in the app.

import type { PlayerNode, SceneGraph } from "../graph.ts";
import type { IsfShader } from "../isf/header.ts";
import { presetInputName } from "../nodes/milkdrop.ts";
import type { Settings } from "../params.ts";
import { linkProgram, Target } from "./gl.ts";
import { ImagePicture } from "./image.ts";
import { divisorOf, IsfPicture } from "./isf.ts";
import { MilkdropPicture, presetJsonUrl, type PresetDebugState } from "./milkdrop.ts";
import type { Picture } from "./picture.ts";
import { VideoPicture } from "./video.ts";

/** What a frame needs beyond each node's settings. */
export interface PictureFrame {
    seconds: number; //!< The player's clock: an ISF shader's TIME.
    elapsed: number; //!< Seconds since the last frame.
    samples: Uint8Array; //!< The sound a preset hears.
    settingsOf: (entry: PlayerNode) => Settings; //!< Each node's settings, moved by its wires.
}

/** A preset's feedback picture, drawn this frame, and the node it comes from. */
interface FeedbackPicture {
    from: string;
    texture: WebGLTexture;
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
        `    { vec4 param = uParam[${i}]; vec4 more = uMore[${i}]; bool flag = uFlag[${i}];\n` +
        `${glsl}\n    }`);

    return `#version 300 es
precision highp float;
uniform sampler2D uPicture;
uniform vec4 uParam[${count}];
uniform vec4 uMore[${count}];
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

/** The chain shader's uniform arrays for `effects` this frame, in order: as PackChainUniforms
 *  in the app's VideoChain.cpp. */
function packChainUniforms(effects: PlayerNode[], frame: PictureFrame) {
    const params: number[] = [];
    const more: number[] = [];
    const flags: number[] = [];
    for (const entry of effects) {
        const [x, y, flag, extra = []] = entry.def.effect!.pass(frame.settingsOf(entry));
        const [z = 0, w = 0, m0 = 0, m1 = 0, m2 = 0, m3 = 0] = extra;
        params.push(x, y, z, w);
        more.push(m0, m1, m2, m3);
        flags.push(flag ? 1 : 0);
    }

    return { params, more, flags };
}

/** A linked pass and where its uniforms are, looked up once. */
type PassProgram = { program: WebGLProgram; uPicture: WebGLUniformLocation | null };
type FitProgram = PassProgram & { uScale: WebGLUniformLocation | null };
type ChainProgram = PassProgram & {
    uParam: WebGLUniformLocation | null;
    uMore: WebGLUniformLocation | null;
    uFlag: WebGLUniformLocation | null;
};

/** `program` with the locations of uPicture and each of `names`. */
function findUniforms<Name extends string>(gl: WebGL2RenderingContext, program: WebGLProgram,
                                           names: Name[]) {
    const found = { program, uPicture: gl.getUniformLocation(program, "uPicture") };
    const locations = Object.fromEntries(names.map((name) => [name, gl.getUniformLocation(program, name)]));
    return { ...found, ...locations } as PassProgram & Record<Name, WebGLUniformLocation | null>;
}

/** The preset's Butterchurn JSON; on failure it warns, and the preset stays black. */
function fetchPresetJson(url: URL): Promise<object> {
    return fetch(url)
        .then((response) => {
            if (!response.ok)
                throw new Error(`${response.status}`);
            return response.json() as Promise<object>;
        })
        .catch((error: unknown) => {
            console.warn(`Zebra player: couldn't load the preset ${url} (${error})`);
            return new Promise<object>(() => {}); // Never loads.
        });
}

function moveEntry<Value>(key: string, from: Map<string, Value>, to: Map<string, Value>): void {
    const value = from.get(key);
    if (value === undefined)
        return;

    from.delete(key);
    to.set(key, value);
}

/** What a node's picture is made from: while it stays the same, so can the picture. */
function describeSource({ node, def }: PlayerNode): string {
    return JSON.stringify([def.type, node.path, node.source, node.loop, node.startSeconds,
        node.isf, node.fileVersion]);
}

/** The scene's picture nodes and the passes between them. */
export class PictureDrawing {
    private readonly gl: WebGL2RenderingContext;
    private readonly graph: SceneGraph;
    private readonly presets = new Map<string, MilkdropPicture>();
    private readonly pictures = new Map<string, Picture>();
    private readonly isfPictures = new Map<string, IsfPicture>();
    private readonly sources = new Map<string, string>(); //!< describeSource, by node.
    private readonly targets = new Map<string, Target>();
    private readonly chainPrograms = new Map<string, ChainProgram>(); //!< By the effects' types.
    private readonly branchPrograms = new Map<string, ChainProgram>(); //!< By a branch's first node.
    private readonly fitProgram: FitProgram;
    private readonly emptyVertices: WebGLVertexArrayObject;
    private readonly shown: PlayerNode | undefined; //!< What's wired into the Viewport.
    private readonly drawnThisFrame = new Set<string>();

    /** Starts loading every picture node's file, from `folder`. `onReady` runs as each loads.
     *  Pictures and linked effects that `previous`, a drawing of the last version of the scene,
     *  has already are taken from it, so a preset or video plays on. */
    constructor(canvas: HTMLCanvasElement, gl: WebGL2RenderingContext, graph: SceneGraph,
                folder: URL, onReady: () => void, previous?: PictureDrawing) {
        this.gl = gl;
        this.graph = graph;
        this.fitProgram = findUniforms(gl, linkProgram(gl, FIT_SHADER), ["uScale"]);
        this.emptyVertices = gl.createVertexArray()!;

        for (const effects of [...(previous?.chainPrograms.keys() ?? [])])
            moveEntry(effects, previous!.chainPrograms, this.chainPrograms);

        const viewport = [...graph.nodes.values()].find((entry) => entry.def.type === "viewport");
        this.shown = viewport && graph.nodeInto(viewport.node.id, 0);

        for (const entry of graph.nodes.values()) {
            this.sources.set(entry.node.id, describeSource(entry));
            if (!previous || !this.takePicture(entry.node.id, previous))
                this.loadPicture(canvas, entry, folder, onReady);
        }
    }

    resize(width: number, height: number): void {
        for (const preset of this.presets.values())
            preset.resize(width, height);
    }

    /** Draws the Viewport's picture into the canvas: over the page if it has alpha, else black. */
    drawFrame(frame: PictureFrame): void {
        this.drawnThisFrame.clear();
        const drawn = this.drawBranch(this.shown, null, frame);
        if (!drawn)
            this.clearCanvas();
    }

    /** Each preset's state, for the debug overlay. */
    describePresets(): PresetDebugState[] {
        return [...this.presets.values()].map((preset) => preset.describe());
    }

    /** Stops what keeps running in the page and frees its textures: before the drawing is
     *  thrown away. */
    release(): void {
        for (const picture of this.pictures.values())
            picture.release?.();
        for (const isf of this.isfPictures.values())
            isf.release();
        for (const target of this.targets.values())
            target.release();
        for (const { program } of [this.fitProgram, ...this.chainPrograms.values()])
            this.gl.deleteProgram(program);
        this.gl.deleteVertexArray(this.emptyVertices);
    }

    /** Moves node `id`'s picture here from `previous`, if it's made from the same file. */
    private takePicture(id: string, previous: PictureDrawing): boolean {
        if (this.sources.get(id) !== previous.sources.get(id))
            return false;

        moveEntry(id, previous.presets, this.presets);
        moveEntry(id, previous.pictures, this.pictures);
        moveEntry(id, previous.isfPictures, this.isfPictures);
        return true;
    }

    private loadPicture(canvas: HTMLCanvasElement, entry: PlayerNode, folder: URL,
                        onReady: () => void): void {
        const { node, def } = entry;
        const gl = this.gl;
        const fileUrl = (path: unknown) => new URL(String(path ?? ""), folder);

        if (def.type === "milkdropPreset") {
            const json = fetchPresetJson(presetJsonUrl(fileUrl(node.path)));
            const name = `the preset "${String(node.path).split("/").pop()}"`;
            this.presets.set(node.id, new MilkdropPicture(canvas, gl, json, name, onReady));
        }

        if (def.type === "isfShader" && node.isf) {
            const name = `the ISF shader "${String(node.path).split("/").pop()}"`;
            this.isfPictures.set(node.id, new IsfPicture(gl, node.isf as IsfShader, name));
        }

        if (def.type === "image")
            this.pictures.set(node.id, new ImagePicture(gl, fileUrl(node.path).href, onReady));

        if (def.type === "videoSource") {
            const source = node.source as Settings | undefined;
            this.pictures.set(node.id, new VideoPicture(gl, fileUrl(source?.path).href, node, onReady));
        }
    }

    /** Draws the picture `first` gives, through any effects before it, blended into `into`
     *  (null: the canvas), or replacing what's there if not `blend`. A branch from a node the
     *  player can't run draws nothing: false. */
    private drawBranch(first: PlayerNode | undefined, into: Target | null,
                       frame: PictureFrame, blend = true): boolean {
        const effects: PlayerNode[] = [];
        let start = first;
        while (start?.def.effect) {
            effects.unshift(start);
            start = this.graph.nodeInto(start.node.id, 0);
        }

        const picture = start && this.drawPicture(start, frame);
        if (!picture)
            return false;

        this.runChain(picture, effects, into, frame, blend);
        return true;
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
            const feedback = this.drawPresetFeedback(id, frame);
            preset.drawInto(target, frame.elapsed, frame.samples, feedback?.texture ?? null);
            this.drawOnTopInputs(id, target, frame, feedback);
            return target;
        }

        const isf = this.isfPictures.get(id);
        if (isf) {
            this.drawIsf(entry, isf, target, frame);
            return target;
        }

        const picture = this.pictures.get(id);
        picture?.refresh(frame.settingsOf(entry));
        if (!picture?.texture)
            return null;

        this.fitPicture(picture, String(entry.node.fit ?? "fill"), target);
        return target;
    }

    /** A preset's "on top" inputs, over its frame. A branch that also feeds its feedback input
     *  is drawn already: its picture is blended over as it is, not drawn again. */
    private drawOnTopInputs(id: string, target: Target, frame: PictureFrame,
                            feedback: FeedbackPicture | null): void {
        for (const wire of this.graph.wiresInto(id)) {
            if (presetInputName(wire.input) !== "onTop")
                continue;

            if (wire.from === feedback?.from)
                this.blendPicture(feedback.texture, target);
            else
                this.drawBranch(this.graph.nodes.get(wire.from), target, frame);
        }
    }

    /** The picture wired into a preset's feedback input, ready for the preset to blend into its
     *  last frame (as the app's VideoChain prepares it for projectM); null if none is wired. */
    private drawPresetFeedback(id: string, frame: PictureFrame): FeedbackPicture | null {
        // One wire, as the app takes one texture per layer.
        const wire = this.graph.wiresInto(id).find((wire) => presetInputName(wire.input) === "feedback");
        if (!wire)
            return null;

        const texture = this.drawInputPicture(this.graph.nodes.get(wire.from), `${id} feedback`, frame);
        return { from: wire.from, texture };
    }

    /** `texture` (straight alpha) blended over `target` by its alpha, as drawBranch blends. */
    private blendPicture(texture: WebGLTexture, target: Target): void {
        this.startPass(this.fitProgram, texture, target, true);
        this.gl.uniform2f(this.fitProgram.uScale, 1, 1);
        this.finishPass();
    }

    /** An ISF shader over its picture inputs, each drawn first into a texture of its own. As in
     *  the app, a shader's step replaces the picture: no blending on the way in. */
    private drawIsf(entry: PlayerNode, isf: IsfPicture, target: Target, frame: PictureFrame): void {
        const id = entry.node.id;
        const images = new Map<string, WebGLTexture>();
        isf.imageInputs.forEach((input, index) => {
            const upstream = this.graph.nodeInto(id, index);
            images.set(input.name, this.drawInputPicture(upstream, `${id} input ${index}`, frame));
        });

        const settings = frame.settingsOf(entry);
        isf.drawInto(target, images, {
            seconds: frame.seconds,
            elapsed: frame.elapsed,
            values: (settings.values ?? {}) as Record<string, number | number[]>,
            divisor: divisorOf(settings.resolution),
        });
    }

    /** The branch from `first` drawn into a texture of its own (`key`), replacing transparent
     *  black, so its alpha comes through as the effects leave it. */
    private drawInputPicture(first: PlayerNode | undefined, key: string,
                             frame: PictureFrame): WebGLTexture {
        const gl = this.gl;
        const target = this.targetFor(key);
        gl.bindFramebuffer(gl.FRAMEBUFFER, target.framebuffer);
        gl.clearColor(0, 0, 0, 0);
        gl.clear(gl.COLOR_BUFFER_BIT);
        this.drawBranch(first, target, frame, false);
        return target.texture!;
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
        gl.uniform2fv(this.fitProgram.uScale, scale);
        this.finishPass();
    }

    /** One pass: the effects' steps over `picture`, blended into `into` by its alpha (or not).
     *  Into the canvas it replaces what Butterchurn drew there, its colour times its alpha, as
     *  browsers take a canvas's pixels: so it lies over the page, or over black, as in the app,
     *  if the canvas has no alpha. */
    private runChain(picture: Target, effects: PlayerNode[], into: Target | null,
                     frame: PictureFrame, blend: boolean): void {
        const gl = this.gl;
        const program = this.chainProgramFor(effects);
        const uniforms = packChainUniforms(effects, frame);
        this.startPass(program, picture.texture!, into, blend);
        if (effects.length > 0) {
            gl.uniform4fv(program.uParam, uniforms.params);
            gl.uniform4fv(program.uMore, uniforms.more);
            gl.uniform1iv(program.uFlag, uniforms.flags);
        }
        if (!into)
            gl.blendFuncSeparate(gl.SRC_ALPHA, gl.ZERO, gl.ONE, gl.ZERO);
        this.finishPass();
    }

    /** The pass for the effects that start a branch: looked up by its first node after the
     *  first frame, as the graph doesn't change. */
    private chainProgramFor(effects: PlayerNode[]): ChainProgram {
        const firstId = effects.at(-1)?.node.id ?? "";
        const known = this.branchPrograms.get(firstId);
        if (known)
            return known;

        const key = effects.map((entry) => entry.def.type).join(" ");
        const program = this.chainPrograms.get(key) ?? this.linkChain(effects);
        this.chainPrograms.set(key, program);
        this.branchPrograms.set(firstId, program);
        return program;
    }

    private linkChain(effects: PlayerNode[]): ChainProgram {
        const shader = chainShader(effects.map((entry) => entry.def.effect!.glsl));
        return findUniforms(this.gl, linkProgram(this.gl, shader), ["uParam", "uMore", "uFlag"]);
    }

    private clearCanvas(): void {
        const gl = this.gl;
        gl.bindFramebuffer(gl.FRAMEBUFFER, null);
        gl.viewport(0, 0, gl.drawingBufferWidth, gl.drawingBufferHeight);
        gl.clearColor(0, 0, 0, 0);
        gl.clear(gl.COLOR_BUFFER_BIT);
    }

    private startPass(program: PassProgram, texture: WebGLTexture, into: Target | null,
                      blend: boolean): void {
        const gl = this.gl;
        gl.bindFramebuffer(gl.FRAMEBUFFER, into?.framebuffer ?? null);
        gl.viewport(0, 0, gl.drawingBufferWidth, gl.drawingBufferHeight);
        gl.useProgram(program.program);
        gl.bindVertexArray(this.emptyVertices);

        // Butterchurn leaves its sampler objects bound, which would override our textures'
        // filtering (a mipmapped sampler makes a picture read black). It rebinds its own.
        gl.bindSampler(0, null);
        gl.activeTexture(gl.TEXTURE0);
        gl.bindTexture(gl.TEXTURE_2D, texture);
        gl.uniform1i(program.uPicture, 0);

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
