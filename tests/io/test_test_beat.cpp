// The made-up beat smoke runs hear in place of an audio device (io/TestBeat.hpp): a kick on
// every beat, the same in both channels, and continuous across buffers.

#include "io/TestBeat.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <vector>

using gv::io::FillTestBeat;

namespace {

constexpr int kRate = 48000;

/// The loudest sample in `frames` frames starting `firstFrame` frames in.
auto LoudestFrom(std::uint64_t firstFrame, size_t frames) -> float
{
    std::vector<float> stereo(frames * 2);
    FillTestBeat(stereo.data(), frames, firstFrame, kRate);

    float loudest = 0.f;
    for (float sample : stereo)
        loudest = std::max(loudest, std::abs(sample));

    return loudest;
}

} // namespace

TEST_CASE("the test beat kicks at the start of each beat and is near silent before the next")
{
    const auto beatFrames = static_cast<std::uint64_t>(kRate * 60.0 / gv::io::kTestBeatsPerMinute);

    CHECK(LoudestFrom(0, 2400) > 0.5f);
    CHECK(LoudestFrom(beatFrames - 2400, 2400) < 0.01f);
    CHECK(LoudestFrom(beatFrames, 2400) > 0.5f);
}

TEST_CASE("the test beat is the same in both channels and continues across buffers")
{
    std::vector<float> whole(1024 * 2);
    FillTestBeat(whole.data(), 1024, 100, kRate);

    std::vector<float> halves(1024 * 2);
    FillTestBeat(halves.data(), 512, 100, kRate);
    FillTestBeat(halves.data() + 1024, 512, 612, kRate);

    CHECK(whole == halves);
    CHECK(whole[200] == whole[201]);
}
