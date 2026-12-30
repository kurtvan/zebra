// Collects a display's marks. See Sketch.hpp.

#include "Sketch.hpp"

#include <algorithm>
#include <cmath>

namespace gv::prototype {

Sketch::Sketch(const Canvas& canvas)
    : m_canvas(canvas)
{
}

auto Sketch::Whole(float size) const -> float
{
    return std::max(m_canvas.isDots ? std::round(size) : size, m_canvas.line);
}

auto Sketch::OnDot(Spot spot) const -> Spot
{
    return m_canvas.isDots ? Spot{std::floor(spot.x) + 0.5f, std::floor(spot.y) + 0.5f} : spot;
}

void Sketch::AddLine(Spot from, Spot to, float lines)
{
    m_marks.push_back(
        {.kind = Mark::Kind::Line, .a = from, .b = to, .thick = lines * m_canvas.line});
}

void Sketch::AddDot(Spot middle)
{
    const Spot dot = OnDot(middle);
    const float half = m_canvas.line * 0.5f;
    AddBox({dot.x - half, dot.y - half}, {dot.x + half, dot.y + half});
}

void Sketch::AddDisc(Spot middle, float radius, float ink)
{
    // A little over whole dots makes the roundest small discs.
    const float reach = m_canvas.isDots ? std::round(radius) + 0.35f : radius;
    m_marks.push_back(
        {.kind = Mark::Kind::Disc, .a = OnDot(middle), .b = {reach, reach}, .ink = ink});
}

void Sketch::AddHalfDisc(Spot middle, float radius, float greyHalf)
{
    AddDisc(middle, radius);
    AddDisc(middle, radius - m_canvas.line);
    m_marks.back().greyHalf = greyHalf;
}

void Sketch::AddBox(Spot bottomLeft, Spot topRight, float ink)
{
    m_marks.push_back({.kind = Mark::Kind::Box, .a = bottomLeft, .b = topRight, .ink = ink});
}

void Sketch::AddFrame(Spot bottomLeft, Spot topRight, float inside)
{
    const float line = m_canvas.line;
    AddBox(bottomLeft, topRight);
    AddBox({bottomLeft.x + line, bottomLeft.y + line}, {topRight.x - line, topRight.y - line},
           inside);
}

void Sketch::AddTriangle(Spot a, Spot b, Spot c, float ink)
{
    m_marks.push_back({.kind = Mark::Kind::Triangle, .a = a, .b = b, .c = c, .ink = ink});
}

} // namespace gv::prototype
