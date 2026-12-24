// Reads the fixture exports in test/fixtures/: folders laid out as Zebra's Export Scene for Web
// writes them (#454), with media from the repo's own test files.

import { readFileSync } from "node:fs";
import { SceneGraph } from "../src/graph.ts";
import type { ExportedScene } from "../src/scene.ts";

export function readFixture(name: string): ExportedScene {
    const file = new URL(`fixtures/${name}/scene.json`, import.meta.url);
    return JSON.parse(readFileSync(file, "utf8")) as ExportedScene;
}

export function readFixtureGraph(name: string): SceneGraph {
    return new SceneGraph(readFixture(name));
}
