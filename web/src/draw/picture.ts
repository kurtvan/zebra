// What an Image or a Video source hands the drawing: a texture and its own size, refreshed each
// frame. pictures.ts places it on the canvas by the node's fit.

import type { Settings } from "../params.ts";

/** A picture from a file, once it has loaded (until then `texture` is null). */
export interface Picture {
    readonly texture: WebGLTexture | null;
    readonly width: number;
    readonly height: number;
    /** Brings the texture up to this frame, with the node's settings for it. */
    refresh(settings: Settings): void;
    /** Lets go of what keeps running in the page (a playing video). */
    release?(): void;
}
