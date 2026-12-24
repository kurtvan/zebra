// Puts one exported scene into a page element: a canvas filling the element, paused while it's
// scrolled out of view, or the folder's fallback.mp4 when the browser can't play the scene.
// The script tag's two-line embed (embed.ts) and single-page apps both come through here.

import { DebugOverlay, debugWanted } from "./debug/overlay.ts";
import { DebugProbe } from "./debug/probe.ts";
import { LiveFollower } from "./live.ts";
import { Player, type PlayerOptions } from "./player.ts";

/** What mount() hands back, for a page (or a React effect) to control and clean up the scene. */
export interface MountedScene {
    pause(): void;
    resume(): void;
    /** Player.setValue. Before `ready`, the latest values wait for the player; with the
     *  fallback video it does nothing. */
    setValue(nodeId: string, setting: string, value: number): void;
    /** Removes the canvas or video and lets go of everything the scene holds. */
    destroy(): void;
    /** The player once it draws; undefined if the fallback video plays instead. */
    ready: Promise<Player | undefined>;
}

const FILL_ELEMENT = "display:block;width:100%;height:100%;object-fit:cover";

/** Plays the scene exported to `folderUrl` (relative to the page) inside `element`. The page
 *  positions and sizes the element; the scene fills it. `{ sound: "pointer" }` has it follow
 *  the visitor's mouse or finger instead of the steady beat. */
export function mount(element: HTMLElement, folderUrl: string,
                      options: PlayerOptions = {}): MountedScene {
    const scene = new SceneInElement(element, folderUrl, options);
    return {
        pause: () => scene.setPausedByPage(true),
        resume: () => scene.setPausedByPage(false),
        setValue: (nodeId, setting, value) => scene.setValue(nodeId, setting, value),
        destroy: () => scene.destroy(),
        ready: scene.ready,
    };
}

/** One mounted scene: whichever of the player or the fallback video is showing, and why it's
 *  paused. */
class SceneInElement {
    readonly ready: Promise<Player | undefined>;
    private player?: Player;
    private follower?: LiveFollower; //!< Only for Zebra's live preview.
    private video?: HTMLVideoElement;
    private pausedByPage = false;
    private inView = true;
    private destroyed = false;
    /** Values set before the player started, the latest per setting, oldest first. */
    private readonly waitingValues = new Map<string, [string, string, number]>();
    private readonly canvas = document.createElement("canvas");
    private readonly folder: URL;
    private readonly visibility: IntersectionObserver;
    private readonly overlay?: DebugOverlay;

    constructor(private readonly element: HTMLElement, folderUrl: string,
                private options: PlayerOptions) {
        const folder = folderUrl.endsWith("/") ? folderUrl : `${folderUrl}/`;
        this.folder = new URL(folder, document.baseURI);
        this.canvas.style.cssText = FILL_ELEMENT;
        element.append(this.canvas);

        this.visibility = new IntersectionObserver((entries) => this.noteVisibility(entries));
        this.visibility.observe(element);
        if (debugWanted(element)) {
            const probe = new DebugProbe();
            this.options = { ...options, probe }; // The player notes its frames into it.
            this.overlay = this.showDebugOverlay(probe);
        }
        this.ready = this.startPlayer();
    }

    setPausedByPage(paused: boolean): void {
        this.pausedByPage = paused;
        this.applyPause();
    }

    setValue(nodeId: string, setting: string, value: number): void {
        if (this.player) {
            this.player.setValue(nodeId, setting, value);
            return;
        }

        const key = JSON.stringify([nodeId, setting]);
        this.waitingValues.delete(key);
        this.waitingValues.set(key, [nodeId, setting, value]);
    }

    destroy(): void {
        this.destroyed = true;
        this.overlay?.destroy();
        this.visibility.disconnect();
        this.follower?.destroy();
        this.player?.destroy();
        this.player = undefined;
        this.removeVideo();
        this.canvas.remove();
    }

    private showDebugOverlay(probe: DebugProbe): DebugOverlay {
        return new DebugOverlay(this.element, {
            probe,
            canvas: this.canvas,
            player: () => this.player,
            inView: () => this.inView,
            pausedByPage: () => this.pausedByPage,
        });
    }

    /** Starts the player, or the fallback video if there's no WebGL 2 or the scene won't start. */
    private async startPlayer(): Promise<Player | undefined> {
        try {
            const player = await Player.start(this.canvas, this.folder.href, this.options);
            if (this.destroyed) {
                player.destroy(); // Unmounted while the scene was loading.
                return undefined;
            }

            this.player = player;
            this.applyWaitingValues(player);
            this.applyPause();
            if (player.liveVersion)
                this.follower = new LiveFollower(this.element, player, this.folder, player.liveVersion);
            return player;
        } catch (error) {
            const reason = (error as Error).message;
            console.warn(`Zebra player: playing the fallback video instead. ${reason}`);
            this.showFallbackVideo();
            return undefined;
        }
    }

    private applyWaitingValues(player: Player): void {
        for (const [nodeId, setting, value] of this.waitingValues.values())
            player.setValue(nodeId, setting, value);

        this.waitingValues.clear();
    }

    /** Swaps the canvas for fallback.mp4: muted, looping and inline, so phones play it
     *  without a tap. A folder without one leaves the element empty. */
    private showFallbackVideo(): void {
        this.canvas.remove();
        if (this.destroyed)
            return;

        const video = document.createElement("video");
        video.muted = true;
        video.loop = true;
        video.playsInline = true;
        video.preload = "auto"; // With reduced motion it never plays: this still shows a frame.
        video.style.cssText = FILL_ELEMENT;
        // No fallback.mp4: an empty element looks better than a broken video.
        video.onerror = () => this.removeVideo();
        video.src = new URL("fallback.mp4", this.folder).href;

        this.video = video;
        this.element.append(video);
        this.applyPause();
    }

    private removeVideo(): void {
        this.video?.removeAttribute("src"); // Stops the download too.
        this.video?.remove();
        this.video = undefined;
    }

    private noteVisibility(entries: IntersectionObserverEntry[]): void {
        this.inView = entries.at(-1)?.isIntersecting ?? this.inView;
        this.applyPause();
    }

    /** Plays only while in view and not paused by the page. Reduced motion keeps the video on
     *  its first frame, as the player keeps a still picture. */
    private applyPause(): void {
        const shouldPlay = this.inView && !this.pausedByPage;
        if (shouldPlay)
            this.player?.resume();
        else
            this.player?.pause();

        const stillMotion = matchMedia("(prefers-reduced-motion: reduce)").matches;
        if (shouldPlay && !stillMotion)
            void this.video?.play().catch(() => {}); // Waits for a tap if the browser insists.
        else
            this.video?.pause();
    }
}
