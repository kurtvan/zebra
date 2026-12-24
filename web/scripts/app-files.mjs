// Bundles the two scripts Zebra's Export Scene for Web needs: zebra-player.js, copied into each
// export, and zebra-converter.js, the preset converter (milk-to-json.mjs) that Zebra runs in
// JavaScriptCore. The app build runs this (src/CMakeLists.txt); npm run build bundles the player.
// Run: node scripts/app-files.mjs <output folder>

import { build } from "esbuild";
import path from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";

const webFolder = path.dirname(path.dirname(fileURLToPath(import.meta.url)));

/** Bundles src/embed.ts and Butterchurn into one minified script at `outfile`. */
export async function bundlePlayer(outfile) {
    const result = await build({
        ...minifiedScript(path.join(webFolder, "src/embed.ts"), outfile),
        // Butterchurn's own minified build gzips about 3 KB smaller than re-minifying its source.
        alias: { butterchurn: path.join(webFolder, "node_modules/butterchurn/lib/butterchurn.min.js") },
        metafile: true,
    });

    return { outfile, metafile: result.metafile };
}

/** Bundles the preset converter, with its fixes, into one script for JavaScriptCore. */
export async function bundleConverter(outfile) {
    await build(minifiedScript(path.join(webFolder, "scripts/converter-entry.mjs"), outfile));
}

function minifiedScript(entry, outfile) {
    return {
        entryPoints: [entry],
        outfile,
        bundle: true,
        minify: true,
        format: "iife",
        target: "es2020",
        legalComments: "none",
        logLevel: "warning",
    };
}

const runAsScript = import.meta.url === pathToFileURL(process.argv[1]).href;
if (runAsScript) {
    if (!process.argv[2]) {
        console.error("Usage: node scripts/app-files.mjs <output folder>");
        process.exit(1);
    }

    const folder = path.resolve(process.argv[2]);
    await bundlePlayer(path.join(folder, "zebra-player.js"));
    await bundleConverter(path.join(folder, "zebra-converter.js"));
}
