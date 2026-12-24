// Follows Zebra's live preview. While someone edits a scene, Zebra serves it as if it were an
// exported folder (src/model/LivePreview.hpp), with "live" in its scene.json, and pushes each
// change to events in that folder: a moved slider's value is set in place, anything more plays
// the scene again from its new scene.json, in the same canvas. An exported folder has no "live",
// so none of this runs for it.

import { addOverlayBox } from "./overlay-box.ts";
import type { Player } from "./player.ts";
import { loadSceneFolder, type LiveVersion } from "./scene.ts";

const REOPEN_MS = 2000;
const REFUSAL_STYLE = "bottom:0;white-space:pre-wrap;font:12px/1.4 system-ui,sans-serif;color:#fff";

/** One step from a version of the scene to the next. */
interface LiveStep {
    revision: number; //!< The version it leads to.
    /** The settings that moved (Player.setValue's arguments); missing: the graph changed. */
    values?: { node: string; setting: string; value: number }[];
}

interface LiveHello extends LiveVersion {
    refusals: string[];
}

/** Keeps `player` showing the newest version of the live scene in `folder`. */
export class LiveFollower {
    private events!: EventSource;
    private reopenTimer = 0;
    private refusalBox?: HTMLElement;
    private loading = false;
    private loadAgain = false; //!< What's loading may be from before the last hello.
    /** Steps that came while a new version loads: it may be older than them. */
    private waitingSteps: LiveStep[] = [];
    private stopped = false;

    /** `shown` is the version `player` started with. */
    constructor(private readonly element: HTMLElement, private readonly player: Player,
                private readonly folder: URL, private shown: LiveVersion) {
        this.listen();
    }

    destroy(): void {
        this.stopped = true;
        clearTimeout(this.reopenTimer);
        this.events.close();
        this.refusalBox?.remove();
    }

    private listen(): void {
        this.events = new EventSource(new URL("events", this.folder));
        this.on("hello", (hello: LiveHello) => this.catchUp(hello));
        this.on("values", (step: LiveStep) => this.takeStep(step));
        this.on("graph", (step: LiveStep) => this.takeStep(step));
        this.on("refusal", (news: { refusals: string[] }) => this.showRefusals(news.refusals));

        // The browser reconnects by itself when Zebra quits, but gives up if something else
        // answers at its address meanwhile.
        this.events.onerror = () => {
            if (this.events.readyState === EventSource.CLOSED)
                this.reopenTimer = window.setTimeout(() => this.listen(), REOPEN_MS);
        };
    }

    private on<Data>(name: string, take: (data: Data) => void): void {
        this.events.addEventListener(name, (event) => take(JSON.parse(event.data) as Data));
    }

    /** On connecting: Zebra may have started again, or gone on without this page. */
    private catchUp(hello: LiveHello): void {
        this.showRefusals(hello.refusals);
        const { session, revision } = this.shown;
        const isCurrent = hello.session === session && hello.revision === revision;
        if (isCurrent)
            return;

        // Before loading, which may fail: the last run's number would hide this run's steps.
        this.shown = { session: hello.session, revision: -1 };
        this.waitingSteps = [];
        this.loadAgain = this.loading;
        void this.playNewestVersion();
    }

    private takeStep(step: LiveStep): void {
        if (this.loading) {
            this.waitingSteps.push(step);
            return;
        }

        if (step.revision <= this.shown.revision)
            return;

        const isNext = step.revision === this.shown.revision + 1;
        if (!step.values || !isNext) {
            void this.playNewestVersion();
            return;
        }

        for (const { node, setting, value } of step.values)
            this.player.setValue(node, setting, value);
        this.shown.revision = step.revision;
    }

    private async playNewestVersion(): Promise<void> {
        if (this.loading)
            return;

        this.loading = true;
        try {
            const loaded = await loadSceneFolder(this.folder.href);
            if (this.stopped)
                return;

            this.player.showScene(loaded);
            this.shown = loaded.scene.live ?? this.shown;
        } catch (error) {
            // Zebra quit just now, say: its next hello or step tries again.
            console.warn(`Zebra player: couldn't follow the live scene: ${(error as Error).message}`);
        } finally {
            this.loading = false;
        }

        if (this.loadAgain) {
            this.loadAgain = false;
            return this.playNewestVersion();
        }

        for (const step of this.waitingSteps.splice(0))
            this.takeStep(step);
    }

    /** A note over the picture naming what the player leaves out; none if it draws it all. */
    private showRefusals(refusals: string[]): void {
        this.refusalBox?.remove();
        this.refusalBox = undefined;
        if (refusals.length === 0)
            return;

        this.refusalBox = addOverlayBox(this.element, "zebra-live-refusals", REFUSAL_STYLE);
        this.refusalBox.textContent = refusals.join("\n");
    }
}
