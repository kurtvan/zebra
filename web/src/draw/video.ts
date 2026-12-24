// The Video source's picture: a muted, looping <video> (which phones play without a tap),
// uploaded as a texture each frame. A wire into its speed changes the playback rate.

import type { Settings } from "../params.ts";
import { uploadPicture } from "./gl.ts";
import type { Picture } from "./picture.ts";

/** A playing video file as a texture. */
export class VideoPicture implements Picture {
    texture: WebGLTexture | null = null;
    private readonly gl: WebGL2RenderingContext;
    private readonly video = document.createElement("video");

    /** Starts `url` playing; `onReady` runs once it has a first frame. */
    constructor(gl: WebGL2RenderingContext, url: string, settings: Settings, onReady: () => void) {
        this.gl = gl;
        const video = this.video;
        video.crossOrigin = "anonymous";
        video.muted = true;
        video.playsInline = true;
        video.loop = settings.loop !== false;
        video.src = url;
        video.currentTime = Number(settings.startSeconds ?? 0);
        video.onloadeddata = onReady;
        video.onerror = () => console.warn(`Zebra player: this browser can't play ${url}`);
        void video.play().catch(() => {}); // Muted video may play without a tap; if not, it waits.
    }

    get width(): number {
        return this.video.videoWidth || 1;
    }

    get height(): number {
        return this.video.videoHeight || 1;
    }

    /** Uploads the current frame, once the video has one. */
    refresh(settings: Settings): void {
        this.video.playbackRate = Number(settings.speed ?? 1);

        const hasFrame = this.video.readyState >= HTMLMediaElement.HAVE_CURRENT_DATA;
        if (!hasFrame)
            return;

        this.texture ??= this.gl.createTexture();
        uploadPicture(this.gl, this.texture!, this.video);
    }

    release(): void {
        this.video.pause();
        this.video.removeAttribute("src");
        this.video.load(); // Drops the file, so the element stops downloading.
    }
}
