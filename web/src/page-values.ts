// The values a page has set on a scene's settings (setValue): kept from before the player starts
// (mount.ts) for as long as the scene is mounted, and written over each version of the scene the
// player shows (player.ts), so the page's value wins over the scene's own.

import type { SceneGraph } from "./graph.ts";
import { writeSetting } from "./signals.ts";

/** One value a page set, as given to setValue. */
export interface PageValue {
    nodeId: string;
    setting: string;
    value: number;
}

/** The latest value a page set per setting. */
export class PageValues {
    /** Oldest first: moving one end of a Band's range may push the other, so order matters. */
    private readonly latest = new Map<string, PageValue>();

    /** Keeps the value even if the scene has no such node now: an edit may bring it back.
     *  One that isn't a number leaves the last good one. */
    remember(nodeId: string, setting: string, value: number): void {
        if (!Number.isFinite(value))
            return;

        const key = JSON.stringify([nodeId, setting]);
        this.latest.delete(key);
        this.latest.set(key, { nodeId, setting, value });
    }

    /** Writes every value over the scene's own. Returns those `graph` has no setting for. */
    writeInto(graph: SceneGraph): PageValue[] {
        return [...this.latest.values()].filter(({ nodeId, setting, value }) =>
            !writeSetting(graph, nodeId, setting, value));
    }
}
