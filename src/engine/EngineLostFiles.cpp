// Files that go away while the scene on screen draws from them: it plays on from what's in memory,
// and they count as missing as soon as it stops showing them.

#include "engine/Engine.hpp"

#include "model/MissingFiles.hpp"

#include <algorithm>

namespace gv::engine {

namespace {

/// The files `graph`'s picture comes from, with each switcher passing what `selection` says.
auto FilesOnScreen(const model::Graph& graph, const SwitcherSelection& selection)
    -> std::set<std::filesystem::path>
{
    const model::Node* viewport = graph.Viewport();

    if (viewport == nullptr)
        return {};

    std::set<std::filesystem::path> files;
    std::vector<std::string> reached{viewport->id};

    for (size_t next = 0; next < reached.size(); ++next)
    {
        const std::string id = reached[next];
        const model::Node* node = graph.Find(id);

        if (node != nullptr)
            files.insert(model::PictureFileOf(*node));

        const auto selected = selection.find(id);
        const bool switches = selected != selection.end();

        for (const model::Wire& wire : graph.wires)
        {
            const bool passes = !switches || wire.toInput == selected->second.input ||
                                wire.toInput == selected->second.fadingOut;
            const bool isNew = std::ranges::find(reached, wire.fromNode) == reached.end();

            if (wire.toNode == id && passes && isNew)
                reached.push_back(wire.fromNode);
        }
    }

    return files;
}

} // namespace

void Engine::KeepLostFilesOnScreen(model::Performance& edited)
{
    m_lostOnScreen = {};
    const int live = m_pool.LiveScene();

    if (!HasScene(live))
        return;

    const auto& before = m_performance.scenes[static_cast<size_t>(live)];
    const auto after = std::ranges::find(edited.scenes, before.id, &model::Scene::id);

    if (after == edited.scenes.end() || after->graph.missingFiles.empty())
        return;

    const auto selection = SelectionFor(live, before, m_pool.LiveItem());
    m_lostOnScreen.scene = before.id;

    for (const auto& file : FilesOnScreen(before.graph, selection))
    {
        const bool wasThere = !before.graph.missingFiles.contains(file);

        if (wasThere && after->graph.missingFiles.erase(file) > 0)
            m_lostOnScreen.files.insert(file);
    }
}

void Engine::LetGoOfLostFiles()
{
    if (m_lostOnScreen.files.empty())
        return;

    const int live = m_pool.LiveScene();
    std::set<std::filesystem::path> onScreen;

    if (HasScene(live) &&
        m_performance.scenes[static_cast<size_t>(live)].id == m_lostOnScreen.scene)
    {
        const auto& scene = m_performance.scenes[static_cast<size_t>(live)];
        onScreen = FilesOnScreen(scene.graph, SelectionFor(live, scene, m_pool.LiveItem()));
    }

    if (std::ranges::includes(onScreen, m_lostOnScreen.files))
        return;

    model::Performance checked = m_performance;

    for (auto& scene : checked.scenes)
    {
        if (scene.id == m_lostOnScreen.scene)
            scene.graph.missingFiles.insert(m_lostOnScreen.files.begin(),
                                            m_lostOnScreen.files.end());
    }

    KeepLostFilesOnScreen(checked);
    UpdateFlatPerformance(checked);
}

} // namespace gv::engine
