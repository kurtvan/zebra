// Files' statuses: asked straight from the disk, or remembered by the app's background checks.

#include "common/FileStatus.hpp"

#include <algorithm>
#include <condition_variable>
#include <iterator>
#include <optional>
#include <thread>
#include <utility>
#include <vector>

namespace gv::files {

namespace {

using Clock = std::chrono::steady_clock;
using std::chrono::milliseconds;

constexpr milliseconds kLongestWait{250}; //!< For the first answer about a file.
constexpr milliseconds kSlowAnswer{100};  //!< From here on, no one waits for the drive.
constexpr milliseconds kPause{250};       //!< Between two rounds over a drive's files.
constexpr milliseconds kLongestPause{5000};

/// How long a file has to be gone to count: some editors delete a file, then write it again.
constexpr milliseconds kGoneFor{400};

std::mutex sharedMutex;
std::shared_ptr<BackgroundFileChecks> sharedChecks;

} // namespace

auto AskDisk(const std::filesystem::path& path) -> FileStatus
{
    std::error_code error;

    if (!std::filesystem::is_regular_file(path, error))
        return {};

    const auto modified = std::filesystem::last_write_time(path, error);

    if (error)
        return {};

    return {.isThere = true, .modified = modified};
}

auto StatusOf(const std::filesystem::path& path) -> FileStatus
{
    std::shared_ptr<BackgroundFileChecks> checks;

    {
        std::lock_guard<std::mutex> lock(sharedMutex);
        checks = sharedChecks;
    }

    return checks != nullptr ? checks->StatusOf(path) : AskDisk(path);
}

void UseBackgroundChecks(std::shared_ptr<BackgroundFileChecks> checks)
{
    std::lock_guard<std::mutex> lock(sharedMutex);
    sharedChecks = std::move(checks);
}

auto DriveOf(const std::filesystem::path& path) -> std::string
{
    auto part = path.begin();
    const bool isOnVolume =
        std::distance(path.begin(), path.end()) > 3 && *part++ == "/" && *part++ == "Volumes";

    return isOnVolume ? "/Volumes/" + part->string() : "/";
}

/// One drive's files and what's known of them, shared with the thread that looks at them.
struct BackgroundFileChecks::Drive {
    struct File {
        FileStatus status;
        bool isAnswered{false}; //!< The drive has answered; until then it counts as not there.
        bool wasTold{false};    //!< Someone was given `status`.
        std::optional<Clock::time_point> goneSince; //!< Not found since then; not yet counted.
    };

    Ask ask;
    std::shared_ptr<std::atomic<std::uint64_t>> changes;

    std::mutex mutex; //!< Guards what follows. Never held while the drive is asked.
    std::condition_variable wake;
    std::condition_variable answered;
    std::map<std::filesystem::path, File> files;
    std::vector<std::filesystem::path> newFiles; //!< Asked for, not looked at yet.
    bool isSlow{false};
    bool isStopped{false};

    /// The thread's work: round after round over the files, the new ones first.
    void KeepLooking()
    {
        std::unique_lock<std::mutex> lock(mutex);

        while (!isStopped)
        {
            const auto start = Clock::now();
            LookAtEveryFile(lock);

            // A slow drive gets longer pauses.
            const auto pause =
                std::clamp<Clock::duration>(10 * (Clock::now() - start), kPause, kLongestPause);
            wake.wait_for(lock, pause, [&] { return isStopped || !newFiles.empty(); });
        }
    }

    void LookAtEveryFile(std::unique_lock<std::mutex>& lock)
    {
        LookAtNewFiles(lock);
        std::vector<std::filesystem::path> paths;

        for (const auto& [path, file] : files)
            paths.push_back(path);

        for (const auto& path : paths)
        {
            if (isStopped)
                return;

            LookAt(path, lock);
            LookAtNewFiles(lock);
        }
    }

    void LookAtNewFiles(std::unique_lock<std::mutex>& lock)
    {
        while (!newFiles.empty() && !isStopped)
        {
            const auto path = std::move(newFiles.back());
            newFiles.pop_back();
            LookAt(path, lock);
        }
    }

    void LookAt(const std::filesystem::path& path, std::unique_lock<std::mutex>& lock)
    {
        lock.unlock();
        const auto start = Clock::now();
        const FileStatus status = ask(path);
        const auto now = Clock::now();
        lock.lock();

        isSlow = now - start > kSlowAnswer;
        TakeAnswer(files[path], status, now);
        answered.notify_all();
    }

    void TakeAnswer(File& file, const FileStatus& status, Clock::time_point now) const
    {
        const bool justWentAway = file.status.isThere && !status.isThere;

        if (!justWentAway)
            file.goneSince.reset();
        else if (!file.goneSince)
            file.goneSince = now;

        const bool mayComeBack = file.goneSince && now - *file.goneSince < kGoneFor;

        if (mayComeBack)
            return;

        const bool isNews = file.wasTold && file.status.isThere != status.isThere;
        file.status = status;
        file.isAnswered = true;
        file.goneSince.reset();

        if (isNews)
            ++*changes;
    }
};

BackgroundFileChecks::BackgroundFileChecks(Ask ask)
    : m_ask(std::move(ask))
    , m_changes(std::make_shared<std::atomic<std::uint64_t>>(0))
{
}

BackgroundFileChecks::~BackgroundFileChecks()
{
    for (auto& [name, drive] : m_drives)
    {
        std::lock_guard<std::mutex> lock(drive->mutex);
        drive->isStopped = true;
        drive->wake.notify_all();
    }
}

auto BackgroundFileChecks::DriveFor(const std::filesystem::path& path) -> std::shared_ptr<Drive>
{
    std::lock_guard<std::mutex> lock(m_mutex);
    auto& drive = m_drives[DriveOf(path)];

    if (drive != nullptr)
        return drive;

    drive = std::make_shared<Drive>();
    drive->ask = m_ask;
    drive->changes = m_changes;

    // Not joined: it may be waiting for a drive that never answers. It shares what it uses.
    std::thread([drive = drive] { drive->KeepLooking(); }).detach();
    return drive;
}

auto BackgroundFileChecks::StatusOf(const std::filesystem::path& path) -> FileStatus
{
    const auto drive = DriveFor(path);
    std::unique_lock<std::mutex> lock(drive->mutex);
    const auto [entry, isNew] = drive->files.try_emplace(path);
    Drive::File& file = entry->second;

    if (isNew)
    {
        drive->newFiles.push_back(path);
        drive->wake.notify_all();
    }

    if (!file.isAnswered && !drive->isSlow)
    {
        const bool gotAnswer =
            drive->answered.wait_for(lock, kLongestWait, [&] { return file.isAnswered; });
        drive->isSlow = !gotAnswer;
    }

    file.wasTold = true;
    return file.status;
}

auto BackgroundFileChecks::Changes() const -> std::uint64_t
{
    return *m_changes;
}

} // namespace gv::files
