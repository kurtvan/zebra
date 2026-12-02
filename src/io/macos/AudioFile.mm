#include "io/AudioFile.hpp"

#include <AudioToolbox/ExtendedAudioFile.h>
#include <CoreFoundation/CoreFoundation.h>

namespace gv::io {

namespace {

/// Closes the file when decoding ends, however it ends.
struct FileCloser
{
    ExtAudioFileRef file{nullptr};
    ~FileCloser()
    {
        if (file != nullptr)
            ExtAudioFileDispose(file);
    }
};

auto Failed(const std::filesystem::path& file, const std::string& why) -> DecodedAudio
{
    return {{}, "Couldn't read the audio file \"" + file.filename().string() + "\": " + why};
}

} // namespace

auto DecodeAudioFile(const std::filesystem::path& file, int sampleRate) -> DecodedAudio
{
    std::error_code ec;
    if (!std::filesystem::is_regular_file(file, ec))
        return Failed(file, "the file isn't there.");
    if (sampleRate <= 0)
        return Failed(file, "no sample rate to decode at.");

    const std::string& name = file.native();
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(nullptr, reinterpret_cast<const UInt8*>(name.data()),
                                                           static_cast<CFIndex>(name.size()), false);
    FileCloser closer;
    const OSStatus opened = ExtAudioFileOpenURL(url, &closer.file);
    CFRelease(url);
    if (opened != noErr)
        return Failed(file, "it isn't an audio format this Mac can play.");

    AudioStreamBasicDescription source{};
    UInt32 size = sizeof(source);
    if (ExtAudioFileGetProperty(closer.file, kExtAudioFileProperty_FileDataFormat, &size, &source) != noErr || source.mChannelsPerFrame == 0)
        return Failed(file, "its format couldn't be read.");

    // Ask Core Audio for float samples at our rate: mono stays mono (copied to both sides below), anything
    // wider is mixed down to stereo by the converter.
    const UInt32 channels = source.mChannelsPerFrame == 1 ? 1 : 2;
    AudioStreamBasicDescription client{};
    client.mSampleRate = sampleRate;
    client.mFormatID = kAudioFormatLinearPCM;
    client.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked;
    client.mChannelsPerFrame = channels;
    client.mBitsPerChannel = 32;
    client.mFramesPerPacket = 1;
    client.mBytesPerFrame = channels * sizeof(float);
    client.mBytesPerPacket = client.mBytesPerFrame;
    if (ExtAudioFileSetProperty(closer.file, kExtAudioFileProperty_ClientDataFormat, sizeof(client), &client) != noErr)
        return Failed(file, "it couldn't be converted to " + std::to_string(sampleRate) + " Hz.");

    SInt64 fileFrames = 0;
    size = sizeof(fileFrames);
    ExtAudioFileGetProperty(closer.file, kExtAudioFileProperty_FileLengthFrames, &size, &fileFrames);

    std::vector<float> samples;
    if (fileFrames > 0)
        samples.reserve(static_cast<size_t>(static_cast<double>(fileFrames) * sampleRate / source.mSampleRate + 1) * channels);
    std::vector<float> chunk(4096 * channels);
    for (;;)
    {
        UInt32 frames = 4096;
        AudioBufferList buffers{};
        buffers.mNumberBuffers = 1;
        buffers.mBuffers[0] = {channels, static_cast<UInt32>(chunk.size() * sizeof(float)), chunk.data()};
        if (ExtAudioFileRead(closer.file, &frames, &buffers) != noErr)
            return Failed(file, "it's damaged or cut short.");
        if (frames == 0)
            break;
        samples.insert(samples.end(), chunk.begin(), chunk.begin() + frames * channels);
    }

    if (channels == 2)
        return {std::move(samples), {}};
    DecodedAudio decoded;
    decoded.stereo.reserve(samples.size() * 2);
    for (const float sample : samples)
    {
        decoded.stereo.push_back(sample);
        decoded.stereo.push_back(sample);
    }
    return decoded;
}

} // namespace gv::io
