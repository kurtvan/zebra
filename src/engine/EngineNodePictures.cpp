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
    PictureSources sources = PictureSourcesOf(m_liveProgram, scene.graph, selection);

    if (!m_handover.fades)
        return sources;

    const SwitcherSelection outgoing = SelectionFor(index, scene, m_handover.item);
    const RenderProgram program = CompileProgram(scene.graph, outgoing);
    return BothSides(std::move(sources), PictureSourcesOf(program, scene.graph, outgoing));
}

void Engine::AskForNodePictures(int index, const std::vector<PictureAsk>& asks) const
{
    if (!HasScene(index) || asks.empty())
        return;

    std::vector<PictureAsk> addressed = asks;

    for (PictureAsk& ask : addressed)
    {
        const auto outgoing = OutgoingSourceOf(ask.source);
        ask.instance = outgoing ? m_handover.instance : m_liveInstance;
        ask.source = outgoing.value_or(ask.source);
    }

    m_nodePictures->Ask(m_performance.scenes[static_cast<size_t>(index)].id, addressed);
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

void Engine::AskForParticleDots(int index, const std::vector<std::string>& nodes) const
{
    const bool isLive = HasScene(index) && index == m_pool.LiveScene();
    if (!isLive || nodes.empty())
        return;

    m_nodePictures->Dots().Ask(m_performance.scenes[static_cast<size_t>(index)].id, nodes);
}

auto Engine::LastParticleDots(int index, const std::string& node) const -> scene3d::DotsCopy
{
    const bool isLive = HasScene(index) && index == m_pool.LiveScene();
    if (!isLive)
        return nullptr;

    return m_nodePictures->Dots().Get(m_performance.scenes[static_cast<size_t>(index)].id, node);
}

void Engine::ForgetGoneNodePictures(const model::Performance& performance)
{
    std::set<NodePictures::Key> nodes;

    for (const model::Scene& scene : performance.scenes)
    {
        for (const model::Node& node : scene.graph.nodes)
        {
            nodes.insert({scene.id, node.id});
            nodes.insert({scene.id, FadingFrom(node.id)});
        }
    }

    m_nodePictures->KeepOnly(nodes);
}

} // namespace gv::engine
