// The script tag's entry point. Two lines put a scene Zebra exported into any page:
//   <div data-zebra-scene="/zebra/my-scene/"></div>
//   <script src="/zebra/my-scene/zebra-player.js" defer></script>
// Each such element gets its scene once the page has loaded, so the page comes first. A page
// with two scenes loads the script twice (each folder has its own copy): only the first runs.
// data-zebra-sound="pointer" on the element has the scene follow the visitor's pointer.

import { mount } from "./mount.ts";
import type { SoundChoice } from "./audio/sound.ts";
import { Player } from "./player.ts";

declare global {
    interface Window {
        ZebraPlayer: { mount: typeof mount; start: typeof Player.start };
        zebraPlayer?: Player; //!< The first scene's player once it draws, for the page's buttons.
    }
}

const firstCopy = !window.ZebraPlayer;
if (firstCopy) {
    window.ZebraPlayer = { mount, start: (...args) => Player.start(...args) };
    whenPageIsIdle(mountTaggedElements);
}

/** Mounts the scene each [data-zebra-scene] element names, once: an element is marked as it
 *  is mounted. */
function mountTaggedElements(): void {
    const unmounted = "[data-zebra-scene]:not([data-zebra-mounted])";
    for (const element of document.querySelectorAll<HTMLElement>(unmounted)) {
        element.dataset.zebraMounted = "";
        const options = { sound: readSoundChoice(element) };
        const scene = mount(element, element.dataset.zebraScene ?? "", options);
        void scene.ready.then(shareFirstPlayer);
    }
}

/** The element's data-zebra-sound, if it names a sound the player knows. */
function readSoundChoice(element: HTMLElement): SoundChoice | undefined {
    const named = element.dataset.zebraSound;
    if (named === "pointer" || named === "beat")
        return named;

    if (named)
        console.warn(`Zebra player: data-zebra-sound="${named}" isn't a sound; try "pointer".`);
    return undefined;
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
