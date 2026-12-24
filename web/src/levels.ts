// The sound side of the graph, each frame: Audio In gives the newest samples, each Band filters
// what's wired into it, and each Envelope follows its input to a level from 0 to 1.

import type { PlayerNode, SceneGraph } from "./graph.ts";
import { BandFilter } from "./nodes/band.ts";
import { EnvelopeFollower } from "./nodes/envelope.ts";
import type { Settings } from "./params.ts";

const SILENCE: Float32Array = new Float32Array(0);

/** The new sound this frame, and how each node's settings read (moved by last frame's wires). */
export interface SoundFrame {
    samples: Float32Array; //!< Mono, -1 to 1: only the samples since the last frame.
    sampleRate: number;
    settingsOf: (entry: PlayerNode) => Settings;
}

/** Keeps each Band's and Envelope's state from frame to frame. */
export class LevelMeters {
    private readonly filters = new Map<string, BandFilter>();
    private readonly followers = new Map<string, EnvelopeFollower>();

    /** Each Envelope's level after this frame's sound, by node id. */
    measure(graph: SceneGraph, frame: SoundFrame): Map<string, number> {
        const levels = new Map<string, number>();
        const heard = new Map<string, Float32Array>(); // Each node's sound, once a frame.

        for (const entry of graph.nodes.values()) {
            if (entry.def.type !== "envelope")
                continue;

            const input = this.soundInto(graph, entry, frame, heard);
            const follower = getOrMake(this.followers, entry.node.id, () => new EnvelopeFollower());
            levels.set(entry.node.id, follower.follow(input, frame.settingsOf(entry), frame.sampleRate));
        }

        return levels;
    }

    /** What `entry` hears on its sound input: silence if nothing the player runs is wired. */
    private soundInto(graph: SceneGraph, entry: PlayerNode, frame: SoundFrame,
                      heard: Map<string, Float32Array>): Float32Array {
        const upstream = graph.nodeInto(entry.node.id, 0);
        return upstream ? this.soundOf(graph, upstream, frame, heard) : SILENCE;
    }

    private soundOf(graph: SceneGraph, entry: PlayerNode, frame: SoundFrame,
                    heard: Map<string, Float32Array>): Float32Array {
        const id = entry.node.id;
        const already = heard.get(id);
        if (already)
            return already;

        heard.set(id, SILENCE); // A loop (the app refuses those) hears silence.
        let sound: Float32Array = SILENCE;
        if (entry.def.type === "audioIn")
            sound = frame.samples;

        if (entry.def.type === "band") {
            const filter = getOrMake(this.filters, id, () => new BandFilter());
            const input = this.soundInto(graph, entry, frame, heard);
            sound = filter.filter(input, frame.settingsOf(entry), frame.sampleRate);
        }

        heard.set(id, sound);
        return sound;
    }
}

function getOrMake<T>(map: Map<string, T>, key: string, make: () => T): T {
    const found = map.get(key) ?? make();
    map.set(key, found);
    return found;
}
