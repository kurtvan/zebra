# Zebra Windows Compatibility Plan

## Executive Summary

Zebra is a cross-platform capable application with only ~3,250 lines of macOS-specific code out of ~112,000 total. The real challenges are **video hardware decoding**, **OpenGL context sharing across threads**, and **output window timing** - not the amount of platform-specific code.

**Estimated Effort**: 200-400 hours (reduced from original 300-500)
**Risk Level**: Medium (significant, but manageable)
**Best Time to Start**: After 3D node graph merge

---

## What's Already Portable

Based on code analysis:

### ✅ Already Cross-Platform
- **Audio**: SDL (`src/io/sdl`) already handles audio input/output
- **projectM**: libprojectM has Windows support via its own project
- **OpenGL**: Core rendering code is platform-agnostic
- **Many IO classes**: `VideoSource`, `MidiInput`, `VideoWriter`, `VideoFrames`, `AudioFile` already behind pure C++ headers

### ⚠️ Truly macOS-Specific (~3,250 lines)
- **`src/app/macos/`**: Output window, display refresh timing, menus
- **`src/io/macOS/`**: CoreMIDI, AVFoundation video, native file dialogs
- **`src/common/paths.mm`**: macOS path handling

### ❌ macOS-Only Dependencies
- **Syphon.framework**: No direct Windows equivalent (OBS Virtual Camera is the alternative)
- **CoreMIDI**: Needs RawMidi or ASIO replacement

---

## Real Challenges

### 1. **Video Hardware Decoding** (Highest Priority)
- Current: AVFoundation hardware decoding hands frames to OpenGL
- Windows: Need equivalent hardware decoding → OpenGL pipeline
- Impact: Core feature, affects video playback, ISF presets with video

### 2. **OpenGL Context Sharing** (High Priority)
- Current: Multiple GL contexts on multiple threads (lanes, thumbnails, output)
- Windows: Need to share contexts or use OpenGL 4.1+ properly
- Impact: Performance, stability across GPU drivers (NVIDIA, AMD, Intel)

### 3. **Output Window & Frame Timing** (High Priority)
- Current: `OutputWindow`, `DisplayRefresh`, `WindowSwap` use macOS APIs
- Windows: Need equivalent for smooth 60fps output
- Impact: User experience, frame rate stability

---

## Revised Phased Implementation Plan

### Phase 1: Foundation & Portability (Weeks 1-4)

#### 1.1 Create OpenGL Abstraction Header
- **Goal**: Single header for OpenGL across platforms
- **Action**: Move macOS OpenGL code out of shared files
- **Benefit**: Simplifies platform abstraction

#### 1.2 Move macOS Code to Platform Layer
- **Goal**: All macOS code in `src/common/platform/macos/`
- **Action**: 
  - Move `src/app/macos/` → `src/common/platform/macos/`
  - Move `src/io/macOS/` → `src/common/platform/macos/`
  - Update includes in remaining code
- **Benefit**: Clear separation, easier to port

#### 1.3 Update CMakeLists.txt
- Remove macOS-only checks
- Add Windows toolchain support (MSVC, MinGW, Clang)
- Configure platform-specific compiler flags
- Make Syphon optional in CMake

**Deliverables**:
- Single OpenGL header abstraction
- All macOS code in platform directory
- Working CMake for both macOS and Windows
- Syphon optional (can be disabled)

---

### Phase 2: Windows Build Verification (Weeks 5-6)

#### 2.1 Small Windows Trial
- **Goal**: Verify basic functionality on Windows
- **Setup**:
  - Single window with projectM
  - One preset, one audio input
  - Basic video file playback
- **Test**: Does it hold frame rate?
- **Impact**: Only proceed if this works

#### 2.2 Windows CI Setup
- Add GitHub Actions for Windows builds
- Test `common`, `model`, `graphview`, `field` layers
- Run their unit tests
- **Benefit**: CI validation before full port

**Deliverables**:
- Working Windows build (minimal)
- Windows CI pipeline
- Test results from Windows trial

---

### Phase 3: Core Platform Features (Weeks 7-12)

#### 3.1 Port Output Window
- Move `OutputWindow`, `DisplayRefresh`, `WindowSwap` to SDL
- Handle fullscreen behavior on Windows
- Ensure smooth frame timing

#### 3.2 Port Video Sources
- `FileVideoSource`: AVFoundation → Windows Media Foundation
- `SteppedVideoSource`: AVAssetReader → Windows equivalent
- `VideoWriter`: AVAssetWriter → Windows Media Foundation

#### 3.3 Port MIDI Input
- `CoreMidiInput.mm` → `RawMidiInput.cpp`
- Handle MIDI channel/CC mapping

#### 3.4 Port File Dialogs
- `macOS/FileDialog.mm` → SDL or native Windows dialogs

**Deliverables**:
- Working output window on Windows
- Video file playback on Windows
- MIDI input on Windows
- File dialogs on Windows

---

### Phase 4: Syphon & Advanced Features (Weeks 13-16)

#### 4.1 Syphon Replacement
- **Option 1**: OBS Virtual Camera (recommended)
- **Option 2**: Windows GDI/DirectShow capture
- **Option 3**: Null implementation for testing

#### 4.2 OpenGL Context Sharing
- Implement context sharing across threads
- Test on various GPU drivers
- Handle driver-specific behaviors

#### 4.3 Advanced Features
- Menu system (ImGui menus)
- Window management
- Additional polish

**Deliverables**:
- Syphon alternative working
- OpenGL context sharing working
- Advanced features polished

---

### Phase 5: Testing & Optimization (Weeks 17-20)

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

2. **Minimal platform-specific code**
   - Keep platform code in `src/common/platform/`
   - Default implementations in `src/common/platform/default/`
   - Platform-specific overrides in `src/common/platform/macos/` and `src/common/platform/windows/`

3. **Feature detection, not platform detection**
   - Check for available features, not OS
   - Provide fallback implementations

4. **Maintain backward compatibility**
   - Don't break existing functionality
   - Add new features incrementally

### Migration Map

| Current Location | New Location | Action |
|-----------------|--------------|--------|
| `src/app/macos/` | `src/common/platform/` | Migrate |
| `src/io/macOS/` | `src/common/platform/` | Migrate |
| `third_party/Syphon/` | Optional/legacy | Deprecate |
| `third_party/projectm/` | Keep or replace | Investigate Windows fork |

---

## Technical Challenges & Solutions

### Challenge 1: Video Hardware Decoding
**Problem**: AVFoundation → OpenGL pipeline needs Windows equivalent  
**Solution**:
- Windows Media Foundation for hardware decoding
- Direct3V11 texture uploads to OpenGL
- Or software decode for simplicity (higher CPU, lower GPU load)

### Challenge 2: OpenGL Context Sharing
**Problem**: Sharing contexts across threads on Windows  
**Solution**:
- Use OpenGL 4.1+ with explicit context sharing
- Or use separate contexts with fence-based synchronization
- Test on NVIDIA (NVIDIA Texture Sharing), AMD, Intel drivers

### Challenge 3: Output Window Timing
**Problem**: macOS display link has no Windows equivalent  
**Solution**:
- Use SDL vsync (disabled, with timeout)
- Or implement custom display refresh timing
- Accept slight frame rate variance

### Challenge 4: Syphon Alternative
**Problem**: Syphon is macOS-only  
**Solution**:
- OBS Virtual Camera (best option, free, cross-platform)
- Windows GDI/DirectDraw capture
- Null implementation for development

### Challenge 5: MIDI on Windows
**Problem**: CoreMIDI is macOS-only  
**Solution**:
- RawMidi library (cross-platform)
- ASIO for professional audio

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
| Phase 1 | 4 weeks | OpenGL abstraction, macOS code migration, CMake Windows support |
| Phase 2 | 2 weeks | Windows trial build, Windows CI pipeline |
| Phase 3 | 6 weeks | Output window, video sources, MIDI input, file dialogs |
| Phase 4 | 4 weeks | Syphon replacement, OpenGL context sharing |
| Phase 5 | 4 weeks | Testing, optimization, installer |
| **Total** | **20 weeks** | **~400 hours** |

---

## Risk Assessment

### High Risk
- **Video hardware decoding**: May require significant work
- **OpenGL context sharing**: Driver-specific issues possible
- **Output timing**: May not match macOS frame-perfect behavior

### Medium Risk
- **Audio device compatibility**: Windows audio stack is complex
- **File system differences**: Windows paths, symlinks, etc.
- **Fullscreen behavior**: Different APIs per Windows version

### Low Risk
- **SDL compatibility**: SDL2 is well-tested on Windows
- **OpenGL bindings**: GLEW/GLAD are mature
- **ImGui**: Cross-platform and well-tested
- **projectM**: Has Windows support

---

## Recommendations

### 1. **Don't Start Now**
- Wait for 3D node graph merge (~39,000 lines)
- Do portability work on Mac first
- This is the right time to refactor

### 2. **Test on Real Windows PC**
- CI machines have no real graphics card
- Need real GPU to test OpenGL context sharing
- Test on NVIDIA, AMD, Intel drivers

### 3. **Keep Vulkan Out**
- Not recommended for this project
- Focus on OpenGL compatibility

### 4. **Prioritize Core Features**
- Milkdrop/ISF first
- Syphon is lower priority
- Video files are essential, Syphon is nice-to-have

---

## Next Steps

1. **After 3D node graph merge**: Start with Phase 1 (portability work)
2. **Week 1-4**: Create OpenGL abstraction, move macOS code
3. **Week 5-6**: Test on Windows, setup CI
4. **Week 7-12**: Port core features (window, video, audio, MIDI)
5. **Continue**: Advanced features, testing, optimization

**Estimated first working Windows build**: 6-8 weeks from portability work (after 3D node graph merge)
