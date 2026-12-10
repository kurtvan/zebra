// The media library behind the Library pane: its folders and background scans, favourites,
// recently used files, what the engine learns about presets, and the texture folder.

#include "app/App.hpp"

#include "common/log.hpp"
#include "common/paths.hpp"

namespace gv::app {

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
    if (auto error = m_favourites.Save(gv::paths::ApplicationSupportDir() / "favourites.json"); !error.empty())
        AddMessage("Could not save favourites: " + error);
}

void App::RecordAddedFiles(const std::vector<std::filesystem::path>& before)
{
    const auto after = gv::library::ShowFiles(m_document.Get());
    std::vector<std::filesystem::path> added;
    std::set_difference(after.begin(), after.end(), before.begin(), before.end(), std::back_inserter(added));
    if (added.empty())
        return;
    const auto now = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    for (const auto& file : added)
        m_recent.Use(gv::library::IdForFile(file), now);
    m_libraryVersion++;
    if (m_options.smoke)
        return;
    if (auto error = m_recent.Save(gv::paths::ApplicationSupportDir() / "recent.json"); !error.empty())
        GV_LOG_ERROR(kLogCategory, "%s", error.c_str());
}

void App::RescanLibrary()
{
    if (!m_settings.libraryFolders.empty())
    {
        m_indexer.Start(m_settings.libraryFolders, m_library);
        return;
    }
    m_library = gv::library::Library(); // no folders left: nothing to show
    m_libraryVersion++;
    m_libraryDirty = true;
}

void App::SetTextureFolder(const std::filesystem::path& folder)
{
    m_settings.texturePaths = {folder};
    ApplyTexturePaths();
    m_availableTextures = gv::library::AvailableTextures(m_settings.texturePaths);
    m_thumbnails.SetTexturePaths({folder.string()});
    m_libraryVersion++;
    SaveSettings();
    AddMessage("Texture folder changed; it applies to scenes prepared from now on.");
}

void App::InitializeLibrary()
{
    const auto dir = gv::paths::ApplicationSupportDir();
    m_library.Load(dir / "library.json");
    if (m_library.Folders() != m_settings.libraryFolders)
        m_library = gv::library::Library();
    m_favourites.Load(dir / "favourites.json");
    // Favourites from when there was one preset folder were relative to it: it's the first folder now.
    if (!m_settings.libraryFolders.empty() && m_favourites.MigrateRelativeIds(m_settings.libraryFolders.front()))
        SaveFavourites();
    m_recent.Load(dir / "recent.json");
    m_availableTextures = gv::library::AvailableTextures(m_settings.texturePaths);
    RescanLibrary(); // background; quick when nothing changed
}

void App::UpdateLibrary(int frame)
{
    if (auto scanned = m_indexer.TakeResult())
    {
        m_library = std::move(*scanned);
        m_libraryVersion++;
        m_libraryDirty = true;
        SaveLibrary();
        if (m_library.Folders() != m_settings.libraryFolders)
            RescanLibrary(); // the folders changed while it scanned
    }
    if (frame % 120 == 0)
    {
        bool changed = false;
        for (const auto& measurement : m_engine.PresetMeasurements())
            changed |= m_library.Record(measurement.path, measurement.frameMs, measurement.error);
        if (changed)
        {
            m_libraryDirty = true;
            m_libraryVersion++;
        }
    }
    for (const auto& finding : m_thumbnails.TakeFindings())
    {
        if (m_library.Record(finding.path, 0.0, finding.error))
        {
            m_libraryDirty = true;
            m_libraryVersion++;
        }
    }
    // Previews never compete with a fullscreen performance.
    m_thumbnails.SetPaused(m_fullscreen);
    if (m_libraryDirty && frame % 1800 == 0)
        SaveLibrary();
}

void App::SaveLibrary()
{
    if (!m_libraryDirty || m_library.Folders().empty() || m_options.smoke)
        return;
    if (auto error = m_library.Save(gv::paths::ApplicationSupportDir() / "library.json"); !error.empty())
        GV_LOG_ERROR(kLogCategory, "%s", error.c_str());
    m_libraryDirty = false;
}

void App::ApplyTexturePaths()
{
    std::vector<std::string> paths;
    for (const auto& path : m_settings.texturePaths)
        paths.push_back(path.string());
    m_engine.SetTexturePaths(paths);
}

} // namespace gv::app
