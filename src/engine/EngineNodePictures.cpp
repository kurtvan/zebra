// The canvas's pictures of what each node makes: which node of the live scene draws them, asking
// the live lane for copies (StepPictures), and the last one of every node (NodePictures).

#include "engine/Engine.hpp"

namespace gv::engine {

auto Engine::LivePictureSources(int index) const -> PictureSources
{
    const bool isLive = HasScene(index) && index == m_pool.LiveScene();

    if (!isLive)
        return {};

    const model::Scene& scene = m_performance.scenes[static_cast<size_t>(index)];
    const SwitcherSelection selection = SelectionFor(index, scene, m_pool.LiveItem());
    return PictureSourcesOf(m_liveProgram, scene.graph, selection);
}

void Engine::AskForNodePictures(int index, const std::vector<PictureAsk>& asks) const
{
    if (!HasScene(index) || asks.empty())
        return;

    m_nodePictures->Ask(m_performance.scenes[static_cast<size_t>(index)].id, asks);
}

void Engine::ShowFinishedNodePictures() const
{
    m_nodePictures->ShowFinished();
}

auto Engine::LastNodePicture(int index, const std::string& node) const -> NodePicture
{
    if (!HasScene(index))
        return {};

    return m_nodePictures->Get(m_performance.scenes[static_cast<size_t>(index)].id, node);
}

void Engine::ForgetGoneNodePictures(const model::Performance& performance)
{
    std::set<NodePictures::Key> nodes;

    for (const model::Scene& scene : performance.scenes)
    {
        for (const model::Node& node : scene.graph.nodes)
            nodes.insert({scene.id, node.id});
    }

    m_nodePictures->KeepOnly(nodes);
}

} // namespace gv::engine
