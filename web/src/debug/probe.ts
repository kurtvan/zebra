// What the debug overlay needs from inside the player's frame: when each frame was drawn, how
// bright it came out, and the notable events, each with its time and frame. The player only
// holds a probe when the page asks for ?zebra-debug, so a normal page runs none of this.

const READING_SIZE = 16; // The frame is shrunk to this many pixels a side before it's read.
const DROP_RATIO = 0.7; // A reading under 70% of the one before (a 30% drop) is logged.
const DARKEST_COMPARED = 4; // Below this (of 255), changes are noise, not a drop.
const EVENTS_KEPT = 8;
const FRAME_WINDOW_MS = 1000;

/** One line of the overlay's log. */
export interface DebugEvent {
    at: number; //!< Seconds since the page opened.
    frame: number; //!< Frames the player had drawn.
    text: string;
}

/** The framebuffer the frame is shrunk into for reading, and where its pixels land. */
interface Reader {
    framebuffer: WebGLFramebuffer;
    pixels: Uint8Array;
}

/** Counts frames, reads their brightness when asked, and keeps the last few events. */
export class DebugProbe {
    frames = 0;
    contextLosses = 0;
    contextLost = false;
    brightness: number | null = null; //!< Sampled mean luma of the last reading, of 255.
    readonly events: DebugEvent[] = [];
    private frameStamps: number[] = [];
    private readingWanted = false;
    private reader?: Reader;

    note(text: string): void {
        this.events.push({ at: performance.now() / 1000, frame: this.frames, text });
        if (this.events.length > EVENTS_KEPT)
            this.events.shift();
    }

    /** Has the next frame read its brightness. */
    requestBrightness(): void {
        this.readingWanted = true;
    }

    /** Called once each frame is drawn: the canvas still holds the picture only until the
     *  frame's task ends, so a reading taken any later would see nothing. */
    noteFrame(canvas: HTMLCanvasElement): void {
        this.frames += 1;
        this.frameStamps.push(performance.now());
        if (!this.readingWanted)
            return;

        this.readingWanted = false;
        const gl = canvas.getContext("webgl2");
        if (gl)
            this.readBrightness(gl);
    }

    noteContextLost(): void {
        this.contextLosses += 1;
        this.contextLost = true;
        this.reader = undefined; // Its framebuffer died with the context.
        this.note("GL context lost");
    }

    noteContextRestored(): void {
        this.contextLost = false;
        this.note("GL context restored");
    }

    /** Frames drawn in the last second, and the longest gap between two of them, in ms. */
    measureFrames(): { fps: number; worstMs: number } {
        const since = performance.now() - FRAME_WINDOW_MS;
        this.frameStamps = this.frameStamps.filter((stamp) => stamp >= since);

        let worstMs = 0;
        for (let i = 1; i < this.frameStamps.length; ++i)
            worstMs = Math.max(worstMs, this.frameStamps[i] - this.frameStamps[i - 1]);
        return { fps: this.frameStamps.length, worstMs };
    }

    /** Shrinks the canvas into a tiny framebuffer and averages its pixels. One LINEAR blit
     *  reads only about 4 canvas pixels per tiny one, so this is a sample of the frame, not its
     *  true mean: thin moving lines can swing it. Good enough to catch the whole frame
     *  darkening, and cheap. */
    private readBrightness(gl: WebGL2RenderingContext): void {
        this.reader ??= makeReader(gl);
        const { framebuffer, pixels } = this.reader;
        const { drawingBufferWidth: width, drawingBufferHeight: height } = gl;

        gl.bindFramebuffer(gl.READ_FRAMEBUFFER, null);
        gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, framebuffer);
        gl.blitFramebuffer(0, 0, width, height, 0, 0, READING_SIZE, READING_SIZE,
            gl.COLOR_BUFFER_BIT, gl.LINEAR);
        gl.bindFramebuffer(gl.READ_FRAMEBUFFER, framebuffer);
        gl.readPixels(0, 0, READING_SIZE, READING_SIZE, gl.RGBA, gl.UNSIGNED_BYTE, pixels);
        gl.bindFramebuffer(gl.FRAMEBUFFER, null); // The next frame starts from the canvas.

        this.noteBrightness(averageLuma(pixels));
    }

    private noteBrightness(brightness: number): void {
        const last = this.brightness;
        this.brightness = brightness;

        const dropped = last !== null && last > DARKEST_COMPARED && brightness < last * DROP_RATIO;
        if (dropped)
            this.note(`brightness dropped ${last.toFixed(0)} → ${brightness.toFixed(0)}`);
    }
}

function makeReader(gl: WebGL2RenderingContext): Reader {
    const renderbuffer = gl.createRenderbuffer();
    gl.bindRenderbuffer(gl.RENDERBUFFER, renderbuffer);
    gl.renderbufferStorage(gl.RENDERBUFFER, gl.RGBA8, READING_SIZE, READING_SIZE);

    const framebuffer = gl.createFramebuffer()!;
    gl.bindFramebuffer(gl.FRAMEBUFFER, framebuffer);
    gl.framebufferRenderbuffer(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.RENDERBUFFER, renderbuffer);
    return { framebuffer, pixels: new Uint8Array(READING_SIZE * READING_SIZE * 4) };
}

/** Mean luma of RGBA pixels, of 255, with the weights the effects use. */
function averageLuma(pixels: Uint8Array): number {
    let sum = 0;
    for (let i = 0; i < pixels.length; i += 4)
        sum += 0.299 * pixels[i] + 0.587 * pixels[i + 1] + 0.114 * pixels[i + 2];
    return sum / (pixels.length / 4);
}
