// ISF (Interactive Shader Format) files: the JSON header, and the GLSL rewritten for WebGL 2.
// As the app's src/isf/IsfHeader.cpp: the same inputs, uniforms and IMG_* functions, so a .fs file
// draws the same in the page. Textures are bottom-up, as in the app: no flip anywhere.

/** An ISF input's "TYPE". */
export type IsfInputType =
    "float" | "bool" | "long" | "color" | "point2D" | "event" | "image" | "audio" | "audioFFT";

/** Numbers in DEFAULT, MIN and MAX for each type (0: an image has none). */
const COMPONENTS: Record<IsfInputType, number> = {
    float: 1, bool: 1, long: 1, color: 4, point2D: 2, event: 1, image: 0, audio: 1, audioFFT: 1,
};

const UNIFORM_TYPES: Record<IsfInputType, string> = {
    float: "float", bool: "bool", event: "bool", long: "int", color: "vec4", point2D: "vec2",
    image: "sampler2D", audio: "sampler2D", audioFFT: "sampler2D",
};

/** One entry of the header's "INPUTS". */
export interface IsfInput {
    name: string;
    type: IsfInputType;
    label: string;
    defaultValue: number[]; //!< 1, 2 or 4 numbers, as the type has; empty if none.
    min: number[];
    max: number[];
    values: number[]; //!< A long's VALUES (0..n-1 if only LABELS are given).
}

/** One entry of "PASSES": draws into TARGET (a buffer later passes read), or the picture. */
export interface IsfPass {
    target: string;
    persistent: boolean;
    floatTarget: boolean;
    width: string; //!< A size expression such as "$WIDTH/2", or empty.
    height: string;
}

/** A parsed .fs file. */
export interface IsfShader {
    inputs: IsfInput[];
    passes: IsfPass[]; //!< Empty: one pass into the picture.
    imported: string[];
    glsl: string; //!< The code after the header comment.
    glslLine: number; //!< The file line it starts on, so compiler messages name file lines.
}

/** Reads an ISF file's header and splits off its GLSL. Throws, saying why, if it can't. */
export function parseIsf(source: string): IsfShader {
    const open = source.search(/\S/);
    if (open < 0 || !source.startsWith("/*", open))
        throw new Error("no ISF header: the file should start with a /*{ ... }*/ comment");

    const close = source.indexOf("*/", open + 2);
    if (close < 0)
        throw new Error("the header comment is never closed with */");

    const header = JSON.parse(source.slice(open + 2, close)) as Record<string, unknown>;
    return {
        inputs: asList(header.INPUTS).map(readInput),
        passes: asList(header.PASSES).filter(isObject).map(readPass),
        imported: readImportedNames(header.IMPORTED),
        glsl: source.slice(close + 2),
        glslLine: source.slice(0, close).split("\n").length,
    };
}

function readInput(entry: unknown): IsfInput {
    const fields = isObject(entry) ? entry : {};
    const name = String(fields.NAME ?? "");
    const type = String(fields.TYPE ?? "") as IsfInputType;
    if (!name || !(type in COMPONENTS))
        throw new Error(`input "${name}" has an unknown TYPE "${type}"`);

    const count = COMPONENTS[type];
    const labels = asList(fields.LABELS);
    const values = Array.isArray(fields.VALUES) ? fields.VALUES.map(Number) : labels.map((_, i) => i);
    return {
        name, type,
        label: String(fields.LABEL ?? ""),
        defaultValue: readNumbers(fields.DEFAULT, count),
        min: readNumbers(fields.MIN, count),
        max: readNumbers(fields.MAX, count),
        values: type === "long" ? values : [],
    };
}

/** `value` as `count` numbers (one number or bool, or an array), or none if it isn't. */
function readNumbers(value: unknown, count: number): number[] {
    if (count === 1 && (typeof value === "number" || typeof value === "boolean"))
        return [Number(value)];

    const isList = Array.isArray(value) && value.length === count && count > 1;
    return isList ? value.map(Number) : [];
}

function readPass(entry: Record<string, unknown>): IsfPass {
    const size = (value: unknown) => (value === undefined ? "" : String(value));
    return {
        target: String(entry.TARGET ?? ""),
        persistent: readFlag(entry.PERSISTENT),
        floatTarget: readFlag(entry.FLOAT),
        width: size(entry.WIDTH),
        height: size(entry.HEIGHT),
    };
}

/** A yes/no field, written as true, 1 or "true" in the wild. */
function readFlag(value: unknown): boolean {
    return value === true || value === "true" || (typeof value === "number" && value !== 0);
}

/** A { name: { PATH } } object, or a [ { NAME, PATH } ] list in older files. */
function readImportedNames(imported: unknown): string[] {
    if (Array.isArray(imported))
        return imported.map((entry) => String(isObject(entry) ? entry.NAME ?? "" : ""));

    return isObject(imported) ? Object.keys(imported) : [];
}

/** The buffers the passes draw into, each once, in the order they first appear. */
export function targetsOf(shader: IsfShader): string[] {
    const named = shader.passes.map((pass) => pass.target).filter((target) => target);
    return [...new Set(named)];
}

export function findInput(shader: IsfShader, name: string): IsfInput | undefined {
    return shader.inputs.find((input) => input.name === name);
}

/** The image inputs, in order: the node's picture inputs. */
export function imageInputsOf(shader: IsfShader): IsfInput[] {
    return shader.inputs.filter((input) => input.type === "image");
}

/** The vertex shader every ISF program shares: a full-screen triangle. */
export const ISF_VERTEX_SHADER = `#version 300 es
out vec2 isf_FragNormCoord;
void main()
{
    vec2 position = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    isf_FragNormCoord = position;
    gl_Position = vec4(position * 2.0 - 1.0, 0.0, 1.0);
}`;

/** The fragment shader for WebGL 2: TranslateIsf in the app, with GLSL ES 3.00's header. */
export function translateIsf(shader: IsfShader): string {
    const uniforms = shader.inputs.map((input) => `uniform ${UNIFORM_TYPES[input.type]} ${input.name};`);
    const buffers = targetsOf(shader).filter((target) => !findInput(shader, target))
        .map((target) => `uniform sampler2D ${target};`);

    return `#version 300 es
precision highp float;
precision highp int;
precision highp sampler2D;
uniform float TIME;
uniform float TIMEDELTA;
uniform int FRAMEINDEX;
uniform vec2 RENDERSIZE;
uniform int PASSINDEX;
uniform vec4 DATE;
in vec2 isf_FragNormCoord;
out vec4 isf_FragColor;
${[...uniforms, ...buffers].join("\n")}
vec4 IMG_NORM_PIXEL(sampler2D img, vec2 uv) { return texture(img, uv); }
vec4 IMG_PIXEL(sampler2D img, vec2 xy) { return texture(img, xy / vec2(textureSize(img, 0))); }
vec4 IMG_THIS_NORM_PIXEL(sampler2D img) { return texture(img, isf_FragNormCoord); }
vec4 IMG_THIS_PIXEL(sampler2D img) { return texture(img, isf_FragNormCoord); }
vec2 IMG_SIZE(sampler2D img) { return vec2(textureSize(img, 0)); }
#line ${shader.glslLine}
${rewriteBody(shader.glsl)}`;
}

/** The shader's own code with the GLSL 1.x names it may use renamed for GLSL ES 3.00. */
function rewriteBody(glsl: string): string {
    const renames: [string, string][] = [
        ["gl_FragColor", "isf_FragColor"], ["texture2D", "texture"], ["texture2DLod", "textureLod"],
        ["texture2DProj", "textureProj"], ["vv_FragNormCoord", "isf_FragNormCoord"], ["varying", "in"],
    ];
    return renames.reduce((text, [from, to]) => text.replace(new RegExp(`\\b${from}\\b`, "g"), to), glsl);
}

function asList(value: unknown): unknown[] {
    return Array.isArray(value) ? value : [];
}

function isObject(value: unknown): value is Record<string, unknown> {
    return typeof value === "object" && value !== null && !Array.isArray(value);
}
