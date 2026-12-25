#pragma once

// Whether a file is there, and when it was last saved. A network drive that's gone can take many
// seconds to answer, so the app asks it on threads of its own (BackgroundFileChecks) and everyone
// else gets the last answer. Tools and tests, which don't start those, ask the disk directly.

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>

namespace gv::files {

struct FileStatus {
    bool isThere{false};                        //!< A file, not a folder.
    std::filesystem::file_time_type modified{}; //!< When it was last saved, while it's there.

    auto operator==(const FileStatus&) const -> bool = default;
};

/// `path`'s status, from the app's background checks while they run, else from the disk.
auto StatusOf(const std::filesystem::path& path) -> FileStatus;

/// Asks the disk, however long that takes.
auto AskDisk(const std::filesystem::path& path) -> FileStatus;

/// The drive `path` is on, by name: "/Volumes/Tour" or "/".
auto DriveOf(const std::filesystem::path& path) -> std::string;

/// Remembers the status of every file it was asked for, and keeps looking at them, on one thread
/// for each drive: a drive that doesn't answer holds up no other.
class BackgroundFileChecks
{
public:
    using Ask = std::function<FileStatus(const std::filesystem::path&)>;

    explicit BackgroundFileChecks(Ask ask = AskDisk);
    ~BackgroundFileChecks(); // doesn't wait for a drive that hasn't answered
    BackgroundFileChecks(const BackgroundFileChecks&) = delete;
    auto operator=(const BackgroundFileChecks&) -> BackgroundFileChecks& = delete;

    /// The last answer. The first time a file is asked for, this waits for one, but only briefly:
    /// a file whose drive is slow counts as not there until it answers. For one thread or many.
    auto StatusOf(const std::filesystem::path& path) -> FileStatus;

    /// Goes up when a file that was asked for turns out to be there, or gone, after all.
    auto Changes() const -> std::uint64_t;

private:
    struct Drive;

    auto DriveFor(const std::filesystem::path& path) -> std::shared_ptr<Drive>;

    Ask m_ask;
    std::shared_ptr<std::atomic<std::uint64_t>> m_changes;
    std::mutex m_mutex;
    std::map<std::string, std::shared_ptr<Drive>> m_drives; //!< By DriveOf.
};

/// From now on StatusOf answers from `checks`; null: from the disk again.
void UseBackgroundChecks(std::shared_ptr<BackgroundFileChecks> checks);

} // namespace gv::files
