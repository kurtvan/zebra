// An exported scene, as Zebra's File > Export Scene for Web writes it (#454): a folder with
// scene.json and media/. The graph inside is the show file's, so nodes and wires read the same.

import { parseIsf } from "./isf/header.ts";

/** One node, as the show file writes it: its id, type and settings side by side. */
export interface SceneNode {
    id: string;
    type: string; //!< The show file's name for the type: "contrast", "milkdropPreset".
    fileVersion?: string; //!< Only from the live preview: changes when the node's file does.
    depths?: Record<string, number>; //!< How far each wired setting moves, by its name (1 if missing).
    [setting: string]: unknown;
}

/** One wire, as the show file writes it. */
export interface SceneWire {
    from: string;
    to: string;
    output?: string; //!< Only from a node with several outputs; missing: its first.
    input?: number | string; //!< A picture or sound input: its name ("onTop") or number.
    param?: string; //!< A Number wire: the name of the setting it moves.
    texture?: string;
}

/** Which version of a scene being edited this is. */
export interface LiveVersion {
    session: string; //!< Zebra's run: another one starts counting again.
    revision: number;
}

/** scene.json. File settings are paths relative to the folder ("media/presets/clock.milk"). */
export interface ExportedScene {
    version: number;
    name: string;
    tempo: number; //!< Beats per minute of the stand-in beat used before any audio.
    graph: { nodes: SceneNode[]; wires: SceneWire[] };
    live?: LiveVersion; //!< Only from Zebra's live preview (live.ts).
}

/** A scene and the folder its media paths start from. */
export interface LoadedScene {
    scene: ExportedScene;
    folder: URL;
}

/** The newest scene.json version this player reads. */
export const SCENE_VERSION = 1;

/** Fetches `folder`/scene.json. A folder URL is relative to the page. */
export async function loadSceneFolder(folder: string): Promise<LoadedScene> {
    const folderUrl = new URL(folder.endsWith("/") ? folder : `${folder}/`, document.baseURI);
    const response = await fetch(new URL("scene.json", folderUrl));

    if (!response.ok)
        throw new Error(`Zebra player: couldn't load ${folderUrl}scene.json (${response.status})`);

    const scene = (await response.json()) as ExportedScene;
    if (scene.version > SCENE_VERSION)
        console.warn(`Zebra player: scene.json is version ${scene.version}, newer than this player.`);

    await readIsfFiles(scene, folderUrl);
    return { scene, folder: folderUrl };
}

/** Reads each ISF shader node's .fs file into its "isf" field: its inputs are its settings. */
async function readIsfFiles(scene: ExportedScene, folder: URL): Promise<void> {
    const isfNodes = scene.graph.nodes.filter((node) => node.type === "isfShader" && node.path);
    await Promise.all(isfNodes.map(async (node) => {
        const url = new URL(String(node.path), folder);
        try {
            const response = await fetch(url);
            if (!response.ok)
                throw new Error(`the file isn't there (${response.status})`);

            node.isf = parseIsf(await response.text());
        } catch (error) {
            console.error(`Zebra player: couldn't read the ISF shader ${url}: ${(error as Error).message}`);
        }
    }));
}
