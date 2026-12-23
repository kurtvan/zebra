// Measures the demo in headless Chrome: time to first frame, frame times, the pause and
// reduced-motion behaviour, and a screenshot of each preset for comparing with Zebra.
// Run after npm run build: npm run measure -- [screenshot folder]

import { createReadStream, existsSync, mkdirSync } from "node:fs";
import { createServer } from "node:http";
import path from "node:path";
import { fileURLToPath } from "node:url";
import puppeteer, { PredefinedNetworkConditions } from "puppeteer-core";

const CHROME = "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome";
const webFolder = path.dirname(path.dirname(fileURLToPath(import.meta.url)));
const shotsFolder = path.resolve(process.argv[2] ?? path.join(webFolder, "dist/shots"));
// When Zebra's smoke run (--smoke-cut-every 2) snapshots a scene: clock.milk's red there is
// 158/255, its time a quarter-second count, so 2.48 s.
const SNAPSHOT_SECONDS = 2.48;
const TYPES = { ".html": "text/html", ".js": "text/javascript", ".json": "application/json",
    ".svg": "image/svg+xml", ".m4a": "audio/mp4" };

const server = await serveWebFolder();
const origin = `http://127.0.0.1:${server.address().port}`;
const browser = await puppeteer.launch({ executablePath: CHROME, headless: true,
    // A fake mic (a beep) that's allowed without asking, and sound that may start on a click.
    args: ["--enable-gpu", "--ignore-gpu-blocklist", "--use-fake-device-for-media-stream",
        "--use-fake-ui-for-media-stream", "--autoplay-policy=user-gesture-required"] });

try {
    console.log("GPU:", await readRenderer());
    await measureStartup("unthrottled", {});
    await measureStartup("phone-like (4x slower CPU, Slow 4G)", { cpu: 4, network: "Slow 4G" });
    await measureGpuTime({ width: 1280, height: 720 });
    await measureGpuTime({ width: 1440, height: 900, deviceScaleFactor: 2 });
    await checkPauseAndStill();
    await checkSoundButtons();
    await screenshotPresets(["clock", "red", "feedback"]);
} finally {
    await browser.close();
    server.close();
}

/** Serves web/ over HTTP, as a page would be: modules and fetch need a real origin. */
function serveWebFolder() {
    const handler = (request, response) => {
        const urlPath = decodeURIComponent(new URL(request.url, "http://x").pathname);
        const file = path.join(webFolder, urlPath);
        const servable = file.startsWith(webFolder) && existsSync(file);
        if (!servable) {
            response.writeHead(404).end();
            return;
        }

        const type = TYPES[path.extname(file)] ?? "application/octet-stream";
        response.writeHead(200, { "Content-Type": type });
        createReadStream(file).pipe(response);
    };

    return new Promise((resolve) => {
        const server = createServer(handler);
        server.listen(0, "127.0.0.1", () => resolve(server));
    });
}

async function openPage(url, options = {}) {
    const { cpu = 1, network, reducedMotion = false } = options;
    const viewport = options.viewport ?? { width: 1280, height: 720 };
    const page = await browser.newPage();
    page.on("pageerror", (error) => console.log("  page error:", error.message));
    page.on("console", (message) => {
        if (message.text().includes("GL_"))
            console.log("  WebGL error:", message.text());
    });
    await page.setViewport(viewport);
    await page.emulateCPUThrottling(cpu);
    if (network)
        await page.emulateNetworkConditions(PredefinedNetworkConditions[network]);
    if (reducedMotion)
        await page.emulateMediaFeatures([{ name: "prefers-reduced-motion", value: "reduce" }]);

    await page.goto(url, { waitUntil: "load" });
    return page;
}

async function readRenderer() {
    const page = await browser.newPage();
    const renderer = await page.evaluate(() => {
        const gl = document.createElement("canvas").getContext("webgl2");
        const info = gl?.getExtension("WEBGL_debug_renderer_info");
        if (!gl)
            return "no WebGL 2";

        return gl.getParameter(info ? info.UNMASKED_RENDERER_WEBGL : gl.RENDERER);
    });
    await page.close();
    return renderer;
}

/** Load and first-frame times, then 5 s of frames: JS time per frame and the frame rate. */
async function measureStartup(label, conditions) {
    const page = await openPage(`${origin}/demo/index.html`, conditions);
    await page.waitForFunction(() => performance.getEntriesByName("zebra-first-frame").length > 0,
        { timeout: 60000 });
    await page.evaluate(() => new Promise((done) => setTimeout(done, 5000)));

    const result = await page.evaluate(() => {
        const navigation = performance.getEntriesByType("navigation")[0];
        const firstFrame = performance.getEntriesByName("zebra-first-frame")[0].startTime;
        const started = performance.getEntriesByName("zebra-start")[0].startTime;
        const loaded = performance.getEntriesByName("zebra-scene-loaded")[0].startTime;
        const times = [...window.zebraPlayer.frameTimes].sort((a, b) => a - b);
        const pick = (share) => times[Math.floor(share * (times.length - 1))];
        return { load: navigation.loadEventEnd, firstFrame, started, loaded, frames: times.length,
            median: pick(0.5), p95: pick(0.95), canvas: document.querySelector("canvas").width };
    });

    console.log(`${label}: page load ${ms(result.load)}, player starts ${ms(result.started)}, ` +
        `scene fetched ${ms(result.loaded)}, first frame ${ms(result.firstFrame)}, ` +
        `JS per frame median ${ms(result.median)} / p95 ${ms(result.p95)}, ` +
        `${result.frames} frames kept, canvas ${result.canvas} px wide`);
    await page.close();
}

/** GPU time per frame (preset and chain), from WebGL timer queries around each frame. */
async function measureGpuTime(viewport) {
    const page = await openPage(`${origin}/demo/index.html`, { viewport });
    await page.waitForFunction(() => window.zebraPlayer?.frameTimes.length > 30);
    await page.evaluate(timeEachFrameOnGpu);
    await page.evaluate(() => new Promise((done) => setTimeout(done, 3000)));

    const result = await page.evaluate(() => {
        const times = [...window.zebraGpuTimes].sort((a, b) => a - b);
        const pick = (share) => times[Math.floor(share * (times.length - 1))];
        const canvas = document.querySelector("canvas");
        return { median: pick(0.5), p95: pick(0.95), frames: times.length,
            canvas: `${canvas.width}x${canvas.height}` };
    });

    console.log(`GPU per frame at ${result.canvas}: median ${result.median.toFixed(2)} ms, ` +
        `p95 ${result.p95.toFixed(2)} ms (${result.frames} frames)`);
    await page.close();
}

/** In the page: wraps the player's private drawFrame in a timer query (measuring only). */
function timeEachFrameOnGpu() {
    const gl = document.querySelector("canvas").getContext("webgl2");
    const timer = gl.getExtension("EXT_disjoint_timer_query_webgl2");
    const player = window.zebraPlayer;
    const drawFrame = player.drawFrame.bind(player);
    const pending = [];
    window.zebraGpuTimes = [];

    player.drawFrame = (elapsed) => {
        const query = gl.createQuery();
        gl.beginQuery(timer.TIME_ELAPSED_EXT, query);
        drawFrame(elapsed);
        gl.endQuery(timer.TIME_ELAPSED_EXT);
        pending.push(query);

        while (pending.length && gl.getQueryParameter(pending[0], gl.QUERY_RESULT_AVAILABLE)) {
            const query = pending.shift();
            window.zebraGpuTimes.push(gl.getQueryParameter(query, gl.QUERY_RESULT) / 1e6);
            gl.deleteQuery(query);
        }
    };
}

/** The loop should stop while the tab is hidden, and draw one still picture with reduced motion. */
async function checkPauseAndStill() {
    const page = await openPage(`${origin}/demo/index.html`);
    await page.waitForFunction(() => window.zebraPlayer?.frameTimes.length > 30);
    const countFrames = () => page.evaluate(() => window.zebraPlayer.frameTimes.length);

    await page.evaluate(hidePage);
    const hiddenAt = await countFrames();
    await page.evaluate(() => new Promise((done) => setTimeout(done, 1000)));
    console.log(`hidden tab: ${(await countFrames()) - hiddenAt} frames drawn in 1 s (want 0)`);
    await page.close();

    const still = await openPage(`${origin}/demo/index.html`, { reducedMotion: true });
    await still.evaluate(() => new Promise((done) => setTimeout(done, 2000)));
    const stillFrames = await still.evaluate(() => window.zebraPlayer?.frameTimes.length);
    // 90 frames make a still picture: one at the start, one more when the image arrives.
    console.log(`reduced motion: ${stillFrames} frames after 2 s (want 180, then none)`);
    await still.screenshot({ path: path.join(shotsFolder, "demo-still.png") });
    await still.close();
}

/** Clicks each sound button and checks the preset now hears something other than silence. */
async function checkSoundButtons() {
    for (const button of ["#track", "#mic"]) {
        const page = await openPage(`${origin}/demo/index.html`);
        await page.waitForFunction(() => window.zebraPlayer);
        await page.click(button);
        await page.evaluate(() => new Promise((done) => setTimeout(done, 1500)));

        const heard = await page.evaluate(() => {
            const samples = window.zebraPlayer.sound.readSamples(0);
            return Math.max(...samples.map((sample) => Math.abs(sample - 128)));
        });
        console.log(`${button} button: loudest sample ${heard} of 127 (want more than 0)`);
        await page.close();
    }
}

/** Each preset alone and silent, at the moment Zebra's smoke snapshot catches it (see the doc). */
async function screenshotPresets(names) {
    mkdirSync(shotsFolder, { recursive: true });

    for (const name of names) {
        const page = await openPage(`${origin}/demo/compare.html?preset=${name}&size=640x360`);
        await page.waitForFunction(pauseWhenPlayedFor, { polling: "raf" }, SNAPSHOT_SECONDS);

        const canvas = await page.$("canvas");
        await canvas.screenshot({ path: path.join(shotsFolder, `butterchurn-${name}.png`) });
        await page.close();
    }

    console.log(`screenshots in ${shotsFolder}`);
}

/** Tells the page its tab is hidden, as switching tabs would. */
function hidePage() {
    Object.defineProperty(document, "hidden", { configurable: true, get: () => true });
    document.dispatchEvent(new Event("visibilitychange"));
}

/** In the page: once the scene has played `seconds`, hides the tab so the frame stays put.
 * Repeats hidePage because Puppeteer sends only this function to the page. */
function pauseWhenPlayedFor(seconds) {
    if (!(window.zebraPlayer?.seconds >= seconds))
        return false;

    Object.defineProperty(document, "hidden", { configurable: true, get: () => true });
    document.dispatchEvent(new Event("visibilitychange"));
    return true;
}

function ms(value) {
    return `${Math.round(value)} ms`;
}
