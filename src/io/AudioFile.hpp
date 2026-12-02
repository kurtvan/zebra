#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace gv::io {

/// A whole audio file, decoded.
struct DecodedAudio
{
    std::vector<float> stereo; //!< Interleaved left/right at the rate asked for; mono files play in both.
    std::string error;         //!< Why the file couldn't be decoded, in plain words; empty on success.
};

/// Decodes `file` (WAV, AIFF, MP3, M4A/AAC, FLAC: whatever Core Audio reads) to stereo floats at `sampleRate`,
/// converting the rate if the file's differs. Blocks until the whole file is read, so call it off the main thread.
auto DecodeAudioFile(const std::filesystem::path& file, int sampleRate) -> DecodedAudio;

} // namespace gv::io
