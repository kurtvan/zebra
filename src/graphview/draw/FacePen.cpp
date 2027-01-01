// White shapes and words with dark edges. See FacePen.hpp.

#include "graphview/draw/FacePen.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>

namespace gv::graphview {

namespace {

/// At least this wide and tall. It grows to the right and up.
auto NoThinnerThan(float least, const Rect& box) -> Rect
{
    return {box.left, box.bottom, std::max(box.right, box.left + least),
            std::max(box.top, box.bottom + least)};
}

} // namespace

FacePen::FacePen(Lettering& lettering, const Mat4& face, float pixel, float strength)
    : m_lettering(lettering)
    , m_face(face)
    , m_dot(std::max(kDot, pixel))
    , m_strength(strength)
{
}

void FacePen::Fill(const Rect& box, Vec3 colour) const
{
    m_lettering.Fill(box.left, box.bottom, box.right, box.top, m_face, colour, m_strength);
}

void FacePen::FillAsOne(std::span<const Rect> boxes) const
{
    for (const Rect& box : boxes)
        Fill(Grown(NoThinnerThan(m_dot, box), m_dot), kInk);

    for (const Rect& box : boxes)
        Fill(NoThinnerThan(m_dot, box), kPaper);
}

void FacePen::Write(const FaceWords& words) const
{
    const Vec3 at{words.left, words.line, 0.0f};
    if (words.isWarning)
    {
        FillAsOne(std::array{CoverOf(words)});
        m_lettering.Write(words.text, at, m_face,
                          {.size = words.size, .colour = kInk, .strength = m_strength});
        return;
    }

    m_lettering.Write(words.text, at, m_face,
                      {.size = words.size,
                       .colour = kPaper,
                       .strength = m_strength,
                       .edge = kInk,
                       .from = words.darkUntil});
    m_lettering.Write(
        words.text, at, m_face,
        {.size = words.size, .colour = kInk, .strength = m_strength, .to = words.darkUntil});
}

void FacePen::Draw(const SliderShape& slider) const
{
    std::array<Rect, 4> parts{slider.filled, slider.line};
    std::size_t count = 2;
    for (const std::optional<Rect>& part : {slider.reach, slider.knob})
    {
        if (part)
            parts[count++] = *part;
    }
    FillAsOne(std::span(parts).first(count));

    if (slider.now)
        FillAsOne(std::array{*slider.now});
}

void FacePen::DrawTick(const Rect& box, bool isOn) const
{
    FillAsOne(std::array{box});
    Fill(Grown(box, -m_dot), kInk);
    if (isOn)
        Fill(Grown(box, -2.0f * m_dot), kPaper);
}

void FacePen::DrawSwatch(const Rect& box, Vec3 colour) const
{
    FillAsOne(std::array{box});
    Fill(Grown(box, -m_dot), colour);
}

void FacePen::DrawFrame(const Rect& box) const
{
    FillAsOne(std::array{Rect{box.left, box.top - m_dot, box.right, box.top},
                         Rect{box.left, box.bottom, box.right, box.bottom + m_dot},
                         Rect{box.left, box.bottom, box.left + m_dot, box.top},
                         Rect{box.right - m_dot, box.bottom, box.right, box.top}});
}

} // namespace gv::graphview
