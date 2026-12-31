# Zebra Windows Compatibility Plan

## Executive Summary

Zebra is currently a macOS-only application that uses several macOS-specific technologies. This plan outlines the work needed to make it cross-platform, with Windows as the primary target.

**Estimated Effort**: 300-500 hours across multiple phases
**Risk Level**: Medium-High (requires substantial refactoring)

---

## Current macOS-Only Dependencies

### 1. **Syphon.framework** (Critical - Milestone 3 feature)
- **Purpose**: Video sharing from other macOS apps
- **Windows Equivalent**: OBS Virtual Camera, Windows GDI capture, or null implementation
- **Complexity**: Medium

### 2. **projectM** (Critical - Core feature)
- **Purpose**: Milkdrop preset rendering, ISF shaders, video effects
- **Status**: libprojectM has Windows support but needs investigation
- **Complexity**: High (requires compatibility testing)

### 3. **macOS-Specific APIs**
- **NSEvent** → Replace with SDL input events
- **CoreMIDI** → Replace with RawMidi or ASIO
- **NSApplication** → Replace with SDL event loop
- **NSView/NSWindow** → Replace with SDL windows
- **Complexity**: Medium

### 4. **App Bundle Structure**
- **Purpose**: macOS app packaging
- **Windows Equivalent**: Single executable or installer (NSIS/Inno Setup)
- **Complexity**: Low

### 5. **macOS Display APIs**
- **Purpose**: Display management, fullscreen handling
- **Windows Equivalent**: SDL handles this cross-platform
- **Complexity**: Low-Medium

---

## Phased Implementation Plan

### Phase 1: Foundation (Weeks 1-4)

#### 1.1 Update CMakeLists.txt
- Remove macOS-only check: `if(NOT APPLE) message(FATAL_ERROR ...)`
- Add Windows toolchain support
- Configure platform-specific compiler flags
- Add Windows SDK dependencies

#### 1.2 Setup Windows Build Environment
- Configure Visual Studio toolchain
- Setup SDL2 for Windows (prebuilt binaries)
- Setup OpenGL for Windows (GLEW/GLAD)
- Configure CMake presets for MSVC and MinGW

#### 1.3 Create Platform Abstraction Layer
- Create `src/common/platform/` directory
- Abstract macOS vs Windows differences
- Provide default implementations for all platforms

#### 1.4 Setup Third-Party Windows Dependencies
- SDL2 for Windows (v2.30+)
- OpenGL (via glad/glfw)
- RawMidi for MIDI support
- nlohmann/json (already cross-platform)

**Deliverables**:
- `CMakeLists.txt` updated for Windows
- Working Visual Studio build configuration
- Working MinGW build configuration
- Basic cross-platform build verification

---

### Phase 2: Core Platform Abstractions (Weeks 5-8)

#### 2.1 Input System
- **File**: `src/common/platform/SDLInput.hpp/.cpp`
- Wrap SDL events in platform-agnostic API
- Handle macOS modifier key differences (Cmd vs Ctrl)
- Handle fullscreen/window toggling

#### 2.2 Audio Input/Output
- **File**: `src/io/SDLAudioInput.cpp/.cpp`
- **File**: `src/io/SDLAudioOutput.cpp/.cpp`
- Use SDL audio for both platforms
- Handle CoreMIDI → RawMidi migration
- Support ASIO for Windows pro-audio

#### 2.3 Display Management
- **File**: `src/app/macos/Displays.hpp/.mm` → `src/common/platform/Displays.hpp/.cpp`
- Abstract macOS display APIs
- Handle fullscreen/window behavior differences
- Support multiple monitors

#### 2.4 File Dialogs
- **File**: `src/app/macos/FileDialog.hpp/.mm` → Cross-platform version
- Use SDL file dialogs or native Windows dialogs
- Handle macOS Finder → Windows Explorer differences

#### 2.5 MIDI Support
- **File**: `src/io/macOS/CoreMidiInput.mm` → `src/common/platform/RawMidiInput.cpp`
- Replace CoreMIDI with RawMidi
- Handle MIDI channel/CC mapping differences

**Deliverables**:
- Working audio input/output on Windows
- Working MIDI input on Windows
- Working file dialogs on Windows
- Working display/window management

---

### Phase 3: Visualizer Engine (Weeks 9-14)

#### 3.1 ProjectM Investigation
- **Action**: Test libprojectM on Windows
- **Options**:
  - Use existing libprojectM Windows builds
  - Port from macOS version
  - Use alternative visualizer framework

#### 3.2 Syphon Replacement
- **Options**:
  - OBS Virtual Camera (recommended for Windows)
  - Windows GDI/DX capture
  - Null implementation for development
  - DirectShow/GraphEdit for custom sources

#### 3.3 OpenGL Compatibility
- Ensure OpenGL 3.3+ works on Windows
- Handle driver differences
- Test on various GPU drivers

#### 3.4 Video Sources
- **File**: `src/io/macOS/FileVideoSource.mm` → Cross-platform
- **File**: `src/io/macOS/SteppedVideoSource.mm` → Cross-platform
- **File**: `src/io/macOS/SyphonVideoSource.mm` → OBS wrapper or null
- **File**: `src/io/macOS/VideoFrames.mm` → Cross-platform
- **File**: `src/io/macOS/VideoWriter.mm` → Cross-platform

**Deliverables**:
- Working projectM on Windows (or documented alternative)
- Syphon replacement implemented
- Video file loading/playing on Windows
- Basic visualizer functionality

---

### Phase 4: Application Shell (Weeks 15-18)

#### 4.1 Menu System
- **File**: `src/app/macos/Menu.hpp/.mm` → Cross-platform
- Replace macOS menu bar with ImGui menu
- Handle OS-specific menu behaviors

#### 4.2 Window Management
- **File**: `src/app/macos/Window.hpp/.mm` → Cross-platform
- Handle window lifecycle differences
- Implement window dragging on Windows

#### 4.3 Output Window
- **File**: `src/app/macos/OutputWindow.mm` → Cross-platform
- Handle fullscreen on Windows
- Implement proper window composition

#### 4.4 Display Refresh
- **File**: `src/app/macos/DisplayRefresh.hpp/.mm` → Cross-platform
- Handle vsync/driver differences

**Deliverables**:
- Working menu system on Windows
- Working window management
- Proper fullscreen support

---

### Phase 5: Polish & Testing (Weeks 19-22)

#### 5.1 Cross-Platform Testing
- Test on Windows 10/11
- Test on various GPU drivers
- Test on different screen resolutions
- Test audio device compatibility

#### 5.2 Performance Optimization
- Optimize for Windows GPU drivers
- Tune OpenGL settings
- Handle thread affinity on Windows

#### 5.3 User Experience
- Fix platform-specific bugs
- Polish UI differences
- Ensure proper error handling

#### 5.4 Distribution
- Create Windows installer (NSIS/Inno Setup)
- Setup auto-updater
- Create documentation

**Deliverables**:
- Working Windows build
- Windows installer
- Performance benchmarks
- Bug report and resolution

---

## Platform Abstraction Strategy

### Design Principles

1. **Prefer SDL for everything possible**
   - Input events
   - Audio
   - File dialogs
   - Window creation

2. **Create minimal platform-specific code**
   - Keep platform code in `src/common/platform/`
   - Default implementations in `src/common/platform/default/`
   - Platform-specific overrides in `src/common/platform/macos/` and `src/common/platform/windows/`

3. **Use feature detection, not platform detection**
   - Check for available features, not OS
   - Provide fallback implementations

4. **Maintain backward compatibility**
   - Don't break existing functionality
   - Add new features incrementally

### File Migration Map

| Current Location | New Location | Action |
|-----------------|--------------|--------|
| `src/app/macos/` | `src/common/platform/` | Migrate |
| `src/io/macOS/` | `src/common/platform/` | Migrate |
| `third_party/Syphon/` | Optional/legacy | Deprecate |
| `third_party/projectm/` | Keep or replace | Investigate |

---

## Technical Challenges & Solutions

### Challenge 1: projectM on Windows
**Problem**: libprojectM is primarily macOS-focused
**Solution**:
- Option A: Use libprojectM Windows fork (if available)
- Option B: Implement custom visualizer using OpenGL
- Option C: Use existing Windows visualizer (e.g., libuv-based)

### Challenge 2: Syphon Alternative
**Problem**: Syphon is macOS-only
**Solution**:
- OBS Virtual Camera (best option)
- Windows GDI capture API
- DirectShow filters
- Null implementation for testing

### Challenge 3: MIDI on Windows
**Problem**: CoreMIDI is macOS-only
**Solution**:
- RawMidi library (cross-platform)
- ASIO for professional audio
- Direct input from MIDI controllers

### Challenge 4: OpenGL on Windows
**Problem**: Driver differences, older drivers
**Solution**:
- Use GLEW/GLAD for OpenGL bindings
- Handle shader compilation errors gracefully
- Provide fallback implementations
- Test on minimum supported drivers

### Challenge 5: File Dialogs
**Problem**: macOS Finder vs Windows Explorer
**Solution**:
- Use SDL file dialogs for consistency
- Or native dialogs per platform
- Handle file path separators

---

## Testing Strategy

### Unit Tests
- Run existing Catch2 tests on Windows
- Add Windows-specific tests
- Test MIDI input/output
- Test audio input/output

### Integration Tests
- Test full scene loading
- Test preset loading
- Test shader compilation
- Test video playback

### Performance Tests
- Benchmark frame rates
- Measure memory usage
- Test on various GPU configurations

### Compatibility Tests
- Windows 10/11
- Various GPU drivers (NVIDIA, AMD, Intel)
- Different screen resolutions
- Multi-monitor setups

---

## Deliverables Timeline

| Phase | Duration | Key Deliverables |
|-------|----------|------------------|
| Phase 1 | 4 weeks | CMake Windows support, Visual Studio build |
| Phase 2 | 4 weeks | Cross-platform audio, MIDI, file dialogs |
| Phase 3 | 6 weeks | projectM on Windows, Syphon replacement |
| Phase 4 | 4 weeks | Menu system, window management |
| Phase 5 | 4 weeks | Testing, optimization, installer |
| **Total** | **22 weeks** | **~550 hours** |

---

## Risk Assessment

### High Risk
- **projectM Windows compatibility**: May require complete rewrite
- **OpenGL driver issues**: May need significant OpenGL code changes
- **MIDI implementation**: RawMidi may have limitations

### Medium Risk
- **Audio device compatibility**: Windows audio stack is complex
- **File system differences**: Windows paths, symlinks, etc.
- **Fullscreen behavior**: Different APIs per Windows version

### Low Risk
- **SDL compatibility**: SDL2 is well-tested on Windows
- **OpenGL bindings**: GLEW/GLAD are mature
- **ImGui**: Cross-platform and well-tested

---

## Recommendation

**Start with Phase 1 immediately** to establish a working cross-platform build infrastructure. This will:
1. Confirm what actually breaks on Windows
2. Identify the true scope of platform-specific code
3. Allow incremental progress with quick wins

**Consider alternatives for projectM** if it doesn't work on Windows:
- Use a custom OpenGL visualizer implementation
- Partner with existing Windows visualizer developers
- Consider licensing/libraries that support Windows

**Prioritize core features** (Milkdrop presets, ISF shaders) over Syphon initially:
- Syphon is a nice-to-have feature
- Core visualizer functionality can work without it

---

## Next Steps

1. **Week 1-2**: Update CMakeLists.txt, test basic build on Windows
2. **Week 3-4**: Migrate SDL-based code, test audio/video files
3. **Week 5-6**: Investigate projectM Windows compatibility
4. **Week 7-8**: Implement Syphon alternative
5. **Continue**: Platform abstractions, testing, optimization

**Estimated first working Windows build**: 6-8 weeks from start
