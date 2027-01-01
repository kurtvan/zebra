# Zebra on Windows: technical design

**Status:** proposal, 2027-01-01, for review before tickets are made.
**Read first:** [the plan](2027-01-01-windows-plan.md), for what we decided and why, then sections 2, 3 and 5 of [the code map](code-map.md).

Numbers about our code are from `main` at d8142b8. Names of new files and types are proposals.

**Contents:** 1 What we checked · 2 Overview · 3 The drawing interface · 4 Shaders · 5 The Vulkan version · 6 Milkdrop presets · 7 Output window and timing · 8 Video · 9 The rest of Windows · 10 Shows and Collect All and Save · 11 Building and testing · 12 The trial · 13 The work, piece by piece · 14 Open questions

## 1. What we checked

The biggest unknown was whether our shaders, and the presets', can be used with Vulkan at all. Ours are written in OpenGL's GLSL, and projectM turns presets into the same. Both use loose uniforms, which Vulkan doesn't allow. Khronos' compiler (glslang 16.1) has "relaxed rules" that gather loose uniforms into one block. We collected the shaders that our drawing tests and projectM hand to OpenGL, compiled each one with those rules, and ran the result through the official validator (`spirv-val`):

| Shaders | Compiled | Valid for Vulkan 1.3 |
|---|---|---|
| The drawing tests', 162 different ones | 156. The other 6 are broken on purpose, to test error messages | 155. The other one reads the Mac's video pictures, and Windows doesn't need it |
| [9,795 public presets](https://github.com/projectM-visualizer/presets-cream-of-the-crop), converted by projectM: 4,566 different shaders that OpenGL accepts | All | All |

projectM refused 67 of the presets before Vulkan came into it, and OpenGL refused 37 shaders. Those don't work on the Mac today either.

Our largest shader (1,077 lines) took 24 ms, and a preset's took 31 ms in the middle case with six running at once. Both include starting the compiler each time, which Zebra won't do.

**So one set of shaders can serve both systems, presets included.** This doesn't prove that the pictures look the same, or that a graphics card's own compiler is fast enough. Nothing was drawn with Vulkan. The trial (section 12) measures those.

## 2. Overview

```
                     shared by both systems
   app ── engine ── scene3d, isf, thumbnails, graphview
                         │
                     gpu (new)        the drawing interface
                    ╱         ╲
          OpenGL version     Vulkan version
         Mac; on Windows     Windows
         for development
```

- **`src/gpu/`** is new, and sits just above `common`. All drawing goes through it. Each version implements the same headers, and the build picks one (`GV_DRAW_WITH=OpenGL` or `Vulkan`), so there are no virtual calls in the drawing.
- **The OpenGL version also builds on Windows.** It's how the app first runs there, what Vulkan's pictures are compared with on the same PC, and the fallback if the trial fails. It isn't shipped unless that happens.
- **Folders for one system** sit beside the code that uses them, as today: `src/app/windows` next to `src/app/macos`, and `src/io/windows` next to `src/io/macos`. CMake picks the folder. Shared code has no `#ifdef` for a system, except in `src/common`.

What has to go behind the drawing interface, in OpenGL calls:

| Folder | Calls | Mostly in |
|---|---|---|
| `engine` | 398 | `VideoChain` (114), `FieldPicture`, `PictureBlender`, `PicturePlacer`, `PictureMixer`, `Engine` |
| `scene3d` | 295 | `ParticleSystem` (72), `ParticlesPass`, `CameraRenderer`, `FieldSurfacesPass` |
| `graphview/draw` | 174 | `GlStateGuard` (34, which goes away), `Paper`, `Program`, `BigPixels` |
| `thumbnails` | 103 | `ThumbnailService`, `ObjectPreviewPainter`, `FieldPreviewShaders` |
| `isf` | 67 | `IsfProgram`, `IsfBuffers` |
| `io` | 45 | `RectToTexture`, which stays Mac-only |
| `app` | 31 | `AppFrame`, `OutputPresenter` |
| `common` | 10 | `GlObjects.hpp`, `GpuTimer` |

## 3. The drawing interface

It covers what Zebra uses, and no more. It works like Vulkan (a pass says up front what it draws into, and work is handed over with a "finished" mark), because OpenGL can follow those rules, while Vulkan can't follow OpenGL's looser ones.

```cpp
namespace gv::gpu {

/// A picture on the graphics card. Move-only; the bottom row comes first, as today.
class Picture;

/// What other code passes round in place of a GLuint. It doesn't own the picture.
struct PictureRef { std::uint32_t id{0}; };

/// Vertex and fragment shader, compiled. Problem() has the compiler's words.
class Program;

/// Blending, depth, stencil, culling and shape: set as a whole for each draw, never left over.
struct DrawState;

/// A moment in a Painter's work. Another thread can wait for it.
class Finished
{
public:
    auto WaitUpTo(std::chrono::nanoseconds patience) const -> bool;
};

/// Draws on one thread. Each lane, the thumbnails, the output and the editor have their own.
class Painter
{
public:
    void StartPass(const Pass& pass); // what to draw into, and whether to clear it or keep it
    void Use(const Program& program, const DrawState& state);
    void Set(const char* uniform, float value); // and the other kinds of value
    void SetPicture(const char* uniform, PictureRef picture, Sampling sampling);
    void Draw(int corners, int copies = 1);
    void EndPass();

    void Copy(PictureRef from, Picture& to, Box place, Smoothing smoothing);
    void WaitFor(const Finished& work); // on the graphics card; the thread goes on
    auto HandOver() -> Finished;        // sends the work so far
};

} // namespace gv::gpu
```

Beside these there are `Buffer`, `Readback` (pictures back to the processor, a frame later), `Timer`, and `PointMover` for particles.

**Rules, checked by both versions in Debug builds and tests.** This way a mistake made on the Mac shows up on the Mac:

1. A pass never reads the picture it draws into.
2. A picture made on one thread is used on another only after a `Finished`.
3. Every pass says whether it clears or keeps what was there.
4. Every uniform is set before a draw. Nothing carries over from the draw before.

**What replaces what:**

| OpenGL today | In the interface | In Vulkan |
|---|---|---|
| A context for each thread, all in one share group | A `Painter` for each thread | One device. Each painter has its own command pool |
| `glFenceSync`, `glWaitSync`, `glClientWaitSync` | `HandOver`, `WaitFor`, `WaitUpTo` | Timeline semaphores, one for each painter |
| 111 `glGetUniformLocation` calls | `Set` by name | A copy of the uniform block, written to a ring of memory for each draw |
| `glBlitFramebuffer` | `Copy` | `vkCmdBlitImage` |
| `glGenerateMipmap` | `MakeSmallerCopies` | A chain of blits |
| Transform feedback (particles) | `PointMover` | A compute shader around the same GLSL text |
| `glTexBuffer` (`DisplayPainter`) | `Buffer`, read in the shader | A texel buffer |
| `glReadPixels` into a buffer (`VideoRender`) | `Readback` | A copy into memory the processor can read |
| `GL_TIME_ELAPSED` queries | `Timer` | Timestamp queries |
| `glFinish` to time one shader | `HandOver().WaitUpTo(…)` | The same |
| `GlStateGuard` | Not needed: no state is left over | |

**Getting there.** `GLuint` is in many headers, `VideoSource` among them. First, `PictureRef` takes its place everywhere, with one bridge function (`gpu::gl::NameOf`) for code that still draws with OpenGL directly. Then the folders move over one by one. At the end the bridge goes, and a test fails if anything outside `src/gpu/opengl` and `src/io/macos` includes an OpenGL header.

## 4. Shaders

One GLSL text for both systems, as today.

- **OpenGL version:** unchanged.
- **Vulkan version:** glslang with relaxed rules turns the text into SPIR-V inside the app. ISF files and field shaders only exist at run time, so this can't be done ahead. It's told to choose locations and bindings itself. Both stages go through it together, so their inputs and outputs match.
- **Uniforms:** glslang's reflection gives each name's place in the block, and `Set` uses that.
- **Line numbers** in an artist's ISF file stay right: glslang follows `#line`. `test_isf_program` checks that.
- **Kept on disk:** the SPIR-V by the text's hash, and the driver's own cache (`VkPipelineCache`), both in the cache folder. A new driver or Zebra version starts them fresh.
- **A new test on the Mac:** every shader the drawing tests compile must also pass glslang and the validator. This is the check in section 1, kept running, so a new Mac visual that Vulkan can't take fails on the day it's written.

Differences that need care:

| | OpenGL | Vulkan | What we do |
|---|---|---|---|
| First row of a picture | Bottom | Top | Nothing while drawing into pictures: the same numbers land in the same rows. Only the last step to the screen flips |
| Which way round a triangle faces | Counted upwards | Counted downwards | The Vulkan version swaps front and back |
| Depth before the viewport | -1 to 1 | 0 to 1 | `VK_EXT_depth_clip_control`, or a line added to vertex shaders where that's missing |
| `gl_VertexID` | Yes | `gl_VertexIndex` | glslang's relaxed rules change it |
| Color of the window | As written | May be converted | A window format without sRGB conversion, so values stay as they are |

## 5. The Vulkan version

**Needs:** Vulkan 1.3, for dynamic rendering, `synchronization2` and timeline semaphores, plus sharing of memory with Direct3D. At startup Zebra checks for these. If something is missing, it says so in plain words, with a link to the card maker's drivers. The trial lists which cards that leaves out.

**Libraries:** Vulkan-Headers, volk (loads Vulkan), Vulkan Memory Allocator, glslang. No larger engine on top. [SDL's own graphics layer](https://discourse.libsdl.org/t/sdl3-gpu-api-interoperability/55204) has no documented way that we found to open a picture shared by another program, and we need that for Spout and video.

**Threads.** Zebra's threads stay as they are: three lanes, thumbnails, output and editor.

- Recording needs no locks, as each painter has its own command pool.
- Sending work to a queue isn't safe from two threads at once, so each queue has one lock. It's held only for the call.
- **The output gets a queue of its own** where the card has one to spare. Otherwise a slow present could hold up the lanes. AMD cards may offer only one graphics queue, so the trial also runs with one.
- Dear ImGui's Vulkan code sends work itself when its letters change. That has to happen under the same lock.

**Pipelines.** In Vulkan, a shader together with its blending and target format is compiled once more by the driver. That must never happen first on a live frame. `Program` prepares the combinations it's used with, and scenes are already drawn once before they go live (`LanePrepare`). In tests, compiling during a live frame counts as a failure.

**Freeing things.** OpenGL waits until the card is done with a picture before freeing it. In Vulkan that's up to us: each painter keeps what was let go until its work has finished.

**When the card stops answering.** Windows resets a card that hangs for about two seconds, and everything on it is lost. A heavy ISF shader could do that. Version 1 writes the crash recovery copy, says which scene was live, and offers to restart. Drawing on without a restart can come later.

**Dear ImGui** has a Vulkan version that fits this (dynamic rendering, pictures registered as descriptor sets). The six places that draw a picture in a panel cast a `GLuint` to `ImTextureID` today. They'll call one function, `gpu::ForImGui(PictureRef)`.

## 6. Milkdrop presets

**Why projectM, and not the original MilkDrop.** projectM is a rewrite of MilkDrop that runs on many systems. The original's code is public (BSD license, 2013), so we looked at starting from that instead:

| | Original MilkDrop 2 | projectM |
|---|---|---|
| Made as | A Winamp plugin for Windows: 48,000 lines, with its own window and menus | A library to build into other apps |
| Presets at once | One: a single global plugin, used in 228 places | Many, which our lanes and thumbnails need |
| Draws with | Direct3D 9, about 625 calls | OpenGL, about 460 calls |
| Preset equations | Partly in assembly, and its Windows project only builds for 32 bits | Portable C |
| Our additions (layers, time, reading its picture) | To be written again | Done |
| The Mac | Doesn't run there | The same look on both systems |

Both need a Vulkan renderer, so the original wouldn't save that work, and it would add the rest. Newer versions don't change this: [MDropDX12](https://github.com/IkeC/MDropDX12) draws with Direct3D 12, but its license doesn't allow commercial use, which doesn't fit MIT. The original stays useful on the PC as a reference, for presets where the question is which look is the right one.

projectM's drawing is about 460 OpenGL calls in 23 files. Its classes (`Shader`, `Framebuffer`, `Texture`, `Sampler`, `RenderItem`) already hold some of them, but the preset code also calls OpenGL directly.

**Where it's done.** Today we patch projectM 4.1.8, the newest release, with seven patch files. A Vulkan renderer is too big for that, so it goes into a copy of projectM in a repository of its own, in commits small enough to offer to projectM later. Our seven patches move there too. projectM's own [request for Vulkan](https://github.com/projectM-visualizer/projectm/issues/683) suggests a header of its own for what Vulkan needs, and we follow that.

**The copy is private for now** (the owner, 2027-01-01). That has three effects:

- GitHub can't make a private fork of a public project, so it's a separate private repository with projectM's history.
- Zebra's repository is public. Its submodule keeps pointing at the public projectM with our patches, so the Mac app and the OpenGL version build for anyone. Only the Vulkan version uses the private copy, and GitHub's builds reach it with a read-only key. Until the copy is public, nobody else can build the Vulkan version.
- projectM's license (LGPL) requires us to offer our changed source with any build we give to others. So the copy has to be public, or its source in the download, by the public test version at the latest.

**Steps in projectM:**

1. Put the direct OpenGL calls behind its own renderer classes, with the pictures unchanged. That's useful to projectM even without Vulkan.
2. Add Vulkan versions of those classes. Zebra hands over its device, a queue with its lock, and the picture to draw into.
3. Shaders: keep the converter from the presets' HLSL to GLSL as it is, with all its quirks, and give its output to glslang. Keeping the converter is what keeps the look.
4. Give our own additions Vulkan versions: drawing into a given target (patch 0001), layer pictures (0002, 0006), reading a preset's picture (0007) and counting objects (0009). Patch 0008 (time) needs none, and 0003 (keeping programs) becomes the pipeline cache.

**What Vulkan does differently:**

| projectM uses | In Vulkan |
|---|---|
| `GL_LINE_LOOP` | Doesn't exist: a strip that ends where it began |
| Smooth lines (`GL_LINE_SMOOTH`) for waves, shapes and motion vectors | `VK_EXT_line_rasterization` where the card has it, else thin quads with soft edges |
| Triangle fans | Available on PC cards |
| `glCopyTexSubImage2D` for blur | A picture copy |
| Reading the last frame while drawing the next | Already two pictures in turn. The rule check in section 3 confirms it |

**In Zebra**, seven files call projectM directly. They go through one small class, `engine/PresetPicture`, so lanes and thumbnails don't know which renderer is behind it.

**Comparing looks.** Presets use random numbers, seeded from the clock and the system. For comparing, a test-only setting fixes the seed, and time and sound are fixed too. Presets that feed their picture back into itself can drift apart from tiny rounding differences. So we compare early frames by numbers, and later ones by the overall look: brightness, color and amount of movement.

## 7. Output window and timing

The classes keep their headers, and Windows gets its own version of each:

| Class | Mac today | Windows |
|---|---|---|
| `OutputWindow` | Borderless AppKit window | Borderless Win32 window over one screen, never taking the keyboard |
| `Displays` | Core Graphics | `EnumDisplayMonitors`, with `WM_DISPLAYCHANGE` for screens plugged in or out |
| `DisplayRefresh` | Core Video display link | `VK_KHR_present_wait2` where the driver has it, else a thread in DXGI's `WaitForVBlank` |
| `WindowSwap` | Timed swap with SDL's vsync off | The same logic around `vkQueuePresentKHR` |
| `FinishedFrames` | Three textures and fences | The same three, through the drawing interface. This becomes shared code |

- **Every wait has a time limit,** as on the Mac. `vkWaitForPresent2KHR` and `vkAcquireNextImageKHR` both take one. `WaitForVBlank` doesn't, so it gets a thread of its own and we wait for that thread instead.
- **The output follows its own screen,** whatever the editor's refresh rate is.
- **Full screen:** a borderless window the size of the screen. `VK_EXT_full_screen_exclusive` only if the trial shows we need it.
- **While a window is dragged or a menu is open,** Windows holds the main thread, as macOS does. `RunWhileMacOsHoldsTheMainThread` gets a name that fits both, and a timer inside Windows' move and menu loops.
- **Sleeping precisely** needs a high-resolution timer on Windows. Ordinary sleeps can be off by 15 ms.
- **Screens with different scaling:** Zebra declares itself aware of each screen's scale, so its pixels stay sharp.

## 8. Video

| Class | Windows version |
|---|---|
| `FileVideoSource` (live playback) | FFmpeg, decoding on the graphics card where it can |
| `SteppedVideoSource`, `VideoFrameReader` (exact frames, for rendering) | FFmpeg, the same reader with a given clock |
| `VideoFrames`, `VideoProbe`, `AudioFile` | FFmpeg on the processor |
| `VideoWriter` | FFmpeg with the card's encoder (NVENC, AMF, Quick Sync), else the one in Windows |
| `SyphonVideoSource` | Spout |

**How a frame reaches Vulkan.** There are two ways, and the trial picks one:

- **A. FFmpeg decodes with Vulkan.** FFmpeg can use [a Vulkan device we give it](https://github.com/FFmpeg/FFmpeg/blob/master/libavutil/hwcontext_vulkan.h), and its frames are Vulkan images with a timeline semaphore, which suits `Finished`.
- **B. FFmpeg decodes with Direct3D 11,** and we open the picture in Vulkan through shared memory. More drivers support this well, but it has more steps.

If neither works for a file, it's decoded on the processor and uploaded.

**Color.** Frames arrive as brightness and color planes (NV12, or P010 for 10 bits). A small shader makes RGB from them, with the file's own color standard and range. Rotation and fitting reuse the rules in `VideoFit`.

**Pace.** Apple's player keeps time for us, and FFmpeg doesn't. A decoding thread for each video keeps a few frames ready, and the position comes from `VideoPlayhead`, which is already shared and tested.

**Spout.** Programs share Direct3D 11 pictures by name. Most use the older kind of handle, which Vulkan also [accepts](https://docs.vulkan.org/refpages/latest/refpages/source/VkExternalMemoryHandleTypeFlagBits.html). Spout's author has [an example](https://github.com/leadedge/SpoutVulkan). Its picture is copied once on arrival, so a sender that quits can't pull it away mid-frame.

**License.** FFmpeg as an LGPL build, in separate DLLs, with its source and build settings published beside the download. No x264 or x265, which are GPL.

## 9. The rest of Windows

| Today on the Mac | On Windows | Notes |
|---|---|---|
| Menu bar (`Menu.mm`) | Dear ImGui menu bar | The items, shortcuts and order move to one list that both read |
| File dialogs, "save changes?", alerts | `IFileDialog`, `TaskDialog` | Same headers |
| Show in Finder, open in browser | `SHOpenFolderAndSelectItems`, `ShellExecute` | The text says "Show in Explorer" |
| Cmd shortcuts | Ctrl | Dear ImGui already swaps the two on the Mac. Check `StuckKeys.hpp` and places that test `KeySuper` |
| Option | Alt | Alt alone must not open the window's system menu |
| Pinch | Ctrl + scroll is how Windows sends it | Zoom must take that, and not mistake it for another command |
| `paths.mm` | `%APPDATA%\Zebra` for settings, `%LOCALAPPDATA%\Zebra` for logs and caches | |
| CoreMIDI | [libremidi](https://github.com/celtera/libremidi), else RtMidi | It must notice devices plugged in later. Our decoder reads Universal MIDI Packets, so messages are turned into those, and clock and cues work unchanged |
| Sound in and out (SDL) | SDL | Check the delay with 256-frame buffers |
| Accelerate's FFT (`AudioSpectrum.cpp`) | pffft | A test compares both on the same sound, as the Beat node depends on it |
| Fonts from `/System/Library/Fonts` | Fira Mono, which we bundle, and Segoe UI Symbol | Three places |
| `os_signpost`, Mach, IOKit (profiler, memory, system numbers) | Windows' own calls | Numbers without a match are left out, not shown as zero |
| Live web preview: sockets (`LivePreviewServer`, `LocalSockets`) | Winsock, behind a few helpers | Letting other devices see it makes Windows ask about the firewall, so the message explains that |
| Web export: presets (`WebPresetConverter`, in JavaScriptCore) | The same converter, in a hidden WebView2 | See below |
| Web export: pictures (`WebImageWriter`, in ImageIO) | Windows Imaging Component | Same rules: shrink, turn upright, drop metadata |
| `localtime_r`, `ssize_t`, `printf` checks | Small helpers in `common` | |

**Converting presets for the web.** Web export and the live preview run the web player's own converter, which needs a JavaScript engine with WebAssembly. [WebView2](https://learn.microsoft.com/en-us/microsoft-edge/webview2/concepts/distribution), Microsoft's browser control, has both and comes with Windows 11, so the download stays small. It runs hidden, on the converter's existing thread, and only loads our own file. The first step is a check that it works without a visible window. Where it's missing, those two features say what to install. The other way, if that fails, is to ship a JavaScript engine such as V8, which is much larger.

**File names.** On Windows, `path.string()` loses letters the system's old code page doesn't have, and we call it about 130 times. Zebra's manifest sets UTF-8 as the code page, and `common` gets `ToUtf8` and `FromUtf8` for what we save and show. Tests use a folder with an accent, an emoji and a space.

**SDL.** We stay on SDL2, at one fixed version built with the app on both systems. Today the Mac uses whatever Homebrew has, and Homebrew's `sdl2` is now a layer on top of SDL3. SDL3 itself is a job for later.

## 10. Shows, and Collect All and Save

**Today** a show stores full paths to presets, videos, shaders, images and fonts. Only the timeline's sound files may have a path relative to the show.

**Changes to the show file (format 8):**

- Any file may have a path relative to the show's folder. It's written with `/` on both systems.
- A file inside the show's folder is saved that way. Every other file keeps its full path, as now.
- Older shows open as before. An older Zebra says that the file is too new, rather than showing everything as missing.
- A feed from another app is stored by name. A Syphon feed opened on Windows stays in the show and waits for a Spout sender with that name.

**Collect All and Save** (File menu, both systems):

```
My Show/
  My Show.json
  Presets/  Textures/  Videos/  Images/  Shaders/  Fonts/  Audio/
```

1. Lists what the show uses, including each preset's textures, which Milkdrop finds by name in the texture folders. Zebra's own shaders are stored by name and aren't copied.
2. Shows the number of files and their size, checks that there's room, and names what can't be collected: missing files, and feeds from other apps.
3. Copies in the background, with progress and Cancel. Cancel removes only what this run copied.
4. Points the show at the copies, as one undo step, and saves.

It never moves, changes or deletes an original. The same file used twice is copied once. Two different files with one name become `Name.mp4` and `Name 2.mp4`. Characters Windows doesn't allow in names are replaced, also on the Mac, or the folder wouldn't be portable.

## 11. Building and testing

**CMake:** `project()` asks for Objective-C only on the Mac, and the stop for other systems goes. The Windows compiler is MSVC. Libraries are fetched at fixed versions, as today. FFmpeg comes from vcpkg, also at a fixed version.

**GitHub builds every PR** ([free for public repositories](https://docs.github.com/en/actions/reference/runners/github-hosted-runners)):

| Machine | Builds | Tests |
|---|---|---|
| macOS (Apple silicon) | The Mac app | All that need no graphics card. Drawing tests if the machine can run them, which we haven't checked |
| Windows | The Windows app, both drawing versions | The same, plus drawing in software with [Mesa's Lavapipe](https://github.com/jakoch/rasterizers), with Vulkan's validation layers on |
| Linux | `common`, `model`, `field`, and the parts of `scene3d` and `graphview` that don't draw | Their tests |

**Before a PR merges:**

- It changes only Windows folders: GitHub's checks, a drawing test run on the PC if it draws, and a review.
- It changes shared drawing: also the full drawing tests on a real Mac, done on the Mac side.

**Drawing tests** (`tests/gl`, 284 cases) move to the drawing interface with the code they test. Then the same tests check both versions.

**`tools/picture_compare`** is new. It draws a list of scenes and presets for a set number of frames, with fixed time, sound and seed, into files. Then it compares two such folders and lists the largest differences first, as numbers and as a page of pairs to look at. It's used for OpenGL against Vulkan on the PC, and for before against after on the Mac.

**Packaging:** a zip with the app and its DLLs, and an installer. Zebra's license and those of its libraries are in the app and the download. The Mac download needs a zip as well. `scripts/make-app.sh` already makes the app.

**New libraries:**

| Library | For | License |
|---|---|---|
| Vulkan-Headers, volk, Vulkan Memory Allocator | Vulkan | Apache-2.0 or MIT |
| glslang | Shaders. In the Mac's tests too | BSD and similar |
| FFmpeg | Video and sound files | LGPL 2.1 or later |
| Spout2 | Video from other apps | BSD 2-Clause |
| libremidi, or RtMidi | MIDI | BSD 2-Clause and MIT; RtMidi's is like MIT |
| pffft | FFT | BSD-like |

## 12. The trial

A program of its own in `tools/vulkan_trial`, not part of the app. It runs on the test PC (NVIDIA). Parts are done in this order, as the first is the likeliest to fail. The owner agreed to the pass marks on 2027-01-01. **They don't change during the trial.**

| | Part | Passes when |
|---|---|---|
| 1 | **Preset look.** 300 public presets, picked at random once and then kept, in Vulkan and in projectM's OpenGL version on the same PC | At least 95% look the same. None that OpenGL can draw is black, broken or missing |
| 2 | **Preset loading.** From file to first frame, with nothing kept from earlier runs, while another thread draws a live scene | The median and the slowest 5% take at most 25% longer than with OpenGL, and the live scene misses no more frames |
| 3 | **Output.** A second screen at another refresh rate, for 10 minutes, while the editor is dragged about and presets load | At most 3 missed refreshes, and never two in a row. Run with one queue and with two |
| 4 | **Threads.** Three lanes, thumbnails and editor on one device | 10 minutes without a message from the validation layers |
| 5 | **Particles.** The particle example, scaled up until OpenGL just holds 60 fps | Vulkan takes no longer for each frame |
| 6 | **Video.** 1080p60 H.264 and 4K30 HEVC, ways A and B from section 8 | One of them gets frames to Vulkan without going through main memory, and drops none |
| 7 | **Spout.** A picture from another app | It shows, and comes back after the other app restarts |

Part 1 needs a first version of projectM's Vulkan renderer: shaders, the warp mesh, blur and the final picture. Waves and shapes follow once those look right.

**The result** is a short report in `docs/` with the numbers.

- **Parts 1 to 4 decide.** If one fails and can't be fixed in a reasonable time, Windows ships on OpenGL.
- **Part 5 is a warning.** Vulkan being slower means that something is wrong, and we find out what first.
- **Parts 6 and 7 pick the method,** as both have another way to do it.

**On OpenGL instead:** sections 3, 7, 9, 10 and 11 stay as they are. Section 5 becomes OpenGL 4.1 with one context for each thread, as on the Mac. Video frames and Spout use NVIDIA's `WGL_NV_DX_interop2` where it works well, and a copy through main memory elsewhere. That needs a short trial of its own.

## 13. The work, piece by piece

Each row is one PR, or a few where it says so, of about 500 lines. Once this design is agreed, they become tickets.

**1. Clean up**

| | Piece | Needs | Where |
|---|---|---|---|
| 1.1 | The 3D graph becomes the only one: on by default (#670), and the 2D graph removed (#671) (2) | | Mac |
| 1.2 | MIT license, and a list of the licenses of what we ship | | Any |
| 1.3 | CMake for three systems. The shared, pure libraries build on Windows and Linux | | Any |
| 1.4 | GitHub builds and tests every PR | 1.3 | Any |
| 1.5 | Small helpers for what only Unix has; `ToUtf8` and `FromUtf8` (2 PRs) | 1.3 | Any |
| 1.6 | SDL2 at a fixed version, built with the app | | Mac |

**2. Trial**

| | Piece | Needs | Where |
|---|---|---|---|
| 2.1 | The trial program: device, window, a shader through glslang, fixed seed, and the OpenGL side to compare with | | PC |
| 2.2 | projectM copy: direct OpenGL calls behind its own classes (several PRs there) | | Any |
| 2.3 | projectM copy: a first Vulkan renderer (several) | 2.1, 2.2 | PC |
| 2.4 | `picture_compare`, and parts 1 and 2 | 2.3 | PC |
| 2.5 | Output and threads: parts 3 and 4 | 2.1 | PC |
| 2.6 | Particles, video and Spout: parts 5 to 7 | 2.1 | PC |
| 2.7 | The report and the decision | 2.4 to 2.6 | Owner |

**3. One drawing interface.** The Mac's pictures and speed stay the same after each piece.

| | Piece | Needs | Where |
|---|---|---|---|
| 3.1 | `PictureRef` in place of `GLuint` in every header, with the bridge (2) | 1.1 | Any |
| 3.2 | `src/gpu`: interface, OpenGL version, rule checks, tests (2) | 2.5 | Any |
| 3.3 | `graphview/draw` (2), as it stands most on its own | 3.1, 3.2 | Any |
| 3.4 | `isf` | 3.2 | Any |
| 3.5 | `engine`: full-screen shaders, `VideoChain`, text and images (3) | 3.4 | Any |
| 3.6 | `engine`: lanes, handing over frames, timers, reading back for renders (2) | 3.5 | Any |
| 3.7 | `scene3d`: camera, surfaces and materials (2) | 3.2 | Any |
| 3.8 | `scene3d`: particles and `PointMover` | 3.7 | Any |
| 3.9 | `thumbnails` (2) | 3.4, 3.7 | Any |
| 3.10 | `PresetPicture` round projectM | 3.6 | Any |
| 3.11 | `app`, Dear ImGui's pictures; the bridge goes, and the guard test comes | all above | Any |
| 3.12 | Mac test: every shader also compiles for Vulkan | | Mac |

**4. The app opens on Windows,** drawn with OpenGL

| | Piece | Needs | Where |
|---|---|---|---|
| 4.1 | OpenGL version on Windows: loader and contexts. Folders that haven't moved to the drawing interface yet get OpenGL through one header on both systems | 3.2 | PC |
| 4.2 | Paths, fonts, logs, system numbers, FFT (2) | 1.5 | PC |
| 4.3 | One list of menu items; menu bar in the window | 1.1 | Any |
| 4.4 | Dialogs, Explorer, browser | 1.3 | PC |
| 4.5 | Editor window: keys, pinch, scaling, dragging, full screen (2) | 4.1 to 4.4 | PC |
| 4.6 | The example shows open and play; the smoke tests run on Windows | 4.5 | PC |

**5. Vulkan**

| | Piece | Needs | Where |
|---|---|---|---|
| 5.1 | Device, memory, painters, queues, freeing, startup check (2) | 2.7, 3.2 | PC |
| 5.2 | Shaders, uniforms, pipelines, caches (2) | 5.1 | PC |
| 5.3 | Copies, smaller copies, reading back, timers | 5.1 | PC |
| 5.4 | `PointMover` with compute | 5.2, 3.8 | PC |
| 5.5 | Dear ImGui and the editor window | 5.2 | PC |
| 5.6 | The drawing tests pass on Vulkan, folder by folder (3) | 5.2, step 3 | PC |
| 5.7 | projectM copy: the rest of the Vulkan renderer (several) | 2.7 | PC |
| 5.8 | Presets in the app, compared over the large set | 5.6, 5.7, 3.10 | PC |
| 5.9 | When the card stops answering | 5.5 | PC |

**6. Everything else the Mac does**

| | Piece | Needs | Where |
|---|---|---|---|
| 6.1 | Screens and output window | 4.5, 5.1 | PC |
| 6.2 | Display timing (2) | 6.1 | PC |
| 6.3 | FFmpeg reader: sound files, lengths, preview frames | 1.3 | PC |
| 6.4 | Live playback on the graphics card (2) | 6.3, 5.3 | PC |
| 6.5 | Exact frames, and writing video files (2) | 6.3, 5.3 | PC |
| 6.6 | MIDI: cues, clock, devices plugged in later | 1.3 | PC |
| 6.7 | Spout, and the node's wording for both systems | 5.3 | PC |
| 6.8 | Live web preview: sockets, firewall message | 1.5, 4.5 | PC |
| 6.9 | Presets for the web, with WebView2 | 1.3 | PC |
| 6.10 | Web export: pictures, the fallback video, the menu item | 6.5, 6.9 | PC |
| 6.11 | A list of everything the Mac app does, each ticked on Windows | all above | PC |
| 6.12 | A two-hour test show | all above | PC |

**7. Collect All and Save**

| | Piece | Needs | Where |
|---|---|---|---|
| 7.1 | Format 8: relative paths for every file | | Any |
| 7.2 | Listing and copying, without the interface; Windows-safe names | 7.1 | Any |
| 7.3 | The menu item, progress, messages and undo | 7.2 | Mac |

**8. Public test version**

| | Piece | Needs | Where |
|---|---|---|---|
| 8.1 | Zip, installer, licenses, the source of FFmpeg and of our projectM | step 6 | PC |
| 8.2 | The Mac download | 1.2, 1.6 | Mac |
| 8.3 | Crash reports saved as files that people can choose to send | 4.6 | PC |
| 8.4 | Notice of a new version | 8.1 | Any |
| 8.5 | Runs on AMD and Intel graphics, and fixes (several) | 8.1 | PC |

**Who can start when:** once 1.3 is in, 2.1, 4.4, 6.3, 6.6, 6.9 and 7.1 don't wait for each other. 3.1 waits for 1.1, as both change the editor's files. New Mac visuals can land at any time, and use the drawing interface once their folder does.

## 14. Open questions

**Answered on 2027-01-01:** the pass marks are right. No preset or show has to be perfect; they should look the same. Web export and the live web preview are in the first version, for full parity. projectM stays, and our copy of it is private for now (section 6).

**For later, with a default**

1. Patents on H.264 and HEVC in a free download. Default: get advice before step 8, and don't publish with FFmpeg's video decoders until then.
2. The smallest graphics card. Default: whatever passes the startup check, with a list from the trial.
3. Moving the Mac to Vulkan. Default: decide after the Windows release.
