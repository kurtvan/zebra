// The entry point of the converter bundle Zebra runs in JavaScriptCore when it exports a scene for
// the web (src/io/macos/WebPresetConverter.mm): one global function, zebraConvertMilk.

import { convertMilkText } from "./milk-to-json.mjs";

// JavaScriptCore has no timers. The converter only uses them to yield, so running the callback
// as a microtask, which JavaScriptCore runs before control returns to Zebra, is enough.
globalThis.setTimeout ??= (callback, ...args) => {
    Promise.resolve().then(() => callback(...args));
    return 0;
};

/** Converts `milkText` and calls `finish(json, "")`, or `finish("", reason)` if it can't. */
globalThis.zebraConvertMilk = (milkText, finish) => {
    convertMilkText(milkText).then(
        (preset) => finish(JSON.stringify(preset), ""),
        (error) => finish("", String(error?.message ?? error)),
    );
};
