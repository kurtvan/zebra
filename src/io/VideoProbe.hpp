#pragma once

#include <filesystem>

namespace gv::io {

/// The length of the video file in seconds, or 0 if it can't be read. Blocks while it reads the file's
/// header, so call it off the main thread (the library indexer does).
auto VideoSeconds(const std::filesystem::path& file) -> double;

} // namespace gv::io
