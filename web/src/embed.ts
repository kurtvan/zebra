// The script tag's entry point: <script src="zebra-player.js" data-scene="my-scene/"
// data-canvas="#background" defer>, where my-scene/ is a folder Zebra exported. Starts once
// the page has loaded, so the page comes first.

import { Player } from "./player.ts";

declare global {
    interface Window {
        ZebraPlayer: typeof Player;
        zebraPlayer?: Player; //!< The player the script tag started, for the page's buttons.
    }
}

window.ZebraPlayer = Player;

const tag = document.currentScript as HTMLScriptElement | null;
const sceneUrl = tag?.dataset.scene;

if (sceneUrl)
    whenPageIsIdle(() => startFromTag(sceneUrl, tag.dataset.canvas ?? "canvas"));

async function startFromTag(scene: string, canvasSelector: string): Promise<void> {
    const canvas = document.querySelector<HTMLCanvasElement>(canvasSelector);
    if (!canvas)
        throw new Error(`Zebra player: no canvas matches "${canvasSelector}".`);

    window.zebraPlayer = await Player.start(canvas, scene);
    window.dispatchEvent(new CustomEvent("zebraplayerready"));
}

/** Runs `start` after the page's load event, when the browser has a moment to spare. */
function whenPageIsIdle(start: () => void): void {
    const startWhenIdle = () => {
        const idle = window.requestIdleCallback ?? ((run: () => void) => setTimeout(run, 1));
        idle(start, { timeout: 500 });
    };

    if (document.readyState === "complete")
        startWhenIdle();
    else
        window.addEventListener("load", startWhenIdle, { once: true });
}
