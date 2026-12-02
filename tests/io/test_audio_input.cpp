// AudioInput::Open never waits on a device for longer than its timeout (CoreAudio can block for minutes).

#include "io/AudioInput.hpp"

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>

using gv::io::AudioInput;
using namespace std::chrono_literals;

namespace {

constexpr SDL_AudioDeviceID kFakeDevice = 42; //!< Not one SDL opened: SDL ignores it.

/// A device that answers only when Answer is called, as CoreAudio did with other copies of the app running.
struct SlowDevice
{
    std::mutex mutex;
    std::condition_variable changed;
    bool answer{false};
    bool fail{false};
    std::atomic<int> opens{0};

    void Answer(bool succeed)
    {
        std::lock_guard lock(mutex);
        answer = true;
        fail = !succeed;
        changed.notify_all();
    }
};

/// Opens `device`, which the helper thread keeps alive while it waits.
auto Opener(const std::shared_ptr<SlowDevice>& device) -> AudioInput::OpenDevice
{
    return [device](const char*, const SDL_AudioSpec& want, SDL_AudioSpec& have, std::string& error) -> SDL_AudioDeviceID {
        device->opens++;
        std::unique_lock lock(device->mutex);
        device->changed.wait(lock, [&] { return device->answer; });
        if (device->fail)
        {
            error = "no such device";
            return 0;
        }
        have = want;
        have.freq = 44100;
        have.channels = 1;
        return kFakeDevice;
    };
}

/// Waits up to a second for `input` to take a late answer.
auto WaitForUpdate(AudioInput& input) -> bool
{
    for (int i = 0; i < 100; ++i)
    {
        if (input.Update())
            return true;
        std::this_thread::sleep_for(10ms);
    }
    return false;
}

} // namespace

TEST_CASE("audio input: a device that answers at once opens as before")
{
    gv::SpscRingBuffer<float> ring(1024);
    auto device = std::make_shared<SlowDevice>();
    device->Answer(true);
    AudioInput input(ring, Opener(device), 2000ms);
    CHECK(input.Open("Mic"));
    CHECK(input.IsOpen());
    CHECK_FALSE(input.IsOpening());
    CHECK(input.DeviceName() == "Mic");
    CHECK(input.SampleRate() == 44100);
    CHECK_FALSE(input.Update());
    input.Close();
    CHECK_FALSE(input.IsOpen());
}

TEST_CASE("audio input: a device that doesn't answer gives up after the timeout, and is taken when it answers")
{
    gv::SpscRingBuffer<float> ring(1024);
    auto device = std::make_shared<SlowDevice>();
    AudioInput input(ring, Opener(device), 50ms);

    const auto start = std::chrono::steady_clock::now();
    CHECK_FALSE(input.Open("Mic"));
    CHECK(std::chrono::steady_clock::now() - start < 1s); // not minutes
    CHECK(input.IsOpening());
    CHECK_FALSE(input.IsOpen());
    CHECK_FALSE(input.Update());

    // Another open while it's still waiting is refused, without asking the device again.
    CHECK_FALSE(input.Open("Other"));
    CHECK(device->opens == 1);

    device->Answer(true);
    REQUIRE(WaitForUpdate(input));
    CHECK(input.IsOpen());
    CHECK_FALSE(input.IsOpening());
    CHECK(input.DeviceName() == "Mic");
    CHECK(input.SampleRate() == 44100);
}

TEST_CASE("audio input: a late failure is reported once, and a closed wait is never taken")
{
    gv::SpscRingBuffer<float> ring(1024);
    {
        auto device = std::make_shared<SlowDevice>();
        AudioInput input(ring, Opener(device), 20ms);
        CHECK_FALSE(input.Open(""));
        device->Answer(false);
        REQUIRE(WaitForUpdate(input));
        CHECK_FALSE(input.IsOpen());
        CHECK_FALSE(input.IsOpening());
        CHECK_FALSE(input.Update());
    }
    {
        auto device = std::make_shared<SlowDevice>();
        AudioInput input(ring, Opener(device), 20ms);
        CHECK_FALSE(input.Open(""));
        input.Close(); // gave up: a new open may start
        CHECK_FALSE(input.IsOpening());
        device->Answer(true);
        CHECK_FALSE(WaitForUpdate(input));
        CHECK_FALSE(input.IsOpen());
    }
}
