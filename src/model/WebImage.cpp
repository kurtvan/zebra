// The size rule and file types for pictures in a web export. See WebImage.hpp.

#include "model/WebImage.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <set>

namespace gv::model {

namespace {

auto LowerExtension(const std::filesystem::path& file) -> std::string
{
    std::string extension = file.extension().string();
    for (char& c : extension)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return extension;
}

} // namespace

auto FitWebImageSize(ImageSize size) -> ImageSize
{
    const int longest = std::max(size.width, size.height);
    if (longest <= kWebImageLongestSide)
        return size;

    const double scale = double(kWebImageLongestSide) / longest;
    return {
        std::max(1, static_cast<int>(std::lround(size.width * scale))),
        std::max(1, static_cast<int>(std::lround(size.height * scale))),
    };
}

auto IsStillImage(const std::filesystem::path& file) -> bool
{
    static const std::set<std::string> kStill = {".png", ".jpg",  ".jpeg", ".heic", ".heif",
                                                 ".tif", ".tiff", ".bmp",  ".webp"};
    return kStill.contains(LowerExtension(file));
}

auto BrowsersShowImage(const std::filesystem::path& file) -> bool
{
    static const std::set<std::string> kShown = {".png", ".jpg", ".jpeg", ".webp"};
    return kShown.contains(LowerExtension(file));
}

} // namespace gv::model
