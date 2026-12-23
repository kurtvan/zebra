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

/** One scene playing in one canvas. */
export class Player {
    /** How long each frame's drawing took in JavaScript, in ms: the last 600 frames. */
    readonly frameTimes: number[] = [];

    private sound: SoundSource;
    private readonly size: CanvasSize;
    private readonly chain: EffectChain;
    private readonly milkdrop: MilkdropNode;
    private readonly image: ImageNode | null;
    private readonly stillMotion = matchMedia("(prefers-reduced-motion: reduce)");
    private clockSeconds = 0;
    private lastFrameAt = 0;
    private frameRequest = 0;

    private constructor(
        private readonly canvas: HTMLCanvasElement,
        private readonly scene: Scene,
        preset: object,
    ) {
        const gl = canvas.getContext("webgl2", { alpha: false, antialias: false, depth: false });
        if (!gl)
            throw new Error("Zebra player: this browser has no WebGL 2.");

        this.size = new CanvasSize(canvas);
        this.size.fitToPage();
        this.milkdrop = new MilkdropNode(canvas, preset);
        this.chain = new EffectChain(gl);
        const redrawStill = () => this.drawStillIfReducedMotion();
        this.image = scene.image ? new ImageNode(gl, scene.image, redrawStill) : null;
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
        this.sound = await listenToMic();
    }

    /** Plays `track` and follows it. Call from a click. */
    async followTrack(track: HTMLAudioElement): Promise<void> {
        this.sound = await listenToTrack(track);
    }

    /** Pauses while the tab is hidden, and follows the reduced-motion setting as it changes. */
    private watchPage(): void {
        document.addEventListener("visibilitychange", () => this.resume());
        this.stillMotion.addEventListener("change", () => this.resume());
        window.addEventListener("resize", () => this.drawStillIfReducedMotion());
    }

    /** Starts the frame loop, or draws one still picture, or stops: whatever the page wants. */
    private resume(): void {
        cancelAnimationFrame(this.frameRequest);
        this.lastFrameAt = performance.now();

        if (document.hidden)
            return;

        if (this.stillMotion.matches) {
            this.drawStill();
            return;
        }

        this.frameRequest = requestAnimationFrame((now) => this.drawLoopFrame(now));
    }

    private drawLoopFrame(now: number): void {
        const elapsed = Math.min((now - this.lastFrameAt) / 1000, LONGEST_STEP_SECONDS);
        this.size.noteFrameTime(now - this.lastFrameAt);
        this.lastFrameAt = now;

        this.drawFrame(elapsed);
        this.frameRequest = requestAnimationFrame((next) => this.drawLoopFrame(next));
    }

    /** With reduced motion: one picture of the preset a few seconds in, redrawn on resize and
     *  when the image arrives. */
    private drawStill(): void {
        for (let i = 0; i < STILL_FRAME_WARMUP; ++i)
            this.drawFrame(1 / 30);
    }

    private drawStillIfReducedMotion(): void {
        if (this.stillMotion.matches)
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

    private fitCanvasToPage(): void {
        if (this.size.fitToPage())
            this.milkdrop.resize(this.canvas.width, this.canvas.height);
    }

    private recordFrameTime(milliseconds: number): void {
        if (this.frameTimes.length === 0)
            performance.mark("zebra-first-frame");

        this.frameTimes.push(milliseconds);
        if (this.frameTimes.length > 600)
            this.frameTimes.shift();
    }
}
