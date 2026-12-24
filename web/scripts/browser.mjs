// Headless Chrome on a local server for web/, shared by measure.mjs and verify.mjs: the
// installed Chrome drawing with this Mac's GPU, with a fake mic that's allowed without asking.

import { createReadStream, existsSync } from "node:fs";
import { createServer } from "node:http";
import path from "node:path";
import { fileURLToPath } from "node:url";
import puppeteer from "puppeteer-core";

const CHROME = "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome";
export const webFolder = path.dirname(path.dirname(fileURLToPath(import.meta.url)));

const TYPES = { ".html": "text/html", ".js": "text/javascript", ".json": "application/json",
    ".svg": "image/svg+xml", ".m4a": "audio/mp4", ".png": "image/png", ".mp4": "video/mp4",
    ".jpg": "image/jpeg", ".jpeg": "image/jpeg", ".fs": "text/plain" };

/** Serves web/ over HTTP on a free port, as a page would be: fetch needs a real origin. */
export function serveWebFolder() {
    const handler = (request, response) => {
        const urlPath = decodeURIComponent(new URL(request.url, "http://x").pathname);
        const file = path.join(webFolder, urlPath);
        const servable = file.startsWith(webFolder) && existsSync(file);
        if (!servable) {
            response.writeHead(404).end();
            return;
        }

        const type = TYPES[path.extname(file).toLowerCase()] ?? "application/octet-stream";
        response.writeHead(200, { "Content-Type": type });
        createReadStream(file).pipe(response);
    };

    return new Promise((resolve) => {
        const server = createServer(handler);
        server.listen(0, "127.0.0.1", () => resolve(server));
    });
}

/** The server's address, for page URLs. */
export function originOf(server) {
    return `http://127.0.0.1:${server.address().port}`;
}

/** Starts headless Chrome on the real GPU, with a fake mic (a beep) that's allowed without
 *  asking. `soundNeedsClick`: sound may start only on a click, as on a visitor's first visit
 *  (but then muted video can't start by itself either). */
export function launchChrome({ soundNeedsClick = false } = {}) {
    const args = ["--enable-gpu", "--ignore-gpu-blocklist", "--use-fake-device-for-media-stream",
        "--use-fake-ui-for-media-stream"];
    if (soundNeedsClick)
        args.push("--autoplay-policy=user-gesture-required");

    return puppeteer.launch({ executablePath: CHROME, headless: true, args });
}

/** In the page: waits for the next frame and reads a 8 × 8 grid of its colours, and their
 *  alphas. */
export function readCanvasAfterNextFrame() {
    const player = window.zebraPlayer;
    const gl = document.querySelector("canvas").getContext("webgl2");
    const drawFrame = player.drawFrame.bind(player);

    return new Promise((done) => {
        player.drawFrame = (elapsed) => {
            drawFrame(elapsed);
            player.drawFrame = drawFrame;
            const points = [];
            const alphas = [];
            const pixel = new Uint8Array(4);
            for (let row = 0; row < 8; ++row) {
                for (let column = 0; column < 8; ++column) {
                    const x = Math.floor((column + 0.5) * gl.drawingBufferWidth / 8);
                    const y = Math.floor((row + 0.5) * gl.drawingBufferHeight / 8);
                    gl.readPixels(x, y, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, pixel);
                    points.push(pixel[0], pixel[1], pixel[2]);
                    alphas.push(pixel[3]);
                }
            }
            done({ points, alphas, unsupported: [...player.unsupported] });
        };
    });
}
