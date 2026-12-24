// VideoWriter on AVFoundation: an AVAssetWriter with a pixel buffer adaptor for the frames and an AAC audio input
// fed float PCM (see io/VideoWriter.hpp).

#include "io/VideoWriter.hpp"

#import <AVFoundation/AVFoundation.h>
#import <CoreMedia/CoreMedia.h>
#import <CoreVideo/CoreVideo.h>

#include <chrono>
#include <cstring>
#include <deque>
#include <thread>

namespace gv::io {

namespace {

constexpr auto kInputTimeout = std::chrono::seconds(30); //!< Waiting for the encoder to take more.

auto CodecOf(VideoCodec codec) -> AVVideoCodecType
{
    return codec == VideoCodec::Hevc ? AVVideoCodecTypeHEVC : AVVideoCodecTypeH264;
}

auto AudioBitRate(VideoQuality quality) -> int
{
    return quality == VideoQuality::Good ? 160'000 : quality == VideoQuality::High ? 256'000 : 320'000;
}

auto VideoInput(const EncoderSettings& encoding) -> AVAssetWriterInput*
{
    NSDictionary* compression = @{
        AVVideoAverageBitRateKey : @(VideoBitRate(encoding)),
        AVVideoExpectedSourceFrameRateKey : @(encoding.fps),
        AVVideoMaxKeyFrameIntervalKey : @(encoding.fps * 2),
    };

    NSDictionary* output = @{
        AVVideoCodecKey : CodecOf(encoding.codec),
        AVVideoWidthKey : @(encoding.width),
        AVVideoHeightKey : @(encoding.height),
        AVVideoCompressionPropertiesKey : compression,
        AVVideoColorPropertiesKey : @{
            AVVideoColorPrimariesKey : AVVideoColorPrimaries_ITU_R_709_2,
            AVVideoTransferFunctionKey : AVVideoTransferFunction_ITU_R_709_2,
            AVVideoYCbCrMatrixKey : AVVideoYCbCrMatrix_ITU_R_709_2,
        },
    };

    AVAssetWriterInput* input = [AVAssetWriterInput assetWriterInputWithMediaType:AVMediaTypeVideo
                                                                   outputSettings:output];
    input.expectsMediaDataInRealTime = NO;
    return input;
}

auto AudioInput(const EncoderSettings& encoding) -> AVAssetWriterInput*
{
    NSDictionary* output = @{
        AVFormatIDKey : @(kAudioFormatMPEG4AAC),
        AVSampleRateKey : @(encoding.sampleRate),
        AVNumberOfChannelsKey : @2,
        AVEncoderBitRateKey : @(AudioBitRate(encoding.quality)),
    };

    AVAssetWriterInput* input = [AVAssetWriterInput assetWriterInputWithMediaType:AVMediaTypeAudio
                                                                   outputSettings:output];
    input.expectsMediaDataInRealTime = NO;
    return input;
}

/// Interleaved stereo 32-bit float PCM at `sampleRate`: what AppendAudio is given.
auto FloatStereoFormat(int sampleRate) -> CMAudioFormatDescriptionRef
{
    AudioStreamBasicDescription pcm{};
    pcm.mSampleRate = sampleRate;
    pcm.mFormatID = kAudioFormatLinearPCM;
    pcm.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked;
    pcm.mBytesPerPacket = 8;
    pcm.mFramesPerPacket = 1;
    pcm.mBytesPerFrame = 8;
    pcm.mChannelsPerFrame = 2;
    pcm.mBitsPerChannel = 32;
    CMAudioFormatDescriptionRef format = nullptr;
    CMAudioFormatDescriptionCreate(kCFAllocatorDefault, &pcm, 0, nullptr, 0, nullptr, nullptr, &format);
    return format;
}

/// Bits per pixel per frame. H.264 at High gives about 20 Mbit/s for 1080p30.
auto BitsPerPixel(VideoQuality quality) -> double
{
    switch (quality)
    {
        case VideoQuality::Good:
            return 0.2;
        case VideoQuality::High:
            return 0.32;
        case VideoQuality::Best:
            return 0.5;
    }
    return 0.32;
}

/// A new MP4 writer at `file`, replacing any file there. Nil with `error` set if it can't be made.
auto CreateAssetWriter(const std::filesystem::path& file, std::string& error) -> AVAssetWriter*
{
    std::error_code ignored;
    std::filesystem::remove(file, ignored); // AVAssetWriter won't replace a file

    NSURL* url = [NSURL fileURLWithPath:[NSString stringWithUTF8String:file.c_str()]];
    NSError* openError = nil;
    AVAssetWriter* writer = [AVAssetWriter assetWriterWithURL:url
                                                     fileType:AVFileTypeMPEG4
                                                        error:&openError];
    if (writer != nil)
        return writer;

    const std::string name = file.filename().string();
    const std::string reason =
        openError != nil ? ": " + std::string(openError.localizedDescription.UTF8String) : ".";
    error = "Couldn't create the video file \"" + name + "\"" + reason;
    return nil;
}

/// Takes BGRA frames of the encoding's size into the video input.
auto PixelBufferAdaptor(AVAssetWriterInput* video, const EncoderSettings& encoding)
    -> AVAssetWriterInputPixelBufferAdaptor*
{
    NSDictionary* pixels = @{
        (id)kCVPixelBufferPixelFormatTypeKey : @(kCVPixelFormatType_32BGRA),
        (id)kCVPixelBufferWidthKey : @(encoding.width),
        (id)kCVPixelBufferHeightKey : @(encoding.height),
    };

    return [AVAssetWriterInputPixelBufferAdaptor
        assetWriterInputPixelBufferAdaptorWithAssetWriterInput:video
                                   sourcePixelBufferAttributes:pixels];
}

auto UnsupportedSizeMessage(const EncoderSettings& encoding) -> std::string
{
    const std::string size =
        std::to_string(encoding.width) + " x " + std::to_string(encoding.height);
    return "This Mac can't encode a " + size + " video with these settings.";
}

} // namespace

auto VideoBitRate(const EncoderSettings& encoding) -> long long
{
    if (encoding.bitRate > 0)
        return encoding.bitRate;

    const double bitsPerPixel = BitsPerPixel(encoding.quality);
    const bool isHevc = encoding.codec == VideoCodec::Hevc;
    const double codecFactor = isHevc ? 0.66 : 1.0; // HEVC needs about two thirds of the bits

    const double bits =
        bitsPerPixel * codecFactor * encoding.width * encoding.height * encoding.fps;
    return static_cast<long long>(bits);
}

struct VideoWriter::Impl
{
    EncoderSettings settings;
    AVAssetWriter* writer{nil};
    AVAssetWriterInput* video{nil};
    AVAssetWriterInput* audio{nil};
    AVAssetWriterInputPixelBufferAdaptor* adaptor{nil};
    CMAudioFormatDescriptionRef audioFormat{nullptr};
    /// Sound not taken yet: the writer interleaves the two inputs, so either may wait for the other.
    std::deque<CMSampleBufferRef> pendingAudio;
    bool audioEnds{false};   //!< The last sound is pending: the audio input finishes once it's taken.
    bool audioEnded{false};
    std::string error;

    ~Impl()
    {
        for (CMSampleBufferRef sample : pendingAudio)
            CFRelease(sample);
        if (audioFormat != nullptr)
            CFRelease(audioFormat);
    }

    /// Hands the audio input as much of the pending sound as it takes now. False if it refused some.
    auto AppendPendingAudio() -> bool
    {
        while (!pendingAudio.empty() && audio.readyForMoreMediaData)
        {
            const BOOL added = [audio appendSampleBuffer:pendingAudio.front()];
            CFRelease(pendingAudio.front());
            pendingAudio.pop_front();
            if (!added)
                return false;
        }
        if (pendingAudio.empty() && audioEnds && !audioEnded)
        {
            [audio markAsFinished];
            audioEnded = true;
        }
        return true;
    }

    /// Waits until `done()`, meanwhile feeding pending sound (the video may be waiting for it). False on a
    /// timeout or a writer error.
    template <typename Done>
    auto WaitFeedingAudio(Done done) -> bool
    {
        const auto deadline = std::chrono::steady_clock::now() + kInputTimeout;
        while (!done())
        {
            if (!AppendPendingAudio() || writer.status != AVAssetWriterStatusWriting || std::chrono::steady_clock::now() > deadline)
                return false;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return true;
    }

    auto Fail(const std::string& what) -> bool
    {
        if (error.empty())
        {
            error = what;
            if (writer.error != nil)
                error += " (" + std::string(writer.error.localizedDescription.UTF8String) + ")";
        }
        return false;
    }
};

VideoWriter::VideoWriter(std::unique_ptr<Impl> impl)
    : m_impl(std::move(impl))
{
}

VideoWriter::~VideoWriter()
{
    if (m_impl->writer.status == AVAssetWriterStatusWriting)
        Cancel(); // never finished: the file is incomplete
}

auto VideoWriter::Open(const EncoderSettings& encoding, std::string& error)
    -> std::unique_ptr<VideoWriter>
{
    auto impl = std::make_unique<Impl>();
    impl->settings = encoding;

    impl->writer = CreateAssetWriter(encoding.file, error);
    if (impl->writer == nil)
        return nullptr;

    impl->video = VideoInput(encoding);
    impl->adaptor = PixelBufferAdaptor(impl->video, encoding);
    if (encoding.withSound)
        impl->audio = AudioInput(encoding);

    const bool canAddVideo = [impl->writer canAddInput:impl->video];
    const bool canAddAudio = impl->audio == nil || [impl->writer canAddInput:impl->audio];
    if (!canAddVideo || !canAddAudio)
    {
        error = UnsupportedSizeMessage(encoding);
        return nullptr;
    }

    [impl->writer addInput:impl->video];
    if (impl->audio != nil)
        [impl->writer addInput:impl->audio];
    impl->audioFormat = FloatStereoFormat(encoding.sampleRate);

    if (![impl->writer startWriting])
    {
        impl->Fail("Couldn't start writing the video file");
        error = impl->error;
        return nullptr;
    }

    [impl->writer startSessionAtSourceTime:kCMTimeZero];
    return std::unique_ptr<VideoWriter>(new VideoWriter(std::move(impl)));
}

auto VideoWriter::AppendFrame(std::span<const std::uint8_t> bgra, long long frame) -> bool
{
    Impl& impl = *m_impl;
    const int width = impl.settings.width;
    const int height = impl.settings.height;
    if (bgra.size() < static_cast<size_t>(width) * height * 4)
        return impl.Fail("A frame was the wrong size for the video.");
    if (!impl.WaitFeedingAudio([&] { return impl.video.readyForMoreMediaData; }))
        return impl.Fail("The video encoder stopped taking frames");
    CVPixelBufferRef buffer = nullptr;
    if (CVPixelBufferPoolCreatePixelBuffer(nullptr, impl.adaptor.pixelBufferPool, &buffer) != kCVReturnSuccess)
        return impl.Fail("Out of memory for video frames.");
    CVPixelBufferLockBaseAddress(buffer, 0);
    auto* base = static_cast<std::uint8_t*>(CVPixelBufferGetBaseAddress(buffer));
    const size_t stride = CVPixelBufferGetBytesPerRow(buffer);
    const auto row = static_cast<size_t>(width) * 4;
    for (int y = 0; y < height; ++y)
        std::memcpy(base + stride * static_cast<size_t>(y), bgra.data() + row * static_cast<size_t>(y), row);
    CVPixelBufferUnlockBaseAddress(buffer, 0);
    const BOOL added = [impl.adaptor appendPixelBuffer:buffer withPresentationTime:CMTimeMake(frame, impl.settings.fps)];
    CVPixelBufferRelease(buffer);
    return added || impl.Fail("The video encoder refused a frame");
}

auto VideoWriter::AppendAudio(std::span<const float> stereo, int64_t firstFrame, bool last) -> bool
{
    Impl& impl = *m_impl;
    if (impl.audio == nil)
        return true; // a silent video: the sound goes nowhere

    impl.audioEnds = impl.audioEnds || last;
    const auto frames = static_cast<CMItemCount>(stereo.size() / 2);
    if (frames == 0)
        return impl.AppendPendingAudio();
    const size_t bytes = static_cast<size_t>(frames) * 8;
    CMBlockBufferRef block = nullptr;
    if (CMBlockBufferCreateWithMemoryBlock(kCFAllocatorDefault, nullptr, bytes, kCFAllocatorDefault, nullptr, 0, bytes,
                                           kCMBlockBufferAssureMemoryNowFlag, &block) != kCMBlockBufferNoErr)
        return impl.Fail("Out of memory for the video's sound.");
    CMBlockBufferReplaceDataBytes(stereo.data(), block, 0, bytes);
    CMSampleBufferRef sample = nullptr;
    const OSStatus made = CMAudioSampleBufferCreateReadyWithPacketDescriptions(
        kCFAllocatorDefault, block, impl.audioFormat, frames, CMTimeMake(firstFrame, impl.settings.sampleRate), nullptr, &sample);
    CFRelease(block);
    if (made != noErr)
        return impl.Fail("Couldn't prepare the video's sound.");
    impl.pendingAudio.push_back(sample);
    return impl.AppendPendingAudio() || impl.Fail("The audio encoder refused the sound");
}

auto VideoWriter::Finish() -> bool
{
    Impl& impl = *m_impl;
    if (impl.writer.status != AVAssetWriterStatusWriting)
        return impl.Fail("The video file couldn't be finished");
    [impl.video markAsFinished];
    impl.audioEnds = true;
    if (!impl.WaitFeedingAudio([&] { return impl.audioEnded; }))
        return impl.Fail("The audio encoder stopped taking sound");
    dispatch_semaphore_t done = dispatch_semaphore_create(0);
    [impl.writer finishWritingWithCompletionHandler:^{
      dispatch_semaphore_signal(done);
    }];
    dispatch_semaphore_wait(done, DISPATCH_TIME_FOREVER);
    return impl.writer.status == AVAssetWriterStatusCompleted || impl.Fail("The video file couldn't be finished");
}

void VideoWriter::Cancel()
{
    Impl& impl = *m_impl;
    if (impl.writer.status == AVAssetWriterStatusWriting)
        [impl.writer cancelWriting]; // also deletes what was written
    std::error_code ec;
    std::filesystem::remove(impl.settings.file, ec);
}

auto VideoWriter::Error() const -> std::string
{
    return m_impl->error;
}

} // namespace gv::io
