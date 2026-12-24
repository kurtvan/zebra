// Converts a folder of presets and compiles each warp and composite shader in headless Chrome the
// way Butterchurn does, to say which ones the web player can't draw, and why, and which presets
// have equations it can't load. Draws nothing.
// Shared by check-shaders.mjs (any folder) and verify.mjs (test/shaders/).

import { readdir } from "node:fs/promises";
import { availableParallelism } from "node:os";
import path from "node:path";
import { Worker } from "node:worker_threads";
import { webFolder } from "./browser.mjs";

const WORKERS = Math.max(2, Math.floor(availableParallelism() / 2));
const PAGES = 4;

/** Every shader of the .milk files in `folder`: { preset, kind, glsl, cause, log, line }, `cause`
 *  null if it compiles and links; the equations that don't parse: { preset, name, reason }; and
 *  how many presets couldn't be converted at all. */
export async function compileFolder(chrome, folder) {
    const converted = await convertInWorkers(await findMilkFiles(folder));
    const presets = converted.filter((preset) => !preset.error);
    const shaders = await compileInChrome(chrome, listShaders(presets));

    const brokenEquations = presets.flatMap(({ file, brokenEquations }) =>
        brokenEquations.map((broken) => ({ preset: nameOf(file), ...broken })));
    const unconverted = converted.length - presets.length;
    return { presetCount: converted.length, unconverted, brokenEquations, shaders };
}

function nameOf(file) {
    return path.basename(file, path.extname(file));
}

async function findMilkFiles(folder) {
    const entries = await readdir(folder, { recursive: true, withFileTypes: true });
    return entries
        .filter((entry) => entry.isFile() && entry.name.toLowerCase().endsWith(".milk"))
        .map((entry) => path.join(entry.parentPath, entry.name))
        .sort();
}

/** Converts each file, spread over worker threads: { file, warp, comp, parserErrors,
 *  brokenEquations } or { file, error }. */
async function convertInWorkers(files) {
    return shareOut(files, WORKERS, async (takeFile, results) => {
        const worker = new Worker(new URL("convert-worker.mjs", import.meta.url));

        for (let file = takeFile(); file; file = takeFile()) {
            const converted = new Promise((resolve, reject) => {
                worker.once("message", resolve);
                worker.once("error", reject);
            });
            worker.postMessage(file);
            results.push(await converted);
            worker.removeAllListeners("error");
        }
        await worker.terminate();
    });
}

/** Every shader the presets have: { preset, kind, glsl, cause }, `cause` set if it can't be
 *  compiled at all. A preset with no shader of a kind (Milkdrop 1's) has nothing to check. */
function listShaders(presets) {
    const found = [];
    for (const { file, warp, comp, parserErrors } of presets) {
        const preset = nameOf(file);
        const parseErrors = [...parserErrors];

        for (const [kind, glsl] of [["warp", warp], ["composite", comp]]) {
            if (!glsl)
                continue;

            const unreadable = glsl.includes("{ parsing failed }");
            const parseError = unreadable ? parseErrors.shift() ?? "no reason given" : null;
            const cause = parseError && `HLSL: ${parseError.replace(/^\(\d+\)\s*:\s*/, "").trim()}`;
            found.push({ preset, kind, glsl, cause, log: parseError });
        }
    }
    return found;
}

/** Compiles each shader Butterchurn's way, spread over pages, and notes why it failed. */
async function compileInChrome(chrome, allShaders) {
    const unread = allShaders.filter((shader) => shader.cause);
    const compiled = await shareOut(allShaders.filter((shader) => !shader.cause), PAGES,
        async (takeShader, results) => {
            const page = await openButterchurnPage(chrome);
            for (let shader = takeShader(); shader; shader = takeShader()) {
                const failure = await page.evaluate(compileShader, shader.kind, shader.glsl);
                const cause = failure && nameCause(failure.log);
                results.push({ ...shader, cause, log: failure?.log, line: failure?.line });
            }
            await page.close();
        });

    return [...unread, ...compiled];
}

async function openButterchurnPage(chrome) {
    const page = await chrome.newPage();
    const library = path.join(webFolder, "node_modules/butterchurn/lib/butterchurn.min.js");
    await page.addScriptTag({ path: library });
    await page.evaluate(() => {
        const canvas = document.createElement("canvas");
        const butterchurn = window.butterchurn.default ?? window.butterchurn;
        const size = { width: 64, height: 64, pixelRatio: 1 };
        window.gl = canvas.getContext("webgl2");
        window.renderer = butterchurn.createVisualizer(null, canvas, size).renderer;
    });
    return page;
}

/** In the page: null if the shader links, or what the browser says is wrong with it and the
 *  line it means. */
function compileShader(kind, glsl) {
    const { gl, renderer } = window;
    const shader = kind === "warp" ? renderer.warpShader : renderer.compShader;
    shader.updateShader(glsl);

    const program = shader.shaderProgram;
    const linked = gl.getProgramParameter(program, gl.LINK_STATUS);
    const [, fragment] = gl.getAttachedShaders(program);
    const log = gl.getShaderInfoLog(fragment) || gl.getProgramInfoLog(program) || "no reason given";
    const lineNumber = Number(log.match(/^ERROR: \d+:(\d+)/)?.[1]);
    const line = gl.getShaderSource(fragment).split("\n")[lineNumber - 1]?.trim() ?? "";
    gl.deleteProgram(program);
    return linked ? null : { log, line };
}

/** The first error in `log` without its line number: what failures are grouped by. */
function nameCause(log) {
    const errors = log.split("\n").filter((line) => line.startsWith("ERROR:"));
    const first = errors[0] ?? log.trim().split("\n")[0];
    return `GLSL: ${first.replace(/^ERROR:\s*\d+:\d+:\s*/, "").trim()}`;
}

/** Runs `count` of `work` side by side on one list: each takes items until none are left and
 *  adds to the shared results. */
async function shareOut(items, count, work) {
    const waiting = [...items].reverse();
    const results = [];
    await Promise.all(Array.from({ length: count }, () => work(() => waiting.pop(), results)));
    return results;
}
