// Makes an exported scene folder ready to upload: checks every file its nodes name (presets,
// pictures, ISF .fs shaders) is in it, converts its media/presets/*.milk for Butterchurn (each
// .json beside its .milk) and copies the player in. Run after a build:
// npm run pack -- <export folder>

import { existsSync } from "node:fs";
import { copyFile, readdir, readFile } from "node:fs/promises";
import path from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";
import { convertMilkFile } from "./presets.mjs";

const webFolder = path.dirname(path.dirname(fileURLToPath(import.meta.url)));
const playerFile = path.join(webFolder, "dist/zebra-player.js");

/** Converts `folder`'s presets and copies the built player into it. */
export async function packSceneFolder(folder) {
    if (!existsSync(path.join(folder, "scene.json")))
        throw new Error(`${folder} has no scene.json: is it a folder Zebra exported?`);

    await checkMediaFiles(folder);
    const presetFolder = path.join(folder, "media/presets");
    const names = existsSync(presetFolder) ? await readdir(presetFolder) : [];
    for (const name of names.filter((file) => file.toLowerCase().endsWith(".milk"))) {
        const milkFile = path.join(presetFolder, name);
        await convertMilkFile(milkFile, milkFile.replace(/\.milk$/i, ".json"));
    }

    await copyFile(playerFile, path.join(folder, "zebra-player.js"));
}

/** Throws, naming them, if any files the scene's nodes name aren't in the folder. */
async function checkMediaFiles(folder) {
    const scene = JSON.parse(await readFile(path.join(folder, "scene.json"), "utf8"));
    const named = scene.graph.nodes.map((node) => node.path ?? node.source?.path).filter(Boolean);
    const missing = named.filter((file) => !existsSync(path.join(folder, file)));
    if (missing.length)
        throw new Error(`${folder} is missing files its scene uses: ${missing.join(", ")}`);
}

const runAsScript = import.meta.url === pathToFileURL(process.argv[1]).href;
if (runAsScript) {
    if (!process.argv[2]) {
        console.error("Usage: npm run pack -- <export folder>");
        process.exit(1);
    }

    // npm runs scripts from web/: a relative folder is from where the command was typed.
    const folder = path.resolve(process.env.INIT_CWD ?? process.cwd(), process.argv[2]);
    await packSceneFolder(folder);
    console.log(`${folder} is ready to upload.`);
}
