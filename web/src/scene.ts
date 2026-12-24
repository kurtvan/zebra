// The exported scene the player draws: one Milkdrop preset, a Contrast effect and an image on
// top. A hand-written stand-in for the show JSON, which the real build would read instead.

/** One scene, as a page hands it to the player (see demo/scene.json). */
export interface Scene {
    preset: string; //!< URL of the preset, converted to Butterchurn's JSON by scripts/build.mjs.
    tempo: number; //!< Beats per minute of the stand-in beat used before any audio.
    contrast: number; //!< The Contrast node's setting: 1 leaves the picture as it is.
    image?: SceneImage; //!< A picture drawn over the preset, if any.
}

/** A picture over the preset, fitted inside the canvas and centred. */
export interface SceneImage {
    src: string; //!< URL of the picture (PNG, JPEG or SVG).
    opacity: number; //!< 0 hides it, 1 draws it fully.
}

/**
 * Fetches a scene (or takes one already in memory) and its preset. URLs inside a scene file are
 * relative to that file; inside an in-memory scene, relative to the page.
 */
export async function loadScene(source: string | Scene): Promise<{ scene: Scene; preset: object }> {
    const sceneUrl = new URL(typeof source === "string" ? source : "", document.baseURI);
    const isUrl = typeof source === "string";
    const scene = isUrl ? ((await fetchJson(sceneUrl)) as Scene) : { ...source };

    scene.preset = new URL(scene.preset, sceneUrl).href;
    if (scene.image)
        scene.image = { ...scene.image, src: new URL(scene.image.src, sceneUrl).href };

    const preset = (await fetchJson(new URL(scene.preset))) as object;
    return { scene, preset };
}

async function fetchJson(url: URL): Promise<unknown> {
    const response = await fetch(url);
    if (!response.ok)
        throw new Error(`Zebra player: couldn't load ${url} (${response.status})`);

    return response.json();
}

// An exported scene, as Zebra's File > Export Scene for Web writes it (#454): a folder with
// scene.json and media/. The graph inside is the show file's, so nodes and wires read the same.
// The player reads it from the next change on; until then it plays the stand-in above.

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
