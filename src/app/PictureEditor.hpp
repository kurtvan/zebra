// The editor view: a scene's picture with no nodes over it, where placed pictures are dragged by
// handles. It's another way to move the sliders of the nodes that say they can be dragged
// (model::OnFrameDef), and keeps nothing of its own but the drag under way and how far it's zoomed.
// GraphEditorView.cpp puts it in the Graph panel.
//
// Its code: what the pointer does (PictureEditor.cpp), the outlines and handles
// (PictureEditorDrawing.cpp), and where they are on screen (PictureHandles).
#pragma once

#include "app/PictureHandles.hpp"
#include "app/nodes/NodeUi.hpp"
#include "model/PicturesOnFrame.hpp"

#include <optional>
#include <string>
#include <vector>

namespace gv::app {

/// What the view shows behind the handles.
struct EditedPicture {
    unsigned int texture{0};  //!< A GL texture, bottom-up; 0: none yet.
    float height{9.f / 16.f}; //!< In its widths.
    std::string scene;        //!< The id of the scene it's of.
    bool seeThrough{false};
    /// The selected node's own picture, not the output: the others aren't there to pick.
    bool onItsOwn{false};
    std::string note; //!< A plain line about it, or empty.
};

/// What a picture is on the frame: where its sliders put it, and where wires have it now.
struct PlacedNode {
    std::string node;
    model::PicturePlacement placed;
    model::PicturePlacement now;
};

class PictureEditor
{
public:
    /// The nodes of the scene that are on its output and can be dragged, back to front, and
    /// `selected` if it can be but isn't on it (last).
    static auto FindPlacedNodes(const std::string& selected,
                                float frameHeight,
                                NodeContext& context) -> std::vector<PlacedNode>;
    /// Whether `selected` can be dragged but isn't on the output, so it needs a picture of its own.
    static auto IsOffOutput(const std::string& selected, NodeContext& context) -> bool;

    /// Draws `picture` in `area` of the current window, with the handles of `selected` over it
    /// unless it's `clean`, and drags them. Returns the node selected now.
    auto Draw(const ScreenBox& area,
              const EditedPicture& picture,
              const std::string& selected,
              bool clean,
              NodeContext& context) -> std::string;

    /// How far it's zoomed and panned.
    FrameZoom zoom;

    [[nodiscard]] auto IsDragging() const -> bool
    {
        return m_drag.has_value();
    }

private:
    struct Drag {
        std::string scene; //!< A copy of a scene has nodes with the same ids.
        std::string node;
        model::NodeParams start; //!< The node's settings when it started.
        model::DragPart part{model::DragPart::Inside};
        ImVec2 from{0.f, 0.f};    //!< Where the pointer went down.
        bool moved{false};        //!< Far enough to be a drag, not a click.
        bool picksBehind{false};  //!< As a click, it selects the picture behind.
        model::SnappedTo snapped; //!< The lines it's on now.
    };

    /// What a press takes: a handle or the inside of a picture, or nothing.
    struct Taken {
        std::string node;
        model::DragPart part{model::DragPart::Inside};
    };

    /// One frame's view of the scene.
    struct View {
        ScreenBox area;
        FrameOnScreen frame;
        const EditedPicture& picture;
        std::vector<PlacedNode> nodes;
        NodeContext& context;

        [[nodiscard]] auto Find(const std::string& node) const -> const PlacedNode*;
    };

    /// Draws the handles, snap lines and note, and shapes the pointer.
    void DrawOverlays(const View& view, const std::string& selected, bool hovered);
    /// Explains the handle or picture under the pointer, else the view.
    void ExplainPointed(const View& view, const std::string& selected) const;

    // PictureEditor.cpp
    /// Presses, drags and releases, on the item just drawn. Returns the node selected now.
    auto FollowButton(const View& view, const std::string& selected) -> std::string;
    /// The node in front at the pointer, or the one behind `selected`.
    static auto PickNode(const View& view, ImVec2 pointer, const std::string& selected)
        -> std::string;
    /// The handle, or the inside, of `selected` that the pointer is on.
    static auto PartAt(const View& view, ImVec2 pointer, const std::string& selected)
        -> std::optional<model::DragPart>;
    /// The selected picture where it can be dragged, else the one in front.
    [[nodiscard]] auto TakenByPress(const View& view, const std::string& selected) const -> Taken;
    /// Forgets how the selection was made if it changed on the graph, or in the Nodes pane.
    void NoticeOtherSelection(const std::string& selected);
    /// A press: starts dragging a handle or a picture. Returns the node selected now.
    auto Press(const View& view, const std::string& selected) -> std::string;
    void StartDrag(const View& view, const Taken& taken);
    /// Sets the dragged node's settings to what the drag so far makes of them.
    void FollowPointer(const View& view);
    /// The button is up. Returns the node selected now.
    auto Release(const View& view, const std::string& selected) -> std::string;
    /// Esc: puts the settings back as they were.
    void CancelDrag(const View& view);
    void SetParams(const View& view, const model::NodeParams& params);
    void ShapePointer(const View& view, const std::string& selected) const;

    // PictureEditorDrawing.cpp
    static void DrawPicture(const View& view);
    static void DrawNote(const View& view, const std::string& selected);
    void DrawHandles(const View& view, const std::string& selected) const;
    /// The outline of the picture a click would select.
    void DrawHovered(const View& view, const std::string& selected) const;
    void DrawSnapLines(const View& view) const;

    std::optional<Drag> m_drag;
    /// The last picture picked as the one in front: another one in front of it takes the next
    /// press.
    std::string m_pickedInFront;
    std::string m_lastSelected; //!< When it was last drawn, in frame `m_lastFrame`.
    int m_lastFrame{0};
};

} // namespace gv::app
