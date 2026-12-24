// Keeps the canvas's pixel size in step with its size on the page, and draws at fewer pixels
// when frames run slow (phones, old laptops): a background shouldn't cost the page its speed.

const MOST_PIXELS_PER_POINT = 1.5; // Sharp enough for a moving background, even on a phone.
const SLOWEST_GOOD_FRAME_MS = 22; // Slower than about 45 frames a second counts as slow...
const SLOW_FRAME_RATIO = 1.35; // ...unless the screen itself is slower: then a third over its best.
const FRAMES_BEFORE_SCALE_DOWN = 60; // About a second of slow frames in a row.
const FRAMES_BEFORE_SCALE_UP = 600; // About ten seconds of good frames in a row.
const SCALE_STEP = 0.75;
const LOWEST_SCALE = 0.5;

/** The canvas's drawing size, and how much it has been scaled down for speed. */
export class CanvasSize {
    private scale = 1;
    private slowFrames = 0;
    private goodFrames = 0;
    private bestFrameMs = Infinity;

    constructor(private readonly canvas: HTMLCanvasElement) {}

    /** Sets the canvas's pixel size from its size on the page. True if it changed. */
    fitToPage(): boolean {
        const pixelsPerPoint = Math.min(window.devicePixelRatio || 1, MOST_PIXELS_PER_POINT);
        const pixels = pixelsPerPoint * this.scale;
        const width = Math.max(1, Math.round(this.canvas.clientWidth * pixels));
        const height = Math.max(1, Math.round(this.canvas.clientHeight * pixels));

        const changed = width !== this.canvas.width || height !== this.canvas.height;
        if (!changed)
            return false; // Setting the size, even to the same, would reallocate the canvas.

        this.canvas.width = width;
        this.canvas.height = height;
        return true;
    }

    /** Notes the time between two frames. A second of slow frames in a row drops to fewer
     *  pixels; ten seconds of good ones climbs back. A screen that is simply slow (30 Hz, Low
     *  Power Mode) doesn't count as slow: frames are judged against the best seen. */
    noteFrameTime(milliseconds: number): void {
        this.bestFrameMs = Math.min(this.bestFrameMs, milliseconds);
        const slowestGood = Math.max(SLOWEST_GOOD_FRAME_MS, this.bestFrameMs * SLOW_FRAME_RATIO);
        const slow = milliseconds > slowestGood;

        this.slowFrames = slow ? this.slowFrames + 1 : 0;
        this.goodFrames = slow ? 0 : this.goodFrames + 1;

        if (this.slowFrames >= FRAMES_BEFORE_SCALE_DOWN)
            this.changeScale(Math.max(LOWEST_SCALE, this.scale * SCALE_STEP));
        else if (this.goodFrames >= FRAMES_BEFORE_SCALE_UP)
            this.changeScale(Math.min(1, this.scale / SCALE_STEP));
    }

    private changeScale(scale: number): void {
        this.scale = scale;
        this.slowFrames = 0;
        this.goodFrames = 0;
    }
}
