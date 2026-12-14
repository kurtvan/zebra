#pragma once

// How wires and pins look, by what they carry: in one place. Their colours come from the theme.
//
// Picture wires are blue, with round pins in the node's input column. Number wires (modulation) are orange,
// with diamond pins; a modulation input's pin sits at the start of the slider it moves (Control::param), so
// the wire visibly plugs into that setting. Audio wires are green, with small square pins. 3D wires (3D objects,
// lights among them) are purple, with triangle pins pointing the way the wire flows. Field wires are teal, with
// hexagon pins.

#include "app/PinPill.hpp"
#include "app/Theme.hpp"
#include "model/Graph.hpp"

#include <imgui.h>

namespace gv::app {

// The theme's wire colours (they follow it as it changes).
inline const ImVec4& kPictureWire = CurrentTheme().wirePicture; //!< Blue.
inline const ImVec4& kNumberWire = CurrentTheme().wireNumber;   //!< Orange.
inline const ImVec4& kAudioWire = CurrentTheme().wireAudio;     //!< Green.
inline const ImVec4& kScene3DWire = CurrentTheme().wire3D;      //!< Purple.
inline const ImVec4& kFieldWire = CurrentTheme().wireField;     //!< Teal.
/// A wire into a setting its node no longer has (a shader input the file lost): red, and faint.
inline const ImVec4& kBrokenWire = CurrentTheme().wireBroken;

inline auto WireColor(model::PortKind kind) -> ImVec4
{
    switch (kind)
    {
        case model::PortKind::Number: return kNumberWire;
        case model::PortKind::Audio: return kAudioWire;
        case model::PortKind::Scene3D: return kScene3DWire;
        case model::PortKind::Field: return kFieldWire;
        case model::PortKind::Picture: break;
    }
    return kPictureWire;
}

/// A unit hexagon's corners (cos, sin of 0, 60... 300 degrees): a field pin.
inline constexpr float kHexagon[6][2] = {{1.f, 0.f}, {0.5f, 0.866f}, {-0.5f, 0.866f}, {-1.f, 0.f}, {-0.5f, -0.866f}, {0.5f, -0.866f}};

/// A pin at `center` with `wires` wires: a dot (a diamond for numbers, a small square for audio, a triangle for 3D, a hexagon
/// for fields), filled when
/// wired, an outline when not; `pill` for two or more (PinPill).
inline void DrawPinShape(ImDrawList* draw, ImVec2 center, model::PortKind kind, int wires, const PinShape& pill, ImU32 color)
{
    if (wires >= 2)
    {
        draw->AddRectFilled(pill.min, pill.max, color, kind == model::PortKind::Picture ? pill.rounding : 1.f);
        return;
    }
    if (kind == model::PortKind::Audio)
    {
        const float r = kPinDotRadius - 1.f;
        const ImVec2 min(center.x - r, center.y - r), max(center.x + r, center.y + r);
        if (wires == 1)
            draw->AddRectFilled(min, max, color, 1.f);
        else
            draw->AddRect(min, max, color, 1.f, 0, 1.6f);
        return;
    }
    if (kind == model::PortKind::Scene3D)
    {
        const float r = kPinDotRadius + 0.5f;
        const ImVec2 tip(center.x + r, center.y), top(center.x - r * 0.75f, center.y - r), bottom(center.x - r * 0.75f, center.y + r);
        if (wires == 1)
            draw->AddTriangleFilled(top, tip, bottom, color);
        else
            draw->AddTriangle(top, tip, bottom, color, 1.6f);
        return;
    }
    if (kind == model::PortKind::Field)
    {
        const float r = kPinDotRadius + 0.5f;
        ImVec2 corners[6];
        for (int i = 0; i < 6; ++i) // flat top and bottom
            corners[i] = ImVec2(center.x + r * kHexagon[i][0], center.y + r * kHexagon[i][1]);
        if (wires == 1)
            draw->AddConvexPolyFilled(corners, 6, color);
        else
            draw->AddPolyline(corners, 6, color, ImDrawFlags_Closed, 1.6f);
        return;
    }
    if (kind == model::PortKind::Number)
    {
        const float r = kPinDotRadius + 0.5f;
        const ImVec2 top(center.x, center.y - r), right(center.x + r, center.y), bottom(center.x, center.y + r), left(center.x - r, center.y);
        if (wires == 1)
            draw->AddQuadFilled(top, right, bottom, left, color);
        else
            draw->AddQuad(top, right, bottom, left, color, 1.6f);
        return;
    }
    if (wires == 1)
        draw->AddCircleFilled(center, kPinDotRadius, color);
    else
        draw->AddCircle(center, 4.5f, color, 0, 1.6f);
}

} // namespace gv::app
