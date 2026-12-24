// The player: draws one exported scene into a canvas, frame after frame. Each frame it runs the
// graph: the sound into the Envelopes, the Number nodes, then the pictures from the Viewport
// back. It hears the stand-in beat or the visitor's pointer, and swaps in real sound when the
// visitor asks for it.

import { listenToMic, listenToTrack } from "./audio/live-sound.ts";
import { listenToPointer } from "./audio/pointer-sound.ts";
import type { SoundChoice, SoundSource } from "./audio/sound.ts";
import { SteadyBeat } from "./audio/steady-beat.ts";
import { CanvasSize } from "./canvas-size.ts";
import type { DebugProbe } from "./debug/probe.ts";
import type { PresetDebugState } from "./draw/milkdrop.ts";
import { PictureDrawing } from "./draw/pictures.ts";
import { SceneGraph } from "./graph.ts";
import { LevelMeters } from "./levels.ts";
import { PageValues, type PageValue } from "./page-values.ts";
import { loadSceneFolder, type LiveVersion, type LoadedScene } from "./scene.ts";
import { evaluateSignals, moveSettings, settingsForFrame, writeSetting, type Signals }
    from "./signals.ts";

const LONGEST_STEP_SECONDS = 0.1; // After a stall, presets carry on rather than jump.
const STILL_FRAME_WARMUP = 90; // Frames drawn for a still picture, so feedback presets fill in.
const RESIZE_SETTLE_MS = 150; // A still picture is redrawn once the window stops changing size.
const SETTING_SETTLE_MS = 150; // And once the page stops changing settings.

/** How a page starts a scene. */
export interface PlayerOptions {
    sound?: SoundChoice; //!< What the scene hears first: the beat unless the page says.
    probe?: DebugProbe; //!< Only with ?zebra-debug: notes frames and events for the overlay.
    pageValues?: PageValues; //!< Only from mount(): what the page set before the player started.
}

/** One scene playing in one canvas. */
export class Player {
    /** How long each frame's drawing took in JavaScript, in ms: the last 600 frames. */
    readonly frameTimes: number[] = [];

    /** Runs when a picture has loaded, or a preset can't be (presetProblems). */
    onPictureSettled?: () => void;

    private sound: SoundSource;
    private readonly size: CanvasSize;
    private graph!: SceneGraph;
    private pictures!: PictureDrawing;
    private readonly meters = new LevelMeters();
    private lastSignals: Signals = new Map();
    private readonly stillMotion = matchMedia("(prefers-reduced-motion: reduce)");
    private readonly listening = new AbortController(); //!< Aborted by destroy().
    private contextLost = false;
    private paused = false; //!< Set by pause(): the page asked, e.g. scrolled out of view.
    private clockSeconds = 0;
    private lastFrameAt = 0;
    private measureNextFrame = false; //!< False for the first frame after a pause.
    private frameRequest = 0;
    private resizeTimer = 0;
    private settingTimer = 0;
    private readonly refusedSettings = new Set<string>(); //!< Warned about once each.
    private readonly pageValues: PageValues;
    private readonly probe?: DebugProbe;

    private constructor(private readonly canvas: HTMLCanvasElement, private loaded: LoadedScene,
                        options: PlayerOptions) {
        this.probe = options.probe;
        this.pageValues = options.pageValues ?? new PageValues();
        this.size = new CanvasSize(canvas);
        this.size.fitToPage();
        for (const { nodeId, setting, value } of this.readGraph())
            this.warnSettingRefused(nodeId, setting, value);
        this.buildDrawing();
        this.sound = this.makeSound(options.sound ?? "beat");
    }

    /** Loads an exported scene (its folder's URL, or one already loaded) and starts drawing it
     *  into `canvas`. */
    static async start(canvas: HTMLCanvasElement, source: string | LoadedScene,
                       options: PlayerOptions = {}): Promise<Player> {
        performance.mark("zebra-start");
        const loaded = typeof source === "string" ? await loadSceneFolder(source) : source;
        performance.mark("zebra-scene-loaded");
        const player = new Player(canvas, loaded, options);

        player.watchPage();
        player.restartDrawing();
        return player;
    }

    /** The scene's nodes the player can't run: drawn as transparent black. */
    get unsupported(): string[] {
        return this.graph.unsupported;
    }

    /** Which version of a scene being edited this is; undefined for an exported one. */
    get liveVersion(): LiveVersion | undefined {
        return this.loaded.scene.live;
    }

    /** How long the scene has played, in seconds, not counting pauses. */
    get seconds(): number {
        return this.clockSeconds;
    }

    /** Every Number output's value in the last frame, by node id. */
    get signals(): Signals {
        return this.lastSignals;
    }

    /** Why each preset that can't be loaded can't be: it's drawn black. */
    get presetProblems(): string[] {
        return this.pictures.describePresetProblems();
    }

    /** Each preset's own clock, levels and fallbacks, for the debug overlay. */
    describePresets(): PresetDebugState[] {
        return this.pictures.describePresets();
    }

    /** Changes a node's setting from the next frame on: an ISF shader's by its input's name.
     *  It's the setting's own value, so a wire into it still moves it (or replaces it) as it
     *  did. A long input takes the index of one of its VALUES. The page's value stays through
     *  later versions of the scene (showScene, setSceneValue). */
    setValue(nodeId: string, setting: string, value: number): void {
        if (Number.isFinite(value))
            this.pageValues.remember(nodeId, setting, value);

        this.writeValue(nodeId, setting, value);
    }

    /** As setValue, but the scene's own value, moved in Zebra: the live preview's. A setting the
     *  page has set keeps the page's. */
    setSceneValue(nodeId: string, setting: string, value: number): void {
        this.writeValue(nodeId, setting, value);
        // All of them: one end of a Band's range may have pushed the other, which the page set.
        this.pageValues.writeInto(this.graph);
    }

    /** Plays `loaded` from the next frame on, in the same canvas and with the same clock and
     *  sound: another version of the scene, from the live preview. What the page set with
     *  setValue stays set, on the nodes this version has. */
    showScene(loaded: LoadedScene): void {
        this.loaded = loaded;
        this.readGraph();
        if (this.contextLost)
            return; // It's built once the context is back.

        const previous = this.pictures;
        this.buildDrawing(previous);
        previous.release();
        this.restartDrawing();
    }

    /** Follows the visitor's mic. Call from a click: the browser asks them first. */
    async followMic(): Promise<void> {
        this.swapSound(await listenToMic(), "mic");
    }

    /** Plays `track` and follows it. Call from a click. */
    async followTrack(track: HTMLAudioElement): Promise<void> {
        this.swapSound(await listenToTrack(track), "track");
    }

    /** Follows the visitor's mouse or finger: no click or prompt needed. */
    followPointer(): void {
        this.swapSound(this.makeSound("pointer"), "pointer");
    }

    /** Goes back to the steady beat, letting go of the mic, track or pointer. */
    followBeat(): void {
        this.swapSound(this.makeSound("beat"), "beat");
    }

    /** Stops drawing until resume(): the scene's clock stops too. */
    pause(): void {
        if (this.paused)
            return; // Restarting would redraw the reduced-motion still for nothing.

        this.paused = true;
        this.restartDrawing();
    }

    /** Carries on after pause(), unless the tab is hidden or the context lost. */
    resume(): void {
        if (!this.paused)
            return;

        this.paused = false;
        this.restartDrawing();
    }

    /** Stops drawing for good and lets go of the page's events, any sound and the GL context.
     *  Call it before removing or replacing the canvas. */
    destroy(): void {
        this.listening.abort();
        cancelAnimationFrame(this.frameRequest);
        clearTimeout(this.resizeTimer);
        clearTimeout(this.settingTimer);
        this.sound.stop?.();
        this.pictures.release();

        // Browsers allow only a few live contexts: a page that mounts and unmounts scenes
        // (a single-page app) would run out waiting for the garbage collector.
        const gl = this.canvas.getContext("webgl2");
        gl?.getExtension("WEBGL_lose_context")?.loseContext();
    }

    private writeValue(nodeId: string, setting: string, value: number): void {
        const wasSet = writeSetting(this.graph, nodeId, setting, value);
        if (!wasSet) {
            this.warnSettingRefused(nodeId, setting, value);
            return;
        }

        this.redrawStillAfterSetting();
    }

    /** Once per setting: a page may call setValue on every pointer move. */
    private warnSettingRefused(nodeId: string, setting: string, value: number): void {
        const name = `"${setting}" on node "${nodeId}"`;
        if (this.refusedSettings.has(name))
            return;

        this.refusedSettings.add(name);
        console.warn(`Zebra player: can't set ${name} to ${value}: ` +
            "the scene has no such setting, or the value isn't a number.");
    }

    /** A still picture doesn't draw the next frame by itself. */
    private redrawStillAfterSetting(): void {
        clearTimeout(this.settingTimer);
        this.settingTimer = window.setTimeout(
            () => this.drawStillIfReducedMotion(), SETTING_SETTLE_MS);
    }

    private makeSound(choice: SoundChoice): SoundSource {
        return choice === "pointer" ? listenToPointer() : new SteadyBeat(this.loaded.scene.tempo);
    }

    private swapSound(next: SoundSource, name: string): void {
        this.sound.stop?.();
        this.sound = next;
        this.probe?.note(`sound: ${name}`);
    }

    /** Reads the loaded scene, with the page's values over its own. Returns the page's values
     *  this scene has no setting for. */
    private readGraph(): PageValue[] {
        this.graph = new SceneGraph(this.loaded.scene);
        if (this.unsupported.length > 0)
            console.info(`Zebra player: not drawn yet: ${this.unsupported.join(", ")}`);

        return this.pageValues.writeInto(this.graph);
    }

    /** Makes everything that lives in the GL context, but what it can take from `previous`:
     *  again after the context is restored, and for another version of the scene. */
    private buildDrawing(previous?: PictureDrawing): void {
        // Fixed for the canvas's life. An opaque canvas is cheaper for the browser, but a scene
        // being edited may get a Luma gate later.
        const alpha = this.liveVersion !== undefined || this.graph.showsPage();
        const gl = this.canvas.getContext("webgl2", { alpha, antialias: false, depth: false });
        if (!gl)
            throw new Error("Zebra player: this browser has no WebGL 2.");

        const onSettled = () => {
            this.drawStillIfReducedMotion();
            this.onPictureSettled?.();
        };
        this.pictures = new PictureDrawing(this.canvas, gl, this.graph, this.loaded.folder,
                                           onSettled, previous);
    }

    /** Pauses while the tab is hidden or the GL context is lost, follows the reduced-motion
     *  setting as it changes, and redraws a still picture when the window settles. */
    private watchPage(): void {
        const options = { signal: this.listening.signal };
        document.addEventListener("visibilitychange", () => this.restartDrawing(), options);
        this.stillMotion.addEventListener("change", () => this.restartDrawing(), options);
        window.addEventListener("resize", () => this.redrawStillAfterResize(), options);

        const canvas = this.canvas;
        canvas.addEventListener("webglcontextlost", (event) => this.pauseForLostContext(event), options);
        canvas.addEventListener("webglcontextrestored", () => this.rebuildForRestoredContext(), options);
    }

    /** Phones drop GL contexts: wait for it to come back rather than draw into nothing. */
    private pauseForLostContext(event: Event): void {
        event.preventDefault(); // Tells the browser the player wants the context back.
        this.contextLost = true;
        cancelAnimationFrame(this.frameRequest);
        this.probe?.noteContextLost();
    }

    private rebuildForRestoredContext(): void {
        this.contextLost = false;
        this.probe?.noteContextRestored();
        this.pictures.release();
        this.buildDrawing();
        this.restartDrawing();
    }

    private redrawStillAfterResize(): void {
        clearTimeout(this.resizeTimer);
        this.resizeTimer = window.setTimeout(() => {
            if (this.fitCanvasToPage())
                this.drawStillIfReducedMotion();
        }, RESIZE_SETTLE_MS);
    }

    /** False once destroyed, while paused or the tab is hidden, or while the GL context is
     *  lost. */
    private canDraw(): boolean {
        const destroyed = this.listening.signal.aborted;
        return !destroyed && !this.paused && !document.hidden && !this.contextLost;
    }

    /** Starts the frame loop, or draws one still picture, or stops: whatever the page wants. */
    private restartDrawing(): void {
        cancelAnimationFrame(this.frameRequest);
        this.lastFrameAt = performance.now();
        this.measureNextFrame = false;
        this.sound.forgetMoves?.();

        if (!this.canDraw())
            return;

        if (this.stillMotion.matches) {
            this.drawStill();
            return;
        }

        this.frameRequest = requestAnimationFrame((now) => this.drawLoopFrame(now));
    }

    private drawLoopFrame(now: number): void {
        // The first frame's timestamp can be earlier than the moment restartDrawing() noted.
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
        const samples = this.sound.readSamples(this.clockSeconds);
        const signals = this.evaluateNumbers(elapsed);

        const settingsOf = settingsForFrame(this.graph, signals);
        this.pictures.drawFrame({ seconds: this.clockSeconds, elapsed, samples, settingsOf });

        this.recordFrameTime(performance.now() - startedAt);
        this.probe?.noteFrame(this.canvas);
    }

    /** The Envelopes hear the sound since the last frame (their settings moved by last frame's
     *  wires), then every Number node runs. */
    private evaluateNumbers(elapsed: number): Signals {
        const sampleRate = this.sound.sampleRate;
        const newest = this.sound.readFloats(this.clockSeconds, Math.round(elapsed * sampleRate));
        const previous = this.lastSignals;
        const levels = this.meters.measure(this.graph, {
            samples: newest,
            sampleRate,
            settingsOf: (entry) => moveSettings(this.graph, entry, previous),
        });

        const inputs = { seconds: this.clockSeconds, levels, previous };
        this.lastSignals = evaluateSignals(this.graph, inputs);
        return this.lastSignals;
    }

    /** True if the canvas changed size. */
    private fitCanvasToPage(): boolean {
        const changed = this.size.fitToPage();
        if (!changed)
            return false;

        const { width, height } = this.canvas;
        this.pictures.resize(width, height);
        this.probe?.note(`canvas resized to ${width}×${height}`);
        return true;
    }

    private recordFrameTime(milliseconds: number): void {
        if (this.frameTimes.length === 0)
            performance.mark("zebra-first-frame");

        this.frameTimes.push(milliseconds);
        if (this.frameTimes.length > 600)
            this.frameTimes.shift();
    }
}
