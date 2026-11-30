#include "io/VideoProbe.hpp"

#import <AVFoundation/AVFoundation.h>

namespace gv::io {

auto VideoSeconds(const std::filesystem::path& file) -> double
{
    @autoreleasepool
    {
        NSURL* url = [NSURL fileURLWithPath:[NSString stringWithUTF8String:file.c_str()]];
        AVURLAsset* asset = [AVURLAsset URLAssetWithURL:url options:@{AVURLAssetPreferPreciseDurationAndTimingKey : @NO}];
        const CMTime duration = asset.duration; // reads the header (synchronously)
        return CMTIME_IS_NUMERIC(duration) ? CMTimeGetSeconds(duration) : 0.0;
    }
}

} // namespace gv::io
