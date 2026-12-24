// File > Export Scene for Web…: asks where to put the selected scene's export folder, writes it
// (model/WebExport.hpp works out what goes in it) on a background thread and tells the artist how it
// went, or why the web player can't play the scene.

#include "app/App.hpp"

#include "app/macos/FileDialog.hpp"
#include "model/WebExport.hpp"

#include <chrono>

namespace gv::app {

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

    StartWebExport(*plan, *folder);
}

void App::StartWebExport(const model::WebExportPlan& plan, const std::filesystem::path& folder)
{
    AddMessage("Exporting to " + folder.string() + "…");

    // Videos can take long to copy, and the visuals must not stop for them. The thread gets its
    // own copy of the plan, so the show stays free to edit.
    m_webExport = std::async(std::launch::async, [plan, folder] {
        const auto problems = model::WriteWebExport(plan, folder);
        return model::DescribeWebExport(plan, folder, problems);
    });
}

void App::ReportFinishedWebExport()
{
    if (!m_webExport.valid())
        return;

    const auto status = m_webExport.wait_for(std::chrono::seconds(0));
    if (status != std::future_status::ready)
        return;

    AddMessage(m_webExport.get());
}

} // namespace gv::app
