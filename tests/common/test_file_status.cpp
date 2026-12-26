// The app's background checks of files: nobody waits long for a drive that doesn't answer, and a
// file that turns up or goes away is noticed.

#include "common/FileStatus.hpp"

#include <catch2/catch_test_macros.hpp>

#include <condition_variable>
#include <set>
#include <thread>

using namespace gv::files;
using namespace std::chrono_literals;

namespace {

/// Files that are there or not, and a drive that can stop answering.
struct FakeDisk {
    std::mutex mutex;
    std::condition_variable plugged;
    std::set<std::filesystem::path> files;
    bool isHanging{false}; //!< Asks about files in /Volumes get no answer.

    void Put(const std::filesystem::path& path)
    {
        std::lock_guard<std::mutex> lock(mutex);
        files.insert(path);
    }

    void Remove(const std::filesystem::path& path)
    {
        std::lock_guard<std::mutex> lock(mutex);
        files.erase(path);
    }

    void SetHanging(bool hanging)
    {
        std::lock_guard<std::mutex> lock(mutex);
        isHanging = hanging;
        plugged.notify_all();
    }

    auto Ask(const std::filesystem::path& path) -> FileStatus
    {
        std::unique_lock<std::mutex> lock(mutex);

        if (DriveOf(path) != "/")
            plugged.wait(lock, [&] { return !isHanging; });

        return {.isThere = files.contains(path)};
    }
};

/// The checks' thread keeps its share of the disk, as the test may end before it does.
auto ChecksOf(const std::shared_ptr<FakeDisk>& disk) -> BackgroundFileChecks::Ask
{
    return [disk](const std::filesystem::path& path) { return disk->Ask(path); };
}

/// Waits up to 5 s for `path` to be there, or not.
auto Becomes(BackgroundFileChecks& checks, const std::filesystem::path& path, bool there) -> bool
{
    const auto deadline = std::chrono::steady_clock::now() + 5s;

    while (checks.StatusOf(path).isThere != there)
    {
        if (std::chrono::steady_clock::now() > deadline)
            return false;

        std::this_thread::sleep_for(5ms);
    }

    return true;
}

} // namespace

TEST_CASE("A file's drive is its volume, or the Mac's own", "[file-status]")
{
    CHECK(DriveOf("/Volumes/Tour/clips/a.mov") == "/Volumes/Tour");
    CHECK(DriveOf("/Volumes/a.mov") == "/");
    CHECK(DriveOf("/Users/me/a.mov") == "/");
    CHECK(DriveOf("a.mov") == "/");
    CHECK(DriveOf("") == "/");
}

TEST_CASE("The first ask about a file gets the disk's answer", "[file-status]")
{
    const auto disk = std::make_shared<FakeDisk>();
    disk->Put("/a.mov");
    BackgroundFileChecks checks(ChecksOf(disk));

    CHECK(checks.StatusOf("/a.mov").isThere);
    CHECK_FALSE(checks.StatusOf("/b.mov").isThere);
    CHECK(checks.Changes() == 0);
}

TEST_CASE("A file that comes back or goes away is noticed", "[file-status]")
{
    const auto disk = std::make_shared<FakeDisk>();
    BackgroundFileChecks checks(ChecksOf(disk));
    CHECK_FALSE(checks.StatusOf("/a.mov").isThere);

    disk->Put("/a.mov");
    CHECK(Becomes(checks, "/a.mov", true));
    CHECK(checks.Changes() == 1);

    disk->Remove("/a.mov");
    CHECK(Becomes(checks, "/a.mov", false));
    CHECK(checks.Changes() == 2);
}

TEST_CASE("A drive that doesn't answer holds up no one", "[file-status]")
{
    const auto disk = std::make_shared<FakeDisk>();
    disk->Put("/Volumes/Tour/a.mov");
    disk->Put("/Volumes/Tour/b.mov");
    disk->Put("/here.mov");
    disk->SetHanging(true);
    BackgroundFileChecks checks(ChecksOf(disk));
    const auto start = std::chrono::steady_clock::now();

    // Only the first ask waits, and not for long. Files on other drives are found meanwhile.
    CHECK_FALSE(checks.StatusOf("/Volumes/Tour/a.mov").isThere);
    CHECK_FALSE(checks.StatusOf("/Volumes/Tour/b.mov").isThere);

    for (int i = 0; i < 100; ++i)
        checks.StatusOf("/Volumes/Tour/" + std::to_string(i) + ".mov");

    CHECK(std::chrono::steady_clock::now() - start < 2s);
    CHECK(checks.StatusOf("/here.mov").isThere);

    disk->SetHanging(false);
    CHECK(Becomes(checks, "/Volumes/Tour/a.mov", true));
    CHECK(Becomes(checks, "/Volumes/Tour/b.mov", true));
    CHECK(checks.Changes() == 2);
}

TEST_CASE("Letting go of the checks doesn't wait for a drive that doesn't answer", "[file-status]")
{
    const auto disk = std::make_shared<FakeDisk>();
    disk->SetHanging(true);
    const auto start = std::chrono::steady_clock::now();

    {
        BackgroundFileChecks checks(ChecksOf(disk));
        checks.StatusOf("/Volumes/Tour/a.mov");
    }

    CHECK(std::chrono::steady_clock::now() - start < 2s);
    disk->SetHanging(false);
}
