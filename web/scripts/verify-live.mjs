// Checks that the player follows Zebra's live preview, for verify.mjs, against a stand-in for
// Zebra on another port, as a site being developed would meet it: a moved slider shows in the next
// frame with nothing rebuilt, a graph change rebuilds without reloading the page and keeps what
// didn't change playing, a file swapped for its namesake is loaded, what can't be drawn is named,
// as is a preset that can't be loaded until one that can comes, and after Zebra restarts the page
// catches up. What the page itself set stays set through all of Zebra's edits. An exported folder
// opens no event stream.

import { readFileSync } from "node:fs";
import { createServer } from "node:http";
import path from "node:path";
import { originOf, readCanvasAfterNextFrame, webFolder } from "./browser.mjs";

const sceneFolder = path.join(webFolder, "dist/scenes/clock-scene");
const PRESET = "milkdrop-1"; // The fixture's nodes.
const SATURATION = "saturation-1";
const SLOW_SCENE_MS = 200; // How long scene.json takes, so steps arrive while it loads.
const NOTE = ".zebra-live-refusals";
const REFUSAL = "The web player can't draw: Raymarch.";

/** Stands in for Zebra: serves the fixture scene live, and pushes what the check tells it. */
class FakeZebra {
    constructor(session) {
        this.session = session;
        this.revision = 0;
        this.refusals = [];
        this.presetFailure = null; //!< "missing" or "broken": what the preset's JSON is.
        this.failedLoads = 0; //!< How many of the next requests for scene.json fail.
        this.scene = JSON.parse(readFileSync(path.join(sceneFolder, "scene.json"), "utf8"));
        this.pages = new Set();
    }

    async listen(port) {
        this.server = createServer((request, response) => this.answer(request, response));
        await new Promise((done) => this.server.listen(port, "127.0.0.1", done));
        return this.server.address().port;
    }

    /** As Zebra quitting: every connection drops. */
    async quit() {
        this.server.closeAllConnections();
        await new Promise((done) => this.server.close(done));
    }

    node(id) {
        return this.scene.graph.nodes.find((node) => node.id === id);
    }

    sendValue(node, setting, value) {
        this.node(node)[setting] = value;
        this.send("values", { revision: ++this.revision, values: [{ node, setting, value }] });
    }

    sendGraph() {
        this.send("graph", { revision: ++this.revision });
    }

    sendRefusals(refusals) {
        this.refusals = refusals;
        this.send("refusal", { refusals });
    }

    send(name, data) {
        for (const page of this.pages)
            page.write(`event: ${name}\ndata: ${JSON.stringify(data)}\n\n`);
    }

    answer(request, response) {
        const place = decodeURIComponent(request.url.replace("/live/", ""));
        response.setHeader("Access-Control-Allow-Origin", "*");
        if (place === "events") {
            this.addPage(response);
            return;
        }

        if (place === "scene.json" && this.failedLoads > 0) {
            --this.failedLoads;
            response.writeHead(503).end();
            return;
        }

        if (place === "scene.json") {
            const live = { session: this.session, revision: this.revision };
            const text = JSON.stringify({ ...this.scene, live });
            setTimeout(() => response.end(text), SLOW_SCENE_MS);
            return;
        }

        const isPreset = place.endsWith(".json");
        if (isPreset && this.presetFailure === "missing") {
            response.writeHead(404).end();
            return;
        }

        const file = readFileSync(path.join(sceneFolder, place));
        response.end(isPreset && this.presetFailure === "broken" ? breakPreset(file) : file);
    }

    addPage(response) {
        this.pages.add(response);
        response.on("close", () => this.pages.delete(response));
        response.writeHead(200, { "Content-Type": "text/event-stream" });
        response.write("retry: 200\n\n");
        const { session, revision, refusals } = this;
        response.write(`event: hello\ndata: ${JSON.stringify({ session, revision, refusals })}\n\n`);
    }
}

/** A preset's JSON with equations no browser can load. */
function breakPreset(json) {
    return JSON.stringify({ ...JSON.parse(json), frame_eqs_str: "a['t'] a['x']=1;" });
}

/** Runs the checks on one page, as one editing session. Returns what's wrong. */
export async function checkLivePreview(browser, server) {
    const page = await browser.newPage();
    const zebra = new FakeZebra("first run");
    const problems = [];
    page.on("pageerror", (error) => problems.push(`live preview page error: ${error.message}`));

    try {
        const port = await zebra.listen(0);
        const scene = `http://127.0.0.1:${port}/live/`;
        await page.goto(`${originOf(server)}/demo/index.html?scene=${scene}&zebra-debug`);
        await page.waitForFunction(isFollowing, { timeout: 15000 }, PRESET);

        problems.push(...await checkValueStep(page, zebra));
        problems.push(...await checkGraphStep(page, zebra));
        problems.push(...await checkSwappedFile(page, zebra));
        problems.push(...await checkRefusals(page, zebra));
        problems.push(...await checkPresetProblem(page, zebra, "missing", "404"));
        problems.push(...await checkPresetProblem(page, zebra, "broken", "Unexpected"));
        problems.push(...await checkRestart(page, zebra, port));
        problems.push(...await checkPageValues(browser, server));
        problems.push(...await checkExportedFolder(browser, server));
    } catch (error) {
        problems.push(`live preview: ${error.message.split("\n")[0]}`);
    }

    await page.close();
    console.log(`live preview: ${problems.length ? "FAILED" : "values, graph, files, refusals, broken presets, restart, page's values"}`);
    return problems;
}

/** In the page: the player draws the live scene's preset. Marks the page, to notice a reload. */
function isFollowing(preset) {
    window.neverReloaded = true;
    return window.zebraPlayer?.pictures.presets.get(preset)?.loaded;
}

/** Saturation 0 turns the next frame grey, with the same drawing. */
async function checkValueStep(page, zebra) {
    await rememberDrawing(page);
    zebra.sendValue(SATURATION, "saturation", 0);
    await waitForSetting(page, SATURATION, "saturation", 0);

    const { points } = await page.evaluate(readCanvasAfterNextFrame);
    const problems = [];
    if (!isGrey(points))
        problems.push("live preview: a moved slider didn't change the next frame");
    if (!(await compareDrawing(page)).sameDrawing)
        problems.push("live preview: a moved slider rebuilt the scene");
    return problems;
}

/** A node taken out rebuilds the scene but keeps its preset; a value sent while the new version
 *  loads isn't lost. */
async function checkGraphStep(page, zebra) {
    await rememberDrawing(page);
    const { graph } = zebra.scene;
    graph.nodes = graph.nodes.filter((node) => node.id !== "contrast-1");
    graph.wires = graph.wires.filter((wire) => ![wire.from, wire.to].includes("contrast-1"));
    graph.wires.push({ from: SATURATION, input: 0, to: "viewport" });
    zebra.sendGraph();
    await new Promise((done) => setTimeout(done, SLOW_SCENE_MS / 2));
    zebra.sendValue(SATURATION, "saturation", 1.5);

    await page.waitForFunction(() => !zebraPlayer.graph.nodes.has("contrast-1"), { timeout: 5000 });
    await waitForSetting(page, SATURATION, "saturation", 1.5);
    const { points } = await page.evaluate(readCanvasAfterNextFrame);
    const { sameDrawing, samePreset, neverReloaded } = await compareDrawing(page);

    const problems = [];
    if (sameDrawing)
        problems.push("live preview: a graph change didn't rebuild the scene");
    if (!samePreset)
        problems.push("live preview: a graph change started an unchanged preset again");
    if (!neverReloaded)
        problems.push("live preview: a graph change reloaded the page");
    if (isGrey(points))
        problems.push("live preview: a value sent while the scene loaded was lost");
    return problems;
}

/** Another preset file of the same name is loaded. */
async function checkSwappedFile(page, zebra) {
    await rememberDrawing(page);
    zebra.node(PRESET).fileVersion = "another";
    zebra.sendGraph();
    const isLoadedAgain = (preset) => {
        const picture = zebraPlayer.pictures.presets.get(preset);
        return picture !== window.lastPreset && picture?.loaded;
    };
    await page.waitForFunction(isLoadedAgain, { timeout: 5000 }, PRESET);
    return [];
}

/** The note names what can't be drawn, and goes once everything can. */
async function checkRefusals(page, zebra) {
    zebra.sendRefusals([REFUSAL]);
    const note = await readNote(page);

    zebra.sendRefusals([]);
    await waitForNoNote(page);
    return note === REFUSAL ? [] : [`live preview: the refusal note reads "${note}"`];
}

/** A preset that can't be loaded is named, with `reason`, in the note, the console and the debug
 *  overlay while the scene plays on, and no longer once the next version's can. */
async function checkPresetProblem(page, zebra, failure, reason) {
    const warnings = [];
    const listen = (message) => warnings.push(message.text());
    page.on("console", listen);
    zebra.presetFailure = failure;
    zebra.node(PRESET).fileVersion = failure;
    zebra.sendGraph();
    const note = await readNote(page);
    const isShownInOverlay = (reason) =>
        window.zebraDebug[0].presets.some((preset) => preset.problem?.includes(reason));
    await page.waitForFunction(isShownInOverlay, { timeout: 5000 }, reason);
    await page.evaluate(readCanvasAfterNextFrame); // Fails if nothing draws any more.
    page.off("console", listen);

    zebra.presetFailure = null;
    zebra.node(PRESET).fileVersion = `after ${failure}`;
    zebra.sendGraph();
    await waitForNoNote(page);
    await page.waitForFunction((preset) => zebraPlayer.pictures.presets.get(preset)?.loaded,
        { timeout: 5000 }, PRESET);

    const says = (text) => text.includes('he preset "clock.milk"') && text.includes(reason);
    const problems = [];
    if (!says(note))
        problems.push(`live preview: the note on a ${failure} preset reads "${note}"`);
    if (!warnings.some(says))
        problems.push(`live preview: no console warning names a ${failure} preset`);
    return problems;
}

async function readNote(page) {
    await page.waitForSelector(NOTE, { timeout: 5000 });
    return page.$eval(NOTE, (note) => note.textContent);
}

function waitForNoNote(page) {
    return page.waitForFunction((note) => !document.querySelector(note), { timeout: 5000 }, NOTE);
}

/** Zebra quits and starts again with the scene edited: the page shows it without reloading, even
 *  if it can't load the scene at first and only the next step tells it to try again. */
async function checkRestart(page, zebra, port) {
    await zebra.quit();
    const restarted = new FakeZebra("second run");
    restarted.failedLoads = 1;
    await restarted.listen(port);
    while (restarted.failedLoads > 0)
        await new Promise((done) => setTimeout(done, 50));
    restarted.sendValue(SATURATION, "saturation", 0);

    await waitForSetting(page, SATURATION, "saturation", 0);
    const { neverReloaded } = await compareDrawing(page);
    await restarted.quit();
    return neverReloaded ? [] : ["live preview: Zebra restarting reloaded the page"];
}

/** The page's own saturation 0 (grey) outlasts Zebra moving that slider, a graph change, its node
 *  leaving and coming back, and a new version that comes while the GL context is lost. */
async function checkPageValues(browser, server) {
    const page = await browser.newPage();
    const zebra = new FakeZebra("page values");
    const port = await zebra.listen(0);
    const scene = `http://127.0.0.1:${port}/live/`;
    await page.goto(`${originOf(server)}/demo/index.html?scene=${scene}`);
    await page.waitForFunction(isFollowing, { timeout: 15000 }, PRESET);
    await page.evaluate((id) => zebraPlayer.setValue(id, "saturation", 0), SATURATION);

    const problems = [];
    const expectGrey = async (moment) => {
        await page.waitForFunction(isDrawingPreset, { timeout: 5000 }, PRESET);
        const { lit, coloured } = await page.evaluate(countPixelsAfterNextFrame);
        if (lit === 0)
            problems.push(`live preview: the picture is black ${moment}`);
        if (coloured > 0)
            problems.push(`live preview: the page's own value was lost ${moment}`);
    };

    // The second value has the page show it: by then it has taken the first.
    zebra.sendValue(SATURATION, "saturation", 1.5);
    zebra.sendValue("contrast-1", "contrast", 1.1);
    await waitForSetting(page, "contrast-1", "contrast", 1.1);
    await expectGrey("when Zebra moved the same slider");

    const { graph } = zebra.scene;
    const whole = structuredClone(graph);
    await showNextGraph(page, zebra);
    await expectGrey("when the graph changed");

    graph.nodes = graph.nodes.filter((node) => node.id !== SATURATION);
    graph.wires = graph.wires.filter((wire) => ![wire.from, wire.to].includes(SATURATION));
    graph.wires.push({ from: PRESET, input: 0, to: "contrast-1" });
    await showNextGraph(page, zebra);
    zebra.scene.graph = whole;
    await showNextGraph(page, zebra);
    await expectGrey("when its node came back");

    await page.evaluate(loseContext);
    await showNextGraph(page, zebra);
    await page.evaluate(() => window.lostContext.restoreContext());
    await expectGrey("when the GL context came back");

    await page.close();
    await zebra.quit();
    return problems;
}

/** In the page: waits for the next frame and counts its lit pixels and its coloured ones. Every
 *  pixel: the preset draws thin lines, which a grid of points can miss. */
function countPixelsAfterNextFrame() {
    const player = window.zebraPlayer;
    const gl = document.querySelector("canvas").getContext("webgl2");
    const { drawingBufferWidth: width, drawingBufferHeight: height } = gl;
    const drawFrame = player.drawFrame.bind(player);

    return new Promise((done) => {
        player.drawFrame = (elapsed) => {
            drawFrame(elapsed);
            player.drawFrame = drawFrame;
            const bytes = new Uint8Array(width * height * 4);
            gl.readPixels(0, 0, width, height, gl.RGBA, gl.UNSIGNED_BYTE, bytes);

            const counts = { lit: 0, coloured: 0 };
            for (let i = 0; i < bytes.length; i += 4) {
                const [red, green, blue] = bytes.subarray(i, i + 3);
                const brightest = Math.max(red, green, blue);
                counts.lit += brightest >= 8 ? 1 : 0;
                counts.coloured += brightest - Math.min(red, green, blue) > 2 ? 1 : 0;
            }
            done(counts);
        };
    });
}

/** Sends a graph change and waits for the page to show that version. */
async function showNextGraph(page, zebra) {
    zebra.sendGraph();
    await page.waitForFunction((revision) => zebraPlayer.liveVersion.revision === revision,
        { timeout: 5000 }, zebra.revision);
}

/** In the page: drops the canvas's GL context, as a phone may, until restoreContext(). */
function loseContext() {
    const canvas = document.querySelector("canvas");
    window.lostContext = canvas.getContext("webgl2").getExtension("WEBGL_lose_context");
    const lost = new Promise((done) =>
        canvas.addEventListener("webglcontextlost", done, { once: true }));
    window.lostContext.loseContext();
    return lost.then(() => {});
}

/** In the page: the GL context is there, and the preset has drawn long enough in it to fill in. */
function isDrawingPreset(preset) {
    const isLost = document.querySelector("canvas").getContext("webgl2").isContextLost();
    return !isLost && zebraPlayer.pictures.presets.get(preset)?.describe().frame > 30;
}

/** A scene.json without "live" opens no event stream. */
async function checkExportedFolder(browser, server) {
    const page = await browser.newPage();
    await page.evaluateOnNewDocument(() => {
        window.eventStreams = 0;
        window.EventSource = class { constructor() { ++window.eventStreams; } };
    });
    await page.goto(`${originOf(server)}/demo/index.html?scene=../dist/scenes/clock-scene/`);
    await page.waitForFunction(() => window.zebraPlayer?.frameTimes.length > 5, { timeout: 15000 });
    const streams = await page.evaluate(() => window.eventStreams);
    await page.close();
    return streams === 0 ? [] : ["an exported folder opened an event stream"];
}

function rememberDrawing(page) {
    return page.evaluate((preset) => {
        window.lastDrawing = zebraPlayer.pictures;
        window.lastPreset = zebraPlayer.pictures.presets.get(preset);
    }, PRESET);
}

function compareDrawing(page) {
    return page.evaluate((preset) => ({
        sameDrawing: window.lastDrawing === zebraPlayer.pictures,
        samePreset: window.lastPreset === zebraPlayer.pictures.presets.get(preset),
        neverReloaded: window.neverReloaded === true,
    }), PRESET);
}

function waitForSetting(page, id, setting, value) {
    const isSet = (id, setting, value) =>
        zebraPlayer.graph.nodes.get(id)?.node[setting] === value;
    return page.waitForFunction(isSet, { timeout: 5000, polling: "raf" }, id, setting, value);
}

/** True if red, green and blue are about the same everywhere. */
function isGrey(points) {
    for (let i = 0; i < points.length; i += 3) {
        const colour = points.slice(i, i + 3);
        if (Math.max(...colour) - Math.min(...colour) > 2)
            return false;
    }
    return true;
}
