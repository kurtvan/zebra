// File > Export Scene for Web…: asks where to put the selected scene's export folder, writes it
// (model/WebExport.hpp works out what goes in it) on a background thread and tells the artist how it
// went, or why the web player can't play the scene.

#include "app/App.hpp"

#include "app/macos/FileDialog.hpp"
#include "common/paths.hpp"
#include "io/WebImageWriter.hpp"
#include "io/WebPresetConverter.hpp"
#include "model/MissingFiles.hpp"
#include "model/WebExport.hpp"
#include "model/WebFallback.hpp"

#include <chrono>

namespace gv::app {

namespace {

/// The player and converter the app build bundles into web/ beside Zebra's other resources, and
/// the picture writer.
auto FindWebExportTools() -> model::WebExportTools
{
    const auto bundles = paths::ResourcesDir() / "web";
    return {
        io::MakeWebPresetConverter(bundles / io::kWebPresetConverterName),
        io::WriteWebImage,
        bundles / model::kWebPlayerScriptName,
    };
}

} // namespace

void App::ExportSelectedSceneForWeb()
{
    // Two exports into one folder would overwrite each other's files halfway through.
    if (m_webExport.valid())
        return AddMessage("Wait for the current web export to finish, then export again.");

    const auto& show = m_document.Get();
    const bool hasScene =
        m_selectedScene >= 0 && m_selectedScene < static_cast<int>(show.scenes.size());
    if (!hasScene)
        return AddMessage("Select a scene to export for the web.");

    const auto& scene = show.scenes[static_cast<size_t>(m_selectedScene)];
    const auto plan = model::PlanSceneExportForWeb(show, scene.id);
    if (!plan)
        return;

    if (!plan->refusal.empty())
    {
        AddMessage(plan->refusal);
        return ShowAlert("Scene Not Exported", plan->refusal);
    }

    const std::string name = plan->scene.value("name", scene.id);
    const auto folder = ChooseSaveFile("Export Scene for Web", name, "");
    if (!folder)
        return;

    StartWebExport(*plan, scene.id, *folder);
}

void App::StartWebExport(const model::WebExportPlan& plan,
                         const std::string& sceneId,
                         const std::filesystem::path& folder)
{
    AddMessage("Exporting to " + folder.string() + "…");
    SayWhatExportMisses(sceneId);

    // Videos take long to copy and presets to convert, and the visuals must not stop for them.
    // The thread gets its own copy of the plan, so the show stays free to edit.
    m_webExport = std::async(std::launch::async, [plan, folder] {
        const auto result = model::WriteWebExport(plan, folder, FindWebExportTools());
        return WrittenWebFolder{
            .exported = result.failure.empty(),
            .message = model::DescribeWebExport(plan, folder, result),
        };
    });

    StartWebFallback(sceneId, folder);
}

void App::SayWhatExportMisses(const std::string& sceneId)
{
    const auto& show = m_document.Get();
    const auto& scene = show.scenes[static_cast<size_t>(show.SceneIndex(sceneId))];

    for (const auto& file : model::MissingFilesOf(scene))
        AddMessage("File not found, so the export plays without it: " + file.string());
}

void App::StartWebFallback(const std::string& sceneId, const std::filesystem::path& folder)
{
    // Made here as well as by the copies' thread: the clip's render opens its file at once.
    std::error_code error;
    std::filesystem::create_directories(folder, error);
    if (error)
    {
        m_webFallbackError = error.message();
        return;
    }

    const auto clip =
        model::ChooseFallbackClipSettings(m_engine.RenderWidth(), m_engine.RenderHeight());
    const auto file = folder / model::kFallbackClipName;

    m_webFallbackError.clear();
    m_webFallback =
        WebFallbackRender::Start(file, clip, m_document.Get(), sceneId, m_webFallbackError);
}

void App::StartSmokeWebExport()
{
    const auto& show = m_document.Get();
    const auto plan = model::PlanSceneExportForWeb(show, show.scenes.front().id);
    if (!plan)
        return;

    if (!plan->refusal.empty())
        return AddMessage(plan->refusal);

    // "out/" has no file name, and the embed snippet names the folder.
    auto folder = m_options.smokeExportWeb;
    if (!folder.has_filename())
        folder = folder.parent_path();

    StartWebExport(*plan, show.scenes.front().id, folder);
}

void App::ReportFinishedWebExport()
{
    if (!m_webExport.valid())
        return;

    const bool folderWritten =
        m_webExport.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
    const bool clipRendered = !m_webFallback || m_webFallback->IsDone();
    if (!folderWritten || !clipRendered)
        return;

    const auto folder = m_webExport.get();
    const auto clipError = FinishWebFallback();

    // Without a folder, the clip doesn't matter.
    auto message = folder.message;
    if (folder.exported)
        message += " " + model::DescribeFallbackClip(clipError);
    AddMessage(message);

    const bool smokeRun = !m_options.smokeExportWeb.empty();
    if (smokeRun)
        m_smokeOk = folder.exported && clipError.empty();
}

auto App::FinishWebFallback() -> std::string
{
    if (!m_webFallback)
        return m_webFallbackError;

    const auto error = m_webFallback->Finish();
    m_webFallback.reset();
    return error;
}

} // namespace gv::app
