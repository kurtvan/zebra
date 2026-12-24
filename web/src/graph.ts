// Reads an exported scene's graph: walks back from the Viewport along every wire, keeps the
// nodes the player supports and names the rest. The app's equivalent is engine/RenderPlan.

import { findNodeDef } from "./nodes/index.ts";
import type { NodeDef } from "./nodes/node-def.ts";
import type { ExportedScene, SceneNode, SceneWire } from "./scene.ts";

/** A node the player runs, with its definition. */
export interface PlayerNode {
    node: SceneNode;
    def: NodeDef;
}

/** The part of a scene's graph that feeds its Viewport. */
export class SceneGraph {
    /** The supported nodes that feed the Viewport, by id, the Viewport first. */
    readonly nodes = new Map<string, PlayerNode>();
    /** The nodes feeding the Viewport that the player can't run: `lumaGate "gate-1"`. */
    readonly unsupported: string[] = [];
    private readonly wiresByTarget = new Map<string, SceneWire[]>();

    constructor(scene: ExportedScene) {
        for (const wire of scene.graph.wires) {
            const into = this.wiresByTarget.get(wire.to) ?? [];
            into.push(wire);
            this.wiresByTarget.set(wire.to, into);
        }

        const viewport = scene.graph.nodes.find((node) => node.type === "viewport");
        if (viewport)
            this.walkBackFrom(viewport, scene.graph.nodes);
    }

    /** Every wire into `id`. */
    wiresInto(id: string): SceneWire[] {
        return this.wiresByTarget.get(id) ?? [];
    }

    /** The node wired into `id`'s picture or sound input number `input`. */
    nodeInto(id: string, input: number): PlayerNode | undefined {
        const wire = this.wiresInto(id).find((wire) => wire.input === input);

        return wire ? this.nodes.get(wire.from) : undefined;
    }

    /** The node wired into the Viewport. */
    shownNode(): PlayerNode | undefined {
        const viewport = [...this.nodes.values()].find((entry) => entry.def.type === "viewport");
        return viewport && this.nodeInto(viewport.node.id, 0);
    }

    /** Whether the page shows through the scene: a Luma gate, Colour key or Opacity is among
     *  the effects after its last picture. */
    showsPage(): boolean {
        let entry = this.shownNode();
        while (entry?.def.effect) {
            if (entry.def.effect.cutsPicture)
                return true;

            entry = this.nodeInto(entry.node.id, 0);
        }
        return false;
    }

    /** The wire into `id`'s setting `param`, if one moves it. */
    wireIntoParam(id: string, param: string): SceneWire | undefined {
        return this.wiresInto(id).find((wire) => wire.param === param);
    }

    private walkBackFrom(viewport: SceneNode, allNodes: SceneNode[]): void {
        const byId = new Map(allNodes.map((node) => [node.id, node]));
        const seen = new Set([viewport.id]);
        const queue = [viewport];

        for (let node = queue.shift(); node; node = queue.shift()) {
            this.keepNode(node);

            for (const wire of this.wiresInto(node.id)) {
                const upstream = byId.get(wire.from);
                if (!upstream || seen.has(upstream.id))
                    continue;

                seen.add(upstream.id);
                queue.push(upstream);
            }
        }
    }

    private keepNode(node: SceneNode): void {
        const def = findNodeDef(node.type);
        if (!def) {
            this.unsupported.push(`${node.type} "${node.id}"`);
            return;
        }

        this.nodes.set(node.id, { node, def });
        for (const input of this.ignoredInputs(node.id, def))
            this.unsupported.push(`${node.type} "${node.id}" input ${input}`);
    }

    /** The inputs of `id` with a wire in that the player doesn't draw, by name. */
    private ignoredInputs(id: string, def: NodeDef): string[] {
        const { drawnInputs, inputName } = def;
        if (!drawnInputs || !inputName)
            return [];

        const wired = this.wiresInto(id).filter((wire) => wire.input !== undefined);
        const names = wired.map((wire) => inputName(wire.input));
        return [...new Set(names.filter((name) => !drawnInputs.includes(name)))];
    }
}

/** What a wire's value is filed under each frame: the node, or the node and its output. */
export function signalKeyOf(wire: SceneWire): string {
    return wire.output ? `${wire.from}.${wire.output}` : wire.from;
}
