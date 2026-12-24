// The media library behind the Library pane: its folders (the user's and the shaders shipped with
// the app) and background scans, favourites, recently used files, what the engine learns about
// presets, and the texture folder.

#include "app/App.hpp"

#include "common/Profiler.hpp"
#include "common/log.hpp"
#include "common/paths.hpp"

#include <algorithm>
#include <iterator>

namespace gv::app {

namespace {

auto SecondsSinceEpoch() -> long long
{
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    return std::chrono::duration_cast<std::chrono::seconds>(now).count();
}

/// The files in `after` that aren't in `before` (both sorted).
auto FilesAdded(const std::vector<std::filesystem::path>& before,
                const std::vector<std::filesystem::path>& after)
    -> std::vector<std::filesystem::path>
{
    std::vector<std::filesystem::path> added;
    std::set_difference(after.begin(), after.end(), before.begin(), before.end(),
                        std::back_inserter(added));
    return added;
}

} // namespace

void App::AddLibraryFolder(const std::filesystem::path& folder)
{
    if (!m_settings.AddLibraryFolder(folder))
        return;

    SaveSettings();
    RescanLibrary();
}

void App::RemoveLibraryFolder(const std::filesystem::path& folder)
{
    if (!m_settings.RemoveLibraryFolder(folder))
        return;

    SaveSettings();
    RescanLibrary();
}

void App::ToggleFavourite(const std::string& id)
{
    m_favourites.Toggle(id);
    SaveFavourites();
}

void App::SaveFavourites()
{
    m_libraryVersion++;
    if (m_options.smoke) // smoke runs leave the library files as they are
        return;

    const auto error = m_favourites.Save(paths::ApplicationSupportDir() / "favourites.json");
    if (!error.empty())
        AddMessage("Could not save favourites: " + error);
}

void App::RecordAddedFiles(const std::vector<std::filesystem::path>& before)
{
    const auto added = FilesAdded(before, library::ShowFiles(m_document.Get()));
    if (added.empty())
        return;

    const auto now = SecondsSinceEpoch();
    for (const auto& file : added)
        m_recent.Use(library::IdForFile(file), now);
    m_libraryVersion++;

    if (m_options.smoke)
        return;

    const auto error = m_recent.Save(paths::ApplicationSupportDir() / "recent.json");
    if (!error.empty())
        GV_LOG_ERROR(kLogCategory, "%s", error.c_str());
}

void App::RescanLibrary()
{
    const auto folders = LibraryFoldersToScan();
    if (!folders.empty())
        return m_indexer.Start(folders, m_library);

    m_library = library::Library(); // no folders left: nothing to show
    m_libraryVersion++;
    m_libraryDirty = true;
}

void App::SetTextureFolder(const std::filesystem::path& folder)
{
    m_settings.texturePaths = {folder};
    ApplyTexturePaths();
    m_availableTextures = library::AvailableTextures(m_settings.texturePaths);
    m_thumbnails.SetTexturePaths({folder.string()});
    m_libraryVersion++;
    SaveSettings();

    AddMessage("Texture folder changed; it applies to scenes prepared from now on.");
}

void App::InitializeLibrary()
{
    const auto dir = paths::ApplicationSupportDir();
    m_library.Load(dir / "library.json");
    if (m_library.Folders() != LibraryFoldersToScan())
        m_library = library::Library();

    // Favourites from when there was one preset folder were relative to it: it's the first
    // folder now.
    m_favourites.Load(dir / "favourites.json");
    const auto& folders = m_settings.libraryFolders;
    const bool migrated = !folders.empty() && m_favourites.MigrateRelativeIds(folders.front());
    if (migrated)
        SaveFavourites();

    m_recent.Load(dir / "recent.json");
    m_availableTextures = library::AvailableTextures(m_settings.texturePaths);
    RescanLibrary(); // background; quick when nothing changed
}

auto App::LibraryFoldersToScan() const -> std::vector<std::filesystem::path>
{
    return library::FoldersToScan(m_settings.libraryFolders, paths::BuiltInShadersDir());
}

void App::UpdateLibrary(int frame)
{
    GV_ZONE("Editor: library");
    TakeFinishedScan();

    if (frame % 120 == 0)
        RecordPresetMeasurements();

    RecordThumbnailFindings();

    // Previews never compete with a fullscreen performance.
    m_thumbnails.SetPaused(m_fullscreen);

    if (m_libraryDirty && frame % 1800 == 0)
        SaveLibrary();
}

void App::TakeFinishedScan()
{
    auto scanned = m_indexer.TakeResult();
    if (!scanned)
        return;

    m_library = std::move(*scanned);
    m_libraryVersion++;
    m_libraryDirty = true;
    SaveLibrary();

    if (m_library.Folders() != LibraryFoldersToScan())
        RescanLibrary(); // the folders changed while it scanned
}

/// What the engine measured about presets: how heavy they are, and which failed to load.
void App::RecordPresetMeasurements()
{
    bool changed = false;
    for (const auto& measurement : m_engine.PresetMeasurements())
        changed |= m_library.Record(measurement.path, measurement.frameMs, measurement.error);

    if (!changed)
        return;

    m_libraryDirty = true;
    m_libraryVersion++;
}

/// Presets and shaders the thumbnails found broken.
void App::RecordThumbnailFindings()
{
    for (const auto& finding : m_thumbnails.TakeFindings())
    {
        if (!m_library.Record(finding.path, 0.0, finding.error))
            continue;

        m_libraryDirty = true;
        m_libraryVersion++;
    }
}

void App::SaveLibrary()
{
    const bool nothingToSave = !m_libraryDirty || m_library.Folders().empty() || m_options.smoke;
    if (nothingToSave)
        return;

    const auto error = m_library.Save(paths::ApplicationSupportDir() / "library.json");
    if (!error.empty())
        GV_LOG_ERROR(kLogCategory, "%s", error.c_str());

    m_libraryDirty = false;
}

void App::ApplyTexturePaths()
{
    std::vector<std::string> folders;
    for (const auto& path : m_settings.texturePaths)
        folders.push_back(path.string());

    m_engine.SetTexturePaths(folders);
}

} // namespace gv::app
