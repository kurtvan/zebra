#include "io/AudioClipCache.hpp"
#include "io/AudioFile.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdint>
#include <fstream>
#include <numbers>
#include <unistd.h>

using namespace gv::io;
using Catch::Approx;

namespace {

constexpr double kHz = 440.0;
constexpr double kAmplitude = 0.5;

/// A scratch folder for one test, removed afterwards.
struct TempDir
{
    std::filesystem::path path = std::filesystem::temp_directory_path() / ("gv_test_audio_" + std::to_string(getpid()));
    TempDir()
    {
        std::filesystem::create_directories(path);
    }
    ~TempDir()
    {
        std::filesystem::remove_all(path);
    }
};

void Put(std::ofstream& out, uint32_t value, int bytes)
{
    for (int i = 0; i < bytes; ++i)
        out.put(static_cast<char>((value >> (8 * i)) & 0xff));
}

/// Writes a 16-bit PCM WAV of a 440 Hz sine: the left channel (or the only one) at kAmplitude, the right
/// inverted. Returns the samples written, as the decoder should see them.
auto WriteSineWav(const std::filesystem::path& file, int rate, int channels, int frames) -> std::vector<int16_t>
{
    std::vector<int16_t> samples;
    for (int n = 0; n < frames; ++n)
    {
        const double value = kAmplitude * std::sin(2.0 * std::numbers::pi * kHz * n / rate);
        samples.push_back(static_cast<int16_t>(std::lround(value * 32767.0)));
        if (channels == 2)
            samples.push_back(static_cast<int16_t>(std::lround(-value * 32767.0)));
    }
    const auto dataBytes = static_cast<uint32_t>(samples.size() * 2);
    std::ofstream out(file, std::ios::binary);
    out.write("RIFF", 4);
    Put(out, 36 + dataBytes, 4);
    out.write("WAVEfmt ", 8);
    Put(out, 16, 4);
    Put(out, 1, 2); // PCM
    Put(out, static_cast<uint32_t>(channels), 2);
    Put(out, static_cast<uint32_t>(rate), 4);
    Put(out, static_cast<uint32_t>(rate * channels * 2), 4);
    Put(out, static_cast<uint32_t>(channels * 2), 2);
    Put(out, 16, 2);
    out.write("data", 4);
    Put(out, dataBytes, 4);
    for (const int16_t sample : samples)
        Put(out, static_cast<uint16_t>(sample), 2);
    return samples;
}

} // namespace

TEST_CASE("a stereo WAV at the engine rate decodes to its exact samples")
{
    TempDir dir;
    const auto file = dir.path / "sine.wav";
    const auto written = WriteSineWav(file, 48000, 2, 4800);

    const auto decoded = DecodeAudioFile(file, 48000);
    REQUIRE(decoded.error.empty());
    REQUIRE(decoded.stereo.size() == written.size());
    for (size_t i = 0; i < written.size(); ++i)
        REQUIRE(decoded.stereo[i] == Approx(written[i] / 32768.0).margin(1e-6));
}

TEST_CASE("a mono WAV plays on both sides")
{
    TempDir dir;
    const auto file = dir.path / "mono.wav";
    const auto written = WriteSineWav(file, 48000, 1, 480);

    const auto decoded = DecodeAudioFile(file, 48000);
    REQUIRE(decoded.stereo.size() == written.size() * 2);
    for (size_t i = 0; i < written.size(); ++i)
    {
        REQUIRE(decoded.stereo[i * 2] == Approx(written[i] / 32768.0).margin(1e-6));
        REQUIRE(decoded.stereo[i * 2 + 1] == decoded.stereo[i * 2]);
    }
}

TEST_CASE("a 44.1 kHz WAV is converted to 48 kHz: same length in time, same pitch")
{
    TempDir dir;
    const auto file = dir.path / "cd.wav";
    WriteSineWav(file, 44100, 2, 44100 / 2); // half a second

    const auto decoded = DecodeAudioFile(file, 48000);
    REQUIRE(decoded.error.empty());
    const auto frames = static_cast<int>(decoded.stereo.size() / 2);
    CHECK(std::abs(frames - 24000) <= 64);

    // Away from the edges (where the converter ramps), the signal is the same sine at the new rate. Fit its
    // phase with one shift, then check every sample.
    double best = 1e9;
    int shift = 0;
    for (int s = -64; s <= 64; ++s)
    {
        double error = 0.0;
        for (int n = 2000; n < 2200; ++n)
            error += std::abs(decoded.stereo[static_cast<size_t>(n) * 2] - kAmplitude * std::sin(2.0 * std::numbers::pi * kHz * (n + s) / 48000.0));
        if (error < best)
            best = error, shift = s;
    }
    for (int n = 1000; n < 22000; ++n)
    {
        const double expected = kAmplitude * std::sin(2.0 * std::numbers::pi * kHz * (n + shift) / 48000.0);
        REQUIRE(decoded.stereo[static_cast<size_t>(n) * 2] == Approx(expected).margin(0.01));
        REQUIRE(decoded.stereo[static_cast<size_t>(n) * 2 + 1] == Approx(-expected).margin(0.01));
    }
}

TEST_CASE("files that can't be decoded say why, in plain words")
{
    TempDir dir;
    CHECK(DecodeAudioFile(dir.path / "gone.wav", 48000).error == "Couldn't read the audio file \"gone.wav\": the file isn't there.");

    std::ofstream(dir.path / "notes.wav") << "these are not samples";
    const auto garbage = DecodeAudioFile(dir.path / "notes.wav", 48000);
    CHECK(garbage.stereo.empty());
    CHECK(garbage.error.find("\"notes.wav\"") != std::string::npos);
}

TEST_CASE("the clip cache decodes in the background, once per file, and feeds the mix")
{
    TempDir dir;
    const auto good = dir.path / "sine.wav";
    const auto written = WriteSineWav(good, 48000, 2, 480);

    int decodes = 0;
    AudioClipCache cache(48000, [&](const std::filesystem::path& file, int rate) {
        ++decodes; // only the worker thread touches this
        return DecodeAudioFile(file, rate);
    });
    CHECK(cache.StateOf(good) == AudioClipCache::State::Unknown);
    CHECK(cache.Audio(good).empty());

    gv::model::Timeline timeline;
    gv::model::AddTrack(timeline);
    gv::model::AddClip(timeline, 0, good, 0.0);
    gv::model::AddClip(timeline, 0, good, 1.0); // the same file twice: decoded once
    gv::model::AddClip(timeline, 0, dir.path / "gone.wav", 2.0);
    cache.Request(timeline);
    cache.WaitUntilIdle();

    CHECK(decodes == 2);
    CHECK(cache.StateOf(good) == AudioClipCache::State::Ready);
    CHECK(cache.StateOf(dir.path / "gone.wav") == AudioClipCache::State::Failed);
    CHECK(cache.Error(dir.path / "gone.wav").find("isn't there") != std::string::npos);
    cache.Request(good);
    cache.WaitUntilIdle();
    CHECK(decodes == 2);

    std::vector<float> stereo(8);
    gv::model::Mix(timeline, 48000, 100, stereo, cache.Lookup());
    CHECK(stereo[0] == Approx(written[200] / 32768.0).margin(1e-6));
    CHECK(stereo[1] == Approx(written[201] / 32768.0).margin(1e-6));
}
