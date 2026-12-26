#include "engine/FileWatcher.hpp"

#include "common/FileStatus.hpp"

namespace gv::engine {

auto FileWatcher::Poll(const std::set<std::filesystem::path>& paths)
    -> std::vector<std::filesystem::path>
{
    std::erase_if(m_modified, [&](const auto& entry) { return !paths.contains(entry.first); });
    std::vector<std::filesystem::path> changed;

    for (const auto& path : paths)
    {
        const auto status = files::StatusOf(path);

        if (!status.isThere)
            continue;

        const auto [seen, isNew] = m_modified.try_emplace(path, status.modified);
        const bool wasSaved = !isNew && seen->second != status.modified;

        if (!wasSaved)
            continue;

        seen->second = status.modified;
        changed.push_back(path);
    }

    return changed;
}

} // namespace gv::engine
