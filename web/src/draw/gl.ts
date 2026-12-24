// WebGL 2 helpers the drawing shares: shader programs, the full-screen triangle, and the
// canvas-sized textures each picture node draws into.

/** A full-screen triangle from gl_VertexID, as in src/engine/VideoChain.cpp. */
export const FULL_SCREEN_VERTEX_SHADER = `#version 300 es
out vec2 vUv;
void main()
{
    vec2 position = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    vUv = position;
    gl_Position = vec4(position * 2.0 - 1.0, 0.0, 1.0);
}`;

/** A canvas-sized RGBA texture and the framebuffer that draws into it. */
export class Target {
    readonly framebuffer: WebGLFramebuffer;
    texture: WebGLTexture | null = null;
    width = 0;
    height = 0;
    private readonly gl: WebGL2RenderingContext;

    constructor(gl: WebGL2RenderingContext) {
        this.gl = gl;
        this.framebuffer = gl.createFramebuffer()!;
    }

    /** Makes the texture `width` × `height`, if it isn't already. */
    resize(width: number, height: number): void {
        if (width === this.width && height === this.height)
            return;

        // A texture's storage is fixed once made, so a new size needs a new texture.
        const gl = this.gl;
        gl.deleteTexture(this.texture);
        this.texture = gl.createTexture();
        gl.bindTexture(gl.TEXTURE_2D, this.texture);
        gl.texStorage2D(gl.TEXTURE_2D, 1, gl.RGBA8, width, height);
        // Smooth, as the app's lane textures: an ISF shader may read between pixels.
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);

        gl.bindFramebuffer(gl.FRAMEBUFFER, this.framebuffer);
        gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, this.texture, 0);
        this.width = width;
        this.height = height;
    }

    release(): void {
        this.gl.deleteTexture(this.texture);
        this.gl.deleteFramebuffer(this.framebuffer);
    }
}

export function linkProgram(gl: WebGL2RenderingContext, fragment: string): WebGLProgram {
    const program = gl.createProgram()!;
    gl.attachShader(program, compileShader(gl, gl.VERTEX_SHADER, FULL_SCREEN_VERTEX_SHADER));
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

/** Uploads a picture or video frame into `texture`, flipped so its top is at the top. */
export function uploadPicture(gl: WebGL2RenderingContext, texture: WebGLTexture,
                              picture: TexImageSource): void {
    gl.bindTexture(gl.TEXTURE_2D, texture);
    gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, true);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, picture);
    gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, false);

    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
}
