// The Image node's picture: loads in the background; until then nothing is drawn for it.

import { uploadPicture } from "./gl.ts";
import type { Picture } from "./picture.ts";

/** A still picture as a texture. */
export class ImagePicture implements Picture {
    texture: WebGLTexture | null = null;
    width = 1;
    height = 1;

    /** Starts loading `url`; `onReady` runs once it's a texture. */
    constructor(gl: WebGL2RenderingContext, url: string, onReady: () => void) {
        const picture = new Image();
        picture.crossOrigin = "anonymous";
        picture.onload = () => {
            this.texture = gl.createTexture();
            uploadPicture(gl, this.texture!, picture);
            this.width = picture.naturalWidth;
            this.height = picture.naturalHeight;
            onReady();
        };
        picture.onerror = () => console.warn(`Zebra player: couldn't load the image ${url}`);
        picture.src = url;
    }

    refresh(): void {}
}
