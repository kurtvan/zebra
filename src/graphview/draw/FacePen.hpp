#pragma once

// Draws on one node's front, over its picture: white with a dark edge, so it can be read on any
// picture. The words and where they go are FaceWords's.

#include "graphview/FaceWords.hpp"
#include "graphview/draw/Lettering.hpp"

#include <span>

namespace gv::graphview {

class FacePen
{
public:
    /// `pixel`: how many of the node's units a pixel is. No line is thinner.
    FacePen(Lettering& lettering, const Mat4& face, float pixel, float strength);

    /// Dark where they lie on something filled.
    void Write(const FaceWords& words) const;
    /// One white shape with one dark edge, and nothing between its parts.
    void Draw(const SliderShape& slider) const;
    /// An open box, with a solid one in it when it's on.
    void DrawTick(const Rect& box, bool isOn) const;
    /// Exactly this colour, in a white frame.
    void DrawSwatch(const Rect& box, Vec3 colour) const;
    /// A line just inside the edges of `box`.
    void DrawFrame(const Rect& box) const;
    /// Boxes that touch, as one shape.
    void FillAsOne(std::span<const Rect> boxes) const;

private:
    void Fill(const Rect& box, Vec3 colour) const;

    Lettering& m_lettering;
    const Mat4& m_face;
    float m_dot; //!< How thick a line is, and an edge.
    float m_strength;
};

} // namespace gv::graphview
