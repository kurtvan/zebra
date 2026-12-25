// The open show: new, open, save, revert, edits and undo, the crash-recovery copy and
// File > Open Recent.

#include "app/App.hpp"

#include "app/macos/FileDialog.hpp"
#include "app/macos/Menu.hpp"
#include "common/log.hpp"
#include "common/paths.hpp"
#include "library/Library.hpp"
#include "model/PerformanceJson.hpp"

#include <algorithm>
#include <fstream>

namespace gv::app {

namespace {

auto HasErrors(const std::vector<model::Issue>& issues) -> bool
{
    return std::any_of(issues.begin(), issues.end(), [](const model::Issue& issue) {
        return issue.severity == model::Issue::Severity::Error;
    });
}

} // namespace

void App::NewPerformance()
{
    if (!ConfirmDiscardChanges())
        return;

    LoadDocument(model::Document());
    AddMessage("New performance.");
}

void App::OpenPerformance(const std::filesystem::path& file)
{
    if (!ConfirmDiscardChanges())
        return;

    auto result = model::LoadPerformance(file);
    if (!result.ok)
    {
        m_issues = result.issues;
        AddMessage("Could not open " + file.string() + " (see the errors above).");
        GV_LOG_ERROR(kLogCategory, "could not open performance %s", file.c_str());
        return;
    }

    const bool movesSmokeLayers = m_options.smoke && !m_options.smokeLayer.empty();
    if (movesSmokeLayers)
        ApplySmokeLayer(result.performance);

    LoadDocument(model::Document(std::move(result.performance), file));
    m_issues = result.issues;
    m_settings.lastPerformance = file;
    AddRecent(file);
    SaveSettings();

    const std::string scenes = std::to_string(m_document.Get().scenes.size());
    AddMessage("Opened " + file.filename().string() + ": " + scenes + " scenes.");
}

void App::SavePerformance()
{
    if (m_document.Path().empty())
        return SavePerformanceAs();

    SaveTo(m_document.Path());
}

void App::SavePerformanceAs()
{
    const auto file = ChooseSaveFile("Save Performance", m_document.Title() + ".json", "json");
    if (!file)
        return;

    SaveTo(*file);
}

void App::RevertPerformance()
{
    if (m_document.Path().empty())
        return;

    // Reverting is the explicit "discard": no save prompt, but mark clean so OpenPerformance
    // doesn't ask.
    const auto path = m_document.Path();
    if (m_document.IsDirty())
        m_document.MarkSaved(path);

    OpenPerformance(path);
}

void App::Edit(model::Performance edited, const std::string& label, const std::string& coalesceKey)
{
    const auto before = library::ShowFiles(m_document.Get());
    m_document.Edit(std::move(edited), label, coalesceKey);
    SyncEngine(!coalesceKey.empty());
    RecordAddedFiles(before);
}

void App::EndEdit()
{
    m_document.EndCoalescing();
    SyncEngine();
}

auto App::EditGraph(int scene,
                    const std::function<void(model::Graph&)>& edit,
                    const std::string& label,
                    const std::string& coalesceKey) -> std::vector<model::GraphError>
{
    const auto before = library::ShowFiles(m_document.Get());
    auto errors = model::TryEditGraph(m_document, scene, edit, label, coalesceKey);
    if (!errors.empty())
        return errors;

    SyncEngine(!coalesceKey.empty());
    RecordAddedFiles(before);
    return errors;
}

void App::Undo()
{
    m_document.Undo();
    SyncEngine();
}

void App::Redo()
{
    m_document.Redo();
    SyncEngine();
}

void App::LoadDocument(model::Document document)
{
    m_document = std::move(document);
    m_showNumber++;
    m_selectedScene = m_document.Get().scenes.empty() ? -1 : 0;
    m_issues.clear();

    SDL_GL_MakeCurrent(m_editorWindow, m_editorContext); // video sources convert frames on it
    UpdateRenderSize(); // before preparing, so the lanes don't prepare at the old size
    m_video.Load(m_document.Get());
    m_engine.LoadPerformance(m_document.Get());

    m_player.Pause();
    m_player.Seek(0.0);
    m_player.SetLoop(0.0, 0.0);
    SyncTimeline();
    m_syncedRevision = m_document.Revision();
    m_syncedPerformance.reset();
    if (m_livePreview)
        m_livePreview->ForgetDocument();
}

void App::SaveTo(const std::filesystem::path& file)
{
    const auto issues = model::Validate(m_document.Get());
    if (HasErrors(issues))
    {
        m_issues = issues;
        AddMessage("Not saved: fix the problems listed above first.");
        return;
    }

    const auto backup = model::BackupOlderFormat(file);
    const auto error = model::SavePerformance(m_document.Get(), file);
    if (!error.empty())
    {
        AddMessage("Could not save: " + error);
        return;
    }

    if (!backup.empty())
    {
        AddMessage("Saved in the new format. The old file was kept as " +
                   backup.filename().string() + " for older versions of the app.");
    }

    m_document.MarkSaved(file);
    m_settings.lastPerformance = file;
    AddRecent(file);
    SaveSettings();
    DeleteRecovery();
    AddMessage("Saved " + file.filename().string() + ".");
}

auto App::ConfirmDiscardChanges() -> bool
{
    const bool nothingToLose = !m_document.IsDirty() || m_options.smoke;
    if (nothingToLose)
        return true;

    switch (AskToSaveChanges(m_document.Title()))
    {
        case SaveChoice::Save:
            SavePerformance();
            return !m_document.IsDirty();
        case SaveChoice::DontSave:
            DeleteRecovery();
            return true;
        case SaveChoice::Cancel:
            return false;
    }
    return false;
}

void App::AddRecent(std::filesystem::path file)
{
    auto& recent = m_settings.recentPerformances;
    recent.erase(std::remove(recent.begin(), recent.end(), file), recent.end());
    recent.insert(recent.begin(), file);
    if (recent.size() > kMaxRecent)
        recent.resize(kMaxRecent);

    SetRecentFiles(recent);
}

auto App::RecoveryFile() const -> std::filesystem::path
{
    return paths::ApplicationSupportDir() / "recovery.json";
}

void App::WriteRecovery()
{
    const bool smokeWithoutCrashDrill = m_options.smoke && !m_options.smokeCrash;
    if (!m_document.IsDirty() || smokeWithoutCrashDrill)
        return;

    model::SavePerformance(m_document.Get(), RecoveryFile());
    std::ofstream(RecoveryFile().string() + ".path") << m_document.Path().string();
}

void App::DeleteRecovery()
{
    std::error_code ec;
    std::filesystem::remove(RecoveryFile(), ec);
    std::filesystem::remove(RecoveryFile().string() + ".path", ec);
}

void App::RestoreRecovery()
{
    std::error_code ec;
    if (!std::filesystem::exists(RecoveryFile(), ec))
        return;

    auto result = model::LoadPerformance(RecoveryFile());
    std::string path;
    std::getline(std::ifstream(RecoveryFile().string() + ".path"), path);
    if (!result.ok)
    {
        DeleteRecovery();
        return;
    }

    auto recovered = result.performance;
    LoadDocument(model::Document(std::move(result.performance), path));
    m_document.Edit(std::move(recovered), "Recover Unsaved Changes"); // marks it unsaved
    m_syncedRevision = m_document.Revision();

    AddMessage("Recovered unsaved changes from your last session. Save to keep them, or "
               "File > Revert to Saved to discard them.");
    GV_LOG_INFO(kLogCategory, "recovered \"%s\" (unsaved: %d) from %s", m_document.Title().c_str(),
                m_document.IsDirty(), RecoveryFile().c_str());
}

} // namespace gv::app
