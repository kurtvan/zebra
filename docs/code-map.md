# Code map

How Zebra's code fits together, in plain words. Read this first, then the code it points at. It describes `main` as of 2026-12-02. When you move or rename something it names, update it here too.

## 1. What Zebra is

Zebra is a live visuals app for macOS. A **show** (a `Performance`) holds up to 128 **scenes**. Each scene is a **node graph** whose wires end in one **Viewport** node: what reaches the Viewport is what the audience sees. The pictures come from MilkDrop presets (rendered by projectM), video files and Syphon feeds, ISF shaders and simple 3D (boxes, spheres, planes, tori, lights, cameras). Number wires from LFOs, Envelopes and maths nodes move any setting (**modulation**), and the audio input drives presets and Envelopes. **Fields** (a number at every point in space) and an audio **timeline** are the newest parts and are only half built.

The program is C++20 with a little Objective-C++ (`.mm`) for macOS APIs. The UI is Dear ImGui with imgui-node-editor; windows, GL contexts and audio come from SDL2. projectM is built from a pinned submodule with our patches applied (`third_party/patches/`, `cmake/ProjectMPatched.cmake`).

## 2. The layers

Each folder in `src/` is one or two static libraries in `src/CMakeLists.txt`. The rule of thumb: the lower a layer, the less it may know. `model` has no GL, no ImGui, no threads and no devices, so tests can run all of it.

```
common ◄── isf ◄── model ◄── scene3d ◄── engine ◄──┐
                     ▲                              │
                     ├── io ◄── library             ├── app (the zebra executable)
common, io, isf ◄── thumbnails ─────────────────────┘
graphview ◄── app (and tools/node_prototype); only its drawing part uses another, common
```
An arrow points at what a layer may use. `app` has two roles with different rules (see `app/` below): its **composition root** (the `App` class, `App*.cpp`) wires the low-level pieces together, while its **UI code** may use only the high-level APIs.

### `src/common/` (`gv_common`)
Small helpers every layer can use. `FileStatus` (whether a file is there and when it was saved, asked in the background so a slow drive never stalls the app), `log.hpp` (thread-safe log file), `paths.hpp` (Application Support and Logs folders, and the scratch root smoke runs use), `SpscRingBuffer.hpp` (the lock-free queue the audio input writes into), `FitRect.hpp` (letterboxing), `FolderMigration` (copies the old "Govtech Visualizer" folders on first launch), `memory`, `ThumbnailVisible.hpp`. Depends on nothing else in `src/`.
- **The profiler** (`Profiler.hpp`): `GV_ZONE("Lane: draw")` names a stage until the end of its scope; `profiler::RunInZone(name, step)` does the same for one line of a step list. Zones cost one relaxed atomic load while no trace records. While one does, each thread's finished zones go into its own lock-free `ZoneRing` (made on its first zone; `NameThisThread` names it), and they are mirrored as os_signpost intervals while Instruments records. Audio callbacks use a track made ahead of time (`MakeTrack`), since they must not allocate. `TraceExport.hpp` writes a Chrome trace JSON that ui.perfetto.dev opens: one track per thread and per GL context. GPU zones are the separate `gv_profiler_gl` library (`GpuTimer.hpp`): a pool of `GL_TIME_ELAPSED` queries per context, read frames later and never waited for. Apple's GL has no GPU timestamps, so GPU zones don't nest, and each is placed when it was sent or when the one before it ended (`GpuTrack`). Lanes record their existing live-frame timer on a `GpuTrack` instead.
- `metrics/`: always-on performance counters. `Metrics.hpp` is what every layer reports to from any thread: live GL objects by type (counted by the wrappers in `GlObjects.hpp`, e.g. `gl::GenTextures`, which our code uses instead of the bare `gl*` calls), `Gauge`s (cache sizes, GPU ms; projectM's textures, framebuffers and programs, read each frame through `engine/ProjectmGlGauges.hpp`), events (engine syncs, the editor's missed display refreshes by cause, lane frames shown twice or never), `Latency`s (p50 and p95 of a delay; `RecentMedianMs` for code that acts on one) and the live scene's costliest nodes (`ReportCostliestNodes`). `LatencyLedger.hpp` is the pure latency bookkeeping: an input or MIDI cut to the frame that showed it, and the age of the modulation, audio and lane frame each new output frame shows, with the audio's split into stages (`AudioStages`: to the tick, to the lane, lane draw, to the output, to the swap, to the screen) (stamped in `Engine::Tick` and `Lane::HandOffFrame`, read with `Engine::PresentedFrameTimes`). `FrameClock.hpp` is the one frame-done hook the editor window and each lane call; the window's frames are timed by when they reach the screen. The editor window's GPU ms come from the profiler's `GpuTimer` through its result sink (`SendResultsTo`, which times zones even while no trace records); each lane's from its live-frame timer. Threads are named by `profiler::NameThisThread`. `MetricsSampler` runs its own thread: once a second it reads them, plus CPU per thread and GPU use from macOS (`SystemStats`), writes `--perf-metrics` JSON lines and logs a `perf:` line every 5 s (with latencies as p50/p95 and missed refreshes). `FrameStats` and `MetricsSample` are the pure maths and text forms.

### `src/model/` (`gv_model`)
What a show *is*, and every rule about it. Pure data and pure functions.
- `Performance.hpp`: `Performance` (name, `Canvas`, `scenes`, `timeline`), `Scene` (id, name, `graph`, `BeatHit`, MIDI `cc20Value`, and derived `entries`), and `kCurrentFormatVersion`.
- `Graph.hpp` (536 lines) / `Graph.cpp` (583): `NodeType`, `PortKind`, each node type's `...Params` struct, `Node`, `Wire`, `Graph`; a node's outputs (`Outputs`, `OutputKind`, `SignalKey`); `ValidateGraph`; the pure edits (`AddNode`, `Connect`, `Disconnect`, `DuplicateNodes`, `FollowWires`).
- `nodes/NodeDef.hpp` (277): `NodeDef`, everything the model knows about one node type (ports, params, validation, JSON, effect shader), and `ParamDef`, one slider that Number wires can move. Also `EvaluateSignals`, `Modulate` and `ModulatedNode`. One file per type: `nodes/<Type>Node.cpp`.
- Show files, in four parts:
  - `PerformanceJson.cpp` (428): the whole show in the current format (canvas, scenes, beat hits, the timeline), `ParsePerformance`, `LoadPerformance`, `SerializePerformance`, `SavePerformance` and `BackupOlderFormat`.
  - `GraphJson.cpp` (241): one scene's nodes and wires; also the helpers node definitions share (`ReadField` and friends are in `nodes/NodeJson.hpp`).
  - `FormatMigrations.cpp` (200): older formats brought up to date, one function per format step (`ConvertClassicScenesToGraphs` for 1–2, `MovePoolVideosIntoNodes` for 2–6, `WireUpAudioInScenes` for 1–3), plus reading the fields only old files have (classic scenes, the video pool).
  - `PerformanceValidation.cpp` (217): `Validate` (whole-show rules), `CheckFiles` (missing files, with `MissingFiles.cpp`) and `FollowSceneWires` (a graph that breaks a rule loads unwired), with their messages.
  - `MissingFiles.cpp`: which files a scene's nodes draw from (`PictureFileOf`), which aren't there (`CheckSceneFiles` fills in `Graph::missingFiles` and `Scene::missingFiles`), and whether a node's picture needs one of them (`DrawsFromMissingFile`).
  - `BuiltInShaderPath.cpp`: Zebra's own shaders are saved by name (`builtin:<file>`), and older shows' full paths into another build find this app's copy.
- **Groups** (`Groups.hpp`): the Group node (`nodes/GroupNode.cpp`, its `GroupParams` hold an inner `Graph` in a `Boxed`, and its pins and sliders), grouping and ungrouping (`GroupEdits.cpp`: `GroupNodes`, `UngroupNode`), and the flat graph (`GroupFlatten.cpp`: `Flatten` lays every group's nodes out, wired through its pins). `ValidateGraph` and `EvaluateSignals` work on the flat graph, so the rest of the model needn't know about groups.
- `Document.hpp`: the open show with its file path, unsaved state and undo history. `TryEditGraph` is the one gate for graph edits.
- `EditKind.hpp`: `IsValueOnlyEdit` tells a slider drag (only setting values changed) from a structural edit; the app sends the engine only the values for the first (`App::SyncEngine`) and a full sync when the drag ends.
- `PicturePlacement.hpp`: where a Place picture node's settings put its picture on the frame. `PictureDrag.hpp`: the same backwards, from dragging the picture to its settings, for the editor view, jumping to the lines of `PictureSnap.hpp`. `PicturesOnFrame.hpp`: which placed pictures are on the output, back to front, and which one a click picks. A node says it can be dragged, and how, in `NodeDef::onFrame`.
- `Timeline.hpp`: audio tracks, clips and scene cues, their edits, the mix, and which scene the cues show when. `Arrange.hpp`: the canvas's auto-layout. `NodeList.hpp`: the Nodes pane's rows. `LegacyScene.hpp`: format 1–2 "classic" scenes, used only while loading.
- `WebExport.hpp`: export for web. `PlanSceneExportForWeb` lists what one scene's folder for the web player holds (scene.json with the nodes feeding the Viewport, groups laid out; media files renamed under `media/`), or refuses a scene the web player can't fully play; `WriteWebExport` writes it, and `WebExportFolder.hpp`'s `FinishWebFolder` makes it ready to upload (each preset's browser JSON beside its .milk, `zebra-player.js`, `embed.html` with the two lines to paste), through a converter the app hands it. Pictures go through a picture writer the app hands it too, and `WebImage.hpp` holds their limits (longest side 1920 px, JPEG quality 0.82). `kWebPlayerNodeTypes` is the one list of node types the web player draws, `kWebPlayerIgnoredInputs` the inputs of those it ignores.
- `LivePreview.hpp`: the live web preview's scene. `PlanLiveScene` lays the edited scene out as an export but leaves its files where they are; `CompareLiveScenes` tells an edit the player follows by setting values from one it rebuilds for; `LiveFeed` numbers the versions and writes the events for each; `ResolveLivePath` is the allow-list of what may be served.
- May depend on: `common`, `isf` (the pure header parser, for ISF shader nodes) and nlohmann/json. **No GL, no ImGui, no SDL.**

### `src/isf/` (`gv_isf` and `gv_isf_gl`)
ISF shader files. `IsfHeader.cpp` (361) parses the JSON header and rewrites the GLSL for our GL 3.3 core context; `IsfSize.cpp` works out pass sizes like `$WIDTH/2`. Both are pure (`gv_isf`). `IsfProgram` compiles and draws one pass and `IsfBuffers` keeps a shader's persistent buffers between frames; those need GL (`gv_isf_gl`). Depends only on `common`.

### `src/scene3d/` (`gv_scene3d` and `gv_scene3d_gl`)
The 3D objects a Camera node sees. `Scene3d.hpp` describes them without drawing: what each one is, its settings and where it is. `Geometry.hpp` is the camera's maths, `Flight.hpp` the course a flying camera takes (the Raymarch node flies with it too), `Aim.hpp` turns a level view towards a target and `ObjectMiddle.hpp` finds that target (the Camera's **Look at**, a target input: `NodeDef::targetInputs`, numbered from `kFirstTargetInput`), and `Meshes.hpp` each object's triangles, built at size one (a detail setting alone rebuilds a mesh; the vertex shader applies radius and size). All of these are pure and tested. Transform, Join objects and Material nodes hand objects on: `SceneOf` composes the transforms on each object's way to the Camera and gives it the Material nearest to it (`model/SceneObjects.hpp` says which nodes those are). `MaterialUniforms.hpp` is what a Material does to a surface, in GLSL. The pictures Materials show are paths of their own in the plan (`CameraStep::images`); `VideoChain` draws each once a frame, before the Camera. `CameraRenderer.cpp` (260) draws them in passes on a lane's GL context: first the ones made of triangles, then `FieldSurfacesPass` finds the ones made by fields (**Field shape**, **Field ground**) by marching a ray per pixel, stopping at the triangles' depth, then the particles. `FieldSurfaces.*` writes that marching, shadow and colour code as shader text for any set of field objects, and works out their numbers; it's pure, points are measured from the camera, and `SurfaceUniforms.*` sets the uniforms, so any other renderer (the Raymarch node, a ray-traced camera) can march the same way. `Lighting.*` is the light and fog both passes share. Depends on `model` and `field` (its compiler, hashing and noise).
- **Particles:** `ParticleLedger` (pure) says which of a Particles node's dots are alive: when, where and how fast each starts, how long it lives, and its slot in a ring of the GPU's buffers, the oldest making way at the cap. A field wired into Where is read on the CPU at each place tried, in the scene: its number is the chance, with a limit on tries for each particle and on reads for each frame. `EmitSurface` (pure) spreads their starts by area over the triangles of the objects wired into Emit from. A burst starts for each rise of the Burst wire since the last frame drawn, those in ticks the lane missed included (`scene3d::EarlierSignals`). `ParticleSystem` moves them on the GPU once a frame (`ParticleMoveShader`: a vertex shader whose results are kept, by transform feedback). A field wired into Push has a shader of its own, compiled with the plan and kept by its text; `ParticlePush` (pure) writes the GLSL that turns the field's slope, where a dot is in the scene, into a push downhill or a swirl. `ParticlesPass` draws them after the solid objects, adding their light up in half floats and then bringing it gently towards white. The systems are kept per loaded scene, by node id (`engine::IsfNodeBuffers::particles`), so every Camera of a scene shares them and a cut starts them fresh.

### `src/field/` (`gv_field`)
Fields compiled to shader code. `FieldCompiler.hpp/.cpp` (about 430 lines together): `Compile(graph, node)` walks the Field wires and lists each node's maths once as steps. `FunctionGlsl` writes them as one GLSL ES 3.00 function `vec4 f(vec3 p)`, with the value in `.x` and the exact gradient in `.yzw` (dual numbers). `Prelude()` holds the shared helpers. `UniformValues` gives each frame's setting values, so moving a slider never recompiles. `Evaluate` does the same maths on the CPU, `Bound` says how far a field can be trusted as a distance (for marching), and `PeriodOf` (`FieldPeriod.cpp`) how far it goes before it repeats. `FieldNoise.hpp/.cpp`: value and gradient noise, 2D and 3D, as prelude GLSL and its CPU twin; integer hashing (no `sin`), so a seed looks the same on every GPU. `FieldOctaves.hpp/.cpp`: a field layered at finer scales. `FieldCells.hpp/.cpp`: the Cells node's fields (Voronoi and jittered grids): one search for the nearest point, shared by its outputs, and a second for the nearest edge. `FieldDistance.hpp/.cpp`: the distance shapes (Sphere, Box, Cylinder, Plane), each the exact distance to its surface. `FieldSpace.hpp/.cpp`: the space operations (Move, Rotate, Scale, Offset by field, Repeat, Make periodic, Polar): the input field looked up at a moved position, its gradient pulled back through the move's Jacobian (the `FieldSpace` node, `model/nodes/FieldSpaceNode.cpp`). `FieldExpression.hpp/.cpp`: reads the Expression node's formula into terms (`ParseExpression`); the compiler turns each term into the steps Field maths nodes would make. Pure: no GL. Depends on `model`. Draw field and Raymarch draw fields as pictures (`engine/` below).

### `src/engine/` (`gv_engine`)
Turns scenes into pictures, live, on worker threads. Depends on `model`, `isf_gl`, `scene3d_gl`, projectM, SDL and GL. It does **not** know about ImGui or devices: video frames come in through `VideoProvider`, audio as samples passed to `Tick`.
- `Engine.hpp` (529): the conductor. Called only on the main thread. Its private section is grouped by the file that implements each part:
  - `Engine.cpp` (360): start and shutdown, render settings, triggers (`Trigger`, `TriggerItem`, `ResetShader`) and `Present`, which mixes both presets of a fade (`PresentFade`).
  - `EnginePerformance.cpp` (481): `LoadPerformance` and `UpdatePerformance` (matching edited scenes, re-planning or re-preparing them), pre-warming, plans (`PlanFor`), reloading saved ISF files.
  - `EngineTick.cpp` (302): `Tick` step by step, running the pool's commands on lanes (`RunPoolCommands`), lane events and the end of a handover.
  - `EngineAudio.cpp` (234): signals (`SignalInputsNow`), input audio and its level, every scene's Bands and Envelopes (`FeedAudioToScenes`), beat hits and what each preset hears (`HeardAudioNow`).
  - `EngineSwitchers.cpp` (625): stepping the live scene's preset and video switchers, skipping inputs whose files are missing, holding an input (`ToggleSwitcherHold`), fades between presets (`StartFade`, `FollowFade`) and between videos and other pictures (`AddFadeSignals`), the live program (`CompileLiveProgram`), and which videos play, wait or stay ready (`VideoNeedsNow`).
  - `EngineLostFiles.cpp`: a file that goes away while it's on screen stays there from memory, and counts as missing once the scene stops showing it.
  - `EngineNodeCosts.cpp`: what each node of the live scene costs (`NodeCosts`), its videos' decoding and upload, the costliest nodes for the metrics and the heavy-scene warning.
  - `EngineStatus.cpp` (215): frame-time measurements, held frames, and what the UI reads (`Scene`, `NodeError`, `GetStats`).
  - `EngineShared.hpp`: the log category and helpers only those files share.
- `RenderPlan.hpp` / `.cpp` (371): compiles a graph into what a lane draws (`CompileProgram`, `LanePlanOf`). Pure.
- `ScenePool.cpp` (470): decides which scenes are prepared on which lane and when the live scene switches. Pure scheduling, no GL or threads.
- `Lane.hpp` / `Lane.cpp` (528 / 418): one worker thread with its own GL context, hosting projectM instances. `Lane.cpp` is the jobs the engine queues and the job loop (`RunJobLoop`). Beside it: `LanePrepare.cpp` (385) loads and warms up a scene's presets (`PrepareSceneInstance`), rechains and releases them, and applies render size and frame rate; `LaneTick.cpp` (223) feeds every preset its audio and draws and publishes the live frame (`DrawLiveFrame`); `LaneDraw.cpp` (400) draws chains of presets, their video branches and feeds, pictures and effect steps, and owns the render targets; `LaneTextures.cpp` (179) draws video into a preset's own images; `LaneShaders.cpp` (125) is the ISF and field shader cache. `NodeCostMeter` times each plan step of one live frame in 30 on its own GPU zone, plus the lane thread's CPU time; `NodeCosts` (pure) says which nodes a step stands for and averages and ranks their costs. `LaneShared.hpp` (104) holds what they share.
- `VideoChain.cpp`: the shader that runs built-in effects (Contrast, Saturation…) and ISF passes. An ISF shader's image inputs after its first each have their own path (`ImageBranches`), drawn first into targets borrowed from a `TargetStack.*`. A preset feeding one is a step of the scene's chain, rendered before it (`AddPresetFrame`).
- `PictureBlender.*`: draws a Blend's two pictures as one, and says what see-through ones do. Its modes are one list, `model/nodes/BlendNode.cpp`. B has a path of its own, as an ISF shader's second input does.
- `PicturePlacer.*`: draws a Place picture node: its input moved, scaled, turned and cropped, see-through all round it. The maths from its settings to a rectangle and its corners is `model/PicturePlacement.*` (pure).
- `PictureMixer.*`: the shader that mixes the two lanes' frames while a switcher fades between presets. A fade between videos or other pictures is a `BlendStep` of the live lane's plan (`isFade`).
- `FinishedFrames.*`: the three textures finished frames travel in to the output window's thread, so neither side waits for the other.
- `FullScreenShader.*`: compiles the shaders that cover a whole picture.
- `ImageFile.*`: decodes an Image node's file (stb_image), shrinking photos over 4096 px, and places it on the canvas for each fit (pure). `ImageTextures.*`: those pictures as textures, one per file, decoded on a thread of their own and shared by every lane; `VideoChain` draws them.
- `TextFont.*`: a Text node's font file (stb_truetype), read once; Fira Mono while it has none. `TextMask.*`: its letters drawn into one coverage mask, a row per line, and where those rows go on the frame, as CSS lays out font-size and line-height. Both pure.
- `TextPicture.*`: one Text node's letters on a lane as a texture, and when they're drawn again: new words or a new font at once, a new size once it has settled. A scene's are drawn while it's prepared, so they're on its first frame. `VideoChain` draws the lines.
- `PictureSources.*` (pure): which node of the live scene draws each node's own picture: itself, for a switcher the input that passes, for the Viewport the finished frame. `StepPictures.*`: copies the node pictures the canvas asked for, small, out of the live frame while a lane draws it, before a later step draws over them (`VideoChain::CopyStepPictures`, `Lane::DrawTopPreset`). `NodePictures.*`: the asks, and every node's last picture, shared by the lanes and the app; a copy is shown once its fence is signalled, so nobody waits. `EngineNodePictures.cpp` is the Engine's side.
- `FieldPicture.*`: draws a Draw field's or Raymarch's field as a picture on a lane (its shaders, its smaller picture, how far a Raymarch has flown). `FieldTerrain.*`: the Raymarch shader, which lights the ground a Height field makes (the marching is `scene3d/FieldSurfaces`'), and its camera and sun as pure maths, so tests follow the same rays on the CPU.
- `EngineClock.hpp`, `PresetClock.hpp`: time (section 3). `BeatHit`, `BeatGrid.hpp`: MIDI-clock timing. `SwitcherClock`: which input a switcher shows, which is next and when, the one a click holds, and how far a fade is; everything that shows a switcher reads its `SwitcherState`.
- `SceneAudio`, `BandFilter`, `EnvelopeFollower`: a scene's audio nodes (Bands, Envelopes, Beats). Pure.
- `BeatTracker`: a Beat node's listening; one tracker feeds its Pulse, Phase and Tempo outputs. `AudioSpectrum` is the engine's one FFT (Accelerate); `OnsetTempo` guesses the tempo and the beats' phase from the last 6 s of spectral flux by autocorrelation, preferring the last tempo it locked on to, and the tracker locks once its guesses agree; before the first lock, each kick-band onset is a beat, and after losing the beat (a breakdown) it keeps the last tempo's beats going until it relocks. `BeatPulse` turns where the beat is into a pulse or a tempo from 0 to 1, and works out how early to fire: the node's own lead, or the measured audio latency (`Engine::SetAudioLatency`, fed by `AppLatency.cpp` from `Latency::RecentMedianMs`). Pure.
- `LfoBeatCounter`: the beats each LFO with a Beat's Tempo wired in has counted (one per scene, `Engine::CountLfoBeats`), by the tempo each tick or on the Beat's Phase wired in; the LFOs read them in `SignalInputs::levels`. Pure.
- `SmoothGlides`: where each Smooth node of the live scene has got to (`Engine::AdvanceSmoothGlides`, at the end of each tick); the nodes read it in `SignalInputs::glides`. A scene going live starts on its inputs. Pure.
- `SpeedPlaces`: the same for where each Speed node has got to (`Engine::AdvanceSpeedPlaces`, right after the audio, so Start again takes on the same tick). Both keep their states in a `LiveNodeStates`.
- `TimelinePlayer`: the timeline's transport and mix. `Measurements`: frame times per scene entry. `FileWatcher`: notices saved ISF files.
- `VideoRender`: renders a show to video offline. Its own `Engine` on a stepped clock, one waited-for frame per tick, from any point on the timeline; frames are read back through two pixel buffers a frame late, so the GPU never stalls. Its videos play against its clock (`ClockSeconds()`), so every rendered frame shows exactly the right video frame.

### `src/io/` (`gv_io`)
Devices and media files. Interfaces live in `io/*.hpp`; macOS code lives in `io/macos/*.mm` and SDL code in `io/sdl/`.
- `AudioInput` (SDL capture into the ring buffer, in 256-frame buffers; `PlayTestBeat` feeds `TestBeat.hpp`'s made-up kick through the same callback in its place for `--smoke-audio`, so smoke runs measure audio latency), `AudioOutput` (SDL playback for the timeline), `MidiInput` (CoreMIDI: CC 20 scene triggers and MIDI clock).
- `VideoSource` (file via AVFoundation, or Syphon), turned into GL textures; `VideoFrames` (small CPU-decoded frames for previews); `VideoProbe` (a video's length).
- Frame-exact video for renders: `SteppedVideoSource.mm` is a file `VideoSource` that plays against a given clock instead of the wall clock (`CreateSteppedVideoSource`). `VideoPlayhead` works out where it is (start, speed, pause, loop, restart; pure), and `VideoFrameReader` (AVAssetReader) decodes exactly the frame showing at that time. Live playback keeps AVPlayer (`FileVideoSource.mm`).
- `AudioFile` (decode a whole file) and `AudioClipCache` (the timeline's decoded clips, on a background thread).
- `VideoWriter` (AVAssetWriter): writes an MP4, H.264 or HEVC with AAC sound, for File > Render Video….
- `LivePreviewServer`: the live web preview's HTTP server on plain sockets: serves the scene the app publishes (only its own files, parts of videos too) and pushes changes to every open page over Server-Sent Events, from threads of its own. `HttpRequest` is the HTTP it reads, without sockets; `LocalSockets` finds a port nobody else answers on; `LivePresetCache` converts each preset once per version of its file.
- `WebPresetConverter` (JavaScriptCore): converts Milkdrop presets for the web player by running the player's own converter, bundled from `web/scripts/milk-to-json.mjs` by the build into `web/zebra-converter.js` beside the binary (with `zebra-player.js`), so exporting needs nothing installed. `WebImageWriter` (ImageIO): writes an export's pictures lighter (shrunk, upright, metadata dropped, JPEG unless really see-through).
- Depends on `common` and `model` (for `VideoSource` settings).

### `src/library/` (`gv_library`)
The media library: every preset, video and shader under the user's folders. `Library.cpp` (594) indexes on a background thread and saves the index; media types are registered with `RegisterMediaType`. `LibraryPane.hpp` holds the Library pane's logic without ImGui (the Shell draws it). `PresetParsing` reads category and author from a preset's path. `PresetStepping` gives previous, next and random presets. Depends on `common`, `model`, `io`, `isf`.

### `src/thumbnails/` (`gv_thumbnails`)
`ThumbnailService.cpp` (705): live mini-previews of presets, videos and shaders for the Library and the canvas, on its own thread and GL context. `SlotPlan.hpp` and `Tiles.hpp` are its pure bookkeeping. `ShaderPreview` draws an ISF shader for a tile.
- **Node previews** (the picture under each node's title on the canvas), shared by every kind of node: `PreviewSchedule` (pure) says when each is redrawn: a still by default, 15 fps while hovered, after an edit upstream, at most 4 times a second while a Number wire moves it (on a clock shared by every preview, so moved ones are drawn together), and in fair turns within a GPU budget per frame (each preview's cost an estimate that follows its cheaper drawings). `PreviewTriggers` (pure) says which edits make a preview stale (the part of the graph upstream of it) and which change a field's code (its shape without settings' values: values are uniforms, never a recompile) and keys previews by scene and node. `PreviewRenderer` draws them on a thread and GL context of its own, double-buffered, and publishes a picture only once the GPU has drawn it, so the editor never waits; it times each one on the GPU (timer queries; the "node previews" GPU gauge on the perf line is their total a frame) and spaces new shader compiles (one per 100 ms), since a compile holds up every context sharing with it. Field nodes: `FieldPreview` (pure: the job, and the greyscale's range over the field's own values) and `FieldPreviewShaders` (GL, a shader per field function).
- Depends on `common`, `field`, `io`, `isf_gl`, projectM.

### `src/graphview/` (`gv_graphview` and `gv_graphview_gl`)
The 3D node graph (Project O, only on the branch `3d-node-graph`). Zebra shows it in the Graph pane while View > 3D Graph is on (`app/Graph3DPane.hpp`). `tools/node_prototype/`, a small program, draws it too, with a made-up graph or a show file's scene (`--show FILE`). Depends on nothing else in `src/`, but for `common`'s counting of OpenGL objects in the drawing part.
- **`gv_graphview`** has no OpenGL, Dear ImGui or SDL, and its build fails if any of its files includes them, however far down (`cmake/CheckPureIncludes.cmake`). `Graph.hpp` is the graph as it's drawn and handled: levels of nodes with rows, sliders, pins and wires. `Places` says where every node is in the world (a group's inside sits in a hollow in the group), `Face` where things sit on a node (`LayOutRows` places every kind of row and makes the node as tall as they need), `FaceWords` what's written there, cut to fit by `Words` (a long title is written smaller first), and `View` where it's all seen from. `Fronts` says which nodes' fronts are flat, near and clear enough to draw an app's own controls on, and where those go in the window. `Route` takes wires round nodes, `WireRoutes` keeps a level's and finds the wires through a box, `Seen` keeps them at right angles on the screen, `Wiring` says which pins there are, and `WireInHand` is the wire being dragged. Which pins would take it, whoever has the graph says (`Hands::SetTakers`). `Hands` is what the mouse and trackpad do. What that would change in a show it only asks for, in plain words with ids that last (`Wishes.hpp`): whoever has the graph takes the wishes every frame and grants them. They hold a slider (`SliderInHand`), a wire (`WireInHand`) or a node (`NodeInHand`: it's shown where the hand has it, and the show has it moved once, when it's let go). `Signals` moves sliders by the numbers on their wires. A display (the little drawing on a node of what its settings do) goes from numbers (`Figures`) to marks (`Displays`, `Sketch`) to black and white dots (`Dots`). `ScreenPictures.hpp` are the pictures on the nodes, given with each frame as textures, and `PicturesSeen` says which of them can be seen, where, and which the pointer is on: only those need making. `Timing.hpp` has every speed, and `Trail` the way back up.
- **`SceneBlocks.hpp`**, also in `gv_graphview`, is what the 3D graph draws from: a real scene as blocks with rows, pins and wires, on levels (the scene, and each group's inside). Plain values, with ids that stay the same from frame to frame. The app makes them (`app/ReadSceneBlocks.hpp`). `LayOut.hpp` turns them into a `Graph`: every block a node as tall as its rows need, standing where the show has it (`OnLevel` and `OnCanvas`: the one place that turns the show's places into the graph's, and back), and every wire between two pins. `SceneBlocks` is the truth and is made again every frame, so nothing in a `Graph` made from it is worth keeping but ids. `Hands::Renew` takes the next frame's: turns, the picked node, the view, and a slider, wire or node being dragged, are found again by level path, node id and row id, and a node that's gone takes its turn along. `Ground` is where a new node goes: the place that was right-clicked (`Hands::TakeGroundClick`), and the shortest way from there to where there's room. What crosses a group's edge goes through two nodes of its own on the inside, `kInputsNode` and `kOutputsNode`, and a group's inside is as big as what's in it.
- **`gv_graphview_gl`** (`draw/`) draws it. **`GraphPainter.hpp` is the way in**: it draws a graph into a texture of a given size, for a window or pane to show, over what's behind it (`Backdrop.hpp`: a picture on some ground, dimmed, or plain white). On anything but white, wires get an edge of ink and dark blocks a light one, so they stand out from any picture. It's made, used and let go with one OpenGL context current (in Zebra: the editor's, on the main thread). `GlStateGuard` gives it a fresh context's state and puts the old one back, `Owned.hpp` deletes its objects, and a shader that doesn't compile is told by `GraphPainter::Problem`: then nothing's drawn. Inside, `Drawing.hpp` is what a frame is drawn from. `GraphPicture` turns nodes and wires into blocks (`Solids`), lines (`Lines`), the nodes' pictures (`Screens`: as they are, whatever the big pixels) and displays (`DisplayPainter`) on a small `Paper`; `BigPixels` outlines that and enlarges it over the picture behind. `NodeText` and `Lettering` write in Dear ImGui's pixel font (`PixelFont`). `Signs` are the trail and the "turn all" button over it.

### `src/app/` (`zebra`, `gv_app_nodes`, `gv_app_settings`)
Everything the user sees and touches. It has two roles, with different rules:
- **The composition root** (the `App` class) creates the devices (audio in and out, MIDI, video sources), caches and the `Engine`, and wires them together. It's the one place allowed to know about the low-level layers.
- **UI code** (`Shell`, `GraphEditor`, `TimelinePane`, `nodes/`) uses **only high-level APIs**: `model`, `engine::Engine` and `TimelinePlayer`, the `Library`, the thumbnail service, and app-level services handed to it through `ShellState` and `AppActions`. **Never `io`, `isf`, `scene3d` or GL directly.**
- **Known exceptions today, being removed:** `Shell.hpp` includes the audio/MIDI device headers; `CanvasNodeContext.cpp` includes `io/VideoSource` and `library/PresetParsing`; `VideoManager.cpp` uses `engine/RenderPlan`; `nodes/NodeUi.hpp` includes `engine/SwitcherClock`.
- **The `App` class** (`App.hpp`, 410), one class split by job:
  - `main.cpp` (214): `main()`: the smoke run's scratch folder, logging, SDL, the editor window and GL context, ImGui, and the frame loop.
  - `AppOptions.hpp` / `.cpp` (66 / 79): the command line, with every flag documented in one place (`ParseOptions`). Pure, in `gv_app_settings`, tested.
  - `App.cpp` (135): startup and shutdown (`Initialize`: settings, the engine, thumbnails, MIDI, the audio input, the first show), settings and messages.
  - `AppDocument.cpp` (266): the open show: new, open, save, revert, edits and undo (`Edit`, `EditGraph`), `LoadDocument`, the crash-recovery copy, File > Open Recent.
  - `AppEngine.cpp` (240): wiring the engine: each frame's tick (`TickEngine`: audio in, the MIDI clock, the timeline), scene triggers from the UI, MIDI and the timeline's cues, the audio and MIDI devices, the render size, and `SyncEngine`.
  - `AppLibrary.cpp` (209): the media library: folders and scans, favourites, recently used files, what the engine and thumbnails learn about presets, the texture folder.
  - `AppMenus.cpp` (183): the menu bar's commands (`RunMenuCommands`), its item states and the window title.
  - `AppFrame.cpp`: one frame (`Frame`): window events, building the editor's UI (`ShellStateForFrame`), then the engine tick just in time for the next refresh (`WaitToTickJustInTime`, `TickTiming.hpp`), then drawing the editor or the fullscreen visuals, toggling fullscreen, frame and GPU times.
  - `AppOutput.cpp`: follows the displays each frame (`macos/Displays`), turns the output window on and off, and tells the artist what became of it. `KeepOutputMoving` goes on ticking the engine while a menu or a dialog holds up the editor's frames. `OutputControl.*` (pure, in `gv_app_settings`, tested) decides: it never covers the editor, and comes back when its display does. `ShellOutput.cpp` is its part of Setup and the status bar.
  - `LiveOutput.*`: the output window, open or closed. `OutputPresenter` is its thread: at every refresh of its display it shows the newest finished frame. `macos/OutputWindow` is the borderless window itself. While it's open, `WindowSwap` paces the editor, and so the engine's ticks, on the output's display.
  - `AppRender.cpp` (171): File > Render Video…: starting, running a slice per frame, cancelling and reporting a `VideoRenderJob`.
  - `AppLivePreview.cpp`: View > Live Web Preview: starts and stops the server and opens the browser. `LivePreviewSession` publishes the selected scene to it as it changes, at most every 150 ms. `--smoke-live-preview` checks it without a browser.
  - `AppWebExport.cpp`: File > Export Scene for Web…: asks for a folder, writes the selected scene's export into it on a background thread, or says why the web player can't play the scene. It also renders the scene's `fallback.mp4` (`WebFallbackRender`: a `VideoRenderJob` in silence, sized by `model/WebFallback.hpp`, run on a thread and GL context of its own) for browsers without WebGL 2.
  - `AppLatency.cpp`: latency to the screen: stamps input events and MIDI cuts, and after each swap measures what the frame brought to the screen (`LatencyLedger`); in a trace, an arrow joins each input to the frame that showed it.
  - `AppGraphArtist.*`: draws the 3D graph for the Graph pane with `graphview`'s `GraphPainter`, made when that first shows and let go at shutdown. Its GPU zone is `Graph: 3D picture`; the log says how long getting ready took.
  - `AppTrace.cpp`: performance traces: `--perf-trace FILE [--perf-trace-seconds S]`, and Performance > Record 10 s Trace (saved in the logs folder, with a message saying where).
  - `AppSmoke.cpp` (373): the `--smoke` test driver: cuts, soak reports, the summary, snapshots and pacing. `AppSmokeEdits.cpp` (387): its scripted edits (`--smoke-edits`, `--smoke-layer`); `AppSmokeCanvas.cpp` (222): the canvas edits among them.
- `Shell.hpp` (261): the editor window. `ShellState` is what the panels read; `AppActions` is what they may ask the app to do; `Shell` draws the panels, one file each:
  - `Shell.cpp` (310): the frame: lays out the dock areas (left, right, bottom, and the Graph in the centre), calls each panel, the collapsed-area strips and hide buttons, the Graph pane. An old layout's Preview pane gives its place to the Graph (`TakeRetiredWindowsPlace`, `PaneDocking.hpp`).
  - `ShellPanels.hpp` (72): what the panel files share: window names, `Shell::SceneListFrame` (one frame of the Scenes list), the level meter and Library item helpers.
  - `ShellTheme.cpp`: the current theme's font, spacing and colours put into ImGui's style (`Shell::ApplyTheme`). `FontFiles.hpp` picks the font file: theme.json's, else the bundled Fira Mono (`assets/fonts/`, copied to `fonts/` beside the binary), else Helvetica.
  - `ShellScenes.cpp` (274): the Scenes pane around its rows: toolbar, Renumber CCs dialog, moving a dragged row, the list's keys and Left/Right scene stepping.
  - `ShellSceneRows.cpp` (293): one row of the Scenes list: name (select, drag, drop, right-click menu), preset, state and badges.
  - `ShellSceneDrops.cpp` (158): putting presets, videos and Finder drops into scenes (`AssignPreset`, `ReplaceLivePreset`, `AcceptDroppedFiles`), and a preset dropped on the canvas's clean view (`AcceptPresetDropOnPicture`).
  - `ShellSceneProperties.cpp` (169): the Scene pane: Go Live, name, CC value, beat hits.
  - `ShellSetup.cpp` (242): the Setup pane: show name, canvas size, audio input, timeline output, MIDI, folders.
  - `ShellLibrary.cpp` (369): the Library pane: search and filters, category tree, list view, item menu, library folders.
  - `ShellLibraryGrid.cpp` (178): the Library's grid of live thumbnails and which thumbnails to prepare.
  - `ShellNodes.cpp` (76): the Nodes pane.
  - `ShellNodeSettings.cpp`: the Node settings pane, docked with the Scene and Setup panes; it comes to the front when the editor view opens.
  - `ShellStatus.cpp` (196): the Status and Messages panes and the status bar.
- **The node canvas** (`GraphEditor.hpp`), one class split by job:
  - `GraphEditor.cpp` (479): `Draw`, the frame in order (toolbar, the picture behind, scroll and pinch, then everything between `ed::Begin` and `ed::End`), one canvas per scene, the view (fit, focus, scroll) and the hashed ids of nodes, pins and wires.
  - `GraphEditorPicture.cpp` (189): the picture behind the graph. `PictureBehindGraph` is the one place that picks it (today the live output); `DrawPicture` letterboxes it to fill the canvas (it never pans or zooms) and dims it by `Settings::pictureDim`. Also the clean view (Tab: hold to peek, tap to keep; the pure state is `CleanViewKey.hpp`) and the toolbar's Dim slider, Clean view toggle and Fullscreen button.
  - `GraphEditorNodes.cpp` (320): each node's box and title bar (status dot, title, expand arrow) and its pins. A single output's pin is on the title row; a node with several has a labelled row per output under it (`DrawOutputRows`), and each output pin has its own key (`OutputKey(node, output)`), so wires, dragging and the drop checks use the pin they started from.
  - `GraphEditorWires.cpp` (194): routing, drawing and hover-testing the wires, and `Accepts` (may the dragged wire go here?).
  - `GraphEditorCreate.cpp` (330): adding what the Add menu picked (`AddMenuPopup.*`, in `gv_app_nodes`, draws it for both graphs), dragging new wires and picking up wired ones, and files dropped from the library or Finder.
  - `GraphEditorPopups.cpp` (142): the node right-click menu, a node's own popup, tooltips, and the red list of reasons for a refused edit.
  - `GraphEditorActions.cpp` (256): selection (wires too), Backspace and Cmd+D, delete, duplicate, saving moved nodes, Arrange.
  - `GraphEditorCosts.cpp`: the "x.x ms" badge over a node costing over a millisecond, live or in its preview (pure rules in `NodeCostBadge.hpp`).
  - `GraphEditorView.cpp`: the editor view in the graph's place: its key (E) and switch, which picture it shows, and the selection, which is the graph's own.
  - `GraphEditor3D.cpp`: the 3D graph in the canvas's place while `Settings::graph3D` is on, and its toolbar, where what only the 2D graph has is greyed. `Graph3DPreviews.*` plans the pictures on its blocks with the same `NodePreviews` and `ChainPreviews` as the canvas, but only those that can be seen, and gives them to the painter. `Graph3DBackdrop.*` puts the live picture behind it, letterboxed and dimmed as behind the canvas, or the theme's own ground.
  - `GraphEditorSettings.cpp`: what the Node settings pane shows: every setting of the selected node, drawn by `DrawNodeBody` as on the node. `PaneNodeContext.*` is the canvas's context but for pins, tips, lists and scrolling.
  - `GraphEditorPreviews.cpp`: node previews: planning each frame's (`NodePreviews`, which also compiles each field node's field when something upstream is edited), the picture under a node's title, the title bar's preview switch and 2D/3D badge, and the toolbar's Previews switch (`Settings::nodePreviews`).
  - `ChainPreviews.*`: the previews of picture nodes: whose picture to copy out of the live frame this editor frame (`PreviewSchedule`'s rule, at most two a frame, each at least once a second; again after an edit upstream, a switcher moving on or a Number wire: `PreviewTriggers`), and which are old because the live scene doesn't draw the node. `nodes/NodePicture.cpp` chooses what a node shows (`ChooseNodePicture`, for both graphs) and draws it on the canvas.
  - `CanvasNodeContext.hpp` / `.cpp` (303): the canvas's `NodeContext`, what a node's UI reads the app through and edits with. `GraphEditorLook.hpp`: what the files share of the look.
- `nodes/<Type>Node.cpp` (`gv_app_nodes`): each node type's canvas UI (`NodeUi`: title, input rows, controls, Add-menu entries). `nodes/NodeUi.hpp` defines `NodeUi`, `Control`, `InputSpec` and `NodeContext`, the narrow interface a node draws through so tests can fake the rest of the app (`tests/nodes/NodeTestKit.hpp`). `nodes/AddMenu.cpp` is what the right-click Add menu offers, its search, and the edit it makes (`AddEntryNode`). `nodes/SettingFolds.*` puts a node's less used settings under headings (`NodeDef::folds`, so far the Camera's), closed on the graph and open in the Node settings pane; which are open is the canvas's, never saved.
- `Graph3DPane.*` (`gv_app_nodes`): a frame of the 3D graph in the pane: `ReadSceneBlocks`, `LayOut`, `Hands`, what the hands ask for, then the picture from its `GraphArtist` (the App's is `AppGraphArtist`; a test's only takes notes). The picture is drawn while the pane is laid out, so before Dear ImGui's own drawing. It asks the app for the pictures that can be seen from there (`Graph3DPlace::picturesOf`). It keeps a view for each scene while the show is open. `Graph3DInput.*` is what a scroll, pinch, click or key does to the `Hands`, without Dear ImGui. **`Graph3DEdits.*` turns their wishes into edits**, through the 2D graph's own functions (`SliderSpecOf`, `SetSlider` and `SetAmount` in `NodeUi`) and a `NodeContext`, so the file and the undo steps are the same. A node in a group is found with `model::GraphInside`, and its edit is one of the outermost group. `Graph3DTyping.*` is the text box over a slider that was clicked. **`Graph3DControls.*` draws the nodes' own controls** over the fronts that are clear, zoomed with their blocks, through the same `NodeControls` and `NodeContext` as the 2D graph, and the preset browser beside its block. A selected block that's small from here has the control that `staysInReach` (a preset's ◀ ▶, Random and Browse) under it, at its usual size. A press on one isn't the graph's. **`Graph3DAdding.*` adds nodes**, on the level that's looked into: `AddOnGround` first tries it on a copy of the graph, to see how big the new blocks are, and then adds them where they're clear of the others. `Graph3DDropping.*` does the same with files from the Library and Finder, shows where one that's dragged would land, and gives it to a node of its kind it's let go on. The edits are `MediaDrops.*`, the 2D graph's own. `Graph3DWires.*` turns a wish for a wire into the edit, tries which pins would take the wire in hand, a few in each frame, and says why one won't. A click selects a node: `Graph3DPlace::selected` is the graph editor's own selection, so the Node settings pane and the Nodes pane follow it, and it them. `GraphEditor::SelectedAnywhere` also has one in a group, which only the 3D graph can select.
- **`NodeMoves.*`** (`gv_app_nodes`): moving nodes, and the undo step's name, for both graphs.
- **`WireEdits.*`** (`gv_app_nodes`): what connecting, moving and unplugging a wire does to a graph, its undo step's name, and why it can't be, for both graphs.
- `ReadSceneBlocks.hpp` (`gv_app_nodes`): describes the scene as blocks for the 3D node graph, every frame, through the same `NodeContext` and `NodeControls` today's canvas draws from, so the two can't disagree. Each group's inside is a level of its own, with wires from the group's pins at its edge. With `BlockScreens` on, a block whose node shows a picture or field has a screen, and `Block::picture` says whose (a group's: the node its pin stands for). `BlockRows.*` reads one node's rows. With `leaveRoomForControls`, it also measures the controls a node draws itself, so its block has room for them, in the look they'll have there (`PaperLook.*`: black on white, right angles, the 3D graph's pixel font). `LevelEditor.*` has the `NodeContext` a node's own controls are drawn and used through, wherever it is: `SceneNodes` finds a node by its groups, and an edit in a group is one of the outermost group. `LevelContext.hpp` is the `NodeContext` nodes are read through: it knows the level's graph, and passes questions on to the canvas's under the node's id in the flat graph. A control that draws itself (`Control::Kind::Custom`) becomes a line of text there: a new one needs a line in its table, which also says whether the control itself goes on the block, only its words, or beside it as a panel. `BlockContext.*` is the `NodeContext` for those: it lays pictures and lists out for a block that's zoomed.
- **File > Render Video…:** `RenderDialog.cpp` is its modal dialog (presets, Length, frame rate, codec, quality, whole timeline or loop region; then the rendered frame, progress, time left and Cancel; then how it went, with Reveal in Finder), with its pure arithmetic in `RenderChoices.hpp` (including what settings.json remembers of the choices) and its presets in `RenderPresets.hpp` (a preset sets the show's canvas size, or is refused with a reason). `VideoRenderJob` (composition root only) joins `engine::VideoRender` to `io::VideoWriter`, with its own `VideoManager` of stepped video sources; the App runs it 30 ms per editor frame and locks editing meanwhile.
- `VideoManager.cpp`: owns the show's video sources and hands frames to the engine (it implements `engine::VideoProvider`). It opens files through a function it's given: AVPlayer live, stepped sources in a render. Nodes with the same file, start and fit share a source. `VideoPace.hpp` (pure) notices a video that can't keep up, for the scene list's "!".
- **The theme** (`gv_app_theme`): `Theme.hpp` is every colour (by role), the font and the sizes, with today's look as the defaults; drawing code reads `CurrentTheme()`, never a literal colour (`tests/app/test_theme.cpp` guards it). `ThemeJson.hpp` reads and writes theme.json, forgiving each bad key on its own. `AppTheme.cpp` keeps the file next to settings.json, reloads it when saved, and runs View > Open Theme File and Reset Theme.
- `Settings`, `PaneLayout` (`gv_app_settings`): the user's settings.json (including the render dialog's last choices and output folder) and which editor areas are collapsed.
- **The editor view**: a scene's picture in the graph's place, where placed pictures are dragged. `PictureHandles.hpp` (pure) says where the frame, the outline and the handles are on screen, which one the pointer is on and which pointer it gets. `PictureEditor` picks, drags and draws them (`PictureEditorDrawing.cpp`) with the edits the sliders make; it keeps nothing but the drag under way and the zoom.
- Canvas helpers, mostly pure headers: `WireRoute.hpp` (522, right-angle wire routing), `WireLook.hpp` (colours and pin shapes per `PortKind`), `PinPill.hpp`, `CanvasZoom.hpp`, `EditorView.hpp`, `MiniMap*.hpp`, `DuplicateKey.hpp`, `CleanViewKey.hpp`.
- `WindowSwap` shows each editor frame without ever waiting forever for the screen. SDL's vsync is off (its wait has no timeout and hangs while the display sleeps). Frames wait for the display's next refresh (`macos/DisplayRefresh.mm`, a Core Video display link) for at most 0.2 s, and move to a 60 fps timer while it has stalled. A frame finished just after a refresh ticked is shown on it rather than waiting a whole refresh more. Smoke runs use the timer unless `--smoke-vsync`. The decisions are pure, in `FramePacer.hpp`; why a refresh was missed (swap, work, late wake) in `RefreshMisses.hpp`.
- `macos/`: native menus, file dialogs and window glue.

### Outside `src/`
`tests/` (section 4), `examples/isf/` (shaders shipped as examples), `examples/timeline-render/` (a show with a timeline, made to render), `tools/` (`node_prototype`, the 3D node graph as a program of its own, a Syphon test server, a MIDI test sender, a compile-timing spike, `beat_probe`, which runs the Beat node's tracker over an audio file or a synthetic song (house, breakbeat, hip-hop, trance with a breakdown, Eurodance), evenly or as the app hears a live input's buffers, and prints its onsets, tempo guesses and locks, and `perf_report`, which summarises a `--perf-metrics` file: fps per window, GPU, CPU per thread, and memory, GL objects and caches first minute against last, growth flagged), `third_party/` (the projectM submodule and our patches), `web/` (the web player; the app build runs `web/scripts/app-files.mjs`, which needs Node.js, to bundle the player and the preset converter the export copies and runs), `scripts/` (`check.sh` builds and tests; `make-app.sh` makes the self-contained Zebra.app from `src/app/macos/Info.plist.in` and `assets/icon/`), `docs/`.

## 3. The main flow

### From show file to screen

```
show.json
  │  model::LoadPerformance → ParsePerformance (migrates old formats) → FollowSceneWires
  │  → Validate → CheckFiles          (src/model/PerformanceJson.cpp, FormatMigrations.cpp,
  │                                     PerformanceValidation.cpp)
  ▼
model::Document  (the Performance, undo history)                (src/model/Document.hpp)
  │  every edit: TryEditGraph / Document::Edit → Revision() goes up
  │  App::SyncEngine sees the new revision                       (src/app/AppEngine.cpp)
  ▼
engine::Engine::LoadPerformance / UpdatePerformance              (src/engine/EnginePerformance.cpp)
  │  ScenePool decides: prepare scene N on lane L, activate it, release it
  │  Engine::PlanFor: CompileProgram(graph, switcher selection) → RenderProgram
  │                   LanePlanOf(program, scene id)            → LanePlan
  ▼
engine::Lane  (worker thread, own GL context)                    (src/engine/Lane*.cpp)
  │  Prepare: load the presets of the plan into projectM instances, compile ISF shaders, warm up
  │  Tick (live instance only): render the chain of presets, video branches, ISF passes,
  │        Camera passes, effects → one of three slot textures, plus a GL fence ("publish")
  ▼
Engine::Present (main thread)  waits on the fence, copies into the presented texture
  ▼
GraphEditor::DrawPicture (behind the Graph)   or   App::DrawFullscreen (the show output)
```

Step by step:
1. **Load.** `model::LoadPerformance` (`src/model/PerformanceJson.cpp`) reads the JSON, converts older formats (`FormatMigrations.cpp`, section 4), runs `FollowWires` and `ValidateGraph` on every scene (`FollowSceneWires`), then `Validate` (whole-show rules) and `CheckFiles` (missing presets, shaders and videos). Problems come back as `Issue`s, located by a JSON path. A graph that breaks a rule loads with its wires removed, so the show still opens.
2. **Hold.** `model::Document` keeps the `Performance` and its undo history. Every edit replaces the whole performance (they are small), so undo is a snapshot. The canvas edits graphs through `AppActions::EditGraph` → `model::TryEditGraph`, which validates a copy first and refuses a bad edit with every error.
3. **Sync.** Each frame, `App::SyncEngine` compares `Document::Revision()` with the last one it saw. If it changed, it calls `VideoManager::Load` and `Engine::UpdatePerformance`. That keeps unchanged scenes' prepared instances and re-prepares only what changed (`NeedsNewInstances`).
4. **Schedule.** `ScenePool` keeps a window of scenes ready (one behind and three ahead of the live one, across three lanes; `kLanes` in `App.hpp`). It answers with `PoolCommand`s (Prepare, Release, Activate), which `Engine::RunPoolCommands` sends to lanes.
5. **Compile.** `CompileProgram` (`src/engine/RenderPlan.cpp`) walks back from the Viewport, following only each switcher's selected input. It orders the presets upstream first and lists, for each preset input, what feeds it: a video branch (video → effects → ISF shaders) or another preset's frame. A loop of presets is refused. `LanePlanOf` flattens that into a `LanePlan`: the chain of presets before the top one, the top preset's branches and feeds, and the effects after it. A scene with no preset draws a `picture` branch straight to the frame. This is the only way a graph is compiled: the Engine keeps the `RenderProgram` itself for the live scene and each scene's first entry (which video plays, `Playable`, `NeedsNewInstances`), and the lanes get its `LanePlan`. Both functions are pure, so `tests/engine/test_render_program.cpp` and `test_render_plan.cpp` check them without GL.
6. **Render.** Each `Lane` runs `Lane::RunJobLoop`, a loop that takes either the newest tick or the next job. Ticks win over slow jobs (loading a preset), so the live scene never waits. Quick jobs (edits, releases) still go first. Only the lane marked live renders on ticks.
7. **Publish and show.** The live lane renders into one of three slot textures and publishes it with a fence (`PublishedFrame`). On the main thread, `Engine::Present` takes the newest frame, waits for its fence on the GPU and copies it into the presented texture. The Graph pane draws that texture behind the nodes, and fullscreen mode draws it over the whole window. On a cut, the outgoing scene keeps rendering until the new one has its first frame (the **handover**), so a cut never shows a held frame.

The **Viewport** is a node, not a window. It's where a scene's graph ends. The picture behind the Graph is where you see what the live scene's Viewport receives.

### Audio in, signals and modulation

```
audio device ─SDL callback─► SpscRingBuffer ─main thread, each frame─► Engine::Tick(samples)
   Engine::FeedAudioToScenes: per scene, SceneAudio runs Bands (BandFilter), Envelopes (EnvelopeFollower) and Beats (BeatTracker)
   Engine::CountLfoBeats: per scene, LfoBeatCounter counts the beats of LFOs following a Beat's Tempo
   Engine::HeardAudioNow: what each preset's Audio input hears (plus the beat hit on the live scene)
   model::EvaluateSignals(graph, SignalInputs{MIDI beats, clock seconds, Envelope levels, last values})
        → SignalValues: one number per Number output (LFO, Envelope, Math, Threshold, Logic…)
   Lane::Tick(audio, video frame, signals, seconds)
        → each preset gets its PCM; Modulated(steps, signals) redoes effect, ISF and Camera settings
```

- Audio comes in on SDL's audio thread (`io/sdl/SdlAudioInput.cpp`) and goes straight into a `SpscRingBuffer`. The main loop (`App::TickEngine`, called by `App::Frame`) drains it once per frame and passes it to `Engine::Tick`. The tick comes after the editor's UI is built, as late as `TickScheduler` allows, and `Engine::Present` waits (until the next refresh at most) for the lane to draw that tick, so each tick is shown on the refresh right after it. The audio latency's stages are in the metrics as `audio stage 1…6`.
- Every scene's audio nodes run every tick, live or not, so the canvas shows them moving while you build.
- **Signals** are computed by `model::EvaluateSignals` (`src/model/nodes/NodeDef.cpp`). Each Number node's `NodeDef::signal` gives its value, in wire order, so a node moved by another sees this frame's value.
- **Modulation**: a Number wire into a param's pin moves that `ParamDef` around its slider value, scaled by the wire's depth (`model::Modulate`, `ModulatedNode`). In the engine, `PassModulation` entries in the plan say which passes to redo each frame (`engine::Modulated` in `RenderPlan.cpp`).
- MIDI (`io/macos/CoreMidiInput.mm`) gives CC 20 scene triggers and the MIDI clock. The clock feeds LFO beats, switcher intervals in beats or bars, and beat hits.

### The engine clock

`engine::EngineClock` (`src/engine/EngineClock.hpp`) is the one clock everything that moves with time reads: LFOs, ISF `TIME`/`TIMEDELTA`, switcher intervals, and the silence the audio nodes follow with no input. It has two modes:
- **Live** (`EngineClock::Live()`): it follows the wall clock. This is what the app uses (`m_engineClock.Advance()` in `App::TickEngine`, before `Engine::Tick`).
- **Stepped** (`EngineClock::Stepped()`): it moves exactly `dt` per `Advance`, counted in whole "flicks", so rendering a show to video gives the same frames every time.

`PresetClock` gives each projectM instance its frame time from this clock, through a projectM patch (`0008-frame-time.patch`). Lanes pass the tick's seconds into their ISF shaders through `ShaderTime`.

## 4. How common changes are made

### Add a node type
1. `src/model/Graph.hpp`: add to `NodeType` (and bump `kNodeTypeCount`), add a `<Type>Params` struct, and add it to the `NodeParams` variant in the same position.
2. `src/model/nodes/<Type>Node.cpp` (plus a `.hpp` only if others need its helpers): write `nodes::<Type>Def()` returning a `NodeDef` (jsonName, idPrefix, displayName, ports, `params`, checks, `write`/`read`). **Outputs:** one output is `output` (its kind; the output is named after it). Several are `outputsFor`, a list of `{name, kind}` in pin order; wires keep an output by its name, so renaming one drops its wires and reordering is safe. Several Number outputs give their values with `outputSignal(node, inputs, output)` in place of `signal`. Extra Picture, 3D and Audio outputs are refused by validation for now. Declare it in `nodes/NodeDef.hpp` and list it in `NodeDefs()` in `nodes/NodeDef.cpp`, at its type's index.
3. `src/app/nodes/<Type>Node.cpp`: write `nodes::<Type>Ui()` returning a `NodeUi` (folder, Add-menu items, controls). Declare it in `app/nodes/NodeUi.hpp` and list it in `NodeUis()` in `NodeUi.cpp`.
4. Add both `.cpp` files to `src/CMakeLists.txt` (`gv_model` and `gv_app_nodes`).
5. If it draws: teach `src/engine/RenderPlan.cpp` (and `LaneDraw.cpp` if it needs a new kind of pass). A built-in effect only needs `NodeDef::effect`, `pass` and `shader`.
6. `tests/nodes/test_<type>.cpp`, listed in `GV_NODE_TESTS` in `tests/CMakeLists.txt`. `tests/nodes/test_node_types.cpp` fails if a type has no test file.

### Add a wire kind
1. `src/model/Graph.hpp`: add to `PortKind`.
2. `src/model/Graph.cpp`: its names in the kind-name switches (used in error messages) and any rule in `ValidateGraph` about where it may go.
3. `src/app/WireLook.hpp`: its colour (`WireColor`) and pin shape.
4. The node types that output or take it: `NodeDef::output` (or `outputsFor`) and `inputKind` in `src/model/nodes/`.
5. Whatever consumes it: today that's `RenderPlan.cpp` for Picture, `SceneAudio.cpp` for Audio, `EvaluateSignals` for Number and `scene3d/Scene3d.cpp` for 3D objects.
6. Tests in `tests/model/test_graph.cpp`.

### Add a field op
1. `src/model/Graph.hpp`: add to `FieldOp` (append it, so saved files keep their meaning).
2. `src/model/nodes/FieldMathNode.cpp`: its name in `kOpNames`, its JSON name in `kOpJson` and the error message listing them, its input count (`FieldInputCount`), its defaults (`FieldMathDefaults`) and which params it shows (`ParamsOfOp`).
3. `src/app/nodes/FieldMathNode.cpp`: an Add-menu entry with a one-line description.
4. `src/field/FieldCompiler.cpp`: a step `Op`, its GLSL (value and gradient, using a `Prelude()` helper if needed), its CPU twin in `Evaluate`, and its effect on `Bound`.
5. `tests/nodes/test_field_math.cpp`.

### Change the show format
1. `src/model/Performance.hpp`: bump `kCurrentFormatVersion` and add one line to its comment saying what changed.
2. `src/model/PerformanceJson.cpp`: write the new form in `SerializePerformance` (or the node's `NodeDef::write`; graphs in `GraphJson.cpp`). Read old files with a named step function in `FormatMigrations.cpp`, called from `ParsePerformance` under an `if (version < N)`, or give a missing field a default in the node's `NodeDef::read`. A renamed node type keeps its old name in `NodeDef::formerJsonNames`.
3. Saving over an older file first copies it to `<name>.v<N>-backup.json` (`BackupOlderFormat`).
4. A round-trip test, plus a test that an old file still opens, in `tests/model/test_performance_json.cpp`. `tests/fixtures/govtech-nov-6th.json` is a real older show.

### Add a panel
1. `src/app/Shell.hpp`: a `Draw<Panel>(ShellState&, AppActions&)` method; a window-name constant in `ShellPanels.hpp`; the panel itself in its own `src/app/Shell<Panel>.cpp` (add it to `src/CMakeLists.txt`).
2. `src/app/Shell.cpp`: call it from `Shell::Draw` inside the right `PaneArea` check, and dock it in `BuildDefaultLayout`. A layout saved before the panel existed won't have it: use `DockInPlaceOf` (`PaneDocking.hpp`) to place it. When a panel goes away, give its place to another with `TakeRetiredWindowsPlace`, so old layouts don't keep an empty space.
3. If it needs data the app owns, add a field to `ShellState` and fill it in `App::ShellStateForFrame` (`AppFrame.cpp`). If it needs to change something, add a method to `AppActions` and implement it in `App`.
4. Put the logic that doesn't need ImGui in its own pure file (as `library/LibraryPane.hpp` does) so it can be tested.

### Add a test
- **Unit tests** (`gv_tests`, Catch2): pure code with no GL. Put them in `tests/<layer>/test_<thing>.cpp` and add the file to `add_executable(gv_tests ...)` in `tests/CMakeLists.txt`. Node-type tests go in `GV_NODE_TESTS`. Fixtures live in `tests/fixtures/`.
- **GL tests** (`gv_gl_tests`): anything that needs a GL context (lanes, the video chain, ISF programs, camera drawing). Put them in `tests/gl/` and add them to `add_executable(gv_gl_tests ...)`. They make a hidden window (`GlTestContext.hpp`, `TestLane.hpp`) and skip themselves if there's no GL. They're labelled `gl` in CTest.
- Run everything with `ctest --test-dir build --output-on-failure`. Never launch the real app to test: use `--smoke` (it uses a scratch folder for settings, library and logs).

## 5. Threads and safety

| Thread | Started in | Does | Talks to others through |
|---|---|---|---|
| **Main (UI)** | `main()` | Events, the document, `Engine::Tick` and `Present`, video sources, ImGui | Owns the `Engine`; calls everything else |
| **Lanes** (3) | `Lane`'s constructor, `Lane::RunJobLoop` | projectM instances, ISF, Camera and effect passes, on its own GL context | Job queue and pending tick (mutex), `LaneEvent`s back (mutex), published frame plus GL fence |
| **Output** | `OutputPresenter`'s constructor, while the output window is open | At each refresh of the audience's display, shows the newest finished frame, on its own GL context | `FinishedFrames` (mutex and GL fences) |
| **Audio input callback** | SDL | Copies samples into the ring buffer | `SpscRingBuffer` (lock-free) |
| **Audio output callback** | SDL | `TimelinePlayer::Render`: mixes the timeline, moves the playhead | Atomics only (`TimelinePlayer.hpp`) |
| **Audio device opener** | `SdlAudioInput.cpp` | Opens a device (CoreAudio can take minutes) | A shared `Pending` with a mutex |
| **MIDI** | CoreMIDI | Decodes CC 20 and clock | Atomics and small mutexes (`CoreMidiInput.mm`) |
| **Thumbnails** | `ThumbnailService::Start` | Tiny projectM instances, shader and video previews, on its own GL context | Wanted list in, textures out (shared GL objects) |
| **Library indexer** | `Library.cpp` | Scans folders, probes videos, parses shaders | Hands back a finished index |
| **Clip decoder** | `AudioClipCache` | Decodes timeline audio files | Decoded audio is never changed or freed while the cache lives |
| **AVFoundation** | macOS | Decodes video files for `FileVideoSource` | Polled on the main thread |

The rules:
- **GL only on the thread that owns the context.** Each lane, the thumbnails and the main thread (the editor context) each have their own context in one share group. Textures cross between them only with a fence (`glFenceSync` / `glWaitSync`). A projectM instance is created, used and destroyed on one lane and never moves.
- **Nothing on an audio callback waits for a lock or allocates.** The input callback writes to the ring buffer; `TimelinePlayer::Render` reads atomics and pre-decoded audio.
- **`Engine` is main-thread only.** Lanes report back through `LaneEvent`s, which `Engine::Tick` drains.
- **`model` has no threads.** Code that needs the document on another thread gets a copy (a `LanePlan`, a `Graph`).
- **Ticks beat preparation.** A lane always renders the live frame before loading another preset.

## 6. Big files to know about

The big-file splits (#316–#321) are done; split a file again when it grows past about 800 lines.

## 7. Glossary

**Shows and scenes**
- **Performance** (the show): a name, a `Canvas` (output size), up to 128 scenes and a timeline. Saved as JSON. `src/model/Performance.hpp`.
- **Scene**: one graph plus its MIDI CC 20 value and beat-hit settings. Only one scene is **live** (on screen) at a time. A scene's **entries** (`Scene::entries`) are the pictures its Viewport can show: one per input of the switcher feeding the Viewport, or just one. Engine code calls an entry's index an **item**.

**Graph pieces**
- **Node**: one box on the canvas: an id, a `NodeType`, a position and its params. Its type's rules live in its `NodeDef`; its canvas UI lives in its `NodeUi`.
- **Port**: an input or output on a node. Most nodes have one output; a node can have several named ones (`NodeDef::outputsFor`). Each param also has a modulation input after the node's other inputs.
- **Wire**: from one of a node's outputs (`Wire::fromOutput`, saved by name) to another node's input. An input takes one wire.
- **PortKind**: what a wire carries. **Picture** (a video, effect, shader or preset frame; blue), **Number** (a value per frame that moves a setting, usually 0..1; orange), **Audio** (from Audio In or a Band), **Scene3D** (a 3D object: a Box, Sphere, Plane, Torus, Light or Particles, or several handed on by a Transform, Join objects or Material, for a Camera) and **Field**.
- **Viewport**: the node every graph has exactly one of (id `viewport`). What's wired into it is the scene's picture.

**Rendering**
- **Preset / projectM**: a MilkDrop `.milk` file, rendered by projectM. Each preset on a lane is its own projectM instance. Presets can feed each other's inputs (layers: Feedback, Before composite, On top, Texture).
- **ISF**: Interactive Shader Format, `.fs` shader files with a JSON header that declares their inputs. `src/isf/`.
- **Effect**: a built-in one-pass picture node (Contrast, Saturation, Luma gate, Opacity, Invert, Colour key), run by `VideoChain`.
- **Blend**: the node that makes one picture out of two, by a mode (Crossfade, On top, Screen…) and an amount.
- **Lane**: a render thread with its own GL context (`engine::Lane`). There are three.
- **LanePlan**: the flat recipe a lane draws for one scene entry, compiled from the graph (`RenderPlan.hpp`).
- **ScenePool**: the scheduler that keeps nearby scenes prepared on lanes and handles triggers (`ScenePool.hpp`).
- **Prepare / warm**: loading a scene's presets and shaders on a lane ahead of time, and rendering a few throwaway frames so the GPU's shader cache is hot.
- **Handover**: during a cut, the outgoing scene keeps rendering until the incoming one has published a frame.

**Signals**
- **Switcher**: a node that passes one of its inputs at a time, moving on every N seconds, beats or bars (optionally shuffled). A switcher feeding the Viewport switches the scene's entries; one in a video chain switches videos.
- **Signal**: the value of a Number output this frame (`SignalValues`, keyed by `SignalKey`: the node id for a first output), from LFO, Envelope, Math, Threshold or Logic nodes.
- **Modulation**: a signal moving a param around its slider value, scaled by the wire's **depth** (-1..1).
- **Envelope / Band / Audio In**: Audio In is the input device, one timeline track, or all of them; a Band filters one frequency range; an Envelope turns loudness into a Number. A track with **In mix** off is a **stem**: left out of what you hear, the render and "All tracks", but an Audio In following just that track hears it (`model::TrackSounds`).
- **Beat hit**: a short synthetic thump mixed into what the live scene's presets hear, on the MIDI clock's beats.

**Fields and timeline**
- **Field**: a number at every point in space, as a recipe (Position, Constant, Field maths, Distance shape, Noise, Cells and Octaves nodes) that the compiler (`src/field/`) turns into shader code. **Draw field** turns one into a picture through a colour ramp (`engine/FieldPicture.*`), and **Raymarch** draws one as a 3D landscape, the field being the ground's height (`engine/FieldTerrain.*`); both wire on like any other picture.
- **Timeline**: the show's audio tracks of clips and its scene cues (`model/Timeline.hpp`). `TimelinePlayer` plays the mix on the audio output and keeps the playhead. While it plays, **scene cues** cut to their scenes (`model::FollowCues`, called by `App::CutToCuedScene` each frame); paused, they do nothing. `model::CuedScene(timeline, seconds)` is the scene cued at any time, for renders. The pane's cue row is `app/TimelineCues.cpp`.

**Time**
- **Engine clock**: the one clock for everything that moves with time. Live (the wall clock) in the app, stepped (exactly one frame per tick) for rendering video (`EngineClock.hpp`).
- **MIDI clock**: tempo and song position from Ableton or another sequencer, used for beats and bars.
