# Web player spike (#451)

Can a Zebra scene run as a small, polite, music-reactive page background? This spike built the smallest player that answers that (decisions on #450): JavaScript and WebGL 2, with Butterchurn for Milkdrop, a canvas plus one script tag. It lives in `web/`. The app is unchanged.

**Short answer: yes.** The whole player is **43 KB gzipped** (36 KB brotli), and almost all of that is Butterchurn. A scene's first frame comes about **150 ms** after the page loads on this Mac. Each frame costs about **2 ms of GPU time** at retina size. The three repo presets look the same in Butterchurn as in Zebra once one default is fixed.

## What was built

```
web/
  package.json, package-lock.json   butterchurn 2.6.7 (shipped); esbuild, typescript,
                                    milkdrop-preset-converter, puppeteer-core (build and measuring only)
  src/embed.ts        the script tag's entry: starts after the page's load event, once the page is idle
  src/player.ts       the frame loop: preset, then effect chain; pauses when hidden; reduced motion
  src/scene.ts        the hand-written export format (a stand-in for the show JSON)
  src/chain.ts        one pass after the preset: the Contrast step, then the image on top
  src/canvas-size.ts  canvas pixels: at most 1.5 per point, and fewer if frames run slow
  src/nodes/          milkdrop.ts (Butterchurn), contrast.ts (GLSL copied from the app), image.ts
  src/audio/          steady-beat.ts (the no-audio stand-in), live-sound.ts (mic, track)
  scripts/build.mjs   converts the repo's .milk presets, bundles the player, prints the sizes
  scripts/measure.mjs headless Chrome: timings, pause, reduced motion, sound buttons, screenshots
  demo/index.html     an example page with the scene as its background; compare.html shows one preset alone
```

The two lines a page needs, beside the exported folder (since #467; the spike used a canvas and
`data-scene`/`data-canvas` on the script tag):

```html
<div data-zebra-scene="/zebra/my-scene/"></div>
<script src="/zebra/my-scene/zebra-player.js" defer></script>
```

The page places and sizes the element (for a background: `position: fixed; inset: 0;
z-index: -1`); the scene fills it, pauses while it's scrolled out of view, and plays the folder's
`fallback.mp4` instead where there's no WebGL 2. A single-page app calls
`ZebraPlayer.mount(element, folderUrl)`, which returns `{ pause, resume, setValue, destroy, ready }`: call
`destroy()` when the component unmounts.

The page can change a node's setting as it plays: `setValue(nodeId, setting, value)`, with the
node's `id` from `scene.json` and the setting's name (an ISF shader's input name); a wire into that
setting still moves it as before. The page's value wins over the scene's, and in the live preview
below it stays through every edit in Zebra: a slider the page has set doesn't move the picture.

To see a scene on the page while editing it, switch on View > Live Web Preview in Zebra and take
both lines from Zebra instead of the exported folder, on a site served from the same Mac:

```html
<div data-zebra-scene="http://127.0.0.1:7480/live/"></div>
<script src="http://127.0.0.1:7480/live/zebra-player.js" defer></script>
```

The page follows each edit by itself: a slider's value is set in place, and anything more plays
the scene again without reloading the page (`web/src/live.ts`). A preset or video whose file didn't
change plays on. A note names what the player can't draw. If the port is taken Zebra uses one of
the next nine; Messages shows the address.

To have the scene follow the visitor's mouse or finger with no
permission prompt, add `data-zebra-sound="pointer"` to the element (or pass `{ sound: "pointer" }`
as `mount()`'s third argument). Speed is a low hum (bass), a sharp change of direction a burst of
noise (treble), and the pointer's height tilts between them; a still pointer is silence, and the
presets carry on on their own clock. The mic and track still replace it when chosen.

- **Audio.** Before any click the scene is silent: File > Export Scene for Web writes `"tempo": 0`. A scene with a tempo above 0 (the demo's) feeds the preset a made-up kick and tick at that tempo instead. "Use my mic" asks for the mic. "Play the track" plays a track that comes with the page (the demo uses `examples/timeline-render/beat.m4a`). Every source gives Butterchurn the same thing, a window of samples each frame. So no `AudioContext` exists until the first click, and the browser never warns about one.
- **Polite.** The loop stops while the tab is hidden. With `prefers-reduced-motion` it draws one still picture instead, and draws it again on resize and when the image arrives. The canvas uses at most 1.5 pixels per point, and drops to 75% and then 50% after a second of frames slower than 22 ms.
- **The effect.** `src/nodes/contrast.ts` holds the Contrast step, copied word for word from `def.shader` in `src/model/nodes/ContrastNode.cpp`. `chain.ts` wraps it the way `ChainShader()` in `src/engine/VideoChain.cpp` does. It compiles under GLSL ES 3.00 unchanged. Saturation's, Opacity's and LumaGate's steps use nothing WebGL 2 lacks (checked by reading them; only Contrast's was compiled here).

![The demo page, still frame with reduced motion: clock.milk, Contrast 1.4 and the image on top](images/2026-12-23-web-player-demo.png)

## Download size

From `npm run build`, minified (esbuild), gzip level 9 and brotli:

| Part | Minified | Gzipped | Brotli |
|---|---|---|---|
| `zebra-player.js` (player and Butterchurn, one file) | 197.1 KB | **42.6 KB** | **36.2 KB** |
| of which the player's own code | 9.3 KB | 3.7 KB | |
| one preset, `clock.json` | 2.4 KB | 0.7 KB | |

- Bundling Butterchurn's own `butterchurn.min.js` saves 3 KB gzipped over re-minifying its source. The build aliases to it.
- The repo's presets are tiny test presets. A real Milkdrop preset converts to roughly 5–40 KB of JSON, about a quarter of that gzipped, because each shader carries about 2 KB of conversion helpers. That's an estimate: only the repo's presets were converted.
- For comparison, the projectM-in-WebAssembly route on #450 was several MB.

## Time to first frame and frame time

From `npm run measure`: headless Chrome 158 on this Mac (an M1 Pro). It draws through **ANGLE on Metal, the real GPU**, not a software renderer. Viewport 1280×720 unless noted.

| | Page load | Player starts | Scene and preset fetched | First frame |
|---|---|---|---|---|
| Unthrottled, local server | 22–28 ms | 30–45 ms | 35–50 ms | **130–150 ms** (one run 386 ms; the very first run 1,176 ms) |
| 4× slower CPU and "Slow 4G" | 2,300 ms | 2,305 ms | 3,470 ms | **3,720 ms** |

- Between the fetch and the first frame (about 100 ms) Butterchurn builds its renderer and compiles its shaders. The 1.2 s first run looks like a cold Metal shader cache, which a first-time visitor would also pay.
- On Slow 4G, most of the time is round trips: the page, then the script, then `scene.json`, then the preset, then the image. Putting the preset inside the scene file would save one round trip (about 0.6 s on Slow 4G).
- The player starts only after the page's `load` event, so the page's own content never waits for it.

| Frame cost | Median | 95th percentile |
|---|---|---|
| JavaScript per frame (preset equations, sound, draw calls) | 1–2 ms | 3–4 ms |
| GPU per frame at 1280×720 (WebGL timer queries) | 0.65–0.8 ms | 0.9 ms |
| GPU per frame at 2160×1350 (1440×900 at 2× density, capped at 1.5) | 2.0 ms | 2.4–3.0 ms |

Checked by `measure.mjs` as well: a hidden tab draws **0 frames** a second. Reduced motion draws its still picture and then **no more frames**. The track button and the (fake) mic both reach the preset.

**What headless Chrome can tell:** load and first-frame times, JavaScript and GPU time per frame on this Mac's GPU, and whether the pause, reduced motion and sound wiring work. **What it can't tell:**
- Safari or iPhone numbers. Different engine, and Metal through WebKit, not ANGLE.
- Real phone speed. Chrome's CPU throttling slows JavaScript, not the GPU, and these test presets do little JavaScript per frame, so the throttled frame times barely moved.
- Smoothness as a person sees it: dropped frames, heat, battery.
- A real mic prompt.

These need the hand check below.

## Presets: Butterchurn compared with Zebra

Each repo preset (`tests/fixtures/presets/`: clock, red, feedback; `examples/` has none) rendered silent in Butterchurn (`demo/compare.html`, headless). Next to each is Zebra's own render from a sandboxed `--smoke --smoke-snapshots` run (`CFFIXED_USER_HOME` in a scratch folder). Both are caught at the same moment of the preset's clock (2.48 s). Zebra on the left, Butterchurn on the right:

![Rows: clock, red, feedback. Left Zebra (projectM), right Butterchurn](images/2026-12-23-web-player-presets.png)

- **red:** identical (255, 0, 0 everywhere).
- **feedback:** identical (black: it draws nothing and nothing is fed in).
- **clock:** the same spiral of wave trails, the same rotation, and the same red from `time` within a fraction of a second. Butterchurn's wave line is brighter and smoother. Zebra's smoke run hears the room through the default mic, and this Butterchurn render hears silence, so the wave differs a little.
- **None failed**, after one fix. Butterchurn draws motion vectors (`mv_a`) by default and projectM doesn't, so a preset that leaves `mv_a` out showed a grid of dots in Butterchurn. `build.mjs` now gives converted presets projectM's default. That's the only default that differs between the two engines' lists. Real presets written by MilkDrop set every value, so it mostly affects hand-written presets.

Three hand-written test presets prove the pipeline. They don't prove the catalogue. The real question is how many of the user's presets convert and look right: the HLSL-to-GLSL step is the likely place to fail. This spike didn't read the user's preset folders. A batch check is a follow-up.

## Converting presets

`milkdrop-preset-converter` 0.1.2 runs in Node as it is (its HLSL-to-GLSL step is `hlslparser-js`, compiled from C++ to JavaScript). `build.mjs` calls `convertPreset(text)` for each `.milk` file and writes Butterchurn's JSON. It's a build-time dependency only, so none of it reaches the page. The package is old (September 2018) and unmaintained, and Butterchurn itself (2.6.7, March 2019) is quiet too. Both are small enough to fork if needed. In the real build it would run when Zebra exports, not when the page loads. Zebra can't run JavaScript itself, so the export would either call Node or include the converter. A pre-converted preset pack doesn't help with our own presets.

**Later, on a real preset:** the converter's HLSL parser (hlslparser-js 0.1.1, run today) reads the second operator of a chain as a boolean and: `a*b*c` became `bvec3(a*b) && bvec3(c)`, so nearly every real preset's shaders failed to link and Butterchurn drew black. `scripts/hlsl-groups.mjs` brackets each chain before converting (`(a*b)*c`, the GetBlur macros written out too), and `presets.mjs` adds the `uniform` the converter leaves off a preset's own textures. A shader that still won't compile is swapped for projectM's fallback: no warp shader, or a plain composite. `npm run verify` plays every packed scene in headless Chrome and fails on WebGL errors, an unreplaced broken shader, an unsupported node, or a black or frozen canvas.

**Later, over 300 presets (#500):** a third of their shaders still fell back. The causes, all in how the converter's output differs from projectM's: `rad`, `ang` and `hue_shader` out of reach of the function the preset's code is put in (two thirds of the failures; Butterchurn's own `rad` and `ang` also measure differently from projectM's, so the converter passes projectM's), `%` between floats, globals that start at a uniform, global ints dropped, a macro naming a declared texture, and `sampler_fw_noisevol_hq`. `scripts/hlsl-fixes.mjs` and `scripts/glsl-fixes.mjs` repair them, with one preset per cause in `test/shaders/`. `npm run check-shaders -- <folder>` compiles a folder's shaders without drawing and groups the failures. A shader that writes to what it's given to read (`q25 = 1`, `texsize.xy = ...`) gets a copy to write to, as projectM gives it (`scripts/glsl-written-inputs.mjs`, #502). Still falling back: shaders projectM can't read either, such as `sampler_state` blocks.

## Things learnt the hard way

- **One canvas, one context.** Butterchurn calls `getContext("webgl2")` on our canvas and gets the context we already made. Our chain then copies its frame (`copyTexSubImage2D`) and draws over it. There's one canvas and no second upload.
- The canvas has no alpha, so the copy must go to an **RGB8** texture. RGBA8 is an invalid copy and gives black with only a console warning. `measure.mjs` now reports any WebGL error.
- **A preset's equations may hold a bare value** (`wave_1_init1=t`), which the converter writes without a semicolon, so Butterchurn couldn't load the preset at all and it stayed black (#504). `scripts/equation-fixes.mjs` ends such statements, and `npm run check-shaders` names presets whose equations don't parse. A preset that still can't be loaded stays black while the scene plays on, and says why: in the console, the debug overlay and the live preview's note.
- **Butterchurn leaves its sampler objects bound.** A mipmapped sampler on unit 1 made our image read as black. The chain unbinds samplers 0 and 1 before drawing. Butterchurn rebinds its own.
- Butterchurn is CommonJS. In an ES-module package, esbuild hands over `{ default: Butterchurn }` as the default import, and `milkdrop.ts` unwraps it.
- Butterchurn advances the preset's `time` by 1/(its frame-rate estimate). It stayed within 0.15 s of the real clock over 4 s.
- **Silence reads as 1** for a preset's `bass`, `mid` and `treb` (and their `_att`), from the first frame, as in projectM (#505; it was 0 for a while). Butterchurn alone reads 0 for some 18 s and then jumps to 1. projectM jumps too, but where silence meets sound: the first sound after silence reads some 250, and after sound stops it reads 0 for the better part of a minute (however long its long average takes to fade), then 1 in one frame. A page has many such changes (a pointer that rests, a paused track), so `src/draw/preset-levels.ts` eases both: a gap under 2 s still reads 0 as in Zebra, then the levels take 2 s to reach 1, and sound comes back about as loud as it left. Envelope nodes read 0 in silence, as in Zebra. The fallback clip is rendered in silence by projectM, so it agrees with the player.
- **Preset inputs:** Zebra's preset node takes pictures into its feedback, before its composite, on top, or as one of its textures. Butterchurn has no such inputs. "On top" is easy (it's our chain). The others need a patched Butterchurn: it's 190 KB of plain JavaScript, so patching is possible. *Later:* feedback needed no patch. Before each frame the player blends the picture into Butterchurn's last frame (`renderer.targetFrameBuffer`, flipped: Butterchurn keeps frames top-down), which the warp then moves, as projectM's feedback layer does in Zebra. Before-composite and texture inputs are still not drawn. A preset's own textures (`sampler_ruin`) read black, as in Zebra with no texture folder.

## Reading the show JSON directly

The show file (version 7) holds `scenes[].graph` with `nodes` (type, id, settings, `depths` for modulation) and `wires` (`from`, `to`, and `input` for a picture or `param` for a number). The player would:

1. **Export, not read the live show.** Paths in the show are absolute files on the Mac (a preset node's `path` is a `.milk` file, a video's a movie file). An export step in Zebra writes a folder: the scene's graph, each preset converted to Butterchurn JSON (inlined, to save a round trip), the media files copied and their paths made relative.
2. **`graph.ts`:** start at the Viewport and walk the picture wires back. Each node it knows becomes a step, as `RenderPlan` does in the app. A node it doesn't know passes its first picture input through, and the player logs which ones it skipped.
3. **Number wires become uniforms.** The app already keeps every wireable setting a uniform (#394), so the same shaders work with values set each frame.
4. **A parity test:** the supported node types listed in `web/` must match the app's settings for those types (`NodeDef::params`), and the player loads the fixture shows. That's the "test fails if a supported node changes" rule on #450.

Roughly: the export step is about 300 lines of C++, `graph.ts` about 200 lines, and each simple node 20–60 lines.

## Which nodes first

| First (a background needs them, and they're cheap) | Why |
|---|---|
| MilkdropPreset | Butterchurn does it; feedback and texture inputs later |
| VideoSource | a `<video muted loop playsinline>` as a texture plays on phones without a click; still images too |
| Contrast, Saturation, Opacity, LumaGate | their GLSL steps work under WebGL 2 as they are (Contrast compiled here, the rest checked by reading): one chain, as in the app |
| Viewport | the end of the walk |
| Lfo, Constant, Math | number wires keep the page moving with no audio |
| AudioIn, Band, Envelope | the analyser already gives the samples; this is what makes it music-reactive |

| Later | Why |
|---|---|
| FieldMath, Noise, Octaves, FieldSpace, Expression, DrawField, Raymarch | `field/FieldCompiler` already writes GLSL ES 3.00, so these port well, but they need the compiler in TypeScript or the shader exported |
| IsfShader | ISF is GLSL already and has web players; needs multipass buffers |
| Switcher, Threshold, Logic | small, once there are scenes to switch |
| Box, Light, Camera, Position | a 3D renderer to port: the biggest piece |
| Group | flatten it at export, as the engine already does |

Not for the web: Syphon sources and MIDI.

## Recommendation for the real build

1. **Keep this approach:** TypeScript, esbuild, Butterchurn as an npm dependency, and one canvas shared with Butterchurn. 43 KB gzipped meets "optimise for tininess" by a wide margin, and leaves room for the node set above while staying under about 60 KB.
2. **Next, the export step** in Zebra (graph JSON with inlined presets and copied media), with the converter run at export. Then `graph.ts` and the first-node table above, with a fixture-show test in `scripts/check.sh`.
3. **Move the effect steps to `shaders/`** (the #450 plan) before the second effect: the same text works on both sides.
4. **Batch-check the user's presets** through the converter and a headless render: one command that reports which fail. That's the real compatibility number.
5. **Fix startup round trips:** inline the preset in the export, and give the page a `<link rel="preload">` for the script and scene.

## Hand check (Safari, iPhone)

Serve the demo from this Mac:

```sh
cd web && npm ci && npm run build
python3 -m http.server 8080 --bind 0.0.0.0
```

1. **Safari on the Mac:** open http://localhost:8080/demo/index.html. It should move to the steady beat at once (the demo scenes set a tempo). Click **Play the track**: it follows the beat track. Reload and click **Use my mic**, say yes, and clap: it should follow the claps. Click **Follow my pointer** and sweep the mouse: the picture should swell with the sweep and settle about a third of a second after you stop; zigzag for a crackle of treble.
2. **Numbers in Safari:** Develop ▸ Show Web Inspector ▸ Console, after about 10 seconds:
   ```js
   performance.getEntriesByName("zebra-first-frame")[0].startTime   // ms to first frame
   (t => t[t.length >> 1])([...zebraPlayer.frameTimes].sort((a, b) => a - b))  // median JS ms per frame
   ```
3. **Switch tabs and back:** it should carry on where it was, without a jump.
4. **Reduce motion** (System Settings ▸ Accessibility ▸ Display ▸ Reduce motion) and reload: a still picture, with the zebra image over it.
5. **iPhone** (same Wi-Fi): open `http://<this Mac's IP>:8080/demo/index.html` (`ipconfig getifaddr en0` prints the IP). Check it moves smoothly and the phone doesn't get warm in a minute. Check that **Play the track** works. The **mic won't work** here: phones allow it only over HTTPS, and localhost counts as secure only on the Mac. For the numbers, connect the phone by cable and use Safari's Develop ▸ (the iPhone) ▸ the page, then run step 2's lines.

## Follow-ups

- The export step in Zebra, and `graph.ts` reading it (above).
- A batch preset check against the user's library.
- Preset inputs (feedback, before composite, textures) need a patched Butterchurn.
- Stereo: the player hands Butterchurn the same samples for left and right.
- `canvas-size.ts` reads a slow frame from the time between frames. On a 30 Hz display, or an iPhone in Low Power Mode (30 fps), it would scale down when it needn't. Measure GPU time instead, or detect the refresh rate.
- YouTube as a sound source stays parked (#450).
