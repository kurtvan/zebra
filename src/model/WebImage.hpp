#pragma once

// Still images in a web export are made lighter for a page: no bigger than a screen needs, JPEG
// unless they're really see-through, metadata dropped. These are the limits and the size rule
// (pure); io/WebImageWriter.hpp does the resizing, and WriteWebExport (WebExport.hpp) uses it.

#include <filesystem>
#include <functional>
#include <string>

namespace gv::model {

/// The longest side a picture keeps in an export, in pixels. Bigger ones are shrunk to it.
inline constexpr int kWebImageLongestSide = 1920;

/// The JPEG quality (0..1) an opaque picture is saved at: no visible loss on a photo.
inline constexpr double kWebImageJpegQuality = 0.82;

struct ImageSize {
    int width{0};
    int height{0};

    auto operator==(const ImageSize&) const -> bool = default;
};

/// `size` shrunk to fit kWebImageLongestSide on its longest side, keeping its shape (at least
/// 1 x 1). Never enlarged.
auto FitWebImageSize(ImageSize size) -> ImageSize;

/// True for the still pictures an export shrinks, by extension: PNG, JPEG, HEIC, TIFF, BMP, WebP.
auto IsStillImage(const std::filesystem::path& file) -> bool;

/// True for the pictures every browser shows as they are: PNG, JPEG, WebP.
auto BrowsersShowImage(const std::filesystem::path& file) -> bool;

/// A picture written into an export folder: where it went (its extension may have changed to
/// .jpg or .png), or why it couldn't be.
struct WrittenImage {
    std::string to;      //!< Relative to the folder, as WebExportCopy::to.
    std::string failure; //!< A sentence; empty if it worked.
};

/// Writes picture `from` into `folder` as `to` for the web (WriteWebImage in io/WebImageWriter).
using WriteImageForWeb = std::function<WrittenImage(const std::filesystem::path& from,
                                                    const std::filesystem::path& folder,
                                                    const std::string& to)>;

} // namespace gv::model
