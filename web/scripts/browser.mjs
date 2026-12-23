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
