// The table of displays, and their drawings. See Displays.hpp.

#include "graphview/Displays.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <span>

namespace gv::graphview {

namespace {

constexpr float kLine = 1.0f; // how thick one is, in dots

/// Room left empty round a drawing.
auto MarginOf(const Sketch& sketch) -> float
{
    return sketch.Whole(sketch.Tall() * 0.08f) + kLine;
}

/// The number's last few seconds, as a line that ends in a ball: where it is now.
void DrawLfo(Sketch& sketch, const Graph& graph, const ScreenShown& shown)
{
    const std::span<const float> samples = SamplesOf(graph, shown);
    if (samples.empty())
        return;

    const float ball = sketch.Whole(sketch.Tall() * 0.05f);
    const float foot = MarginOf(sketch) + ball;
    const float room = sketch.Tall() - foot * 2.0f;
    const float now = sketch.Wide() - foot; // where the ball is
    const auto spotAt = [&](float x) -> std::optional<Spot> {
        const auto ago = std::lround((now - x) / now * static_cast<float>(kSamplesAcross - 1));
        const int age = std::max(static_cast<int>(ago), 0);
        const std::optional<float> height = PeakAged(samples, age, age + 1);
        if (!height)
            return std::nullopt;

        return Spot{x, foot + room * *height};
    };

    std::optional<Spot> last = spotAt(0.5f);
    for (float x = 1.5f; x < now + 1.0f; x += 1.0f)
    {
        const std::optional<Spot> next = spotAt(std::min(x, now));
        if (last && next)
            sketch.AddLine(*last, *next);
        last = next;
    }

    const Spot place{now, foot + room * samples.back()};
    sketch.AddDisc(place, ball + kLine, 0.0f);
    sketch.AddDisc(place, ball);
}

/// How loud the sound has been, as a solid shape that runs in from the right.
void DrawLoudness(Sketch& sketch, const Graph& graph, const ScreenShown& shown)
{
    const std::span<const float> samples = SamplesOf(graph, shown);
    const float foot = MarginOf(sketch);
    const float room = sketch.Tall() - foot * 2.0f;
    const int columns = static_cast<int>(sketch.Wide());

    for (int column = 0; column < columns; ++column)
    {
        const int newest = (columns - 1 - column) * kSamplesAcross / columns;
        const int oldest = (columns - column) * kSamplesAcross / columns;
        const std::optional<float> peak = PeakAged(samples, newest, oldest);
        if (!peak)
            continue;

        const float x = static_cast<float>(column);
        sketch.AddBox({x, foot}, {x + 1.0f, foot + sketch.Whole(room * *peak)});
    }
}

/// Where the bars of a band go, in dots.
struct Bars {
    float left{0.0f}, foot{0.0f}, tall{1.0f}; //!< Of the frame round them.
    float wide{1.0f};                         //!< The frame's width.
    float pitch{1.0f}, gap{1.0f};             //!< From one bar to the next, and between them.
};

auto PlaceBars(const Sketch& sketch) -> Bars
{
    const float edge = kLine * 2.0f; // the frame, and a gap inside it
    Bars bars{.foot = MarginOf(sketch)};
    bars.tall = sketch.Whole(sketch.Tall() - bars.foot * 2.0f);
    bars.pitch = sketch.Whole((sketch.Wide() * 0.8f - edge * 2.0f) / BandFigure::kBars);
    bars.gap = sketch.Whole(bars.pitch * 0.3f);
    bars.wide = bars.pitch * BandFigure::kBars - bars.gap + edge * 2.0f;
    const float scale = kLine * 4.0f; // the width of the scale and the gap after it
    bars.left = sketch.Whole((sketch.Wide() - bars.wide + scale) * 0.5f);
    return bars;
}

/// Marks at each quarter of the height, left of the frame.
void AddScale(Sketch& sketch, const Bars& bars)
{
    for (int quarter = 0; quarter <= 4; ++quarter)
    {
        const float up = sketch.Whole(bars.tall * 0.25f * static_cast<float>(quarter));
        const float y = bars.foot + std::max(up, kLine);
        sketch.AddBox({bars.left - kLine * 4.0f, y - kLine}, {bars.left - kLine * 2.0f, y});
    }
}

/// Bars stepping along with the sound, in a frame beside a scale of quarters.
void DrawBand(Sketch& sketch, const Graph& graph, const ScreenShown& shown)
{
    const std::span<const float> samples = SamplesOf(graph, shown);
    if (samples.empty())
        return;

    const Bars bars = PlaceBars(sketch);
    const float edge = kLine * 2.0f;
    sketch.AddFrame({bars.left, bars.foot}, {bars.left + bars.wide, bars.foot + bars.tall});

    const BandFigure band = BandFigureOf(samples);
    for (int bar = 0; bar < BandFigure::kBars; ++bar)
    {
        const std::optional<float> level = band.bars[static_cast<std::size_t>(bar)];
        if (!level)
            continue;

        const float x = bars.left + edge + bars.pitch * static_cast<float>(bar);
        const float height = sketch.Whole((bars.tall - edge * 2.0f) * *level);
        const float low = bars.foot + edge;
        sketch.AddBox({x, low}, {x + bars.pitch - bars.gap, low + height});
    }

    AddScale(sketch, bars);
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

/// One display: whose it is, and its drawing.
struct Display {
    Screen screen{Screen::None};
    std::string_view type{}; //!< The node type's name in show files. "": no node of the app's.
    void (*draw)(Sketch& sketch, const Graph& graph, const ScreenShown& shown){nullptr};
};

constexpr std::array<Display, 4> kDisplays{{
    {Screen::Scope, "audioIn", DrawLoudness},
    {Screen::Band, "band", DrawBand},
    {Screen::Lfo, "lfo", DrawLfo},
    {Screen::Light, "", DrawLight},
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

auto DisplayOfType(std::string_view type) -> Screen
{
    const auto* found = std::ranges::find(kDisplays, type, &Display::type);
    const bool isListed = !type.empty() && found != kDisplays.end();
    return isListed ? found->screen : Screen::None;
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
