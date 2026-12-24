#pragma once

// The fallback clip a web export holds for browsers without WebGL 2: fallback.mp4, a short
// loopable H.264 video of the scene, without sound. These are its settings and the words about it (pure); the
// app's WebFallbackRender renders it.

#include <string>

namespace gv::model {

/// The clip's file name in the export folder. The web player (web/src/mount.ts) plays it, muted
/// and looping, when there's no WebGL 2 or the scene won't start.
inline constexpr const char* kFallbackClipName = "fallback.mp4";

/// Ten seconds at 120 BPM is exactly 20 beats, so the clip loops on the beat.
inline constexpr double kFallbackClipSeconds = 10.0;
static_assert(kFallbackClipSeconds * 120.0 / 60.0 == 20.0, "the clip must hold whole beats");
inline constexpr int kFallbackClipFps = 30;

/// About 2.2 Mbit/s at 1280 x 720: a little under 3 MB for the clip, which a page's background
/// can afford.
inline constexpr double kFallbackClipBitsPerPixel = 0.08;

/// How the clip is encoded.
struct FallbackClipSettings {
    int width{1280};      //!< Even.
    int height{720};      //!< Even.
    long long bitRate{0}; //!< Video bits per second.
};

/// The clip for a canvas `canvasWidth` x `canvasHeight`: its shape, at most 1280 x 720 (720 x 1280
/// standing up), even sizes.
auto ChooseFallbackClipSettings(int canvasWidth, int canvasHeight) -> FallbackClipSettings;

/// The sentence the export's message ends with: the clip is ready, or why there's none (`error`).
auto DescribeFallbackClip(const std::string& error) -> std::string;

} // namespace gv::model
