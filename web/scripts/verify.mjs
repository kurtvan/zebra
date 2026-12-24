// Checks that each packed scene in dist/scenes/ really draws, in headless Chrome on this Mac's
// GPU: no page or WebGL errors, no shader that failed to link without the player drawing on
// without it, every node supported, and a canvas that's neither black nor frozen. Saves a
// screenshot of each at a fixed moment in dist/shots/, to set beside Zebra's smoke snapshot of
// the same scene. Then checks that the presets in test/shaders/ keep their shaders, the two-line
// embed (verify-embed.mjs) and following Zebra's live preview (verify-live.mjs). Run after npm run build (and pack, for other exports):
// npm run verify [-- scene folder names]. Exits 1 if anything fails.

import { mkdirSync, readdirSync } from "node:fs";
import path from "node:path";
import { launchChrome, originOf, readCanvasAfterNextFrame, serveWebFolder, webFolder }
    from "./browser.mjs";
import { compileFolder } from "./compile-shaders.mjs";
import { checkEmbed } from "./verify-embed.mjs";
import { checkLivePreview } from "./verify-live.mjs";

const scenesFolder = path.join(webFolder, "dist/scenes");
const shotsFolder = path.join(webFolder, "dist/shots");
const SAMPLE_TIMES = 3; // Canvas readings, a second apart.
const DARKEST_DRAWN = 8; // A reading whose brightest point is below this (of 255) is black.
// When Zebra's smoke run (--smoke-cut-every 2) snapshots a scene, by the scene's own clock.
const SNAPSHOT_SECONDS = 2.48;
// Zebra's smoke render size, 1920 x 1246, at a third.
const SIZE = { width: 640, height: 415 };
// Nodes a fixture holds on purpose, to test the list of unsupported nodes.
const EXPECTED_UNSUPPORTED = { "clock-scene": ['drawField "draw-field-1"'] };

mkdirSync(shotsFolder, { recursive: true });
const names = process.argv.length > 2 ? process.argv.slice(2) : readdirSync(scenesFolder);
const server = await serveWebFolder();
const browser = await launchChrome();
let failed = 0;
let shaderProblems = [];
let embedProblems = [];
let liveProblems = [];

try {
    for (const name of names) {
        const problems = await checkScene(name);
        failed += problems.length > 0 ? 1 : 0;
        printProblems(problems);
    }

    shaderProblems = await checkPresetShaders();
    printProblems(shaderProblems);

    embedProblems = await checkEmbed(browser, server);
    printProblems(embedProblems);

    liveProblems = await checkLivePreview(browser, server);
    printProblems(liveProblems);
} finally {
    await browser.close();
    server.close();
}

console.log(failed ? `${failed} of ${names.length} scenes failed.` : `All ${names.length} scenes draw.`);
if (shaderProblems.length)
    console.log("A preset in test/shaders/ lost a shader or its equations.");
if (embedProblems.length)
    console.log("The two-line embed failed.");
if (liveProblems.length)
    console.log("Following the live preview failed.");
const otherProblems = [...shaderProblems, ...embedProblems, ...liveProblems];
process.exit(failed || otherProblems.length ? 1 : 0);

function printProblems(problems) {
    for (const problem of problems)
        console.log(`  FAIL: ${problem}`);
}

/** Compiles the shaders of the presets in test/shaders/, one preset per thing the converter
 *  repairs. Returns what's wrong with each that fails. */
async function checkPresetShaders() {
    const result = await compileFolder(browser, path.join(webFolder, "test/shaders"));
    const failed = result.shaders.filter((shader) => shader.cause);
    console.log(`preset shaders: ${result.shaders.length - failed.length} of ` +
        `${result.shaders.length} compile`);

    const problems = failed.map(({ preset, kind, cause }) => `${preset}'s ${kind} shader: ${cause}`);
    if (result.unconverted)
        problems.push(`${result.unconverted} preset(s) in test/shaders/ can't be converted`);
    for (const { preset, name, reason } of result.brokenEquations)
        problems.push(`${preset}'s ${name} equations: ${reason}`);

    return problems;
}

/** Plays one scene for a few seconds. Returns what's wrong with it (empty if nothing). */
async function checkScene(name) {
    const page = await browser.newPage();
    const heard = listenToPage(page);
    await page.evaluateOnNewDocument(preparePage);
    await page.setViewport(SIZE);
    const query = `scene=../dist/scenes/${name}/&size=${SIZE.width}x${SIZE.height}`;
    await page.goto(`${originOf(server)}/demo/compare.html?${query}`);

    const problems = [];
    try {
        await page.waitForFunction(() => window.zebraPlayer?.frameTimes.length > 0, { timeout: 15000 });
        await screenshotAtSnapshotTime(page, name);
        const readings = await readCanvasOverTime(page);
        problems.push(...judgeReadings(readings));
        problems.push(...judgeNodes(name, readings.at(-1).unsupported));
    } catch (error) {
        problems.push(`didn't start drawing: ${error.message.split("\n")[0]}`);
    }

    const linkFailures = await page.evaluate(() => window.zebraLinkFailures);
    problems.push(...judgeShaders(linkFailures, heard.fallbacks));
    problems.push(...countRepeats(heard.errors));
    console.log(`${name}: ${describeScene(heard, linkFailures)}`);
    await page.close();
    return problems;
}

/** Collects the page's errors and the player's shader fallbacks as they come. */
function listenToPage(page) {
    const heard = { errors: [], fallbacks: [] };
    page.on("pageerror", (error) => heard.errors.push(`page error: ${error.message}`));
    page.on("console", (message) => {
        const text = message.text();
        if (text.includes("drawn without its"))
            heard.fallbacks.push(text);
        else if (text.includes("couldn't be loaded"))
            heard.errors.push(text);
        else if (text.startsWith("Failed to load resource"))
            return; // The response listener names the file.
        else if (text.includes("WebGL") || text.includes("GL_") || message.type() === "error")
            heard.errors.push(`console: ${text.split("\n")[0]}`);
    });
    page.on("response", (response) => {
        const missing = response.status() >= 400 && !response.url().endsWith("favicon.ico");
        if (missing)
            heard.errors.push(`${response.status()} for ${response.url()}`);
    });
    return heard;
}

/** Each different message once, with how many times it came. */
function countRepeats(messages) {
    const counts = new Map();
    for (const message of messages)
        counts.set(message, (counts.get(message) ?? 0) + 1);

    return [...counts].map(([message, count]) => (count > 1 ? `${message} (×${count})` : message));
}

function describeScene(heard, linkFailures) {
    const fallbacks = heard.fallbacks.map((text) => text.replace(/^Zebra player: /, ""));
    const reasons = linkFailures.map((log) => `  (${log.split("\n")[0]})`);
    return [`${linkFailures.length} shader(s) didn't link`, ...fallbacks].join("; ")
        + reasons.map((reason) => `\n${reason}`).join("");
}

/** In the page, before it loads: notes each shader program that fails to link, and why, and
 *  adds a way to hide and show the tab. */
function preparePage() {
    // For pauseWhenPlayedFor: tells the page its tab is hidden (or shown), as switching tabs would.
    window.setPageHidden = (hidden) => {
        Object.defineProperty(document, "hidden", { configurable: true, get: () => hidden });
        document.dispatchEvent(new Event("visibilitychange"));
    };
    window.zebraLinkFailures = [];
    const link = WebGL2RenderingContext.prototype.linkProgram;
    WebGL2RenderingContext.prototype.linkProgram = function (program) {
        link.call(this, program);
        if (this.getProgramParameter(program, this.LINK_STATUS))
            return;

        const logs = this.getAttachedShaders(program).map((shader) => this.getShaderInfoLog(shader));
        window.zebraLinkFailures.push(logs.join(" ").trim().slice(0, 300));
    };
}

/** Pauses the scene once it has played SNAPSHOT_SECONDS, saves the canvas, and plays on. */
async function screenshotAtSnapshotTime(page, name) {
    await page.waitForFunction(pauseWhenPlayedFor, { polling: "raf" }, SNAPSHOT_SECONDS);
    const canvas = await page.$("canvas");
    await canvas.screenshot({ path: path.join(shotsFolder, `verify-${name}.png`) });
    await page.evaluate(() => setPageHidden(false));
}

/** In the page: once the scene has played `seconds`, hides the tab so the frame stays put. */
function pauseWhenPlayedFor(seconds) {
    if (!(window.zebraPlayer?.seconds >= seconds))
        return false;

    setPageHidden(true);
    return true;
}

/** Reads the canvas a few times, a second apart, each straight after a frame. */
async function readCanvasOverTime(page) {
    const readings = [];
    for (let i = 0; i < SAMPLE_TIMES; ++i) {
        await page.evaluate(() => new Promise((done) => setTimeout(done, 1000)));
        readings.push(await page.evaluate(readCanvasAfterNextFrame));
    }
    return readings;
}

/** Black if no reading has a bright point; frozen if every reading is the same. */
function judgeReadings(readings) {
    const brightest = Math.max(...readings.flatMap((reading) => reading.points));
    const first = readings[0].points.join();
    const frozen = readings.every((reading) => reading.points.join() === first);
    const problems = [];
    if (brightest < DARKEST_DRAWN)
        problems.push(`the canvas is black (brightest point ${brightest} of 255)`);
    else if (frozen)
        problems.push("the canvas doesn't change over 3 s");

    return problems;
}

function judgeNodes(name, unsupported) {
    const expected = EXPECTED_UNSUPPORTED[name] ?? [];
    const surprising = unsupported.filter((node) => !expected.includes(node));
    return surprising.length ? [`not drawn: ${surprising.join(", ")}`] : [];
}

/** Every shader that failed to link must have been replaced: the player says so each time. */
function judgeShaders(linkFailures, fallbacks) {
    if (linkFailures.length <= fallbacks.length)
        return [];

    return [`${linkFailures.length - fallbacks.length} shader(s) failed with no fallback: ` +
        linkFailures.join(" | ")];
}
