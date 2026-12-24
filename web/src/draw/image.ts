// The Image node: a picture over the preset, fitted inside the canvas and centred. It loads in
// the background; until then the chain draws without it.

import type { SceneImage } from "../scene.ts";

/** Where the picture sits, in the canvas's 0–1 coordinates: x, y, width, height. */
export type Placement = [number, number, number, number];

/** A picture as a texture, once it has loaded. */
export class ImageNode {
    texture: WebGLTexture | null = null;
    private picture: HTMLImageElement | null = null;

    constructor(
        private readonly gl: WebGL2RenderingContext,
        readonly settings: SceneImage,
        onReady: () => void,
    ) {
        const picture = new Image();
        picture.crossOrigin = "anonymous";
        picture.onload = () => {
            this.uploadPicture(picture);
            onReady();
        };
        picture.src = settings.src;
    }

    /** Fits the picture inside a canvas of this shape, keeping its own shape. */
    placeIn(canvasWidth: number, canvasHeight: number): Placement {
        if (!this.picture)
            return [0, 0, 1, 1];

        const canvasAspect = canvasWidth / canvasHeight;
        const pictureAspect = this.picture.naturalWidth / this.picture.naturalHeight;
        const width = Math.min(1, pictureAspect / canvasAspect);
        const height = Math.min(1, canvasAspect / pictureAspect);

        return [(1 - width) / 2, (1 - height) / 2, width, height];
    }

    private uploadPicture(picture: HTMLImageElement): void {
        const gl = this.gl;
        this.texture = gl.createTexture();

        gl.bindTexture(gl.TEXTURE_2D, this.texture);
        gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, true);
        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, picture);
        gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, false);

        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
        gl.bindTexture(gl.TEXTURE_2D, null);

        this.picture = picture;
    }
}
