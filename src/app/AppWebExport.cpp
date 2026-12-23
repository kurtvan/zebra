// File > Export Scene for Web…: asks where to put the selected scene's export folder, writes it
// (model/WebExport.hpp works out what goes in it) and tells the artist how it went, or why the web
// player can't play the scene.

#include "app/App.hpp"

#include "app/macos/FileDialog.hpp"
#include "model/WebExport.hpp"

namespace gv::app {

void App::ExportSelectedSceneForWeb()
{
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

    const auto problems = model::WriteWebExport(*plan, *folder);
    AddMessage(model::DescribeWebExport(*plan, *folder, problems));
}

} // namespace gv::app
