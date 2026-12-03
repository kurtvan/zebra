// AVFoundation readback of a rendered MP4 for the render tests (see Mp4Info.hpp).

#include "gl/Mp4Info.hpp"

#import <AVFoundation/AVFoundation.h>

#include <algorithm>
#include <cmath>

namespace gv::test {

namespace {

/// Decodes every frame of `track`, counting them; for audio, also finds the loudest sample.
auto CountSamples(AVAsset* asset, AVAssetTrack* track, NSDictionary* settings, double* peak) -> long long
{
    NSError* error = nil;
    AVAssetReader* reader = [AVAssetReader assetReaderWithAsset:asset error:&error];
    AVAssetReaderTrackOutput* output = [AVAssetReaderTrackOutput assetReaderTrackOutputWithTrack:track outputSettings:settings];
    [reader addOutput:output];
    if (![reader startReading])
        return -1;
    long long count = 0;
    while (CMSampleBufferRef sample = [output copyNextSampleBuffer])
    {
        count += CMSampleBufferGetNumSamples(sample);
        CMBlockBufferRef block = CMSampleBufferGetDataBuffer(sample);
        if (peak != nullptr && block != nullptr)
        {
            size_t length = 0;
            char* data = nullptr;
            CMBlockBufferGetDataPointer(block, 0, nullptr, &length, &data);
            const auto* floats = reinterpret_cast<const float*>(data);
            for (size_t i = 0; i < length / sizeof(float); ++i)
                *peak = std::max(*peak, static_cast<double>(std::fabs(floats[i])));
        }
        CFRelease(sample);
    }
    return count;
}

} // namespace

auto ReadMp4(const std::filesystem::path& file) -> Mp4Info
{
    Mp4Info info;
    @autoreleasepool
    {
        AVURLAsset* asset = [AVURLAsset URLAssetWithURL:[NSURL fileURLWithPath:@(file.c_str())] options:nil];
        AVAssetTrack* video = [asset tracksWithMediaType:AVMediaTypeVideo].firstObject;
        AVAssetTrack* audio = [asset tracksWithMediaType:AVMediaTypeAudio].firstObject;
        if (video == nil)
            return info;
        info.opened = true;
        info.width = static_cast<int>(video.naturalSize.width);
        info.height = static_cast<int>(video.naturalSize.height);
        info.videoSeconds = CMTimeGetSeconds(video.timeRange.duration);
        info.videoFrames = CountSamples(asset, video, @{(id)kCVPixelBufferPixelFormatTypeKey : @(kCVPixelFormatType_32BGRA)}, nullptr);
        if (audio != nil)
        {
            info.hasAudio = true;
            info.audioSeconds = CMTimeGetSeconds(audio.timeRange.duration);
            NSDictionary* pcm = @{AVFormatIDKey : @(kAudioFormatLinearPCM), AVLinearPCMBitDepthKey : @32, AVLinearPCMIsFloatKey : @YES,
                                  AVLinearPCMIsNonInterleaved : @NO, AVLinearPCMIsBigEndianKey : @NO};
            CountSamples(asset, audio, pcm, &info.audioPeak);
        }
    }
    return info;
}

} // namespace gv::test
