// Keeps the canvas's pixel size in step with its size on the page, and draws at fewer pixels
// when frames run slow (phones, old laptops): a background shouldn't cost the page its speed.

const MOST_PIXELS_PER_POINT = 1.5; // Sharp enough for a moving background, even on a phone.
const SLOWEST_GOOD_FRAME_MS = 22; // Slower than about 45 frames a second counts as slow.
const LOWEST_SCALE = 0.5;

/** The canvas's drawing size, and how much it has been scaled down for speed. */
export class CanvasSize {
    private scale = 1;
    private slowFrames = 0;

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

    /** Counts slow frames; after a second's worth in a row, drops to fewer pixels. */
    noteFrameTime(milliseconds: number): void {
        const slow = milliseconds > SLOWEST_GOOD_FRAME_MS;
        this.slowFrames = slow ? this.slowFrames + 1 : 0;

        const canScaleDown = this.scale > LOWEST_SCALE;
        if (this.slowFrames < 60 || !canScaleDown)
            return;

        this.scale = Math.max(LOWEST_SCALE, this.scale * 0.75);
        this.slowFrames = 0;
    }
}
