// Checks the two-line embed on the demo page (demo/index.html), for verify.mjs: it draws, a
// browser without WebGL 2 gets the folder's fallback.mp4, scrolling the scene away stops its
// frames, ZebraPlayer.mount()'s destroy() lets go of everything, two scenes on one page
// (demo/two-scenes.html) get one canvas each, with the pointer sound a moving mouse moves
// the bass and the picture more than a still one, ?zebra-debug (only) shows the overlay,
// in silence a preset hears bass 1 for good, as in Zebra, and eases back to it after sound,
// mount()'s setValue() changes the picture, and a scene that ends in a Luma gate lets the page
// show through (demo/cut-out.html).

import { originOf, readCanvasAfterNextFrame } from "./browser.mjs";

const SIZE = { width: 640, height: 415 };
const SCENE = "../dist/scenes/clock-scene/"; // Its fixture has a fallback.mp4.
const DARKEST_DRAWN = 8; // As in verify.mjs: a brightest point below this (of 255) is black.
const BASS_ENVELOPE = "envelope-1"; // The fixture's Envelope, following a bass Band.
// Short, so the preset's own drift doesn't hide what the bass does to the picture.
const PICTURE_WINDOW_MS = 400;
const SILENT_SECONDS = 26; // Past the 18 s Butterchurn takes to notice silence.
const HUM_FADE_SECONDS = 3; // More than the pointer's sound takes to die away: that isn't silence.
const LARGEST_STEP = 0.05; // How far the preset's levels may move in one frame of silence.

/** Runs each check. Returns what's wrong (empty if nothing). */
export async function checkEmbed(browser, server) {
    const demoUrl = `${originOf(server)}/demo/index.html?scene=${SCENE}`;
    const checks = [checkEmbedDraws, checkFallbackVideo, checkScrollingAwayPauses, checkDestroy,
        checkTwoScenes, checkPointerSound, checkDebugOverlay, checkSilentLevels, checkSetValue,
        checkCutOutScene];
    const problems = [];

    for (const check of checks) {
        const page = await browser.newPage();
        const errors = [];
        page.on("pageerror", (error) => errors.push(`page error: ${error.message}`));
        await page.setViewport(SIZE);
        try {
            problems.push(...(await check(page, demoUrl)), ...errors);
        } catch (error) {
            problems.push(`${check.name}: ${error.message.split("\n")[0]}`);
        }
        await page.close();
    }

    const passed = "draws, falls back, pauses, cleans up, one per scene, follows the pointer, " +
        "debug overlay, levels in silence, set values, cut-out";
    const summary = problems.length ? "FAILED" : passed;
    console.log(`two-line embed: ${summary}`);
    return problems;
}

async function openDemo(page, demoUrl) {
    await page.goto(demoUrl);
    await waitForFrames(page);
}

/** Waits for the page's first scene to draw half a second's frames. */
function waitForFrames(page) {
    const drawing = () => window.zebraPlayer?.frameTimes.length > 30;
    return page.waitForFunction(drawing, { timeout: 15000 });
}

/** The element gets a canvas that isn't black. */
async function checkEmbedDraws(page, demoUrl) {
    await openDemo(page, demoUrl);
    const canvasInElement = () => !!document.querySelector("[data-zebra-scene] canvas");
    const inElement = await page.evaluate(canvasInElement);
    const reading = await page.evaluate(readCanvasAfterNextFrame);
    const brightest = Math.max(...reading.points);

    const problems = [];
    if (!inElement)
        problems.push("the embed's canvas isn't inside the [data-zebra-scene] element");
    if (brightest < DARKEST_DRAWN)
        problems.push(`the embed's canvas is black (brightest point ${brightest} of 255)`);
    return problems;
}

/** With no WebGL 2, the element plays fallback.mp4 instead of a canvas. */
async function checkFallbackVideo(page, demoUrl) {
    await page.evaluateOnNewDocument(hideWebGl2);
    await page.goto(demoUrl);

    const playing = () => {
        const video = document.querySelector("[data-zebra-scene] video");
        return video?.currentTime > 0.2 && !video.paused;
    };
    await page.waitForFunction(playing, { timeout: 10000 });

    const canvasLeft = await page.evaluate(() => !!document.querySelector("canvas"));
    return canvasLeft ? ["without WebGL 2 the canvas stays beside the fallback video"] : [];
}

/** In the page, before it loads: a browser without WebGL 2. */
function hideWebGl2() {
    const getContext = HTMLCanvasElement.prototype.getContext;
    HTMLCanvasElement.prototype.getContext = function (type, ...options) {
        return type === "webgl2" ? null : getContext.call(this, type, ...options);
    };
}

/** No frames while the element is scrolled out of view; frames again when it's back. */
async function checkScrollingAwayPauses(page, demoUrl) {
    await openDemo(page, demoUrl);
    await page.evaluate(() => {
        // The demo's background is fixed in place: put it in the page's flow, at the top.
        const background = document.getElementById("background");
        background.style.cssText = "position:absolute;width:100%;height:300px";
        document.body.style.minHeight = "400vh";
        window.scrollTo(0, document.body.scrollHeight);
    });

    const awayFrames = await countFramesInOneSecond(page);
    await page.evaluate(() => window.scrollTo(0, 0));
    const backFrames = await countFramesInOneSecond(page);

    const problems = [];
    if (awayFrames > 0)
        problems.push(`${awayFrames} frames drawn in 1 s while scrolled out of view (want 0)`);
    if (backFrames === 0)
        problems.push("no frames once scrolled back into view");
    return problems;
}

/** Frames drawn in a second, after a moment for the page to notice the scroll. */
async function countFramesInOneSecond(page) {
    const countFrames = () => page.evaluate(() => window.zebraPlayer.frameTimes.length);
    await page.evaluate(() => new Promise((done) => setTimeout(done, 300)));
    const before = await countFrames();
    await page.evaluate(() => new Promise((done) => setTimeout(done, 1000)));
    return (await countFrames()) - before;
}

/** Two folders' scripts on one page: each element gets one canvas, not one per script. */
async function checkTwoScenes(page, demoUrl) {
    await page.goto(new URL("two-scenes.html", demoUrl).href);
    await waitForFrames(page);
    await page.evaluate(() => new Promise((done) => setTimeout(done, 1000)));

    const canvasCounts = await page.evaluate(countCanvasesPerScene);
    const onePerScene = canvasCounts.every((count) => count === 1);
    if (onePerScene)
        return [];

    return [`two scenes on one page: ${canvasCounts.join(", ")} canvases (want 1 each)`];
}

/** In the page: how many canvases each [data-zebra-scene] element holds. */
function countCanvasesPerScene() {
    const elements = [...document.querySelectorAll("[data-zebra-scene]")];
    return elements.map((element) => element.querySelectorAll("canvas").length);
}

/** destroy() empties the element, loses the GL context and stops every frame for good. */
async function checkDestroy(page, demoUrl) {
    await openDemo(page, demoUrl);
    const result = await page.evaluate(mountAndDestroy, SCENE);

    const problems = [];
    if (result.children > 0)
        problems.push(`destroy() left ${result.children} element(s) in the scene's element`);
    if (!result.contextLost)
        problems.push("destroy() kept the GL context");
    if (result.framesAfter > 0)
        problems.push(`${result.framesAfter} frames drawn after destroy()`);
    return problems;
}

/** In the page: mounts a second scene, lets it draw, destroys it, and pokes the page as a
 *  visitor would to see whether anything still answers. */
async function mountAndDestroy(scene) {
    const wait = (ms) => new Promise((done) => setTimeout(done, ms));
    const element = document.createElement("div");
    element.style.cssText = "width:200px;height:200px";
    document.body.prepend(element);

    const mounted = ZebraPlayer.mount(element, scene);
    const player = await mounted.ready;
    while (player.frameTimes.length < 10)
        await wait(50);

    const gl = element.querySelector("canvas").getContext("webgl2");
    mounted.destroy();
    const framesAtDestroy = player.frameTimes.length;
    document.dispatchEvent(new Event("visibilitychange"));
    window.dispatchEvent(new Event("resize"));
    await wait(500);

    return {
        children: element.childElementCount,
        contextLost: gl.isContextLost(),
        framesAfter: player.frameTimes.length - framesAtDestroy,
    };
}

/** With data-zebra-sound="pointer": a still mouse is silence, so the bass Envelope stays flat;
 *  sweeping the mouse to and fro raises it, and changes the picture more than a second of
 *  resting does. */
async function checkPointerSound(page, demoUrl) {
    await openDemo(page, `${demoUrl}&sound=pointer`);
    await page.mouse.move(SIZE.width / 2, SIZE.height / 2);

    const still = await watchScene(page, () => wait(PICTURE_WINDOW_MS));
    const moving = await watchScene(page, () => sweepMouse(page, PICTURE_WINDOW_MS));
    console.log(`pointer sound: bass ${still.loudest.toFixed(2)} still, `
        + `${moving.loudest.toFixed(2)} moving; picture change ${still.change.toFixed(1)} still, `
        + `${moving.change.toFixed(1)} moving`);

    const problems = [];
    if (still.loudest > 0.05)
        problems.push(`with a still mouse the bass Envelope reads ${still.loudest.toFixed(2)}`);
    if (moving.loudest < 0.3)
        problems.push(`a moving mouse only lifts the bass Envelope to ${moving.loudest.toFixed(2)}`);
    if (moving.change <= still.change)
        problems.push("a moving mouse changes the picture no more than a still one");
    return problems;
}

/** Runs `act`, noting the bass Envelope's loudest value meanwhile and how far the canvas moved
 *  from before to after (mean change per colour, of 255). */
async function watchScene(page, act) {
    const before = await page.evaluate(readCanvasAfterNextFrame);
    await page.evaluate(startBassWatch, BASS_ENVELOPE);
    await act();
    const loudest = await page.evaluate(() => window.stopBassWatch());
    const after = await page.evaluate(readCanvasAfterNextFrame);

    const differences = before.points.map((value, i) => Math.abs(value - after.points[i]));
    const change = differences.reduce((sum, value) => sum + value, 0) / differences.length;
    return { loudest, change };
}

/** In the page: notes the Envelope's loudest value each frame until stopBassWatch(). */
function startBassWatch(envelopeId) {
    let loudest = 0;
    let watching = true;
    const note = () => {
        loudest = Math.max(loudest, window.zebraPlayer.signals.get(envelopeId) ?? 0);
        if (watching)
            requestAnimationFrame(note);
    };
    window.stopBassWatch = () => {
        watching = false;
        return loudest;
    };
    note();
}

/** Sweeps the mouse to and fro across the page, a step a frame, as a visitor might: about one
 *  window width a second. */
async function sweepMouse(page, milliseconds) {
    const stepCount = Math.round(milliseconds / 16);
    for (let step = 0; step < stepCount; ++step) {
        const across = (step % 40) < 20 ? step % 20 : 20 - (step % 20); // To and fro.
        const x = SIZE.width * (0.25 + across / 40);
        const y = SIZE.height * (0.5 + 0.1 * Math.sin(step / 5));
        await page.mouse.move(x, y);
        await wait(16);
    }
}

/** No overlay or window.zebraDebug without ?zebra-debug; with it, the overlay shows the frame
 *  rate and a brightness reading of a frame that isn't black. */
async function checkDebugOverlay(page, demoUrl) {
    const problems = [];
    await openDemo(page, demoUrl);
    await wait(600); // Two of the overlay's updates, had it been made.
    if (await page.evaluate(readDebugOverlay))
        problems.push("the debug overlay shows without ?zebra-debug");

    await openDemo(page, `${demoUrl}&zebra-debug`);
    const hasReading = () => typeof window.zebraDebug?.[0]?.brightness === "number";
    await page.waitForFunction(hasReading, { timeout: 3000 });
    const overlay = await page.evaluate(readDebugOverlay);
    if (!overlay?.text.includes("fps"))
        problems.push("?zebra-debug shows no overlay with the frame rate");
    if (!(overlay?.brightness > DARKEST_DRAWN / 4))
        problems.push(`the debug overlay reads brightness ${overlay?.brightness} of a drawn frame`);
    return problems;
}

/** In the page: the overlay's text and the first scene's brightness, or null if neither. */
function readDebugOverlay() {
    const box = document.querySelector("[data-zebra-scene] .zebra-debug");
    if (!box && !window.zebraDebug)
        return null;
    return { text: box?.textContent ?? "", brightness: window.zebraDebug?.[0]?.brightness };
}

/** With the pointer sound and a still mouse the preset hears silence: its levels stay 1, while
 *  the Envelope reads 0. A moving mouse lifts the bass, not wildly, and when it rests the levels
 *  ease back to 1. The silence is fed faster than real time. */
async function checkSilentLevels(page, demoUrl) {
    await openDemo(page, `${demoUrl}&sound=pointer`);
    await page.mouse.move(SIZE.width / 2, SIZE.height / 2);
    await page.evaluate(sharePresetLevels);
    const silent = await page.evaluate(hearFrames, SILENT_SECONDS, BASS_ENVELOPE);
    const loudest = await watchPresetBass(page, () => sweepMouse(page, PICTURE_WINDOW_MS));
    await page.evaluate(hearFrames, HUM_FADE_SECONDS, BASS_ENVELOPE);
    const resting = await page.evaluate(hearFrames, SILENT_SECONDS, BASS_ENVELOPE);

    const problems = [];
    const { lowest, highest, envelope } = silent;
    if (lowest !== 1 || highest !== 1)
        problems.push(`in silence the preset hears levels from ${lowest} to ${highest} (want 1)`);
    if (envelope !== 0)
        problems.push(`in silence the Envelope reads ${envelope} (want 0)`);
    if (loudest < 1.2 || loudest > 10)
        problems.push(`after silence a moving mouse lifts the preset's bass to ${loudest}`);
    if (resting.largestStep > LARGEST_STEP || resting.last !== 1)
        problems.push(`after sound the preset's levels end at ${resting.last} (want 1), with ` +
            `steps up to ${resting.largestStep}`);
    return problems;
}

/** In the page: window.presetLevels, the first preset's Butterchurn levels. The player keeps
 *  them private: verify reaches in on purpose. */
function sharePresetLevels() {
    const preset = [...window.zebraPlayer.pictures.presets.values()][0];
    window.presetLevels = preset.visualizer.renderer.audioLevels;
}

/** In the page: draws `seconds` of frames at once. Returns the range of the preset's bass, mid
 *  and treb and their _att, their largest step from one frame to the next, the last bass, and
 *  the `envelope` node's highest value. */
function hearFrames(seconds, envelope) {
    const player = window.zebraPlayer;
    const { val, att } = window.presetLevels;
    const heard = { lowest: Infinity, highest: -Infinity, largestStep: 0, envelope: 0 };
    let previous = null;
    for (let frame = 0; frame < seconds * 60; ++frame) {
        player.drawFrame(1 / 60);
        const levels = [...val, ...att];
        const steps = levels.map((level, i) => Math.abs(level - (previous ?? levels)[i]));
        heard.lowest = Math.min(heard.lowest, ...levels);
        heard.highest = Math.max(heard.highest, ...levels);
        heard.largestStep = Math.max(heard.largestStep, ...steps);
        heard.envelope = Math.max(heard.envelope, player.signals.get(envelope) ?? NaN);
        previous = levels;
    }
    return { ...heard, last: val[0] };
}

/** Runs `act`, returning the preset's loudest bass meanwhile. */
async function watchPresetBass(page, act) {
    await page.evaluate(() => {
        window.presetBass = { loudest: 0, watching: true };
        const note = () => {
            const watch = window.presetBass;
            watch.loudest = Math.max(watch.loudest, window.presetLevels.val[0]);
            if (watch.watching)
                requestAnimationFrame(note);
        };
        note();
    });
    await act();
    return page.evaluate(() => {
        window.presetBass.watching = false;
        return window.presetBass.loudest;
    });
}

/** setValue() before the player is ready applies once it starts (the preset goes grey at
 *  saturation 0), and after it changes the next frame; an unknown setting warns once. */
async function checkSetValue(page, demoUrl) {
    const warnings = [];
    page.on("console", (message) => {
        if (message.text().includes("can't set"))
            warnings.push(message.text());
    });
    await openDemo(page, demoUrl);
    await page.evaluate(mountGreyScene, SCENE);
    const early = await page.evaluate(readCanvasAfterNextFrame);
    await page.evaluate(() => {
        window.mounted.setValue("saturation-1", "saturation", 1);
        window.mounted.setValue("saturation-1", "sparkle", 1);
        window.mounted.setValue("saturation-1", "sparkle", 1);
    });
    const later = await page.evaluate(readCanvasAfterNextFrame);

    const problems = [];
    if (widestColourSpread(early.points) > 2)
        problems.push("setValue() before ready didn't turn the picture grey");
    if (widestColourSpread(later.points) <= 2)
        problems.push("setValue() didn't bring the picture's colour back");
    if (warnings.length !== 1)
        problems.push(`an unknown setting set twice warned ${warnings.length} times (want 1)`);
    return problems;
}

/** The page shows where the gate cuts and nowhere else; a scene that cuts nothing stays opaque. */
async function checkCutOutScene(page, demoUrl) {
    await openDemo(page, demoUrl);
    const solidHasAlpha = await page.evaluate(canvasHasAlpha);
    await openDemo(page, new URL("cut-out.html", demoUrl).href);
    const cutHasAlpha = await page.evaluate(canvasHasAlpha);
    const pixels = await page.evaluate(countCutPixelsAfterNextFrame);

    const problems = [];
    if (solidHasAlpha || !cutHasAlpha)
        problems.push(`canvas alpha: ${solidHasAlpha} for a solid scene, ${cutHasAlpha} for a cut-out`);
    if (pixels.cut === 0 || pixels.kept === 0 || pixels.between > 0)
        problems.push(`the gate cut ${pixels.cut} pixels, kept ${pixels.kept}, half-cut ${pixels.between}`);
    if (pixels.tinted > 0)
        problems.push(`${pixels.tinted} pixels the gate cut still have colour, which would tint the page`);
    return problems;
}

/** In the page: waits for the next frame and counts its see-through and solid pixels. Every one:
 *  the preset draws thin lines, which a grid of points can miss. */
function countCutPixelsAfterNextFrame() {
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

            const counts = { cut: 0, kept: 0, between: 0, tinted: 0 };
            for (let i = 0; i < bytes.length; i += 4) {
                const alpha = bytes[i + 3];
                counts[alpha === 0 ? "cut" : alpha === 255 ? "kept" : "between"] += 1;
                if (alpha === 0 && bytes[i] + bytes[i + 1] + bytes[i + 2] > 0)
                    counts.tinted += 1;
            }
            done(counts);
        };
    });
}

/** In the page. */
function canvasHasAlpha() {
    return document.querySelector("canvas").getContext("webgl2").getContextAttributes().alpha;
}

/** In the page: swaps the demo's scene for one set to saturation 0 before it's ready, as
 *  window.mounted, and the one readCanvasAfterNextFrame reads. */
async function mountGreyScene(scene) {
    window.zebraPlayer.destroy();
    for (const canvas of document.querySelectorAll("canvas"))
        canvas.remove();

    const element = document.createElement("div");
    element.style.cssText = "width:320px;height:200px";
    document.body.prepend(element);
    window.mounted = ZebraPlayer.mount(element, scene);
    window.mounted.setValue("saturation-1", "saturation", 0);
    window.zebraPlayer = await window.mounted.ready;
}

/** The largest gap between red, green and blue at any point read: 0 for a grey picture. */
function widestColourSpread(points) {
    let widest = 0;
    for (let i = 0; i < points.length; i += 3) {
        const colour = points.slice(i, i + 3);
        widest = Math.max(widest, Math.max(...colour) - Math.min(...colour));
    }
    return widest;
}

function wait(milliseconds) {
    return new Promise((done) => setTimeout(done, milliseconds));
}
