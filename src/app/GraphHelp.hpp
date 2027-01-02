#pragma once

// What the graph's toolbar and menus, the editor view and the mini-map say about themselves, in
// plain words. Kept together so they read as one. The drawing code hands them to Help.hpp.

#include "app/Help.hpp"
#include "model/PictureDrag.hpp"

namespace gv::app::help {

// The toolbar.
inline constexpr HelpText kFitGraph{.name = "Fit",
                                    .what = "Moves and zooms the view so every node fits in it.",
                                    .shortcut = "F"};
inline constexpr HelpText kArrange{
    .name = "Arrange",
    .what = "Tidies the nodes along their wires, sources on the left and the Viewport on the "
            "right. Cmd+Z puts them back."};
inline constexpr HelpText kArrangeIn3D{
    .name = "Arrange",
    .what = "Tidies the nodes along their wires, sources on the left and the Viewport on the "
            "right. Cmd+Z puts them back.",
    .next = "Select several first to tidy only those."};
inline constexpr HelpText kArrangeSelected{
    .name = "Arrange",
    .what = "Tidies the selected nodes along their wires. The others stay where they are. Cmd+Z "
            "puts them back."};
inline constexpr HelpText kGraphZoom{
    .name = "Zoom",
    .what = "How far the view is zoomed. Pinch, or scroll with Cmd held, to change it."};
inline constexpr HelpText kDim{
    .name = "Dim",
    .what = "How dark the picture behind the nodes is. Turn it up to read the nodes more easily."};
inline constexpr HelpText kCleanView{
    .name = "Clean view",
    .what = "Hides the nodes and shows the picture at full brightness.",
    .next = "Hold Tab for a quick look, or tap it to stay.",
    .shortcut = "Tab"};
inline constexpr HelpText kMiniMapSwitch{
    .name = "Mini-map",
    .what = "Shows the whole Graph small in the corner. Click or drag on it to go there."};
inline constexpr HelpText kPreviews{
    .name = "Previews",
    .what = "Shows what each node makes, under its title. Point at a node to see it move."};
inline constexpr HelpText kFullscreen{
    .name = "Fullscreen",
    .what = "Fills this screen with only the visuals. Esc brings the window back.",
    .shortcut = "Cmd+F"};

// The canvas itself.
inline constexpr HelpText kCanvas{
    .name = "Graph",
    .what = "Boxes make or change things, and wires carry them left to right to the Viewport.",
    .next = "Right-click to add, drag dot to dot to wire. Scroll or pinch to look around; F fits."};
inline constexpr HelpText kGraph3D{
    .name = "3D graph",
    .what = "The scene as blocks to add, move, wire, tune and delete.",
    .next = "Right-click for menus. Click or box to select. Backspace deletes. Scroll to move, "
            "pinch to zoom. R turns, H hides the sliders, Esc goes back."};
inline constexpr HelpText kShow2DGraph{
    .name = "Show the 2D graph",
    .what = "Brings back the graph where you can change everything."};
inline constexpr HelpText kCleanCanvas{.name = "Clean view",
                                       .what = "Only the picture, with the nodes hidden.",
                                       .next = "Tap Tab to bring the Graph back.",
                                       .shortcut = "Tab"};
inline constexpr HelpText kMiniMap{.name = "Mini-map",
                                   .what =
                                       "The whole Graph, small. The outline is the part you see.",
                                   .next = "Click or drag to look somewhere else."};

// A node's right-click menu.
inline constexpr HelpText kCollapseNode{.name = "Collapse",
                                        .what = "Folds the node down to its title, to save room."};
inline constexpr HelpText kExpandNode{.name = "Expand",
                                      .what = "Opens the node again, to show its settings."};
inline constexpr HelpText kGroupNodes{
    .name = "Group",
    .what = "Puts this node, or the selected ones, inside one node to tidy the Graph.",
    .shortcut = "Cmd+G"};
inline constexpr HelpText kUngroupNodes{.name = "Ungroup",
                                        .what = "Takes the nodes back out of their group.",
                                        .shortcut = "Shift+Cmd+G"};
inline constexpr HelpText kShowPreview{.name = "Show Preview", .what = "Show this node's preview."};
inline constexpr HelpText kHidePreview{.name = "Hide Preview", .what = "Hide this node's preview."};
inline constexpr HelpText kRemoveWire{
    .name = "Remove",
    .what = "Takes this wire, or the selected ones, away. Cmd+Z brings it back.",
    .shortcut = "Delete"};
inline constexpr HelpText kDeleteNode{
    .name = "Delete",
    .what = "Takes this node and its wires away. Cmd+Z brings them back.",
    .shortcut = "Delete"};

// The bar beside what's selected in the 3D graph.
inline constexpr HelpText kDuplicateSelected{
    .name = "Duplicate",
    .what = "Copies the selected nodes, and the wires into them.",
    .shortcut = "Cmd+D"};
inline constexpr HelpText kDeleteSelected{
    .name = "Delete",
    .what = "Takes what's selected away, and a node's wires with it. Cmd+Z brings it back.",
    .shortcut = "Delete"};
inline constexpr HelpText kTurnWireEnds{
    .name = "Turn",
    .what = "Turns the blocks at both ends of the selected wires to show what each wire joins.",
    .next = "Press it again, or Esc, to turn them back."};

// The editor view.
inline constexpr HelpText kEditorFit{
    .name = "Fit",
    .what = "Shows the whole picture again, after zooming or moving round it.",
    .shortcut = "F"};
inline constexpr HelpText kEditorZoom{
    .name = "Zoom",
    .what = "How far the picture is zoomed. Pinch, or scroll with Cmd held, to change it."};
inline constexpr HelpText kEditorClean{
    .name = "Clean view",
    .what = "Hides the outlines and handles, so you see only the picture.",
    .shortcut = "Tab"};
inline constexpr HelpText kEditorPicture{
    .name = "Editor view",
    .what = "The scene's picture, where you drag placed pictures into place.",
    .next = "Click one to pick it. Scroll to move, pinch to zoom, press E for the Graph."};
inline constexpr HelpText kEditorCleanPicture{.name = "Editor view",
                                              .what =
                                                  "The scene's picture, with the handles hidden.",
                                              .next = "Untick Clean view to drag again."};
inline constexpr HelpText kDragInside{.name = "Picture",
                                      .what =
                                          "Drag to move it. Click again to pick the one behind.",
                                      .next = "Shift: straight across or up. Cmd: no snapping."};
inline constexpr HelpText kDragCorner{
    .name = "Corner",
    .what = "Drag to make the picture bigger or smaller.",
    .next = "Shift keeps its shape, Option sizes it around the cross, Cmd stops snapping."};
inline constexpr HelpText kDragEdge{.name = "Edge",
                                    .what = "Drag to crop that side of the picture.",
                                    .next = "Cmd stops snapping."};
inline constexpr HelpText kDragTurn{.name = "Turn handle",
                                    .what = "Drag to turn the picture around the cross.",
                                    .next = "Shift turns it in steps of 15 degrees."};
inline constexpr HelpText kDragPivot{.name = "Cross",
                                     .what = "The point the picture turns around. Drag to move it.",
                                     .next = "Cmd stops snapping."};

/// What dragging `part` of a placed picture does.
inline auto HelpForDrag(model::DragPart part) -> const HelpText&
{
    switch (part)
    {
        case model::DragPart::Inside:
            return kDragInside;
        case model::DragPart::Turn:
            return kDragTurn;
        case model::DragPart::Pivot:
            return kDragPivot;
        case model::DragPart::Left:
        case model::DragPart::Right:
        case model::DragPart::Bottom:
        case model::DragPart::Top:
            return kDragEdge;
        case model::DragPart::BottomLeft:
        case model::DragPart::BottomRight:
        case model::DragPart::TopRight:
        case model::DragPart::TopLeft:
            break;
    }
    return kDragCorner;
}

} // namespace gv::app::help
