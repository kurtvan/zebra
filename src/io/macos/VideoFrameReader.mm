// VideoFrameReader on AVFoundation: an AVAssetReader decoding forward from a time, keeping the frame on screen and
// the one after it, so it knows when to move on (see VideoFrameReader.hpp).

#include "io/VideoFrameReader.hpp"

#include "common/log.hpp"

#include <algorithm>

#import <AVFoundation/AVFoundation.h>
#import <CoreVideo/CoreVideo.h>

namespace gv::io {

namespace {

constexpr const char* kLogCategory = "video";
constexpr double kTimeTolerance = 1e-6; //!< A time a hair before a frame's start (rounding) still shows that frame.
constexpr double kLeadInSeconds = 0.5;  //!< Decoding starts this much early, so the frame already showing is found.
constexpr double kSkipAheadSeconds = 2.0; //!< Further ahead than this, starting again beats decoding every frame.

void Release(VideoFrameReader::Frame& frame)
{
    if (frame.pixels != nullptr)
        CVPixelBufferRelease(frame.pixels);
    frame = {};
}

} // namespace

struct VideoFrameReader::Impl
{
    AVURLAsset* asset{nil};
    AVAssetTrack* track{nil};
    AVAssetReader* reader{nil};
    AVAssetReaderTrackOutput* output{nil};
    double duration{0.0};
    std::array<double, 6> transform{1.0, 0.0, 0.0, 1.0, 0.0, 0.0};
    double readFrom{0.0};    //!< Where the reader started decoding.
    Frame current;           //!< On screen.
    Frame next;              //!< Decoded, not on screen yet.
    bool currentIsFirst{false}; //!< The reader's first frame: it also shows before it starts.
    bool finished{false};    //!< The reader has no more frames.

    ~Impl()
    {
        [reader cancelReading];
        Release(current);
        Release(next);
    }

    /// Whether `seconds` can't be reached by decoding forward from the current frame (cheaply).
    auto NeedsNewReader(double seconds) const -> bool
    {
        if (current.pixels == nullptr || seconds < readFrom)
            return true;
        return (seconds < current.seconds && !currentIsFirst) || seconds > current.seconds + kSkipAheadSeconds;
    }

    /// Starts decoding again from a little before `seconds` and takes the first frame.
    void StartReadingAt(double seconds)
    {
        [reader cancelReading];
        Release(current);
        Release(next);
        finished = false;
        readFrom = std::max(0.0, seconds - kLeadInSeconds);
        NSError* error = nil;
        reader = [AVAssetReader assetReaderWithAsset:asset error:&error];
        if (reader == nil)
        {
            GV_LOG_ERROR(kLogCategory, "can't read %s: %s", asset.URL.path.UTF8String, error.localizedDescription.UTF8String);
            return;
        }
        reader.timeRange = CMTimeRangeMake(CMTimeMakeWithSeconds(readFrom, 90000), kCMTimePositiveInfinity);
        NSDictionary* settings = @{
            (NSString*) kCVPixelBufferPixelFormatTypeKey: @(kCVPixelFormatType_32BGRA),
            (NSString*) kCVPixelBufferIOSurfacePropertiesKey: @{},
        };
        output = [AVAssetReaderTrackOutput assetReaderTrackOutputWithTrack:track outputSettings:settings];
        output.alwaysCopiesSampleData = NO;
        if (![reader canAddOutput:output])
            return;
        [reader addOutput:output];
        if ([reader startReading])
            current = ReadNextFrame();
        currentIsFirst = true;
    }

    /// The next decoded frame; no pixels at the end (or on an error).
    auto ReadNextFrame() -> Frame
    {
        while (!finished)
        {
            CMSampleBufferRef sample = [output copyNextSampleBuffer];
            if (sample == nullptr)
            {
                finished = true;
                if (reader.status == AVAssetReaderStatusFailed)
                    GV_LOG_ERROR(kLogCategory, "decoding %s failed: %s", asset.URL.path.UTF8String, reader.error.localizedDescription.UTF8String);
                break;
            }
            Frame frame;
            if (CVImageBufferRef image = CMSampleBufferGetImageBuffer(sample); image != nullptr)
                frame = {CVPixelBufferRetain(image), CMTimeGetSeconds(CMSampleBufferGetPresentationTimeStamp(sample))};
            CFRelease(sample);
            if (frame.pixels != nullptr)
                return frame;
        }
        return {};
    }

    /// Moves on to the last frame that starts at or before `seconds`.
    void AdvanceTo(double seconds)
    {
        while (true)
        {
            if (next.pixels == nullptr)
                next = ReadNextFrame();
            if (next.pixels == nullptr || next.seconds > seconds)
                return;
            Release(current);
            current = next;
            next = {};
            currentIsFirst = false;
        }
    }
};

auto VideoFrameReader::Open(const std::filesystem::path& file) -> std::unique_ptr<VideoFrameReader>
{
    @autoreleasepool
    {
        std::error_code ec;
        if (!std::filesystem::is_regular_file(file, ec))
            return nullptr;
        auto impl = std::make_unique<Impl>();
        impl->asset = [AVURLAsset URLAssetWithURL:[NSURL fileURLWithPath:@(file.c_str())] options:@{AVURLAssetPreferPreciseDurationAndTimingKey: @YES}];
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations" // blocking is fine: a render opens its videos before it starts
        impl->track = [impl->asset tracksWithMediaType:AVMediaTypeVideo].firstObject;
#pragma clang diagnostic pop
        if (impl->track == nil)
            return nullptr;
        const CMTime length = impl->asset.duration;
        impl->duration = CMTIME_IS_NUMERIC(length) ? CMTimeGetSeconds(length) : 0.0;
        const CGAffineTransform t = impl->track.preferredTransform;
        impl->transform = {t.a, t.b, t.c, t.d, t.tx, t.ty};
        impl->StartReadingAt(0.0);
        if (impl->current.pixels == nullptr)
            return nullptr;
        return std::unique_ptr<VideoFrameReader>(new VideoFrameReader(std::move(impl)));
    }
}

VideoFrameReader::VideoFrameReader(std::unique_ptr<Impl> impl)
    : m_impl(std::move(impl))
{
}

VideoFrameReader::~VideoFrameReader() = default;

auto VideoFrameReader::FrameAt(double seconds) -> Frame
{
    @autoreleasepool
    {
        if (m_impl->duration > 0.0)
            seconds = std::min(seconds, m_impl->duration); // after the end: its last frame
        seconds += kTimeTolerance;
        if (m_impl->NeedsNewReader(seconds))
            m_impl->StartReadingAt(seconds);
        m_impl->AdvanceTo(seconds);
        return m_impl->current;
    }
}

auto VideoFrameReader::DurationSeconds() const -> double
{
    return m_impl->duration;
}

auto VideoFrameReader::UprightTransform() const -> std::array<double, 6>
{
    return m_impl->transform;
}

} // namespace gv::io
