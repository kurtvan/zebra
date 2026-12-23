// An exported scene, as Zebra's File > Export Scene for Web writes it (#454): a folder with
// scene.json and media/. The graph inside is the show file's, so nodes and wires read the same.

/** One node, as the show file writes it: its id, type and settings side by side. */
export interface SceneNode {
    id: string;
    type: string; //!< The show file's name for the type: "contrast", "milkdropPreset".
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

/** scene.json. File settings are paths relative to the folder ("media/presets/clock.milk"). */
export interface ExportedScene {
    version: number;
    name: string;
    tempo: number; //!< Beats per minute of the stand-in beat used before any audio.
    graph: { nodes: SceneNode[]; wires: SceneWire[] };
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

    return { scene, folder: folderUrl };
}
