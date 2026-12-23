// Builds the player into web/dist/: the minified script, the repo's presets converted to
// Butterchurn's JSON, and the demo's track. Prints the download sizes. Run: npm run build.

import { build } from "esbuild";
import { readFileSync } from "node:fs";
import { copyFile, mkdir, readFile, readdir, writeFile } from "node:fs/promises";
import { createRequire } from "node:module";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { brotliCompressSync, gzipSync } from "node:zlib";

const webFolder = path.dirname(path.dirname(fileURLToPath(import.meta.url)));
const repoFolder = path.dirname(webFolder);
const distFolder = path.join(webFolder, "dist");

// Only the repo's own presets: never the user's preset folders.
const presetFolders = [
    path.join(repoFolder, "tests/fixtures/presets"),
    path.join(repoFolder, "examples"),
];

// Where projectM (Zebra) and Butterchurn start a value a preset leaves out at different places,
// projectM's wins. Only motion vectors differ: Butterchurn draws them unless told not to.
const PROJECTM_DEFAULTS = { mv_a: 0 };

await mkdir(path.join(distFolder, "presets"), { recursive: true });
const presets = await convertPresets();
const bundle = await bundlePlayer();
await copyFile(
    path.join(repoFolder, "examples/timeline-render/beat.m4a"),
    path.join(distFolder, "beat.m4a"),
);
printSizes(bundle, presets);

/** Converts every .milk file in the preset folders. Returns each output file's path. */
async function convertPresets() {
    const converter = createRequire(import.meta.url)("milkdrop-preset-converter");
    const written = [];

    for (const milkFile of await findMilkFiles()) {
        const preset = await converter.convertPreset(await readFile(milkFile, "utf8"));
        preset.baseVals = { ...PROJECTM_DEFAULTS, ...preset.baseVals };
        const name = path.basename(milkFile, ".milk");
        const jsonFile = path.join(distFolder, "presets", `${name}.json`);

        await writeFile(jsonFile, JSON.stringify(preset));
        written.push(jsonFile);
    }

    return written;
}

async function findMilkFiles() {
    const found = [];
    for (const folder of presetFolders) {
        const entries = await readdir(folder, { recursive: true, withFileTypes: true });
        const isMilkFile = (entry) => entry.isFile() && entry.name.endsWith(".milk");
        const milkEntries = entries.filter(isMilkFile);
        found.push(...milkEntries.map((entry) => path.join(entry.parentPath, entry.name)));
    }

    return found;
}

/** Bundles src/embed.ts and Butterchurn into one minified script. */
async function bundlePlayer() {
    const outfile = path.join(distFolder, "zebra-player.js");
    const result = await build({
        entryPoints: [path.join(webFolder, "src/embed.ts")],
        outfile,
        bundle: true,
        minify: true,
        format: "iife",
        target: "es2020",
        legalComments: "none",
        // Butterchurn's own minified build gzips about 3 KB smaller than re-minifying its source.
        alias: { butterchurn: "./node_modules/butterchurn/lib/butterchurn.min.js" },
        metafile: true,
        logLevel: "warning",
    });

    return { outfile, metafile: result.metafile };
}

function printSizes(bundle, presetFiles) {
    const script = readSizes(bundle.outfile);
    console.log(
        `zebra-player.js  ${kilobytes(script.raw)} minified, ${kilobytes(script.gzip)} gzipped, ` +
            `${kilobytes(script.brotli)} brotli`,
    );

    const output = bundle.metafile.outputs[path.relative(process.cwd(), bundle.outfile)];
    const inputs = output?.inputs ?? {};
    const butterchurnBytes = Object.entries(inputs)
        .filter(([file]) => file.includes("node_modules"))
        .reduce((sum, [, input]) => sum + input.bytesInOutput, 0);
    console.log(`  of which packages (Butterchurn): ${kilobytes(butterchurnBytes)} minified`);

    for (const file of presetFiles) {
        const preset = readSizes(file);
        const name = path.basename(file);
        console.log(`presets/${name}  ${kilobytes(preset.raw)}, ${kilobytes(preset.gzip)} gzipped`);
    }
}

function readSizes(file) {
    const bytes = readFileSync(file);
    return {
        raw: bytes.length,
        gzip: gzipSync(bytes, { level: 9 }).length,
        brotli: brotliCompressSync(bytes).length,
    };
}

function kilobytes(bytes) {
    return `${(bytes / 1024).toFixed(1)} KB`;
}
