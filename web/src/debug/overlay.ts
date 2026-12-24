// The debug overlay, for chasing bugs that only show in a visitor's own browser: with
// ?zebra-debug in the page's URL (or data-zebra-debug on the element) each scene shows a few
// lines of numbers in its corner, four times a second, and window.zebraDebug holds the same
// numbers to copy from the console. Without the flag none of this is made.

import type { PresetDebugState } from "../draw/milkdrop.ts";
import type { Player } from "../player.ts";
import type { DebugEvent, DebugProbe } from "./probe.ts";

const UPDATE_MS = 250;
const BOX_STYLE = "position:absolute;top:0;left:0;z-index:2147483647;pointer-events:none;" +
    "margin:0;padding:4px 6px;max-width:100%;overflow:hidden;white-space:pre;" +
    "font:11px/1.35 ui-monospace,monospace;color:#7f7;background:rgb(0 0 0 / 0.7)";

/** Every number the overlay shows, as window.zebraDebug holds it. */
export interface DebugSnapshot {
    fps: number;
    worstFrameMs: number;
    canvasPixels: [number, number];
    elementSize: [number, number];
    seconds: number | null; //!< The player's clock; null before it starts or with the video.
    frames: number;
    presets: PresetDebugState[];
    contextLosses: number;
    paused: string; //!< "no", or why: hidden, offscreen, manual, context lost, reduced motion.
    brightness: number | null;
    events: DebugEvent[];
}

declare global {
    interface Window {
        zebraDebug?: DebugSnapshot[]; //!< One per mounted scene, in mount order.
    }
}

/** What the overlay reads from the mounted scene. */
export interface DebugSource {
    probe: DebugProbe;
    canvas: HTMLCanvasElement;
    player(): Player | undefined;
    inView(): boolean;
    pausedByPage(): boolean;
}

/** True if the page asks for the overlay on `element`. */
export function debugWanted(element: HTMLElement): boolean {
    const inUrl = new URLSearchParams(location.search).has("zebra-debug");
    return inUrl || element.dataset.zebraDebug !== undefined;
}

/** The overlay on one scene's element. */
export class DebugOverlay {
    private readonly box = document.createElement("pre");
    private readonly timer: number;
    private readonly snapshots: DebugSnapshot[];
    private snapshot?: DebugSnapshot;
    private lastPaused = "";
    private lastPresets = "";

    constructor(private readonly element: HTMLElement, private readonly source: DebugSource) {
        this.box.className = "zebra-debug";
        this.box.style.cssText = BOX_STYLE;
        // The box sits in the element's corner only if the element is positioned.
        if (getComputedStyle(element).position === "static")
            element.style.position = "relative";
        element.append(this.box);

        this.snapshots = window.zebraDebug ??= [];
        this.timer = window.setInterval(() => this.update(), UPDATE_MS);
    }

    destroy(): void {
        clearInterval(this.timer);
        this.box.remove();
        const index = this.snapshots.indexOf(this.snapshot!);
        if (index >= 0)
            this.snapshots.splice(index, 1);
    }

    private update(): void {
        const next = this.readSnapshot();
        this.noteChanges(next);

        this.shareSnapshot(next);
        this.box.textContent = formatSnapshot(next);
        this.source.probe.requestBrightness(); // Read inside the next frame, shown next update.
    }

    /** Puts `next` in window.zebraDebug, in this scene's place. */
    private shareSnapshot(next: DebugSnapshot): void {
        const index = this.snapshots.indexOf(this.snapshot!);
        if (index >= 0)
            this.snapshots[index] = next;
        else
            this.snapshots.push(next);
        this.snapshot = next;
    }

    private readSnapshot(): DebugSnapshot {
        const { probe, canvas } = this.source;
        const player = this.source.player();
        const { fps, worstMs } = probe.measureFrames();
        return {
            fps,
            worstFrameMs: worstMs,
            canvasPixels: [canvas.width, canvas.height],
            elementSize: [this.element.clientWidth, this.element.clientHeight],
            seconds: player?.seconds ?? null,
            frames: probe.frames,
            presets: player?.describePresets() ?? [],
            contextLosses: probe.contextLosses,
            paused: this.describePause(),
            brightness: probe.brightness,
            events: [...probe.events],
        };
    }

    private describePause(): string {
        const reasons = [];
        if (document.hidden)
            reasons.push("hidden");
        if (!this.source.inView())
            reasons.push("offscreen");
        if (this.source.pausedByPage())
            reasons.push("manual");
        if (this.source.probe.contextLost)
            reasons.push("context lost");
        if (matchMedia("(prefers-reduced-motion: reduce)").matches)
            reasons.push("reduced motion"); // The loop stops after one still picture.
        return reasons.join(", ") || "no";
    }

    /** Logs pausing and resuming, and each preset loading or losing a shader, as they show. */
    private noteChanges(next: DebugSnapshot): void {
        const probe = this.source.probe;
        if (next.paused !== this.lastPaused)
            probe.note(next.paused === "no" ? "playing" : `paused: ${next.paused}`);
        this.lastPaused = next.paused;

        const presets = next.presets.map(describePresetLoad).join("; ");
        if (presets !== this.lastPresets && presets)
            probe.note(presets);
        this.lastPresets = presets;
    }
}

function describePresetLoad(preset: PresetDebugState): string {
    const fallbacks = preset.fallbacks.map((kind) => `, no ${kind} shader`).join("");
    return `${preset.name} ${preset.loaded ? "loaded" : "loading"}${fallbacks}`;
}

function formatSnapshot(shot: DebugSnapshot): string {
    const seconds = shot.seconds === null ? "no player" : `${shot.seconds.toFixed(2)} s`;
    const brightness = shot.brightness === null ? "?" : shot.brightness.toFixed(1);
    const lines = [
        `fps ${shot.fps}  worst ${shot.worstFrameMs.toFixed(1)} ms`,
        `canvas ${shot.canvasPixels.join("×")} px  element ${shot.elementSize.join("×")}` +
            `  dpr ${window.devicePixelRatio}`,
        `clock ${seconds}  frame ${shot.frames}`,
        ...shot.presets.flatMap(formatPreset),
        `paused ${shot.paused}  context losses ${shot.contextLosses}`,
        `brightness ${brightness} (sampled)`,
        ...shot.events.map((event) => `${event.at.toFixed(2)}s f${event.frame} ${event.text}`),
    ];
    return lines.join("\n");
}

function formatPreset(preset: PresetDebugState): string[] {
    const levels = preset.levels;
    const level = (band: string) =>
        `${band} ${levels[band].toFixed(2)}/${levels[`${band}_att`].toFixed(2)}`;
    const fallback = preset.fallbacks.length ? `  fallback: ${preset.fallbacks.join(", ")}` : "";
    return [
        `${preset.name.replace(/^the preset /, "")}${fallback}`,
        `  frame ${preset.frame}  time ${preset.time.toFixed(2)}  fps ${preset.fps.toFixed(1)}`,
        `  ${level("bass")}  ${level("mid")}  ${level("treb")}`,
        `  decay ${preset.decay?.toFixed(3) ?? "?"}  gamma ${preset.gamma?.toFixed(2) ?? "?"}`,
    ];
}
