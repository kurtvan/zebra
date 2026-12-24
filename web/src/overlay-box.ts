// A box of text over a scene's element: the debug overlay's numbers (debug/overlay.ts) and what
// the live preview leaves out (live.ts).

const BOX_STYLE = "position:absolute;left:0;z-index:2147483647;pointer-events:none;margin:0;" +
    "padding:4px 6px;max-width:100%;box-sizing:border-box;overflow:hidden;" +
    "background:rgb(0 0 0 / 0.7);";

/** Adds a box called `className` to `element`, in the corner `style` puts it. */
export function addOverlayBox(element: HTMLElement, className: string,
                              style: string): HTMLPreElement {
    const box = document.createElement("pre");
    box.className = className;
    box.style.cssText = BOX_STYLE + style;

    // The box sits in the element's corner only if the element is positioned.
    if (getComputedStyle(element).position === "static")
        element.style.position = "relative";
    element.append(box);
    return box;
}
