// The player: draws one scene into a canvas, frame after frame. It runs the preset, then the
// effect chain, and swaps the stand-in beat for real sound when the visitor asks for it.

import { listenToMic, listenToTrack } from "./audio/live-sound.ts";
import type { SoundSource } from "./audio/sound.ts";
import { SteadyBeat } from "./audio/steady-beat.ts";
import { CanvasSize } from "./canvas-size.ts";
import { EffectChain } from "./chain.ts";
import { ImageNode } from "./nodes/image.ts";
import { MilkdropNode } from "./nodes/milkdrop.ts";
import { loadScene, type Scene } from "./scene.ts";

const LONGEST_STEP_SECONDS = 0.1; // After a stall, presets carry on rather than jump.
const STILL_FRAME_WARMUP = 90; // Frames drawn for a still picture, so feedback presets fill in.
const RESIZE_SETTLE_MS = 150; // A still picture is redrawn once the window stops changing size.

/** One scene playing in one canvas. */
export class Player {
    /** How long each frame's drawing took in JavaScript, in ms: the last 600 frames. */
    readonly frameTimes: number[] = [];

    private sound: SoundSource;
    private readonly size: CanvasSize;
    private chain!: EffectChain;
    private milkdrop!: MilkdropNode;
    private image!: ImageNode | null;
    private readonly stillMotion = matchMedia("(prefers-reduced-motion: reduce)");
    private readonly listening = new AbortController(); //!< Aborted by destroy().
    private contextLost = false;
    private clockSeconds = 0;
    private lastFrameAt = 0;
    private measureNextFrame = false; //!< False for the first frame after a pause.
    private frameRequest = 0;
    private resizeTimer = 0;

    private constructor(
        private readonly canvas: HTMLCanvasElement,
        private readonly scene: Scene,
        private readonly preset: object,
    ) {
        this.size = new CanvasSize(canvas);
        this.size.fitToPage();
        this.buildDrawing();
        this.sound = new SteadyBeat(scene.tempo);
    }

    /** Loads a scene (its URL, or the scene itself) and starts drawing it into `canvas`. */
    static async start(canvas: HTMLCanvasElement, source: string | Scene): Promise<Player> {
        performance.mark("zebra-start");
        const { scene, preset } = await loadScene(source);
        performance.mark("zebra-scene-loaded");
        const player = new Player(canvas, scene, preset);

        player.watchPage();
        player.resume();
        return player;
    }

    /** How long the scene has played, in seconds, not counting pauses. */
    get seconds(): number {
        return this.clockSeconds;
    }

    /** Follows the visitor's mic. Call from a click: the browser asks them first. */
    async followMic(): Promise<void> {
        this.swapSound(await listenToMic());
    }

    /** Plays `track` and follows it. Call from a click. */
    async followTrack(track: HTMLAudioElement): Promise<void> {
        this.swapSound(await listenToTrack(track));
    }

    /** Stops drawing for good and lets go of the page's events and any sound. Call it before
     *  removing or replacing the canvas. */
    destroy(): void {
        this.listening.abort();
        cancelAnimationFrame(this.frameRequest);
        clearTimeout(this.resizeTimer);
        this.sound.stop?.();
    }

    private swapSound(next: SoundSource): void {
        this.sound.stop?.();
        this.sound = next;
    }

    /** Makes everything that lives in the GL context: again after the context is restored. */
    private buildDrawing(): void {
        const gl = this.canvas.getContext("webgl2", { alpha: false, antialias: false, depth: false });
        if (!gl)
            throw new Error("Zebra player: this browser has no WebGL 2.");

        this.milkdrop = new MilkdropNode(this.canvas, this.preset);
        this.chain = new EffectChain(gl);
        const redrawStill = () => this.drawStillIfReducedMotion();
        this.image = this.scene.image ? new ImageNode(gl, this.scene.image, redrawStill) : null;
    }

    /** Pauses while the tab is hidden or the GL context is lost, follows the reduced-motion
     *  setting as it changes, and redraws a still picture when the window settles. */
    private watchPage(): void {
        const options = { signal: this.listening.signal };
        document.addEventListener("visibilitychange", () => this.resume(), options);
        this.stillMotion.addEventListener("change", () => this.resume(), options);
        window.addEventListener("resize", () => this.redrawStillAfterResize(), options);
        this.canvas.addEventListener("webglcontextlost", (event) => this.pauseForLostContext(event), options);
        this.canvas.addEventListener("webglcontextrestored", () => this.rebuildForRestoredContext(), options);
    }

    /** Phones drop GL contexts: wait for it to come back rather than draw into nothing. */
    private pauseForLostContext(event: Event): void {
        event.preventDefault(); // Tells the browser the player wants the context back.
        this.contextLost = true;
        cancelAnimationFrame(this.frameRequest);
    }

    private rebuildForRestoredContext(): void {
        this.contextLost = false;
        this.buildDrawing();
        this.resume();
    }

    private redrawStillAfterResize(): void {
        clearTimeout(this.resizeTimer);
        this.resizeTimer = window.setTimeout(() => {
            if (this.fitCanvasToPage())
                this.drawStillIfReducedMotion();
        }, RESIZE_SETTLE_MS);
    }

    /** False once destroyed, while the tab is hidden, or while the GL context is lost. */
    private canDraw(): boolean {
        return !this.listening.signal.aborted && !document.hidden && !this.contextLost;
    }

    /** Starts the frame loop, or draws one still picture, or stops: whatever the page wants. */
    private resume(): void {
        cancelAnimationFrame(this.frameRequest);
        this.lastFrameAt = performance.now();
        this.measureNextFrame = false;

        if (!this.canDraw())
            return;

        if (this.stillMotion.matches) {
            this.drawStill();
            return;
        }

        this.frameRequest = requestAnimationFrame((now) => this.drawLoopFrame(now));
    }

    private drawLoopFrame(now: number): void {
        // The first frame's timestamp can be earlier than the moment resume() noted.
        const elapsed = Math.min(Math.max(0, now - this.lastFrameAt) / 1000, LONGEST_STEP_SECONDS);
        if (this.measureNextFrame)
            this.size.noteFrameTime(now - this.lastFrameAt);
        this.measureNextFrame = true;
        this.lastFrameAt = now;

        this.drawFrame(elapsed);
        this.frameRequest = requestAnimationFrame((next) => this.drawLoopFrame(next));
    }

    /** With reduced motion: one picture of the preset a few seconds in, redrawn when the
     *  window settles at a new size and when the image arrives. */
    private drawStill(): void {
        for (let i = 0; i < STILL_FRAME_WARMUP; ++i)
            this.drawFrame(1 / 30);
    }

    private drawStillIfReducedMotion(): void {
        if (this.stillMotion.matches && this.canDraw())
            this.drawStill();
    }

    private drawFrame(elapsed: number): void {
        const startedAt = performance.now();
        this.fitCanvasToPage();

        this.clockSeconds += elapsed;
        this.milkdrop.drawFrame(elapsed, this.sound.readSamples(this.clockSeconds));
        this.chain.drawOver(this.scene.contrast, this.image);

        this.recordFrameTime(performance.now() - startedAt);
    }

    /** True if the canvas changed size. */
    private fitCanvasToPage(): boolean {
        const changed = this.size.fitToPage();
        if (changed)
            this.milkdrop.resize(this.canvas.width, this.canvas.height);
        return changed;
    }

    private recordFrameTime(milliseconds: number): void {
        if (this.frameTimes.length === 0)
            performance.mark("zebra-first-frame");

        this.frameTimes.push(milliseconds);
        if (this.frameTimes.length > 600)
            this.frameTimes.shift();
    }
}
