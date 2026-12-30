// Places a display on the big pixels and fills them in. See Dots.hpp.

#include "Dots.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <limits>

namespace gv::prototype {

namespace {

constexpr float kMostDots = 1600.0f; // each way: more than any window has big pixels
constexpr float kOffTies = 0.013f;   // so a place halfway between two dots always goes the same way

auto ToWhole(float value) -> float
{
    return std::floor(value + 0.5f + kOffTies);
}

/// How far a step on a face goes on the paper, in big pixels.
auto StepOnPaper(Vec3 step, const Mat4& body, const View& view, BigPixelsAcross paper) -> Spot
{
    const Vec3 seen = Along(view.Lens() * view.Eye() * body, step);
    return {seen.x * paper.wide * 0.5f, seen.y * paper.tall * 0.5f};
}

/// A stretch of a face, moved to start on a whole big pixel and be `dots` of them long.
void LineUp(float& from, float& to, float startOnPaper, float perUnit, float dots)
{
    const float unitsPerDot = 1.0f / perUnit;
    from += (ToWhole(startOnPaper) - startOnPaper) * unitsPerDot;
    to = from + dots * unitsPerDot;
}

/// The nearest dots to a stretch from `from` to `to`, kept on the display.
struct DotRange {
    int from{0}, to{0};
};

auto DotsBetween(float from, float to, int most) -> DotRange
{
    const float last = static_cast<float>(most);
    return {static_cast<int>(std::clamp(std::floor(from), 0.0f, last)),
            static_cast<int>(std::clamp(std::ceil(to), 0.0f, last))};
}

/// Which side of the line from `a` to `b` a spot is on.
auto SideOf(Spot a, Spot b, Spot spot) -> float
{
    return (b.x - a.x) * (spot.y - a.y) - (b.y - a.y) * (spot.x - a.x);
}

} // namespace

auto PlaceDots(const Rect& screen,
               float height,
               const Mat4& body,
               const View& view,
               BigPixelsAcross paper) -> DotsPlace
{
    constexpr float kStraight = 0.001f; // big pixels a unit
    const Spot across = StepOnPaper({1.0f, 0.0f, 0.0f}, body, view, paper);
    const Spot up = StepOnPaper({0.0f, 1.0f, 0.0f}, body, view, paper);
    const float perUnit = ScaleOf(body) / view.HeightSeen() * paper.tall;
    const auto dotsIn = [](float length, float dotsPerUnit) {
        return std::clamp(ToWhole(length * dotsPerUnit), 1.0f, kMostDots);
    };

    DotsPlace place{.face = screen};
    const float wide = screen.right - screen.left;
    const float tall = screen.top - screen.bottom;
    const float dotsWide = dotsIn(wide, std::hypot(across.x, across.y));
    const float dotsTall = dotsIn(tall, std::hypot(up.x, up.y));
    place.wide = static_cast<int>(dotsWide);
    place.tall = static_cast<int>(dotsTall);
    place.canvas = {.wide = dotsIn(wide, perUnit), .tall = dotsIn(tall, perUnit), .isDots = true};

    // Leaning, its sides cross the big pixels anyway.
    const bool isStraight = std::abs(across.y) < kStraight && std::abs(up.x) < kStraight &&
                            across.x > kStraight && up.y > kStraight;
    if (!isStraight)
        return place;

    const Vec3 corner = view.InWindow(PointAt(body, {screen.left, screen.bottom, height}));
    LineUp(place.face.left, place.face.right, (corner.x + 1.0f) * 0.5f * paper.wide, across.x,
           dotsWide);
    LineUp(place.face.bottom, place.face.top, (corner.y + 1.0f) * 0.5f * paper.tall, up.y,
           dotsTall);
    return place;
}

Dots::Dots(const DotsPlace& place)
    : m_wide(place.wide)
    , m_tall(place.tall)
    , m_squeezeX(static_cast<float>(place.wide) / place.canvas.wide)
    , m_squeezeY(static_cast<float>(place.tall) / place.canvas.tall)
    , m_dots(static_cast<std::size_t>(place.wide) * static_cast<std::size_t>(place.tall))
{
}

auto Dots::IsBlack(int x, int y) const -> bool
{
    const bool isOn = x >= 0 && y >= 0 && x < m_wide && y < m_tall;
    return isOn && m_dots[static_cast<std::size_t>(y * m_wide + x)] != 0;
}

auto Dots::Squeezed(Spot spot) const -> Spot
{
    return {spot.x * m_squeezeX, spot.y * m_squeezeY};
}

/// Greys are a pattern of black and white, the same wherever the node is.
void Dots::Put(int x, int y, float ink)
{
    constexpr std::array<float, 16> kPattern{0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
    if (x < 0 || y < 0 || x >= m_wide || y >= m_tall)
        return;

    const auto inPattern = static_cast<std::size_t>((y % 4) * 4 + x % 4);
    const bool isBlack = ink * 16.0f > kPattern[inPattern] + 0.5f;
    m_dots[static_cast<std::size_t>(y * m_wide + x)] = isBlack ? 255 : 0;
}

void Dots::Paint(const Mark& mark)
{
    switch (mark.kind)
    {
        case Mark::Kind::Line:
            PaintLine(mark);
            break;
        case Mark::Kind::Disc:
            PaintDisc(mark);
            break;
        case Mark::Kind::Box:
            PaintBox(mark);
            break;
        case Mark::Kind::Triangle:
            PaintTriangle(mark);
            break;
    }
}

/// Dot by dot along its longer way, so it never has a gap.
void Dots::PaintLine(const Mark& line)
{
    const Spot from = Squeezed(line.a);
    const Spot to = Squeezed(line.b);
    const int thick = std::max(static_cast<int>(std::lround(line.thick)), 1);
    const int back = (thick - 1) / 2;
    const auto dot = [](float place) { return static_cast<int>(std::floor(place)); };
    const int acrossBy = dot(to.x) - dot(from.x);
    const int upBy = dot(to.y) - dot(from.y);
    const int steps = std::max({std::abs(acrossBy), std::abs(upBy), 1});
    for (int step = 0; step <= steps; ++step)
    {
        const float share = static_cast<float>(step) / static_cast<float>(steps);
        const int x = dot(from.x) + static_cast<int>(std::lround(share * acrossBy)) - back;
        const int y = dot(from.y) + static_cast<int>(std::lround(share * upBy)) - back;
        for (int i = 0; i < thick * thick; ++i)
            Put(x + i % thick, y + i / thick, line.ink);
    }
}

void Dots::PaintDisc(const Mark& disc)
{
    const Spot middle = Squeezed(disc.a);
    const Spot reach = Squeezed(disc.b);
    const DotRange across = DotsBetween(middle.x - reach.x, middle.x + reach.x, m_wide);
    const DotRange up = DotsBetween(middle.y - reach.y, middle.y + reach.y, m_tall);
    for (int y = up.from; y < up.to; ++y)
        for (int x = across.from; x < across.to; ++x)
        {
            const float asideX = (static_cast<float>(x) + 0.5f - middle.x) / reach.x;
            const float asideY = (static_cast<float>(y) + 0.5f - middle.y) / reach.y;
            if (asideX * asideX + asideY * asideY > 1.0f)
                continue;

            Put(x, y, disc.greyHalf > 0.0f ? 0.5f - 0.5f * asideX / disc.greyHalf : disc.ink);
        }
}

void Dots::PaintBox(const Mark& box)
{
    const Spot from = Squeezed(box.a);
    const Spot to = Squeezed(box.b);
    // Never thinner than a dot, so lines last while a node turns.
    const auto left = static_cast<int>(std::lround(from.x));
    const auto bottom = static_cast<int>(std::lround(from.y));
    const int right = std::max(static_cast<int>(std::lround(to.x)), left + 1);
    const int top = std::max(static_cast<int>(std::lround(to.y)), bottom + 1);
    const bool isEmpty = box.b.x <= box.a.x || box.b.y <= box.a.y;
    if (isEmpty)
        return;

    for (int y = std::max(bottom, 0); y < std::min(top, m_tall); ++y)
        for (int x = std::max(left, 0); x < std::min(right, m_wide); ++x)
            Put(x, y, box.ink);
}

void Dots::PaintTriangle(const Mark& triangle)
{
    const Spot a = Squeezed(triangle.a);
    const Spot b = Squeezed(triangle.b);
    const Spot c = Squeezed(triangle.c);
    const DotRange across =
        DotsBetween(std::min({a.x, b.x, c.x}), std::max({a.x, b.x, c.x}), m_wide);
    const DotRange up = DotsBetween(std::min({a.y, b.y, c.y}), std::max({a.y, b.y, c.y}), m_tall);
    for (int y = up.from; y < up.to; ++y)
        for (int x = across.from; x < across.to; ++x)
        {
            const Spot dot{static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f};
            const float one = SideOf(a, b, dot);
            const float two = SideOf(b, c, dot);
            const float three = SideOf(c, a, dot);
            const bool isInside =
                (one >= 0 && two >= 0 && three >= 0) || (one <= 0 && two <= 0 && three <= 0);
            if (isInside)
                Put(x, y, triangle.ink);
        }
}

} // namespace gv::prototype
