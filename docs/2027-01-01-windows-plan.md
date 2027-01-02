# Zebra on Windows: the plan

**Status:** agreed, 2027-01-01. The tickets are in [Project P](https://github.com/kurtvan/zebra/issues/743).
**How it works in detail:** [the technical design](2027-01-01-technical-windows.md).

## In short

Zebra becomes a free public download for Windows 11 and the Mac. Both run the same app, with the same interface.

On Windows, everything is drawn with Vulkan, a newer graphics system than the OpenGL we use on the Mac. That includes the Milkdrop presets, whose library (projectM) only draws with OpenGL today. So the work starts with a trial on a real PC. If the trial fails, Windows ships on OpenGL instead.

The Mac app stays on OpenGL for now and keeps getting new features.

## What we decided

| Question | Decision |
|---|---|
| Who it's for | Anyone, as a free download, for Mac too. Not signed at first, so both systems show a warning |
| License | MIT |
| Interface | One, shared: the 3D graph and the panels round it. Only menus, dialogs, the output window and display timing are made for each system |
| 2D graph | Removed, and never ported |
| Graphics | Vulkan on Windows from the first release. The Mac stays on OpenGL for now |
| If the trial fails | Windows ships on OpenGL 4.1, and Vulkan waits |
| How presets must look | The same to the eye, not pixel for pixel |
| First version includes | Everything the Mac app does, as far as possible: also video files, a second-screen output, MIDI with clock and scene cues, video from other apps (Spout), web export and the live web preview |
| Preset library | projectM stays, also on Windows. The original MilkDrop isn't a better start ([why](2027-01-01-technical-windows.md#6-milkdrop-presets)) |
| Video files | FFmpeg on Windows, Apple's player on the Mac |
| Files in a show | Stay where they are. **Collect All and Save** makes a portable copy when asked |
| PCs | Windows 11 on an Intel or AMD processor, with a graphics card that passes our check at startup |
| Linux | No version, but the shared code is also built there automatically |
| How work lands | Small PRs to `main`, built and tested on both systems |
| New Mac features | Carry on meanwhile, new visuals included |

### Not in the first Windows version

- Automatic updates. Zebra says when a new version is out, and links to it.
- Windows on ARM processors, Windows 10 and Linux.

## Two options for the interface

**One shared interface (chosen).** The 3D graph is our own drawing, and the panels use Dear ImGui. Neither needs a Mac. What does is small: 1,420 lines in `src/app/macos`, for menus, dialogs, windows and display timing.

**Two parallel interfaces.** Native panels for each system would feel a little more at home. But every panel, and every later change to one, would be built, tested and fixed twice. The 3D graph would gain nothing, as it's our own drawing either way.

We also looked at replacing the interface library:

| Option | Why not |
|---|---|
| Qt | Good on both systems, but every panel would be rewritten |
| JUCE | Made for audio apps. Its license (AGPL or paid) doesn't suit a free MIT app |
| Slint, Flutter, Avalonia | Full rewrites, the last two in another language |
| Electron and other web interfaces | A full rewrite, and live pictures are hard to show without copying them |

## The cost of Vulkan on one system only

- Every new visual has to work in two renderers until the Mac moves too. Three things keep that bearable: one thin drawing interface, one set of shaders, and a tool that compares the pictures.
- Windows arrives later than it would on OpenGL.
- New Mac visuals made during the port add to it.

**The way out:** the Mac can move to Vulkan later through [KosmicKrisp](https://www.khronos.org/blog/from-portability-to-conformance-a-new-chapter-for-layered-vulkan-on-apple), which needs Apple silicon and macOS 26. Then the OpenGL code goes. That's a decision for after the Windows release.

## The steps

Each step ends with something that can be checked. **Where** says which machine the work is done on.

| | Step | Where | Done when |
|---|---|---|---|
| 1 | **Building on three systems.** The license, and the shared code on Windows and Linux | PC | GitHub builds and tests every PR on Mac, Windows and Linux |
| 2 | **Zebra draws on the PC,** with OpenGL | PC | The drawing tests run there, and two sets of pictures can be compared |
| 3 | **projectM's drawing** goes behind classes of its own, in our copy | Either | OpenGL is called in one folder there, and the presets look exactly as before |
| 4 | **Trial.** A small program of its own draws presets, particles, a video and a Spout picture in Vulkan, and shows them on a second screen | PC | It meets the pass marks in the design, or we fall back to OpenGL |
| 5 | **One drawing interface.** All drawing goes through it, folder by folder | Either; the Mac's drawing tests run on a Mac | No OpenGL call is left outside it, and the Mac's pictures and speed are unchanged |
| 6 | **The app opens on Windows.** Files, text, sound, menus and dialogs work there, still drawn with OpenGL. Only developers use this build | PC | The example shows open and play |
| 7 | **Vulkan.** Our own drawing first, then the presets | PC | Every example show and test preset looks the same as with OpenGL |
| 8 | **Everything else the Mac does.** Output window, video files, MIDI, Spout, web export and live web preview | PC | A two-hour show runs without a missed cue, a crash or growing memory |
| 9 | **Collect All and Save.** Useful on the Mac straight away | Either | A collected show opens on another computer with nothing missing |
| 10 | **Public test version** | Both | It runs on NVIDIA, AMD and Intel graphics |

**What can overlap:** step 6 doesn't wait for the trial. Nor do the parts of step 8 that don't draw (sound files, MIDI, reading videos, the web features), or step 9. Step 5 waits for the trial's decision, and for the 2D graph to be removed on the Mac side (#671), so that we don't move drawing code that's about to go.

**Why OpenGL runs on Windows at all (steps 2 and 6):** it gives us a working app to build on early, something to compare Vulkan with on the same PC, and a fallback that's known to work.

## Working on two machines

- The Windows machine never has to build the Mac app. GitHub builds it for every PR, and that's free for public repositories.
- A PR that changes shared drawing also needs the drawing tests to pass on a real Mac. That's done on the Mac side before it merges.
- A new visual made on the Mac goes through the drawing interface as soon as its folder uses it. Until the Vulkan version can draw it, the Windows app says so on the node instead of showing something wrong.

## Risks

| Risk | What we do about it |
|---|---|
| Presets look different or load with a hitch | The trial measures both on real presets, before anything else is built on it |
| projectM's makers go another way with Vulkan, and we maintain our version alone | Talk to them during the trial. Keep our changes in small pieces they could take over |
| A heavy shader hangs the graphics card, and Windows resets it | Zebra saves the show first, says what happened and offers to restart |
| The output stutters when the two screens refresh at different speeds | It has its own thread and its own pass mark in the trial |
| AMD or Intel cards behave differently | Test on borrowed machines before the public version. The startup check refuses what can't work, in plain words |
| Video patents (H.264 and HEVC) | Get advice before the public download. This is still open |

## Time

There's no date here on purpose. Steps 5 and 7 are the bulk of the work, and the trial is what tells us how long they take. We estimate after step 4.
