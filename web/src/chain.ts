// The effect chain after the preset: copies Butterchurn's picture out of the canvas, runs the
// Contrast step on it, lays the image over it and draws the result back. One pass, one draw.

import { contrastNode } from "./nodes/contrast.ts";
import type { ImageNode } from "./draw/image.ts";

// A full-screen triangle from gl_VertexID, as in src/engine/VideoChain.cpp.
const VERTEX_SHADER = `#version 300 es
out vec2 vUv;
void main()
{
    vec2 position = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    vUv = position;
    gl_Position = vec4(position * 2.0 - 1.0, 0.0, 1.0);
}`;

const FRAGMENT_SHADER = `#version 300 es
precision mediump float;
uniform sampler2D uPreset;
uniform sampler2D uImage;
uniform float uContrast;
uniform vec4 uImagePlace;
uniform float uImageOpacity;
in vec2 vUv;
out vec4 fragColor;
void main()
{
    vec3 color = texture(uPreset, vUv).rgb;
    vec2 param = vec2(uContrast, 0.0);
    { ${contrastNode.effect!.glsl} }
    color = clamp(color, 0.0, 1.0);

    vec2 imageUv = (vUv - uImagePlace.xy) / uImagePlace.zw;
    bool insideImage = all(greaterThanEqual(imageUv, vec2(0.0)))
        && all(lessThanEqual(imageUv, vec2(1.0)));
    if (insideImage && uImageOpacity > 0.0)
    {
        vec4 picture = texture(uImage, imageUv);
        color = mix(color, picture.rgb, picture.a * uImageOpacity);
    }
    fragColor = vec4(color, 1.0);
}`;

/** The post-preset pass and the texture it reads the preset's picture from. */
export class EffectChain {
    private readonly program: WebGLProgram;
    private readonly emptyVertices: WebGLVertexArrayObject;
    private presetPicture: WebGLTexture | null = null;
    private pictureSize = [0, 0];
    private readonly uniforms: Record<string, WebGLUniformLocation | null> = {};

    constructor(private readonly gl: WebGL2RenderingContext) {
        this.program = linkProgram(gl, VERTEX_SHADER, FRAGMENT_SHADER);
        this.emptyVertices = gl.createVertexArray()!;

        for (const name of ["uPreset", "uImage", "uContrast", "uImagePlace", "uImageOpacity"])
            this.uniforms[name] = gl.getUniformLocation(this.program, name);
    }

    /** Runs the chain over what Butterchurn just drew, in place. */
    drawOver(contrast: number, image: ImageNode | null): void {
        const gl = this.gl;
        const width = gl.drawingBufferWidth;
        const height = gl.drawingBufferHeight;

        this.copyCanvasToTexture(width, height);

        gl.bindFramebuffer(gl.FRAMEBUFFER, null);
        gl.viewport(0, 0, width, height);
        gl.disable(gl.BLEND);
        gl.useProgram(this.program);
        gl.bindVertexArray(this.emptyVertices);

        // Butterchurn leaves its sampler objects bound, which would override our textures'
        // filtering (a mipmapped sampler makes the image read black). It rebinds its own.
        gl.bindSampler(0, null);
        gl.bindSampler(1, null);

        this.setImageUniforms(image, width, height);
        gl.uniform1f(this.uniforms.uContrast, contrast);
        gl.uniform1i(this.uniforms.uPreset, 0);
        gl.activeTexture(gl.TEXTURE0);
        gl.bindTexture(gl.TEXTURE_2D, this.presetPicture);

        gl.drawArrays(gl.TRIANGLES, 0, 3);
        gl.bindVertexArray(null); // Butterchurn draws with the default vertex array.
    }

    private copyCanvasToTexture(width: number, height: number): void {
        const gl = this.gl;
        gl.bindFramebuffer(gl.READ_FRAMEBUFFER, null);
        gl.activeTexture(gl.TEXTURE0);

        const sizeChanged = width !== this.pictureSize[0] || height !== this.pictureSize[1];
        if (sizeChanged) {
            // A texture's storage is fixed once made, so a new size needs a new texture.
            gl.deleteTexture(this.presetPicture);
            this.presetPicture = gl.createTexture();
            gl.bindTexture(gl.TEXTURE_2D, this.presetPicture);
            gl.texStorage2D(gl.TEXTURE_2D, 1, gl.RGB8, width, height); // The canvas has no alpha.
            gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
            gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
            this.pictureSize = [width, height];
        }

        gl.bindTexture(gl.TEXTURE_2D, this.presetPicture);
        gl.copyTexSubImage2D(gl.TEXTURE_2D, 0, 0, 0, 0, 0, width, height);
    }

    private setImageUniforms(image: ImageNode | null, width: number, height: number): void {
        const gl = this.gl;
        const imageReady = image?.texture != null;
        if (!imageReady) {
            gl.uniform1f(this.uniforms.uImageOpacity, 0);
            return;
        }

        gl.uniform4fv(this.uniforms.uImagePlace, image.placeIn(width, height));
        gl.uniform1f(this.uniforms.uImageOpacity, image.settings.opacity);
        gl.uniform1i(this.uniforms.uImage, 1);
        gl.activeTexture(gl.TEXTURE1);
        gl.bindTexture(gl.TEXTURE_2D, image.texture);
    }
}

function linkProgram(gl: WebGL2RenderingContext, vertex: string, fragment: string): WebGLProgram {
    const program = gl.createProgram()!;
    gl.attachShader(program, compileShader(gl, gl.VERTEX_SHADER, vertex));
    gl.attachShader(program, compileShader(gl, gl.FRAGMENT_SHADER, fragment));
    gl.linkProgram(program);

    if (!gl.getProgramParameter(program, gl.LINK_STATUS))
        throw new Error(`Zebra player: shader didn't link: ${gl.getProgramInfoLog(program)}`);

    return program;
}

function compileShader(gl: WebGL2RenderingContext, type: number, source: string): WebGLShader {
    const shader = gl.createShader(type)!;
    gl.shaderSource(shader, source);
    gl.compileShader(shader);

    if (!gl.getShaderParameter(shader, gl.COMPILE_STATUS))
        throw new Error(`Zebra player: shader didn't compile: ${gl.getShaderInfoLog(shader)}`);

    return shader;
}
