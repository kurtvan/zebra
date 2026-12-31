// The table of displays, and their drawings. See Displays.hpp.

#include "graphview/Displays.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace gv::graphview {

namespace {

constexpr float kLine = 1.0f; // how thick one is, in dots

/// Room left empty round a drawing.
auto MarginOf(const Sketch& sketch) -> float
{
    return sketch.Whole(sketch.Tall() * 0.08f) + kLine;
}

/// A line through heights across the whole display. `heightAt` takes a place across, 0..1.
template<typename HeightAt>
void AddCurve(Sketch& sketch, HeightAt heightAt)
{
    const int steps = static_cast<int>(sketch.Wide());
    const auto spotAt = [&](int i) {
        const float across = (static_cast<float>(i) + 0.5f) / static_cast<float>(steps);
        return Spot{across * sketch.Wide(), heightAt(across)};
    };
    for (int i = -1; i < steps; ++i)
        sketch.AddLine(spotAt(i), spotAt(i + 1)); // from one edge past the other
}

/// A ball riding the wave: more rate squeezes it together, more amount makes it taller.
void DrawLfo(Sketch& sketch, const Graph& graph, const ScreenShown& shown)
{
    const LfoFigure lfo = LfoFigureOf(graph, shown);
    const float middle = sketch.Tall() * 0.5f;
    const float ball = sketch.Whole(sketch.Tall() * 0.09f);
    const float swing = (middle - MarginOf(sketch) - ball) * lfo.tall;
    const auto heightAt = [&](float across) { return middle + swing * lfo.HeightAt(across); };

    AddCurve(sketch, heightAt);
    const Spot place{sketch.Wide() * 0.5f, heightAt(0.5f)};
    sketch.AddDisc(place, ball + kLine, 0.0f);
    sketch.AddDisc(place, ball);
}

/// Bars hopping with the sound, in a frame as tall as the level, beside a scale of quarters.
void DrawBand(Sketch& sketch, const Graph& graph, const ScreenShown& shown)
{
    const BandFigure band = BandFigureOf(graph, shown);
    const float foot = MarginOf(sketch);
    const float room = sketch.Tall() - foot * 2.0f;
    const float edge = kLine * 2.0f; // the frame, and a gap inside it
    const float pitch = sketch.Whole((sketch.Wide() * 0.8f - edge * 2.0f) / BandFigure::kBars);
    const float gap = sketch.Whole(pitch * 0.3f);
    const float wide = pitch * BandFigure::kBars - gap + edge * 2.0f;
    const float scale = kLine * 4.0f; // the width of the scale and the gap after it
    const float left = sketch.Whole((sketch.Wide() - wide + scale) * 0.5f);
    const float tall = sketch.Whole(room * band.level);

    sketch.AddFrame({left, foot}, {left + wide, foot + tall});
    for (int bar = 0; bar < BandFigure::kBars; ++bar)
    {
        const float x = left + edge + pitch * static_cast<float>(bar);
        const float share = band.bars[static_cast<std::size_t>(bar)];
        const float height = sketch.Whole((tall - edge * 2.0f) * share);
        if (tall > edge * 2.0f + kLine)
            sketch.AddBox({x, foot + edge}, {x + pitch - gap, foot + edge + height});
    }

    for (int quarter = 0; quarter <= 4; ++quarter)
    {
        const float y =
            foot + std::max(sketch.Whole(room * 0.25f * static_cast<float>(quarter)), kLine);
        sketch.AddBox({left - scale, y - kLine}, {left - kLine * 2.0f, y});
    }
}

/// How the ground under the light is seen: from a little above, so away is up.
struct Ground {
    Spot block{};      //!< The middle of the block's foot.
    float half{1.0f};  //!< Of the block's width.
    float reach{1.0f}; //!< The longest shadow's length.
    float slant{0.5f}; //!< How long a line going away looks, to one going across.

    auto At(float across, float away) const -> Spot
    {
        return {block.x + across, block.y + away * slant};
    }
};

/// Everything the block's square foot covers on its way along the shadow. Grey, as nodes' shadows
/// are.
void AddShadow(Sketch& sketch, const Ground& ground, const LightFigure& light)
{
    constexpr float kShade = 0.5f;
    constexpr std::array<Spot, 4> kCorners{{{-1, -1}, {1, -1}, {1, 1}, {-1, 1}}};
    const float across = light.shadowAcross * ground.reach;
    const float away = light.shadowAway * ground.reach;
    const auto cornerAt = [&](std::size_t corner, float along) {
        const Spot way = kCorners[corner % 4];
        return ground.At(way.x * ground.half + across * along, way.y * ground.half + away * along);
    };

    for (std::size_t side = 0; side < 4; ++side)
    {
        const Spot nearOne = cornerAt(side, 0.0f);
        const Spot nearOther = cornerAt(side + 1, 0.0f);
        const Spot farOne = cornerAt(side, 1.0f);
        const Spot farOther = cornerAt(side + 1, 1.0f);
        sketch.AddTriangle(nearOne, nearOther, farOther, kShade);
        sketch.AddTriangle(nearOne, farOther, farOne, kShade);
    }
    sketch.AddTriangle(cornerAt(0, 1.0f), cornerAt(1, 1.0f), cornerAt(2, 1.0f), kShade);
    sketch.AddTriangle(cornerAt(0, 1.0f), cornerAt(2, 1.0f), cornerAt(3, 1.0f), kShade);
}

/// Its top and the side that faces the viewer, which is dark with the sun ahead.
void AddBlock(Sketch& sketch, const Ground& ground, float tall, bool isDark)
{
    const float deep = sketch.Whole(ground.half * ground.slant * 2.0f);
    const float left = ground.block.x - ground.half;
    const float right = ground.block.x + ground.half;
    const float foot = ground.block.y - deep * 0.5f;
    sketch.AddFrame({left, foot + tall - kLine}, {right, foot + tall + deep});
    sketch.AddFrame({left, foot}, {right, foot + tall}, isDark ? 0.5f : 0.0f);
}

/// A disc with a square for each ray, as far down as the horizon.
void AddSun(Sketch& sketch, Spot place, float radius, float horizon)
{
    constexpr int kRays = 8;
    const float out = radius + kLine * 2.0f;
    for (int ray = 0; ray < kRays; ++ray)
    {
        const float way = static_cast<float>(ray) * kQuarterTurn * 0.5f;
        const Spot at{place.x + std::cos(way) * out, place.y + std::sin(way) * out};
        if (at.y > horizon + kLine)
            sketch.AddDot(at);
    }
    sketch.AddDisc(place, radius);
}

/// A sun crossing the sky with Turn, higher with Tilt, over a block and its shadow.
void DrawLight(Sketch& sketch, const Graph& graph, const ScreenShown& shown)
{
    const LightFigure light = LightFigureOf(graph, shown);
    const float size = std::min(sketch.Tall(), sketch.Wide() * 0.8f);
    const float margin = MarginOf(sketch);
    const float horizon = sketch.Whole(sketch.Tall() * 0.42f);
    const float sun = sketch.Whole(size * 0.09f);
    const float rays = sun + kLine * 2.5f;

    const float middle = sketch.Whole(sketch.Wide() * 0.5f);
    const float side = middle - margin - rays;
    const float low = horizon + sun + kLine;
    const float high = sketch.Tall() - margin - rays;
    const Spot place{middle + light.across * side, Mix(low, high, light.up)};
    sketch.AddBox({0.0f, horizon - kLine}, {sketch.Wide(), horizon});
    AddSun(sketch, place, sun, horizon);

    const Ground ground{.block = {middle, sketch.Whole(sketch.Tall() * 0.22f)},
                        .half = sketch.Whole(size * 0.11f),
                        .reach = sketch.Wide() * 0.42f,
                        .slant = 0.24f};
    AddShadow(sketch, ground, light);
    AddBlock(sketch, ground, sketch.Whole(size * 0.2f), light.isInFront);
}

/// A half-black, half-white ball, with fewer greys between as contrast goes up.
void DrawContrast(Sketch& sketch, const Graph& graph, const ScreenShown& shown)
{
    const float room = std::min(sketch.Tall(), sketch.Wide()) * 0.5f - MarginOf(sketch);
    sketch.AddHalfDisc({sketch.Wide() * 0.5f, sketch.Tall() * 0.5f}, sketch.Whole(room),
                       ContrastFigureOf(graph, shown).greyHalf);
}

/// A mountain with more and smaller bumps, and a row of squares that counts its octaves.
void DrawOctaves(Sketch& sketch, const Graph& graph, const ScreenShown& shown)
{
    const OctavesFigure octaves = OctavesFigureOf(graph, shown);
    const float margin = MarginOf(sketch);
    const float square = sketch.Whole(sketch.Tall() * 0.07f) + kLine * 2.0f;
    const float foot = margin + square + kLine * 2.0f;
    const float room = sketch.Tall() - margin - foot;
    AddCurve(sketch, [&](float across) { return foot + room * octaves.HeightAt(across); });

    const float pitch = square + kLine * 2.0f;
    const float left =
        sketch.Whole((sketch.Wide() - pitch * OctavesFigure::kMost + kLine * 2.0f) * 0.5f);
    for (int octave = 0; octave < OctavesFigure::kMost; ++octave)
    {
        const float x = left + pitch * static_cast<float>(octave);
        const float inside = square - kLine * 2.0f;
        const float share = octaves.ShareOfOctave(octave);
        const float filled = inside * share;
        sketch.AddFrame({x, margin}, {x + square, margin + square}, share < 1.0f ? 0.0f : 1.0f);
        if (filled > 0.0f && share < 1.0f)
            sketch.AddBox({x + kLine, margin + kLine},
                          {x + kLine + sketch.Whole(filled), margin + kLine + inside});
    }
}

/// The sound as it comes in.
void DrawScope(Sketch& sketch, const Graph& graph, const ScreenShown& /*shown*/)
{
    const float middle = sketch.Tall() * 0.5f;
    const float swing = middle - MarginOf(sketch);
    AddCurve(sketch, [&](float across) { return middle + swing * SoundAt(graph.seconds, across); });
}

/// The last seconds of a node's output, newest at the right with a ball on it.
void DrawTrace(Sketch& sketch, const Graph& graph, const ScreenShown& shown)
{
    const Node& node = graph.levels[static_cast<std::size_t>(shown.level)]
                           .nodes[static_cast<std::size_t>(shown.node)];
    const std::vector<float>& trace = node.trace;
    if (trace.size() < 2)
        return;

    const float room = 4.0f;
    const bool isClear = node.traceFoot > 0.0f; // of the title and the sliders
    const float dots = sketch.Tall() / node.faceTall;
    const float foot = room + (isClear ? node.traceFoot * dots : 4.0f);
    const float top = sketch.Tall() - room - (isClear ? 20.0f * dots : 4.0f);
    const auto last = static_cast<float>(trace.size() - 1);
    const auto heightAt = [&](float across) {
        const float at = std::clamp(across, 0.0f, 1.0f) * last;
        const auto from = static_cast<std::size_t>(at);
        const std::size_t to = std::min(from + 1, trace.size() - 1);
        const float value = trace[from] + (trace[to] - trace[from]) * (at - std::floor(at));
        return foot + value * (top - foot);
    };
    AddCurve(sketch, heightAt);
    sketch.AddDisc({sketch.Wide() - 6.0f, heightAt(1.0f - 6.0f / sketch.Wide())}, 3.0f);
}

struct Display {
    Screen screen{Screen::None};
    void (*draw)(Sketch& sketch, const Graph& graph, const ScreenShown& shown){nullptr};
};

constexpr std::array<Display, 7> kDisplays{{
    {Screen::Scope, DrawScope},
    {Screen::Band, DrawBand},
    {Screen::Octaves, DrawOctaves},
    {Screen::Contrast, DrawContrast},
    {Screen::Lfo, DrawLfo},
    {Screen::Light, DrawLight},
    {Screen::Trace, DrawTrace},
}};

auto DisplayFor(Screen screen) -> const Display*
{
    const auto* found = std::ranges::find(kDisplays, screen, &Display::screen);
    return found != kDisplays.end() ? found : nullptr;
}

} // namespace

auto IsDisplay(Screen screen) -> bool
{
    return DisplayFor(screen) != nullptr;
}

void DrawDisplay(const Graph& graph,
                 const ScreenShown& shown,
                 const Canvas& canvas,
                 std::vector<Mark>& marks)
{
    marks.clear();
    const Display* display = DisplayFor(shown.screen);
    if (display == nullptr)
        return;

    Sketch sketch{canvas, marks};
    display->draw(sketch, graph, shown);
}

} // namespace gv::graphview
