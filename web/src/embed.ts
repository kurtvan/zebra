// The script tag's entry point. Two lines put a scene Zebra exported into any page:
//   <div data-zebra-scene="/zebra/my-scene/"></div>
//   <script src="/zebra/my-scene/zebra-player.js" defer></script>
// Each such element gets its scene once the page has loaded, so the page comes first.

import { mount } from "./mount.ts";
import { Player } from "./player.ts";

declare global {
    interface Window {
        ZebraPlayer: { mount: typeof mount; start: typeof Player.start };
        zebraPlayer?: Player; //!< The first scene's player once it draws, for the page's buttons.
    }
}

window.ZebraPlayer = { mount, start: (canvas, source) => Player.start(canvas, source) };
whenPageIsIdle(mountTaggedElements);

/** Mounts the scene each [data-zebra-scene] element names. */
function mountTaggedElements(): void {
    for (const element of document.querySelectorAll<HTMLElement>("[data-zebra-scene]")) {
        const scene = mount(element, element.dataset.zebraScene ?? "");
        void scene.ready.then(shareFirstPlayer);
    }
}

/** Lets the page's own buttons reach the first scene (to follow the mic, say). */
function shareFirstPlayer(player: Player | undefined): void {
    if (!player || window.zebraPlayer)
        return;

    window.zebraPlayer = player;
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
