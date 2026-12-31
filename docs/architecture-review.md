# Zebra Architecture Review

**Date**: 2026-12-02  
**Author**: Kurt Van  
**Status**: Updated with feedback from initial Windows compatibility plan

---

## Feedback Summary

This review incorporates feedback from an initial Windows compatibility plan review:

- **The original plan overestimated work** and underestimated what's already portable
- **Only ~3,250 lines** of the ~112,000 total are macOS-specific (in `src/app/macos/`, `src/io/macOS/`, and `src/common/paths.mm`)
- **Most code is already portable**: `VideoSource`, `MidiInput`, `VideoWriter`, `VideoFrames`, `AudioFile` are behind pure C++ headers
- **Audio already uses SDL** (`src/io/sdl`)
- **projectM has Windows support** via its own project
- **The real challenges** are:
  1. Video hardware decoding that hands frames to OpenGL without copying
  2. OpenGL 4.1 with shared contexts on multiple threads
  3. Output window and frame timing (`OutputWindow`, `DisplayRefresh`, `WindowSwap`)
- **Recommended approach** (from review):
  1. Portability work on Mac first (one header for OpenGL, macOS code out of shared files, Syphon optional in CMake)
  2. Windows build in GitHub Actions for core layers
  3. Small Windows trial: window, projectM, one preset, audio
  4. Then video files, MIDI, dialogs, menus, output window, Spout
- **Timing**: Wait until after 3D node graph merge (~39,000 lines added) before starting portability work
- **Vulkan**: Keep out of scope

---

## Executive Summary

Zebra is a sophisticated C++20 live visuals application built with SDL2, OpenGL, Dear ImGui, and projectM. The architecture demonstrates excellent layering, separation of concerns, and testability, with a well-defined composition root pattern. While there are macOS-specific dependencies that block Windows deployment, **only ~3,250 lines of code are truly platform-specific**.

This review identifies:
- **Strengths**: Clean layering, testable architecture, excellent documentation
- **Weaknesses**: macOS API coupling in critical paths, external macOS-only dependencies
- **Opportunities**: Platform abstraction via SDL, removing macOS-only dependencies
- **Threats**: Syphon/projectM licensing, single-threaded UI, complex build system

**Key insight from feedback**: The real work is video hardware decoding, OpenGL context sharing across threads, and output window timing - not the amount of platform-specific code.

---

---

## 1. Architectural Layers

### Layer Diagram

```
┌─────────────────────────────────────────────────────────────────┐
│                         App (UI Layer)                           │
│   Shell, GraphEditor, nodes/ panels, menus, windows, output     │
│   Uses: model, engine, library, thumbnails, io (high-level API) │
└─────────────────────────────────────────────────────────────────┘
                             ▲
┌─────────────────────────────────────────────────────────────────┐
│                          Engine Layer                            │
│   Engine, Lanes, Switchers, Clocks, Video/ISF/Field rendering   │
│   Uses: model, isf_gl, scene3d_gl, projectM, SDL, GL            │
└─────────────────────────────────────────────────────────────────┘
                             ▲
┌─────────────────────────────────────────────────────────────────┐
│                          Scene3D Layer                           │
│   Scene3d, Geometry, Particles, Materials, Lights, Camera       │
│   Uses: model, field, common                                     │
└─────────────────────────────────────────────────────────────────┘
                             ▲
┌─────────────────────────────────────────────────────────────────┐
│                          Field Layer                             │
│   FieldCompiler, Noise, Distance, Space, Expression              │
│   Uses: model                                                   │
└─────────────────────────────────────────────────────────────────┘
                             ▲
┌─────────────────────────────────────────────────────────────────┐
│                          ISF Layer                               │
│   IsfHeader, IsfProgram, IsfBuffers                             │
│   Uses: common                                                  │
└─────────────────────────────────────────────────────────────────┘
                             ▲
┌─────────────────────────────────────────────────────────────────┐
│                          Model Layer                             │
│   Performance, Scene, Graph, Node, Wire, Document               │
│   Uses: common, isf (pure parser), json                         │
│   NO GL, NO ImGui, NO SDL, NO threads, NO devices               │
└─────────────────────────────────────────────────────────────────┘
                             ▲
┌─────────────────────────────────────────────────────────────────┐
│                        Common Layer                              │
│   FileStatus, log.hpp, paths.hpp, memory, ThumbnailVisible      │
│   NO dependencies on other layers                               │
└─────────────────────────────────────────────────────────────────┘
┌─────────────────────────────────────────────────────────────────┐
│                        IO Layer                                  │
│   AudioInput, AudioOutput, MidiInput, VideoSource, VideoWriter  │
│   macOS: io/macos/*.mm  SDL: io/sdl/*.cpp                       │
└─────────────────────────────────────────────────────────────────┘
┌─────────────────────────────────────────────────────────────────┐
│                       Library & Thumbnails                       │
│                       External (not in src/)                     │
└─────────────────────────────────────────────────────────────────┘
```

### Layer Analysis

**✅ Excellent Layering**: The layering is clean and well-documented. Lower layers have minimal dependencies, making testing feasible.

**⚠️ Known Violations** (from code-map):
- `Shell.hpp` includes audio/MIDI device headers
- `CanvasNodeContext.cpp` includes `io/VideoSource`
- `VideoManager.cpp` uses `engine/RenderPlan`
- `nodes/NodeUi.hpp` includes `engine/SwitcherClock`

These should be refactored to maintain layer integrity.

---

## 2. Thread Model

### Current Architecture

```
┌────────────────────────────────────────────────────────────────┐
│                    Main Thread (UI)                             │
│  - SDL event loop                                               │
│  - ImGui rendering                                               │
│  - Engine::Tick / Present                                        │
│  - Document / Undo history                                       │
│  - Device management                                            │
└────────────────────────────────────────────────────────────────┘
                              │
┌────────────────────────────────────────────────────────────────┐
│                    Lanes (3 worker threads)                     │
│  - Own GL context each                                          │
│  - projectM instances                                           │
│  - ISF/Field/Camera rendering                                   │
│  - RunJobLoop: job queue + tick                                 │
└────────────────────────────────────────────────────────────────┘
                              │
┌────────────────────────────────────────────────────────────────┐
│                    Output Thread                                │
│  - Shows finished frames to audience display                    │
│  - Own GL context                                               │
└────────────────────────────────────────────────────────────────┘
                              │
┌────────────────────────────────────────────────────────────────┐
│                  Background Threads                             │
│  - Thumbnails (own GL context)                                  │
│  - Library indexer                                              │
│  - AudioClipCache                                               │
│  - LivePreviewServer HTTP server                                │
└────────────────────────────────────────────────────────────────┘
```

### Thread Analysis

**✅ Good Practices**:
- Strict separation of GL contexts per thread
- Lock-free ring buffer for audio input
- Proper fence-based synchronization
- No allocation in audio callbacks

**⚠️ Concerns**:
- Output thread is single-threaded for display
- No explicit GPU multithreading (would need future OpenGL work)
- ProjectM instances are single-threaded per lane

---

## 3. Platform Coupling Analysis

### Critical macOS Dependencies

| Component | macOS API | Impact | Migration Priority |
|-----------|-----------|--------|-------------------|
| `io/macos/Displays` | Core Video display link | Output window positioning | High |
| `io/macos/OutputWindow` | NSView, NSWindow | Native window | High |
| `io/macos/CoreMidiInput.mm` | CoreMIDI | MIDI input | Medium |
| `io/macos/VideoSource` | AVFoundation | Video capture | Medium |
| `io/macos/SteppedVideoSource.mm` | AVAssetReader | Stepped playback | Medium |
| `io/macos/LivePreviewServer` | (none) | HTTP server | Low |
| `App::main` | SDL + macOS glue | Main loop | Medium |

### Critical External Dependencies

| Component | Platform | Alternative | Priority |
|-----------|----------|-------------|----------|
| **Syphon** | macOS-only | OBS Virtual Camera, GDI/DirectDraw | High |
| **projectM** | Cross-platform | Windows fork available | High |
| **CoreMIDI** | macOS-only | RawMidi library | High |
| **NSApplication** | macOS-only | SDL event loop | High |
| **NSEvent** | macOS-only | SDL input | Medium |

---

## 4. Strengths

### 4.1 Clean Separation of Concerns

The layering is exemplary for a C++ graphics application:
- Model layer is pure, testable, and thread-safe
- Engine layer owns all GL and rendering
- UI layer uses only high-level APIs
- Common layer has zero dependencies

### 4.2 Excellent Testability

The architecture supports comprehensive testing:
- Unit tests for pure model code
- GL tests for rendering (with fake contexts)
- Smoke tests for integration
- Node tests with NodeTestKit

### 4.3 Well-Documented Architecture

The `docs/code-map.md` file is exceptional:
- Clear layer diagrams
- Step-by-step guides for adding features
- Glossary of all terms
- Thread model documentation

### 4.4 Performance Optimization

Multiple optimization strategies are in place:
- Per-thread GL contexts
- Fence-based synchronization
- Lock-free audio buffers
- GPU timer queries (no stalls)
- Threaded video decoding
- Shader cache warming

### 4.5 Robust Error Handling

- Crash-recovery copy for documents
- Missing files are tracked and reported
- Validation before graph edits
- Metrics and profiling built-in

---

## 5. Weaknesses

### 5.1 macOS API Coupling

The application is tightly coupled to macOS APIs:
- Output window uses NSView/NSWindow
- CoreMIDI for MIDI input
- AVFoundation for video capture
- Core Video for display refresh timing

### 5.2 External macOS-Only Dependencies

- **Syphon**: No Windows equivalent exists
- **CoreMIDI**: No cross-platform alternative in current setup
- **NSApplication lifecycle**: Tied to macOS event loop

### 5.3 Layering Violations

Several files violate the layering contract:
- `Shell.hpp` includes device headers
- `CanvasNodeContext.cpp` includes `io/VideoSource`
- `VideoManager.cpp` uses `engine/RenderPlan`

These create circular dependencies and reduce testability.

### 5.4 Complex Build System

CMake with projectM submodule and platform-specific patches is complex:
- Platform-specific CMakeLists.txt logic
- Submodule management
- Platform-specific build rules

### 5.5 Limited GPU Multithreading

Single GL context per lane limits GPU utilization:
- Modern GPUs can handle multiple contexts
- No explicit work-stealing or load balancing
- Could benefit from GPU-side parallelism

---

## 6. Opportunities

### 6.1 Platform Abstraction via SDL

SDL2 provides a complete abstraction layer for:
- **Audio**: `SDL_AudioDevice` (input/output)
- **Input**: `SDL_Event` (keyboard, mouse, gamepad)
- **Display**: `SDL_Window` / `SDL_Renderer`
- **Timing**: `SDL_Delay`, `SDL_GetTicks()`

**Migration Path**:
1. Replace `io/macos/` with `io/sdl/` implementations
2. Remove macOS-specific event handling
3. Use SDL for output window creation
4. Keep only macOS glue for native menu integration

### 6.2 Syphon Alternatives

**Option 1: OBS Virtual Camera** (Recommended)
- Free, open-source
- Works with any OpenGL app
- Cross-platform
- Lower overhead than Syphon

**Option 2: Windows GDI/DirectShow**
- Built-in Windows capabilities
- Lower quality but simpler
- Can be wrapped in SDL

**Option 3: RenderDoc/NDI**
- NDI is cross-platform
- Higher latency
- Better for professional broadcast

### 6.3 CoreMIDI Alternatives

**RawMidi Library**
- Cross-platform MIDI handling
- Simple API
- Already used in many projects

**Alternative: PortMidi**
- Cross-platform
- Widely used
- Slightly more complex

### 6.4 NSApplication Abstraction

**Option 1: Remove NSApplication entirely**
- Use SDL main loop
- No native menus (or use SDL menus)
- Loss of native look/feel

**Option 2: SDL with native menu bridge**
- Keep NSApplication for menu bar
- Use SDL for everything else
- Hybrid approach (current)

### 6.5 Code Quality Improvements

**Refactoring Opportunities**:
1. Fix layering violations
2. Extract pure interfaces
3. Add more unit tests for edge cases
4. Improve error messages
5. Document complex algorithms

---

## 7. Threats

### 7.1 External Dependency Risks

| Dependency | Risk | Mitigation |
|------------|------|------------|
| projectM | License changes | Test Windows fork |
| Syphon | No alternative | OBS Virtual Camera |
| OpenGL | Driver changes | Test on multiple GPUs |
| SDL2 | EOL concerns | SDL3 migration |

### 7.2 Technical Debt

- Layering violations accumulate
- Platform-specific code grows
- Test coverage may be incomplete
- CMake complexity increases

### 7.3 Performance Bottlenecks

- Single-threaded UI limits responsiveness
- GPU multithreading not utilized
- Memory fragmentation in long sessions
- Shader cache can grow large

### 7.4 Platform Limitations

- macOS-only features can't be replaced
- Some APIs have no Windows equivalent
- Testing on Windows is slower
- Native look-and-feel differs

---

## 8. Recommendations

### 8.1 Short-Term (1-2 months)

**High Priority**:
1. **Document current architecture** (✅ Done via code-map.md)
2. **Create Windows compatibility plan** (✅ Done)

**Medium Priority**:
3. **Fix layering violations** in Shell and CanvasNodeContext
4. **Add unit tests** for layering violations
5. **Improve error messages** for platform-specific failures

**Timing**: **Do NOT start Windows port yet**. Wait for 3D node graph merge (~39,000 lines) before starting portability work. The portability work should be done on Mac when the architecture is simpler.

---

### 8.2 Medium-Term (3-6 months)

**High Priority**:
1. **Port output window** to SDL (remove NSView/NSWindow)
2. **Add CoreMIDI abstraction** (try RawMidi first)
3. **Test OBS Virtual Camera** with Zebra
4. **Add Windows CI** to GitHub Actions

**Medium Priority**:
5. **Refactor layering violations** systematically
6. **Add GPU multithreading** if performance bottleneck
7. **Improve shader cache** management

### 8.3 Long-Term (6-12 months)

**High Priority**:
1. **Complete SDL migration** for all io/ code
2. **Remove macOS-specific dependencies**
3. **Cross-platform CI/CD pipeline**
4. **Performance profiling** on both platforms

**Medium Priority**:
5. **SDL3 migration** (if SDL2 EOL)
6. **GPU compute shaders** for parallel processing
7. **Memory management improvements**

---

## 9. Migration Path to Windows

**Updated approach based on feedback**:

1. **Do portability work on Mac first** (low cost, high benefit):
   - Create one header for OpenGL abstraction
   - Move macOS code out of shared files
   - Make Syphon optional in CMake

2. **Add Windows CI** for core layers (`common`, `model`, `graphview`, `field`)

3. **Small Windows trial** on real PC with GPU:
   - Window with projectM
   - One preset, one audio input
   - Basic video file playback
   - Test frame rate stability

4. **Then full port**: video files, MIDI, dialogs, menus, output window, Spout

### Revised Phases

#### Phase 1: Portability Work on Mac (Weeks 1-4)
- [ ] Create single OpenGL header abstraction
- [ ] Move macOS code to `src/common/platform/macos/`
- [ ] Make Syphon optional in CMake
- [ ] Setup Windows CI in GitHub Actions

#### Phase 2: Windows Trial (Weeks 5-6)
- [ ] Build minimal Windows application
- [ ] Test on real Windows PC with GPU
- [ ] Verify projectM works on Windows
- [ ] Verify basic video/audio playback
- [ ] Evaluate if frame rate is acceptable

#### Phase 3: Core Platform (Weeks 7-12)
- [ ] Port output window to SDL
- [ ] Add CoreMIDI abstraction (RawMidi)
- [ ] Fix layering violations
- [ ] Port AudioInput/Output to SDL
- [ ] Port VideoSource implementations
- [ ] Test OBS Virtual Camera integration

#### Phase 4: Video & Advanced (Weeks 13-16)
- [ ] Port VideoWriter to Windows
- [ ] Port file dialogs
- [ ] Port menu system
- [ ] Test on various GPU drivers
- [ ] Optimize OpenGL context sharing

#### Phase 5: Polish & Distribution (Weeks 17-20)
- [ ] Performance optimization
- [ ] Memory improvements
- [ ] Final cross-platform testing
- [ ] Windows installer creation
- [ ] Documentation updates

**Estimated timeline**: 20 weeks for full compatibility (reduced from original 22 weeks)
**Alternative**: 8-12 weeks for core features (Milkdrop/ISF, video, audio) with Syphon/MIDI as lower priority

**When to start**: After 3D node graph merge, not now
**Why wait**: The portability work should be done on Mac when the architecture is simpler

---

---

## 10. Conclusion

Zebra's architecture is **well-designed** with excellent layering, testability, and documentation. The main challenge is **macOS-specific dependencies** that must be abstracted or replaced.

**Key Insights**:
- ✅ Clean separation of concerns
- ✅ Excellent testability
- ✅ Only ~3,250 lines are macOS-specific (not the ~100k originally assumed)
- ⚠️ macOS API coupling in critical paths
- ⚠️ External macOS-only dependencies (Syphon, CoreMIDI)
- ✅ Strong performance optimization

**Real Challenges** (from feedback):
1. Video hardware decoding that hands frames to OpenGL without copying
2. OpenGL 4.1 with shared contexts on multiple threads
3. Output window and frame timing

**Verdict**: Zebra is **mature and maintainable**, with a clear path to Windows compatibility through SDL abstraction and dependency replacement. The architecture supports incremental migration, reducing risk.

**Updated Estimate** (from feedback): 20 weeks for full compatibility, or 8-12 weeks for core features. Start after 3D node graph merge.

**Timing**: **Do NOT start Windows port yet**. The portability work should be done on Mac when the architecture is simpler (after 3D node graph merge).

---

## Appendix A: Glossary

| Term | Definition |
|------|------------|
| **Lane** | Render worker thread with own GL context |
| **ProjectM** | MilkDrop preset renderer |
| **ISF** | Interactive Shader Format (`.fs` files) |
| **Field** | Number field at every point in space |
| **Viewport** | Node where scene graph ends |
| **Switcher** | Node that switches between inputs |
| **Signal** | Value from Number output per frame |
| **Modulation** | Signal moving param around slider value |
| **Warm** | Pre-render throwaway frames for GPU cache |

---

## Appendix B: File Size Guidelines

From code-map:
- Split files past **~800 lines**
- Big files to know: `Engine.hpp` (529), `Engine.cpp` (360), `RenderPlan.cpp` (371)

---

*End of Architecture Review*
