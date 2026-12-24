// The ImageIO side of WebImageWriter.hpp: decode, shrink and turn upright in one thumbnail call,
// check for real transparency, then encode.

#include "io/WebImageWriter.hpp"

#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#import <ImageIO/ImageIO.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

#include <algorithm>
#include <vector>

namespace gv::io {

namespace {

auto FileUrl(const std::filesystem::path& file) -> NSURL*
{
    return [NSURL fileURLWithPath:[NSString stringWithUTF8String:file.c_str()]];
}

auto NumberProperty(NSDictionary* properties, CFStringRef key) -> int
{
    NSNumber* number = properties[(__bridge NSString*) key];
    return number ? number.intValue : 0;
}

/// The picture's size as it's seen: EXIF orientations 5 to 8 turn it a quarter.
auto UprightSize(CGImageSourceRef source) -> model::ImageSize
{
    NSDictionary* properties =
        CFBridgingRelease(CGImageSourceCopyPropertiesAtIndex(source, 0, nullptr));
    const int width = NumberProperty(properties, kCGImagePropertyPixelWidth);
    const int height = NumberProperty(properties, kCGImagePropertyPixelHeight);
    const int orientation = NumberProperty(properties, kCGImagePropertyOrientation);

    const bool turned = orientation >= 5 && orientation <= 8;
    return turned ? model::ImageSize{height, width} : model::ImageSize{width, height};
}

/// The picture upright and shrunk to fit; null if it can't be decoded.
auto DecodeForWeb(CGImageSourceRef source) -> CGImageRef
{
    const auto size = model::FitWebImageSize(UprightSize(source));
    NSDictionary* options = @{
        (__bridge NSString*) kCGImageSourceCreateThumbnailFromImageAlways: @YES,
        (__bridge NSString*) kCGImageSourceCreateThumbnailWithTransform: @YES,
        (__bridge NSString*)
        kCGImageSourceThumbnailMaxPixelSize: @(std::max(size.width, size.height)),
    };
    return CGImageSourceCreateThumbnailAtIndex(source, 0, (__bridge CFDictionaryRef) options);
}

/// True if any pixel is at all see-through, not merely stored with an alpha channel.
auto HasRealAlpha(CGImageRef image) -> bool
{
    const CGImageAlphaInfo alpha = CGImageGetAlphaInfo(image);
    const bool storesAlpha = alpha != kCGImageAlphaNone && alpha != kCGImageAlphaNoneSkipFirst &&
                             alpha != kCGImageAlphaNoneSkipLast;
    if (!storesAlpha)
        return false;

    const size_t width = CGImageGetWidth(image);
    const size_t height = CGImageGetHeight(image);
    std::vector<uint8_t> rgba(width * height * 4);
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    CGContextRef context = CGBitmapContextCreate(rgba.data(), width, height, 8, width * 4, space,
                                                 kCGImageAlphaPremultipliedLast);
    CGColorSpaceRelease(space);
    CGContextDrawImage(context, CGRectMake(0, 0, width, height), image);
    CGContextRelease(context);

    for (size_t i = 3; i < rgba.size(); i += 4)
        if (rgba[i] != 255)
            return true;
    return false;
}

/// Encodes `image` to `file` as JPEG or PNG, with no metadata. False if it couldn't.
auto EncodeImage(CGImageRef image, const std::filesystem::path& file, bool asPng) -> bool
{
    UTType* type = asPng ? UTTypePNG : UTTypeJPEG;
    CGImageDestinationRef destination = CGImageDestinationCreateWithURL(
        (__bridge CFURLRef) FileUrl(file), (__bridge CFStringRef) type.identifier, 1, nullptr);
    if (destination == nullptr)
        return false;

    NSDictionary* options = @{
        (__bridge NSString*)
        kCGImageDestinationLossyCompressionQuality: @(model::kWebImageJpegQuality),
    };
    CGImageDestinationAddImage(destination, image,
                               asPng ? nullptr : (__bridge CFDictionaryRef) options);
    const bool written = CGImageDestinationFinalize(destination);
    CFRelease(destination);
    return written;
}

/// True if the picture has nothing the export would strip: no location, no camera, upright as
/// stored and no bigger than the limit. Only then may the original go out as it is.
auto IsAlreadyClean(CGImageSourceRef source) -> bool
{
    NSDictionary* properties =
        CFBridgingRelease(CGImageSourceCopyPropertiesAtIndex(source, 0, nullptr));
    NSDictionary* tiff = properties[(__bridge NSString*) kCGImagePropertyTIFFDictionary];

    const bool hasLocation = properties[(__bridge NSString*) kCGImagePropertyGPSDictionary] != nil;
    const bool namesCamera = tiff[(__bridge NSString*) kCGImagePropertyTIFFMake] != nil ||
                             tiff[(__bridge NSString*) kCGImagePropertyTIFFModel] != nil;
    const bool upright = NumberProperty(properties, kCGImagePropertyOrientation) <= 1;
    const auto size = UprightSize(source);
    const bool smallEnough = model::FitWebImageSize(size) == size;

    return !hasLocation && !namesCamera && upright && smallEnough;
}

/// Shrinks the picture into `target` (extension chosen here). The written path, or empty on failure.
auto WriteShrunkImage(CGImageSourceRef source, std::filesystem::path target)
    -> std::filesystem::path
{
    CGImageRef image = DecodeForWeb(source);
    if (image == nullptr)
        return {};

    const bool asPng = HasRealAlpha(image);
    target.replace_extension(asPng ? ".png" : ".jpg");
    const bool written = EncodeImage(image, target, asPng);
    CGImageRelease(image);
    return written ? target : std::filesystem::path();
}

auto FileSize(const std::filesystem::path& file) -> std::uintmax_t
{
    std::error_code error;
    const auto size = std::filesystem::file_size(file, error);
    return error ? 0 : size;
}

auto CopyOriginal(const std::filesystem::path& from,
                  const std::filesystem::path& folder,
                  const std::string& to) -> model::WrittenImage
{
    std::error_code error;
    std::filesystem::copy_file(from, folder / to, std::filesystem::copy_options::overwrite_existing,
                               error);
    if (error)
        return {to, "Could not copy " + from.string() + ": " + error.message() + "."};
    return {to, ""};
}

} // namespace

auto WriteWebImage(const std::filesystem::path& from,
                   const std::filesystem::path& folder,
                   const std::string& to) -> model::WrittenImage
{
    @autoreleasepool
    {
        std::error_code error;
        std::filesystem::create_directories((folder / to).parent_path(), error);

        CGImageSourceRef source =
            CGImageSourceCreateWithURL((__bridge CFURLRef) FileUrl(from), nullptr);
        const auto written =
            source ? WriteShrunkImage(source, folder / to) : std::filesystem::path();
        const bool clean = source && IsAlreadyClean(source);
        if (source)
            CFRelease(source);

        // A HEIC or TIFF that can't be converted would go out as a picture browsers can't show.
        const bool browsersShowOriginal = model::BrowsersShowImage(from);
        if (written.empty() && !browsersShowOriginal)
            return {to, "Could not convert " + from.string() + " for browsers."};

        const bool shrunk = !written.empty() && FileSize(written) < FileSize(from);
        const bool keepOriginal = written.empty() || (!shrunk && browsersShowOriginal && clean);
        if (!keepOriginal)
            return {std::filesystem::relative(written, folder).string(), ""};

        if (!written.empty() && written != folder / to)
            std::filesystem::remove(written, error);
        return CopyOriginal(from, folder, to);
    }
}

} // namespace gv::io
