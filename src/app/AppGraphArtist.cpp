// The painter, made when the 3D graph first shows. See AppGraphArtist.hpp.

#include "app/AppGraphArtist.hpp"

#include "app/Widgets.hpp"
#include "common/Profiler.hpp"
#include "common/log.hpp"
#include "graphview/StudyLook.hpp"
#include "graphview/draw/GraphPainter.hpp"

#include <chrono>
#include <utility>

namespace gv::app {

namespace {

/// In the colour that a picked wire is lit in.
auto BoxOf(const graphview::Hands& hands) -> std::optional<graphview::FlatBox>
{
    const std::optional<graphview::Rect> box = hands.BoxSeen();
    if (!box)
        return std::nullopt;

    return graphview::FlatBox{*box, {kAccent.x, kAccent.y, kAccent.z}};
}

} // namespace

AppGraphArtist::AppGraphArtist(profiler::GpuTimer* gpu, std::function<void()> waitForPictures)
    : m_gpu(gpu)
    , m_waitForPictures(std::move(waitForPictures))
{
}

AppGraphArtist::~AppGraphArtist() = default;

void AppGraphArtist::Release()
{
    m_painter.reset();
}

void AppGraphArtist::MakePainter()
{
    GV_ZONE("Graph: 3D shaders");
    const auto start = std::chrono::steady_clock::now();
    m_painter = std::make_unique<graphview::GraphPainter>();
    const std::chrono::duration<double, std::milli> took = std::chrono::steady_clock::now() - start;

    if (m_painter->Problem().empty())
        GV_LOG_INFO("graph3d", "ready to draw in %.0f ms", took.count());
    else
        GV_LOG_ERROR("graph3d", "%s", m_painter->Problem().c_str());
}

auto AppGraphArtist::CanDraw() -> bool
{
    if (m_painter == nullptr)
        MakePainter();

    return m_painter->Problem().empty();
}

auto AppGraphArtist::DrawGraph(const GraphToDraw& wanted) -> unsigned int
{
    if (!CanDraw())
        return 0;

    if (m_waitForPictures)
        m_waitForPictures();

    const graphview::Hands& hands = wanted.hands;
    GV_ZONE("Graph: draw 3D picture");
    GV_GPU_ZONE(m_gpu, kGpuZone);

    return m_painter->Draw(
        {.graph = wanted.graph,
         .view = wanted.view,
         .width = wanted.width,
         .height = wanted.height,
         .sharpness = wanted.sharpness,
         .bigPixel = wanted.bigPixel,
         .picked = hands.PicksSeen().nodes,
         .wireHeld = hands.WireHeld(),
         .lit = hands.Lit(),
         .signs = graphview::StudyNow().shows.empty()
                      ? std::optional(graphview::Signs{.level = hands.LevelHere(),
                                                       .side = hands.SideShown()})
                      : std::nullopt,
         .box = BoxOf(hands),
         .seconds = wanted.seconds,
         .pictures = wanted.pictures,
         .behind = wanted.behind});
}

} // namespace gv::app
