// Collects a display's marks. See Sketch.hpp.

#include "graphview/Sketch.hpp"

#include <algorithm>
#include <cmath>

namespace gv::graphview {

Sketch::Sketch(const Canvas& canvas, std::vector<Mark>& marks)
    : m_canvas(canvas)
    , m_marks(marks)
{
}

auto Sketch::Whole(float size) -> float
{
    return std::max(std::round(size), 1.0f);
}

auto Sketch::OnDot(Spot spot) -> Spot
{
    return {std::floor(spot.x) + 0.5f, std::floor(spot.y) + 0.5f};
}

void Sketch::AddLine(Spot from, Spot to)
{
    m_marks.push_back({.kind = Mark::Kind::Line, .a = from, .b = to});
}

void Sketch::AddDot(Spot middle)
{
    const Spot dot = OnDot(middle);
    constexpr float kHalf = 0.5f;
    AddBox({dot.x - kHalf, dot.y - kHalf}, {dot.x + kHalf, dot.y + kHalf});
}

void Sketch::AddDisc(Spot middle, float radius, float ink)
{
    // A little over whole dots makes the roundest small discs.
    const float reach = std::round(radius) + 0.35f;
    m_marks.push_back(
        {.kind = Mark::Kind::Disc, .a = OnDot(middle), .b = {reach, reach}, .ink = ink});
}

void Sketch::AddHalfDisc(Spot middle, float radius, float greyHalf)
{
    AddDisc(middle, radius);
    AddDisc(middle, radius - 1.0f);
    m_marks.back().greyHalf = greyHalf;
}

void Sketch::AddBox(Spot bottomLeft, Spot topRight, float ink)
{
    m_marks.push_back({.kind = Mark::Kind::Box, .a = bottomLeft, .b = topRight, .ink = ink});
}

void Sketch::AddFrame(Spot bottomLeft, Spot topRight, float inside)
{
    constexpr float kLine = 1.0f;
    AddBox(bottomLeft, topRight);
    AddBox({bottomLeft.x + kLine, bottomLeft.y + kLine}, {topRight.x - kLine, topRight.y - kLine},
           inside);
}

void Sketch::AddTriangle(Spot a, Spot b, Spot c, float ink)
{
    m_marks.push_back({.kind = Mark::Kind::Triangle, .a = a, .b = b, .c = c, .ink = ink});
}

} // namespace gv::graphview
