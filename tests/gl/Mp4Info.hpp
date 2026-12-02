#pragma once

// Reads back what a rendered MP4 holds, through AVFoundation (the render tests' independent check of the file).

#include <filesystem>

namespace gv::test {

struct Mp4Info
{
    bool opened{false};
    long long videoFrames{0}; //!< Counted by decoding every frame.
    double videoSeconds{0.0};
    int width{0};
    int height{0};
    bool hasAudio{false};
    double audioSeconds{0.0};
    double audioPeak{0.0}; //!< The loudest decoded sample, 0..1.
};

auto ReadMp4(const std::filesystem::path& file) -> Mp4Info;

} // namespace gv::test
