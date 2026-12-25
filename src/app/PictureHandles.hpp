// The editor view's geometry on screen: where the frame is, however far it's zoomed; where a placed
// picture's handles are, always as big; and which one the pointer is on. Pure
// (test_picture_handles.cpp).
#pragma once

#include "model/PictureDrag.hpp"

#include <imgui.h>

#include <array>
#include <optional>
#include <span>

namespace gv::app {

/// A rectangle on screen.
struct ScreenBox {
    ImVec2 min{0.f, 0.f};
    ImVec2 max{0.f, 0.f};

    [[nodiscard]] auto Size() const -> ImVec2
    {
        return {max.x - min.x, max.y - min.y};
    }
    [[nodiscard]] auto Contains(ImVec2 point) const -> bool
    {
        return point.x >= min.x && point.x <= max.x && point.y >= min.y && point.y <= max.y;
    }
};

/// Where the scene's frame is on screen. Its shape is the picture's.
struct FrameOnScreen {
    ScreenBox box;

    /// The frame's height in its widths, as model/PicturePlacement takes it.
    [[nodiscard]] auto Height() const -> float;
    [[nodiscard]] auto ToScreen(model::FramePoint point) const -> ImVec2;
    [[nodiscard]] auto ToFrame(ImVec2 point) const -> model::FramePoint;
    /// `pixels` on screen as fractions of the frame.
    [[nodiscard]] auto Reach(float pixels) const -> model::FramePoint;
};

/// How far the editor view is zoomed and panned.
class FrameZoom
{
public:
    /// The frame in `area`: with room round it for handles at zoom 1, then zoomed and panned.
    [[nodiscard]] auto Place(const ScreenBox& area, float frameHeight) const -> FrameOnScreen;
    /// Zooms by `factor`, keeping what's under `pointer` there.
    void ZoomAt(float factor, ImVec2 pointer, const ScreenBox& area);
    void Pan(ImVec2 pixels);
    /// Back to the whole frame.
    void Fit();
    [[nodiscard]] auto Zoom() const -> float
    {
        return m_zoom;
    }

private:
    float m_zoom{1.f};
    ImVec2 m_pan{0.f, 0.f}; //!< In screen pixels.
};

/// A placed picture's outline and handles on screen.
struct PictureHandles {
    std::array<ImVec2, 4> corners; //!< In model::CornersOf's order.
    ImVec2 turn;                   //!< The round handle outside it.
    ImVec2 turnFoot;               //!< Where its stalk meets the outline.
    ImVec2 pivot;
    bool showsPivot{true}; //!< Not on a picture so small that it would be in the way.

    /// The middle of edge `part`.
    [[nodiscard]] auto MiddleOf(model::DragPart part) const -> ImVec2;
};

/// `placement`'s handles. The turn handle is above the picture, or where there's room in `area`.
auto PlaceHandles(const model::PicturePlacement& placement,
                  const FrameOnScreen& frame,
                  const ScreenBox& area) -> PictureHandles;

/// Which of `parts` the pointer is on, but for the inside (model::IsOnPicture says that).
auto HandleAt(const PictureHandles& handles, ImVec2 pointer, std::span<const model::DragPart> parts)
    -> std::optional<model::DragPart>;

/// The pointer's shape over `part`: its arrows go the way it drags, on a turned picture too.
auto PointerFor(model::DragPart part, const PictureHandles& handles) -> ImGuiMouseCursor;

} // namespace gv::app
