// What the editor view draws: the picture, the outlines and handles over it, the lines a drag snaps
// to and a plain line of help (PictureEditor.hpp). Every line has a dark edge, to read on bright
// and dark pictures.

#include "app/PictureEditor.hpp"
#include "app/Theme.hpp"
#include "app/Widgets.hpp"

#include <cmath>

namespace gv::app {

using model::DragPart;

namespace {

constexpr float kLine = 1.5f;
constexpr float kEdge = 1.5f; //!< The dark edge, each side.
constexpr float kCornerHalf = 4.5f;
constexpr float kBarHalfLength = 9.f; //!< An edge's handle.
constexpr float kBarHalfWidth = 2.5f;
constexpr float kTurnRadius = 5.5f;
constexpr float kPivotArm = 7.f;

/// `outline` round the corners `corners`, over its dark edge.
void DrawOutline(const std::array<ImVec2, 4>& corners, const ImVec4& outline)
{
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImU32 edge = ImGui::GetColorU32(CurrentTheme().handleEdge);
    const auto& [a, b, c, d] = corners;
    draw->AddQuad(a, b, c, d, edge, kLine + 2.f * kEdge);
    draw->AddQuad(a, b, c, d, ImGui::GetColorU32(outline), kLine);
}

void DrawEdgedLine(ImVec2 from, ImVec2 to, const ImVec4& colour)
{
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImU32 edge = ImGui::GetColorU32(CurrentTheme().handleEdge);
    draw->AddLine(from, to, edge, kLine + 2.f * kEdge);
    draw->AddLine(from, to, ImGui::GetColorU32(colour), kLine);
}

/// A handle's block at `at`, lying along `direction` (one pixel long).
void DrawBlock(ImVec2 at, ImVec2 direction, float halfLength, float halfWidth, bool lit)
{
    const auto cornersOf = [&](float length, float width) -> std::array<ImVec2, 4> {
        const ImVec2 along(direction.x * length, direction.y * length);
        const ImVec2 aside(-direction.y * width, direction.x * width);
        return {ImVec2(at.x - along.x - aside.x, at.y - along.y - aside.y),
                ImVec2(at.x + along.x - aside.x, at.y + along.y - aside.y),
                ImVec2(at.x + along.x + aside.x, at.y + along.y + aside.y),
                ImVec2(at.x - along.x + aside.x, at.y - along.y + aside.y)};
    };

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const Theme& theme = CurrentTheme();
    const auto outer = cornersOf(halfLength + kEdge, halfWidth + kEdge);
    const auto inner = cornersOf(halfLength, halfWidth);
    const ImU32 fill = ImGui::GetColorU32(lit ? theme.placedOutline : theme.handle);
    draw->AddQuadFilled(outer[0], outer[1], outer[2], outer[3],
                        ImGui::GetColorU32(theme.handleEdge));
    draw->AddQuadFilled(inner[0], inner[1], inner[2], inner[3], fill);
}

/// The turn handle on its stalk.
void DrawTurnHandle(const PictureHandles& handles, bool lit)
{
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const Theme& theme = CurrentTheme();
    const ImU32 fill = ImGui::GetColorU32(lit ? theme.placedOutline : theme.handle);
    DrawEdgedLine(handles.turnFoot, handles.turn, theme.placedOutline);
    draw->AddCircleFilled(handles.turn, kTurnRadius + kEdge, ImGui::GetColorU32(theme.handleEdge));
    draw->AddCircleFilled(handles.turn, kTurnRadius, fill);
}

void DrawPivot(ImVec2 at, bool lit)
{
    const Theme& theme = CurrentTheme();
    const ImVec4& colour = lit ? theme.placedOutline : theme.handle;
    DrawEdgedLine(ImVec2(at.x - kPivotArm, at.y), ImVec2(at.x + kPivotArm, at.y), colour);
    DrawEdgedLine(ImVec2(at.x, at.y - kPivotArm), ImVec2(at.x, at.y + kPivotArm), colour);
}

/// The handle that drags `part` of a picture turned by `turn`; its inside has none.
void DrawHandle(const PictureHandles& handles, DragPart part, float turn, bool lit)
{
    const ImVec2 along(std::cos(turn), -std::sin(turn)); // down is up on screen
    const ImVec2 up(along.y, -along.x);

    switch (part)
    {
        case DragPart::Inside:
            return;
        case DragPart::Turn:
            return DrawTurnHandle(handles, lit);
        case DragPart::Pivot:
            if (handles.showsPivot)
                DrawPivot(handles.pivot, lit);
            return;
        case DragPart::Top:
        case DragPart::Bottom:
            return DrawBlock(handles.MiddleOf(part), along, kBarHalfLength, kBarHalfWidth, lit);
        case DragPart::Left:
        case DragPart::Right:
            return DrawBlock(handles.MiddleOf(part), up, kBarHalfLength, kBarHalfWidth, lit);
        case DragPart::BottomLeft:
        case DragPart::BottomRight:
        case DragPart::TopRight:
        case DragPart::TopLeft:
            break;
    }

    const auto corner = static_cast<size_t>(part) - static_cast<size_t>(DragPart::BottomLeft);
    DrawBlock(handles.corners[corner], along, kCornerHalf, kCornerHalf, lit);
}

/// Whether two placements look the same: no corner is a pixel apart.
auto LooksSame(const std::array<ImVec2, 4>& a, const std::array<ImVec2, 4>& b) -> bool
{
    for (size_t i = 0; i < a.size(); ++i)
    {
        if (std::hypot(a[i].x - b[i].x, a[i].y - b[i].y) > 1.f)
            return false;
    }

    return true;
}

} // namespace

void PictureEditor::DrawPicture(const View& view)
{
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const Theme& theme = CurrentTheme();
    const auto& [min, max] = view.frame.box;
    const auto texture = static_cast<ImTextureID>(view.picture.texture);

    draw->AddRectFilled(view.area.min, view.area.max, ImGui::GetColorU32(theme.canvasBackground));
    draw->AddRectFilled(min, max, ImGui::GetColorU32(theme.letterbox));

    if (view.picture.seeThrough)
        DrawCheckerboard(draw, min, max, 16.f);
    if (view.picture.texture != 0)
        draw->AddImage(texture, min, max, ImVec2(0, 1), ImVec2(1, 0)); // GL is bottom-up

    draw->AddRect(min, max, ImGui::GetColorU32(theme.previewOutline));
}

void PictureEditor::DrawHovered(const View& view, const std::string& selected)
{
    const ImVec2 pointer = ImGui::GetIO().MousePos;

    if (PartAt(view, pointer, selected))
        return;

    const PlacedNode* node = view.Find(PickNode(view, pointer, {}));

    if (node == nullptr)
        return;

    DrawOutline(PlaceHandles(node->now, view.frame, view.area).corners, CurrentTheme().placedHover);
}

void PictureEditor::DrawHandles(const View& view, const std::string& selected) const
{
    const PlacedNode* node = view.Find(selected);

    if (node == nullptr || node->placed.width <= 0.f || node->placed.height <= 0.f)
        return;

    const Theme& theme = CurrentTheme();
    const PictureHandles handles = PlaceHandles(node->placed, view.frame, view.area);
    const PictureHandles now = PlaceHandles(node->now, view.frame, view.area);
    const auto& parts = model::Def(view.context.SceneGraph().Find(selected)->type).onFrame->parts;
    const auto pointed =
        m_drag ? std::optional(m_drag->part) : HandleAt(handles, ImGui::GetIO().MousePos, parts);

    if (!LooksSame(now.corners, handles.corners))
        DrawOutline(now.corners, theme.placedNow);

    DrawOutline(handles.corners, theme.placedOutline);

    for (const DragPart part : parts)
        DrawHandle(handles, part, node->placed.turn, part == pointed);
}

void PictureEditor::DrawSnapLines(const View& view) const
{
    if (!m_drag)
        return;

    const ImVec4& colour = CurrentTheme().snapLine;
    const model::SnappedTo& snapped = m_drag->snapped;

    if (snapped.across)
    {
        const float x = view.frame.ToScreen({*snapped.across, 0.f}).x;
        DrawEdgedLine(ImVec2(x, view.area.min.y), ImVec2(x, view.area.max.y), colour);
    }

    if (snapped.up)
    {
        const float y = view.frame.ToScreen({0.f, *snapped.up}).y;
        DrawEdgedLine(ImVec2(view.area.min.x, y), ImVec2(view.area.max.x, y), colour);
    }
}

void PictureEditor::DrawNote(const View& view, const std::string& selected)
{
    const PlacedNode* node = view.Find(selected);
    const bool nothingShows =
        node != nullptr && (node->placed.width <= 0.f || node->placed.height <= 0.f);
    std::string note = view.picture.note;

    if (nothingShows)
        note = "None of this picture shows: give it more scale, or less crop.";
    else if (note.empty() && view.nodes.empty())
        note = "Nothing to drag yet: on the graph, wire a picture through a Place picture node.";

    if (note.empty())
        return;

    const ImVec2 at(view.area.min.x + 10.f, view.area.min.y + 8.f);
    ImGui::GetWindowDrawList()->AddText(at, ImGui::GetColorU32(CurrentTheme().dimText),
                                        note.c_str());
}

} // namespace gv::app
