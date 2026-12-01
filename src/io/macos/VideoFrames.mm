#include "io/VideoFrames.hpp"

#include <algorithm>
#include <cmath>

#import <AVFoundation/AVFoundation.h>
#import <CoreVideo/CoreVideo.h>

namespace gv::io {

namespace {

class AssetFrames final : public VideoFrames
{
public:
    AssetFrames(AVAssetReader* reader, AVAssetReaderTrackOutput* output, CGAffineTransform transform, CGSize natural, double duration, int width, int height)
        : m_reader(reader)
        , m_output(output)
        , m_duration(duration)
        , m_width(width)
        , m_height(height)
    {
        // Where each output pixel's centre lands in the decoded frame: fill the upright picture, then undo the
        // rotation the file asks the player to apply.
        const CGRect upright = CGRectApplyAffineTransform(CGRectMake(0, 0, natural.width, natural.height), transform);
        const double scale = std::max(width / upright.size.width, height / upright.size.height);
        const double left = upright.origin.x + (upright.size.width - width / scale) * 0.5;
        const double top = upright.origin.y + (upright.size.height - height / scale) * 0.5;
        m_toFrame = CGAffineTransformConcat(CGAffineTransformMake(1.0 / scale, 0, 0, 1.0 / scale, left, top), CGAffineTransformInvert(transform));
    }

    ~AssetFrames() override
    {
        [m_reader cancelReading];
    }

    auto Next(std::vector<std::uint8_t>& rgba) -> std::optional<double> override
    {
        @autoreleasepool
        {
            CMSampleBufferRef sample = [m_output copyNextSampleBuffer];
            if (sample == nullptr)
                return std::nullopt;
            const double seconds = CMTimeGetSeconds(CMSampleBufferGetPresentationTimeStamp(sample));
            CVImageBufferRef image = CMSampleBufferGetImageBuffer(sample);
            if (image != nullptr)
                Scale(image, rgba);
            CFRelease(sample);
            return image != nullptr ? std::optional(seconds) : std::nullopt;
        }
    }

    auto DurationSeconds() const -> double override
    {
        return m_duration;
    }

private:
    /// Samples the BGRA frame at each output pixel (2 x 2 per pixel, averaged).
    void Scale(CVImageBufferRef image, std::vector<std::uint8_t>& rgba) const
    {
        rgba.assign(static_cast<size_t>(m_width) * m_height * 4, 255);
        CVPixelBufferLockBaseAddress(image, kCVPixelBufferLock_ReadOnly);
        const auto* base = static_cast<const std::uint8_t*>(CVPixelBufferGetBaseAddress(image));
        const size_t stride = CVPixelBufferGetBytesPerRow(image);
        const int frameWidth = static_cast<int>(CVPixelBufferGetWidth(image));
        const int frameHeight = static_cast<int>(CVPixelBufferGetHeight(image));
        for (int y = 0; y < m_height && base != nullptr; ++y)
        {
            std::uint8_t* out = &rgba[static_cast<size_t>(m_height - 1 - y) * m_width * 4]; // bottom-up
            for (int x = 0; x < m_width; ++x, out += 4)
            {
                int sum[3] = {0, 0, 0};
                for (const double dy : {0.25, 0.75})
                {
                    for (const double dx : {0.25, 0.75})
                    {
                        const CGPoint p = CGPointApplyAffineTransform(CGPointMake(x + dx, y + dy), m_toFrame);
                        const int px = std::clamp(static_cast<int>(p.x), 0, frameWidth - 1);
                        const int py = std::clamp(static_cast<int>(p.y), 0, frameHeight - 1);
                        const std::uint8_t* bgra = base + static_cast<size_t>(py) * stride + static_cast<size_t>(px) * 4;
                        for (int c = 0; c < 3; ++c)
                            sum[c] += bgra[2 - c];
                    }
                }
                for (int c = 0; c < 3; ++c)
                    out[c] = static_cast<std::uint8_t>(sum[c] / 4);
            }
        }
        CVPixelBufferUnlockBaseAddress(image, kCVPixelBufferLock_ReadOnly);
    }

    AVAssetReader* m_reader;
    AVAssetReaderTrackOutput* m_output;
    CGAffineTransform m_toFrame{};
    double m_duration{0.0};
    int m_width{0};
    int m_height{0};
};

} // namespace

auto OpenVideoFrames(const std::filesystem::path& file, double startSeconds, int width, int height) -> std::unique_ptr<VideoFrames>
{
    @autoreleasepool
    {
        std::error_code ec;
        if (width <= 0 || height <= 0 || !std::filesystem::is_regular_file(file, ec))
            return nullptr;
        AVURLAsset* asset = [AVURLAsset URLAssetWithURL:[NSURL fileURLWithPath:@(file.c_str())] options:nil];
        // Blocking reads are fine here: previews open videos on their own thread (as the library indexer does).
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
        AVAssetTrack* track = [asset tracksWithMediaType:AVMediaTypeVideo].firstObject;
#pragma clang diagnostic pop
        NSError* error = nil;
        AVAssetReader* reader = track != nil ? [AVAssetReader assetReaderWithAsset:asset error:&error] : nil;
        if (reader == nil)
            return nullptr;
        const CMTime length = asset.duration;
        const double duration = CMTIME_IS_NUMERIC(length) ? CMTimeGetSeconds(length) : 0.0;
        const double start = duration > 0.0 && startSeconds >= duration ? 0.0 : std::max(startSeconds, 0.0);
        reader.timeRange = CMTimeRangeMake(CMTimeMakeWithSeconds(start, 600), kCMTimePositiveInfinity);
        AVAssetReaderTrackOutput* output =
            [AVAssetReaderTrackOutput assetReaderTrackOutputWithTrack:track outputSettings:@{(NSString*) kCVPixelBufferPixelFormatTypeKey: @(kCVPixelFormatType_32BGRA)}];
        output.alwaysCopiesSampleData = NO;
        if (![reader canAddOutput:output])
            return nullptr;
        [reader addOutput:output];
        if (![reader startReading])
            return nullptr;
        return std::make_unique<AssetFrames>(reader, output, track.preferredTransform, track.naturalSize, duration, width, height);
    }
}

} // namespace gv::io
