#pragma once

// A made-up beat for runs with no audio device: a kick drum on every beat, as interleaved stereo.
// Pure; AudioInput::PlayTestBeat feeds it in place of a device in smoke runs (--smoke-audio).
// Tested in tests/io/test_test_beat.cpp.

#include <cstddef>
#include <cstdint>

namespace gv::io {

constexpr double kTestBeatsPerMinute = 120.0;

/// Writes `frames` stereo frames of the beat into `stereo`, starting `firstFrame` frames after it
/// began, at `sampleRate`.
void FillTestBeat(float* stereo, std::size_t frames, std::uint64_t firstFrame, int sampleRate);

} // namespace gv::io
