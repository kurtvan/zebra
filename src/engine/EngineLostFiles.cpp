// Files that go away while the scene on screen draws from them: it plays on from what's in memory,
// and they count as missing as soon as it stops showing them.

#include "engine/Engine.hpp"

#include "model/MissingFiles.hpp"

#include <algorithm>

namespace gv::engine {

namespace {

/// The files `graph`'s picture comes from, with each switcher passing what `selection` says.
auto DrawnFiles(const model::Graph& graph, const SwitcherSelection& selection)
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

auto Engine::FilesOnScreen(int scene) const -> std::set<std::filesystem::path>
{
    if (!HasScene(scene))
        return {};

    const auto& shown = m_performance.scenes[static_cast<size_t>(scene)];
    std::set<std::filesystem::path> files;

    if (scene == m_pool.LiveScene())
        files = DrawnFiles(shown.graph, SelectionFor(scene, shown, m_pool.LiveItem()));

    if (IsHandingOver(scene))
        files.merge(
            DrawnFiles(shown.graph, SelectionFor(scene, shown, std::max(m_handover.item, 0))));

    return files;
}

void Engine::KeepLostFilesOnScreen(model::Performance& edited)
{
    m_lostOnScreen.clear();

    for (int index = 0; HasScene(index); ++index)
    {
        const auto onScreen = FilesOnScreen(index);
        const auto& before = m_performance.scenes[static_cast<size_t>(index)];
        const auto after = std::ranges::find(edited.scenes, before.id, &model::Scene::id);

        if (onScreen.empty() || after == edited.scenes.end())
            continue;

        for (const auto& file : onScreen)
        {
            const bool wasThere = !before.graph.missingFiles.contains(file);

            if (wasThere && after->graph.missingFiles.erase(file) > 0)
                m_lostOnScreen[before.id].insert(file);
        }
    }
}

void Engine::LetGoOfLostFiles()
{
    const auto isLeft = [this](const auto& lost) {
        return !std::ranges::includes(FilesOnScreen(m_performance.SceneIndex(lost.first)),
                                      lost.second);
    };

    if (std::ranges::none_of(m_lostOnScreen, isLeft))
        return;

    model::Performance checked = m_performance;

    for (auto& scene : checked.scenes)
    {
        const auto lost = m_lostOnScreen.find(scene.id);

        if (lost != m_lostOnScreen.end())
            scene.graph.missingFiles.insert(lost->second.begin(), lost->second.end());
    }

    KeepLostFilesOnScreen(checked);
    UpdateFlatPerformance(checked);
}

} // namespace gv::engine
