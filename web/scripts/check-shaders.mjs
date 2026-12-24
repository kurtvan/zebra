// Says how many of a folder's presets keep their own shaders on the web, groups the shaders that
// don't compile by cause (compile-shaders.mjs), and names the presets whose equations don't parse,
// which wouldn't load. About half a minute for 300 presets.
// Run: npm run check-shaders -- <folder> [--json <file>]

import { writeFile } from "node:fs/promises";
import path from "node:path";
import { parseArgs } from "node:util";
import { launchChrome } from "./browser.mjs";
import { compileFolder } from "./compile-shaders.mjs";

const EXAMPLES_PER_CAUSE = 3;

const { values: options, positionals } = parseArgs({
    options: { json: { type: "string" } },
    allowPositionals: true,
});

if (positionals.length !== 1) {
    console.error("Usage: npm run check-shaders -- <folder of .milk files> [--json <file>]");
    process.exit(1);
}

const chrome = await launchChrome();
try {
    const result = await compileFolder(chrome, path.resolve(positionals[0]));
    printSummary(result);
    if (options.json)
        await writeFile(options.json, JSON.stringify(result.shaders, null, 2));
} finally {
    await chrome.close();
}

function printSummary({ presetCount, unconverted, brokenEquations, shaders }) {
    console.log(`${presetCount} presets, ${unconverted} not converted at all`);
    console.log(`equations: ${brokenEquations.length} don't parse`);
    for (const { preset, name, reason } of brokenEquations)
        console.log(`    ${preset}, ${name}: ${reason}`);

    for (const kind of ["warp", "composite"]) {
        const ofKind = shaders.filter((shader) => shader.kind === kind);
        const failed = ofKind.filter((shader) => shader.cause);
        console.log(`${kind}: ${ofKind.length - failed.length} of ${ofKind.length} compile, ` +
            `${failed.length} fall back`);
    }

    const failures = shaders.filter((shader) => shader.cause);
    const byCause = Object.entries(Object.groupBy(failures, (shader) => shader.cause));
    for (const [cause, group] of byCause.sort((a, b) => b[1].length - a[1].length))
        printCause(cause, group);
}

function printCause(cause, group) {
    console.log(`\n${group.length} × ${cause}`);
    for (const { kind, preset, line } of group.slice(0, EXAMPLES_PER_CAUSE)) {
        console.log(`    ${kind}  ${preset}`);
        if (line)
            console.log(`        ${line.slice(0, 160)}`);
    }
}
