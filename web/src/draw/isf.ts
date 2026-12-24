// The ISF shader node's picture: compiles a .fs file for WebGL 2 and draws its passes, with the
// buffers between them kept from frame to frame. As the app's IsfProgram and IsfBuffers
// (src/isf/): the shader draws at the canvas size divided by the node's resolution, and its
// picture is scaled up smoothly.

import { findInput, imageInputsOf, ISF_VERTEX_SHADER, targetsOf, translateIsf,
    type IsfInput, type IsfPass, type IsfShader } from "../isf/header.ts";
import { findBadSize, passSize, sizeVariables } from "../isf/size.ts";
import type { Target } from "./gl.ts";

/** What an ISF frame reads besides its pictures. */
export interface IsfFrame {
    seconds: number; //!< TIME.
    elapsed: number; //!< TIMEDELTA.
    values: Record<string, number | number[]>; //!< The inputs' values by name (else DEFAULT).
    divisor: number; //!< 1, 2 or 4: the node's resolution.
}

/** A frame as each pass sees it: with DATE (year, month, day, seconds since midnight). */
type PassFrame = IsfFrame & { date: number[] };

/** A texture a pass draws into, twice over: a pass reads one while it draws the other. */
interface Buffer {
    textures: WebGLTexture[];
    framebuffers: WebGLFramebuffer[];
    width: number;
    height: number;
    floating: boolean;
    front: number; //!< The one holding the latest picture.
}

const DIVISORS: Record<string, number> = { full: 1, half: 2, quarter: 4 };

/** The node's resolution setting ("half") as the divisor of the canvas size. */
export function divisorOf(resolution: unknown): number {
    return DIVISORS[String(resolution)] ?? 1;
}

/** One ISF node's compiled shader and buffers. */
export class IsfPicture {
    private readonly gl: WebGL2RenderingContext;
    private readonly program: WebGLProgram | null;
    private readonly locations = new Map<string, WebGLUniformLocation | null>();
    private readonly buffers = new Map<string, Buffer>();
    private readonly vertices: WebGLVertexArrayObject;
    private picture: Buffer | null = null;
    private frameIndex = 0;

    constructor(gl: WebGL2RenderingContext, private readonly shader: IsfShader, name: string) {
        this.gl = gl;
        this.vertices = gl.createVertexArray()!;
        const problem = findUnsupported(shader);
        this.program = problem ? null : compileIsf(gl, shader, name);
        if (problem)
            console.warn(`Zebra player: ${name} can't run: ${problem}`);
    }

    /** The image inputs, in order: the node's picture inputs. */
    get imageInputs(): IsfInput[] {
        return imageInputsOf(this.shader);
    }

    /** Draws every pass, the picture scaled over all of `target`. `images`: each image input's
     *  texture by name (a missing one reads black). Draws nothing if the shader didn't compile. */
    drawInto(target: Target, images: Map<string, WebGLTexture>, frame: IsfFrame): void {
        if (!this.program)
            return;

        const width = Math.max(Math.floor(target.width / frame.divisor), 1);
        const height = Math.max(Math.floor(target.height / frame.divisor), 1);
        const variables = sizeVariables(this.shader.inputs, firstNumbers(frame.values), width, height);
        const passes = this.shader.passes.length ? this.shader.passes : [blankPass()];
        const sizes = passes.map((pass) => passSize(pass, variables));
        const date = readDate();

        // Every buffer first, so a pass that reads one a later pass draws reads black at first.
        passes.forEach((pass, index) => {
            if (pass.target)
                this.fitBuffer(pass.target, sizes[index], pass.floatTarget);
        });

        let shown: Buffer | null = null;
        passes.forEach((pass, index) => {
            // Fitted again before its textures are read: two passes may size one buffer differently.
            if (pass.target)
                this.fitBuffer(pass.target, sizes[index], pass.floatTarget);

            const textures = new Map(images);
            for (const [name, buffer] of this.buffers)
                textures.set(name, buffer.textures[buffer.front]);

            shown = this.drawPass(pass, index, sizes[index], textures, { ...frame, date });
        });

        this.showPicture(shown!, target);
        ++this.frameIndex;
    }

    /** Frees its shader and buffers: before it's thrown away. */
    release(): void {
        for (const buffer of [this.picture, ...this.buffers.values()])
            releaseBuffer(this.gl, buffer);
        this.gl.deleteProgram(this.program);
        this.gl.deleteVertexArray(this.vertices);
    }

    /** Draws one pass into its buffer, or (the picture) into the picture buffer. */
    private drawPass(pass: IsfPass, index: number, size: [number, number],
                     textures: Map<string, WebGLTexture>, frame: PassFrame): Buffer {
        const buffer = pass.target
            ? this.fitBuffer(pass.target, size, pass.floatTarget)
            : (this.picture = fitBuffer(this.gl, this.picture, size, pass.floatTarget));
        const back = pass.target ? 1 - buffer.front : 0;

        this.render(buffer.framebuffers[back], size, index, textures, frame);
        buffer.front = back;
        return buffer;
    }

    private fitBuffer(name: string, size: [number, number], floating: boolean): Buffer {
        const buffer = fitBuffer(this.gl, this.buffers.get(name) ?? null, size, floating, 2);
        this.buffers.set(name, buffer);
        return buffer;
    }

    /** One draw of the program over all of `framebuffer`: IsfProgram::Render. */
    private render(framebuffer: WebGLFramebuffer, [width, height]: [number, number], passIndex: number,
                   textures: Map<string, WebGLTexture>, frame: PassFrame): void {
        const gl = this.gl;
        gl.bindFramebuffer(gl.FRAMEBUFFER, framebuffer);
        gl.viewport(0, 0, width, height);
        gl.disable(gl.BLEND);
        gl.useProgram(this.program);
        this.setClock(width, height, passIndex, frame);

        let unit = 0;
        for (const input of this.shader.inputs) {
            if (isPicture(input))
                this.bindTexture(input.name, textures.get(input.name) ?? null, unit++);
            else
                this.setValue(input, frame.values[input.name]);
        }
        for (const name of targetsOf(this.shader).filter((name) => !findInput(this.shader, name)))
            this.bindTexture(name, textures.get(name) ?? null, unit++);

        gl.bindVertexArray(this.vertices);
        gl.drawArrays(gl.TRIANGLES, 0, 3);
        gl.bindVertexArray(null); // Butterchurn draws with the default vertex array.
        gl.activeTexture(gl.TEXTURE0);
    }

    private setClock(width: number, height: number, passIndex: number, frame: PassFrame): void {
        const gl = this.gl;
        gl.uniform1f(this.locate("TIME"), frame.seconds);
        gl.uniform1f(this.locate("TIMEDELTA"), frame.elapsed);
        gl.uniform1i(this.locate("FRAMEINDEX"), this.frameIndex);
        gl.uniform2f(this.locate("RENDERSIZE"), width, height);
        gl.uniform1i(this.locate("PASSINDEX"), passIndex);
        gl.uniform4fv(this.locate("DATE"), frame.date);
    }

    private bindTexture(name: string, texture: WebGLTexture | null, unit: number): void {
        const gl = this.gl;
        gl.activeTexture(gl.TEXTURE0 + unit);
        gl.bindSampler(unit, null); // Butterchurn leaves its sampler objects bound.
        gl.bindTexture(gl.TEXTURE_2D, texture);
        gl.uniform1i(this.locate(name), unit);
    }

    /** An input's value: the node's, else its DEFAULT, else zero. */
    private setValue(input: IsfInput, given: number | number[] | undefined): void {
        const gl = this.gl;
        const v = [...(given === undefined ? input.defaultValue : [given].flat()), 0, 0, 0, 0];
        const location = this.locate(input.name);
        if (input.type === "float")
            gl.uniform1f(location, v[0]);
        else if (input.type === "point2D")
            gl.uniform2f(location, v[0], v[1]);
        else if (input.type === "color")
            gl.uniform4f(location, v[0], v[1], v[2], v[3]);
        else
            gl.uniform1i(location, Math.round(v[0])); // bool, event, long
    }

    private locate(name: string): WebGLUniformLocation | null {
        if (!this.locations.has(name))
            this.locations.set(name, this.gl.getUniformLocation(this.program!, name));

        return this.locations.get(name)!;
    }

    /** Scales the picture over all of `target`, smoothly. */
    private showPicture(picture: Buffer, target: Target): void {
        const gl = this.gl;
        gl.bindFramebuffer(gl.READ_FRAMEBUFFER, picture.framebuffers[picture.front]);
        gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, target.framebuffer);
        gl.blitFramebuffer(0, 0, picture.width, picture.height, 0, 0, target.width, target.height,
            gl.COLOR_BUFFER_BIT, gl.LINEAR);
        gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    }
}

/** What the shader uses that the player can't run, or "" (the app's UnsupportedFeature). */
function findUnsupported(shader: IsfShader): string {
    if (shader.imported.length)
        return "it uses imported images.";

    const badSize = findBadSize(shader);
    return badSize ? `a pass has a size that can't be worked out: "${badSize}".` : "";
}

function compileIsf(gl: WebGL2RenderingContext, shader: IsfShader, name: string): WebGLProgram | null {
    const program = gl.createProgram()!;
    for (const [type, source] of [[gl.VERTEX_SHADER, ISF_VERTEX_SHADER], [gl.FRAGMENT_SHADER, translateIsf(shader)]] as const) {
        const stage = gl.createShader(type)!;
        gl.shaderSource(stage, source);
        gl.compileShader(stage);
        gl.attachShader(program, stage);
    }
    gl.linkProgram(program);
    if (gl.getProgramParameter(program, gl.LINK_STATUS))
        return program;

    const log = gl.getAttachedShaders(program)!.map((stage) => gl.getShaderInfoLog(stage)).join(" ");
    console.error(`Zebra player: ${name} can't run: its shader didn't compile: ${log.trim()}`);
    return null;
}

function releaseBuffer(gl: WebGL2RenderingContext, buffer: Buffer | null): void {
    buffer?.textures.forEach((texture) => gl.deleteTexture(texture));
    buffer?.framebuffers.forEach((framebuffer) => gl.deleteFramebuffer(framebuffer));
}

/** `buffer` at this size and format with `count` textures, made (transparent black) if not. */
function fitBuffer(gl: WebGL2RenderingContext, buffer: Buffer | null, [width, height]: [number, number],
                   floating: boolean, count = 1): Buffer {
    const fits = buffer && buffer.width === width && buffer.height === height
        && buffer.floating === floating && buffer.textures.length === count;
    if (fits)
        return buffer;

    releaseBuffer(gl, buffer);
    const made: Buffer = { textures: [], framebuffers: [], width, height, floating, front: 0 };
    for (let i = 0; i < count; ++i) {
        made.textures.push(makeBufferTexture(gl, width, height, floating));
        made.framebuffers.push(makeClearFramebuffer(gl, made.textures[i]));
    }
    return made;
}

function makeBufferTexture(gl: WebGL2RenderingContext, width: number, height: number,
                           floating: boolean): WebGLTexture {
    // Float buffers need an extension to draw into; 16-bit floats filter without another.
    const canFloat = floating && gl.getExtension("EXT_color_buffer_float");
    const texture = gl.createTexture()!;
    gl.bindTexture(gl.TEXTURE_2D, texture);
    gl.texStorage2D(gl.TEXTURE_2D, 1, canFloat ? gl.RGBA16F : gl.RGBA8, width, height);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
    return texture;
}

function makeClearFramebuffer(gl: WebGL2RenderingContext, texture: WebGLTexture): WebGLFramebuffer {
    const framebuffer = gl.createFramebuffer()!;
    gl.bindFramebuffer(gl.FRAMEBUFFER, framebuffer);
    gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, texture, 0);
    gl.clearColor(0, 0, 0, 0);
    gl.clear(gl.COLOR_BUFFER_BIT);
    return framebuffer;
}

function readDate(): number[] {
    const now = new Date();
    const secondsToday = now.getHours() * 3600 + now.getMinutes() * 60 + now.getSeconds();
    return [now.getFullYear(), now.getMonth() + 1, now.getDate(), secondsToday];
}

function isPicture(input: IsfInput): boolean {
    return input.type === "image" || input.type === "audio" || input.type === "audioFFT";
}

function blankPass(): IsfPass {
    return { target: "", persistent: false, floatTarget: false, width: "", height: "" };
}

function firstNumbers(values: Record<string, number | number[]>): Record<string, number> {
    return Object.fromEntries(Object.entries(values).map(([name, value]) => [name, [value].flat()[0]]));
}
