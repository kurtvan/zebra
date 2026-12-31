// Puts a frame together. See GraphPainter.hpp.

#include "graphview/draw/GraphPainter.hpp"

#include "graphview/draw/BigPixels.hpp"
#include "graphview/draw/GlStateGuard.hpp"
#include "graphview/draw/GraphPicture.hpp"
#include "graphview/draw/Lettering.hpp"
#include "graphview/draw/NodeText.hpp"
#include "graphview/draw/Paper.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace gv::graphview {

namespace {

constexpr float kLineWidth = 1.4f; // points: of the lines on nodes
constexpr float kWireWidth = 2.0f; // points: of a wire, however close it is

/// How many big pixels cover this many of the screen's.
auto CoveredBy(int pixels, int bigPixel) -> int
{
    return (pixels + bigPixel - 1) / bigPixel;
}

/// The same on paper this big, whose pixels are big ones.
auto InBigPixels(const Drawing& drawing, int width, int height, int bigPixel) -> Drawing
{
    Drawing small = drawing;
    small.width = static_cast<float>(width);
    small.height = static_cast<float>(height);
    small.line = 1.0f;
    small.wire = std::max(std::round(drawing.wire / static_cast<float>(bigPixel)), 1.0f);
    return small;
}

} // namespace

/// Everything that holds OpenGL objects.
struct GraphPainter::Tools {
    GraphPicture shapes{};
    BigPixels bigPixels{};
    Lettering lettering{};
    Paper paper{Paper::Kind::Plain};
    Paper smallPaper{Paper::Kind::Small}; //!< A pixel of it is a big pixel of the other.

    void DrawFrame(const GraphFrame& frame, const Drawing& drawing);
};

/// The shapes are drawn small and enlarged over the picture behind. That picture and the previews
/// are the scene's, so they stay at full size. So does the text: letters made of pixels that big
/// couldn't be read.
void GraphPainter::Tools::DrawFrame(const GraphFrame& frame, const Drawing& drawing)
{
    const int bigPixel = frame.bigPixel;
    const int smallWidth = CoveredBy(frame.width, bigPixel);
    const int smallHeight = CoveredBy(frame.height, bigPixel);
    smallPaper.Begin(smallWidth, smallHeight);
    shapes.DrawShapes(InBigPixels(drawing, smallWidth, smallHeight, bigPixel), smallPaper);
    const bool isOnWhite = frame.behind.IsPlainWhite();
    bigPixels.DrawOutlines(smallPaper, isOnWhite);

    paper.Begin(frame.width, frame.height);
    if (!isOnWhite)
        bigPixels.LayBehind(frame.behind, frame.width, frame.height);

    // It's solid from here on: soft edges would make it see-through wherever they lie.
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
    glViewport(0, 0, smallWidth * bigPixel, smallHeight * bigPixel);
    bigPixels.Enlarge(smallPaper, bigPixel);
    shapes.FillScreens(drawing, smallPaper, bigPixel);
    DrawNodeText(lettering, drawing);

    if (!frame.signs)
        return;

    const auto inPoints = [&](int pixels) { return static_cast<float>(pixels) / frame.sharpness; };
    DrawSigns(lettering, frame.graph, *frame.signs,
              {inPoints(frame.width), inPoints(frame.height), inPoints(bigPixel), isOnWhite});
}

GraphPainter::GraphPainter()
{
    const GlStateGuard guard;
    m_tools = std::make_unique<Tools>();
    m_problem = FirstProblem(
        {m_tools->shapes.Problem(), m_tools->bigPixels.Problem(), m_tools->lettering.Problem()});
}

GraphPainter::~GraphPainter() = default;

/// Panning moves what's drawn by whole big pixels, but not zooming: then it would jump.
auto GraphPainter::SteadyView(const GraphFrame& frame) -> View
{
    const Look& now = frame.view.Now();
    const bool isZooming = now.distance != m_steady.distance;
    if (isZooming)
        m_steady = now;

    const auto pixelsHigh = static_cast<float>(frame.height) / static_cast<float>(frame.bigPixel);
    View view = isZooming ? frame.view : frame.view.SnappedTo(pixelsHigh, m_steady.at);
    view.SetShape(static_cast<float>(frame.width) / static_cast<float>(frame.height));
    return view;
}

auto GraphPainter::Draw(const GraphFrame& frame) -> GLuint
{
    const bool hasSize = frame.width > 0 && frame.height > 0 && frame.bigPixel > 0;
    if (!hasSize || !m_problem.empty())
        return 0;

    const GlStateGuard guard;
    const View view = SteadyView(frame);
    const bool isEmpty = frame.graph.levels.empty();
    const std::vector<PlacedLevel> placed =
        isEmpty ? std::vector<PlacedLevel>{} : PlaceNodes(frame.graph, view);
    const Drawing drawing{.graph = frame.graph,
                          .view = view,
                          .placed = placed,
                          .picked = frame.picked,
                          .hasDarkDisplays = frame.hasDarkDisplays,
                          .wireHeld = frame.wireHeld,
                          .lit = frame.lit,
                          .seconds = frame.seconds,
                          .width = static_cast<float>(frame.width),
                          .height = static_cast<float>(frame.height),
                          .line = kLineWidth * frame.sharpness,
                          .wire = kWireWidth * frame.sharpness,
                          .isOnWhite = frame.behind.IsPlainWhite(),
                          .pictures = frame.pictures};
    m_tools->DrawFrame(frame, drawing);
    return m_tools->paper.Colours();
}

} // namespace gv::graphview
