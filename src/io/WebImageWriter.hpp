#pragma once

// Writes a picture into a web export folder made lighter for a page (model/WebImage.hpp's rules),
// with ImageIO: shrunk to fit, turned upright by its EXIF orientation, metadata dropped, JPEG
// unless it's really see-through. Used by Export Scene for Web, on its background thread.

#include "model/WebImage.hpp"

namespace gv::io {

/// Writes picture `from` into `folder` as `to`, its extension changed to .jpg or .png. Keeps the
/// original instead when that's smaller and browsers show it. Safe on any thread.
auto WriteWebImage(const std::filesystem::path& from,
                   const std::filesystem::path& folder,
                   const std::string& to) -> model::WrittenImage;

} // namespace gv::io
