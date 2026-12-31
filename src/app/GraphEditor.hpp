#pragma once

// The node canvas a scene's graph is edited on. Its code is split by job: the frame and navigation
// (GraphEditor.cpp), the picture behind it (GraphEditorPicture.cpp), nodes and pins
// (GraphEditorNodes.cpp), wires (GraphEditorWires.cpp), creating nodes and wires
// (GraphEditorCreate.cpp), popups and errors (GraphEditorPopups.cpp), selection and keys
// (GraphEditorActions.cpp), node previews (GraphEditorPreviews.cpp), what nodes cost
// (GraphEditorCosts.cpp), the editor view in its place (GraphEditorView.cpp), dropping a node on a
// wire (GraphEditorInsert.cpp), the 3D graph in its place (GraphEditor3D.cpp).

#include "app/ChainPreviews.hpp"
#include "app/CleanViewKey.hpp"
#include "app/EditorView.hpp"
#include "app/Graph3DPane.hpp"
#include "app/Graph3DPreviews.hpp"
#include "app/NodeCostBadge.hpp"
#include "app/NodeMoves.hpp"
#include "app/NodePreviews.hpp"
#include "app/PictureEditor.hpp"
#include "app/PinPill.hpp"
#include "app/SignalPreviews.hpp"
#include "app/WireEdits.hpp"
#include "app/WireRoute.hpp"
#include "app/nodes/NodeUi.hpp"
#include "common/ThumbnailVisible.hpp"
#include "model/Graph.hpp"
#include "model/Performance.hpp"
#include "model/WireInsert.hpp"
#include "thumbnails/ThumbnailService.hpp"

#include <imgui.h>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace ax::NodeEditor {
struct EditorContext;
}

namespace gv::engine {
class Engine;
}

namespace gv::model {
struct Performance;
}

namespace gv::app {

class AppActions;
class PaneNodeContext;
struct AddEntry;
struct MiniMapFrame;
struct Settings;
struct ShellState;

/// The node canvas: draws a scene's graph with imgui-node-editor over its picture, and turns what
/// the user does on it (wiring, moving, deleting, adding, dropping, editing a node's controls) into
/// graph edits through AppActions::EditGraph, which validates them.
///
/// Node positions live in the graph (and its undo history); zoom and pan are kept per scene for the session
/// only. Wires are checked before they're made: inputs that would refuse the wire being dragged are dimmed, and
/// a refused wire or edit shows every reason near the mouse.
class GraphEditor
{
public:
    /// The picture drawn behind the graph, and whose it is.
    struct CanvasPicture
    {
        unsigned int texture{0}; //!< A GL texture, bottom-up; 0: none yet.
        int width{0};
        int height{0};
        int scene{-1}; //!< The scene it shows (an index), or -1.
    };

    GraphEditor() = default;
    ~GraphEditor();

    GraphEditor(const GraphEditor&) = delete;
    auto operator=(const GraphEditor&) -> GraphEditor& = delete;

    /// Draws scene `scene` in the rest of the current window.
    void Draw(ShellState& state, AppActions& actions, int scene);

    /// The only node selected on scene `sceneId`'s canvas, or empty.
    auto SelectedNode(const std::string& sceneId) const -> std::string;

    /// On scene `sceneId`'s next draw: selects only `node` and centres the view on it, keeping the zoom.
    void FocusNode(const std::string& sceneId, const std::string& node);
    /// What `node`'s title bar on scene `scene`'s canvas says.
    auto TitleOf(ShellState& state, AppActions& actions, int scene, const model::Node& node) -> std::string;

    /// Every setting of the selected node of scene `scene`, for the Node settings pane
    /// (GraphEditorSettings.cpp).
    void DrawNodeSettings(ShellState& state, AppActions& actions, int scene);

    /// E swaps the graph for the editor view, and back, unless something is being typed or dragged.
    static void ReadEditorViewKey(ShellState& state);

    /// Whether the graph is hidden this frame, showing only its picture (the clean-view key or
    /// toggle).
    auto ShowsCleanView() const -> bool
    {
        return m_cleanView.IsClean();
    }

    /// Whether the mouse was over the canvas last frame (Finder drops then add nodes there).
    auto Hovered() const -> bool
    {
        return m_hovered;
    }
    /// Adds the node each file makes (preset, video, ISF shader) as one undo step: where the mouse is if it's over
    /// the canvas, else left of the scene's nodes.
    void DropFiles(ShellState& state, AppActions& actions, int scene, const std::vector<std::filesystem::path>& files);

    /// The preset thumbnails the canvas showed this frame big enough to see, for ThumbnailService::SetWanted.
    /// Cleared by Draw.
    auto WantedThumbnails() const -> const std::vector<thumbnails::Request>&
    {
        return m_wantedThumbnails;
    }
    /// The preset thumbnails the canvas showed this frame too small or off screen: they keep their last
    /// picture without rendering new frames.
    auto KeptThumbnails() const -> const std::vector<thumbnails::Request>&
    {
        return m_keptThumbnails;
    }
    void ClearWantedThumbnails()
    {
        m_wantedThumbnails.clear();
        m_keptThumbnails.clear();
    }

private:
    friend class CanvasNodeContext;

    struct Pin
    {
        std::string node;
        bool output{false};
        int input{0};
        std::string texture;
        model::PortKind kind{model::PortKind::Picture};
        ImVec2 center{0, 0}; //!< In canvas coordinates.
        PinSide side{PinSide::Left};
        int wires{0}; //!< How many wires meet here: two or more draw it as a pill (PinPill.hpp).
        int outputIndex{0}; //!< Outputs: which of the node's (model::Outputs).
    };

    /// Per scene: the editor (with its zoom and pan) and what we last told it about node positions.
    struct Canvas
    {
        ax::NodeEditor::EditorContext* context{nullptr};
        std::map<std::string, ImVec2> pushed; //!< Node position last given to the editor, by node id.
        int frames{0};
        EditorView view; //!< Zooms and pans the view without drifting.
        std::vector<std::string> selectedNodes;
        std::vector<uint64_t> selectedLinks;
        bool selectedInEditorView{false}; //!< The editor hasn't been told of selectedNodes yet.
        /// The node selected in a group, in the 3D graph. Then selectedNodes is empty.
        std::optional<graphview::NodeName> selectedInGroup;
    };

    struct ErrorNote
    {
        std::vector<model::GraphError> errors;
        ImVec2 position;
        std::chrono::steady_clock::time_point shown;
    };

    /// A closed heading's row on a node (model::SettingFold), where a wire let go opens it.
    struct ClosedFoldRow {
        std::string node;
        std::string heading;
        std::string key;  //!< Its entry in m_openFolds.
        ImVec2 min{0, 0}; //!< In canvas coordinates.
        ImVec2 max{0, 0};
    };

    /// Where the canvas is on screen this frame.
    struct CanvasArea
    {
        ImVec2 origin{0, 0}; //!< Top left.
        ImVec2 size{0, 0};
        ImVec2 corner{0, 0}; //!< Bottom right.
        bool hasRoom{false}; //!< Big enough to draw the graph in (not a pane still being laid out).
    };

    /// This frame's scroll and pinch, read before ed::Begin (which moves ImGui's mouse into canvas coordinates).
    struct ViewInput
    {
        ImVec2 wheel{0, 0};
        ImVec2 mouse{0, 0};    //!< The pointer on screen.
        bool zoomKey{false};   //!< Cmd or Ctrl is down: the scroll zooms.
        bool scrolled{false};  //!< The scroll is the canvas's (not a list's inside a node).
        bool pinched{false};   //!< A trackpad pinch over the canvas.
    };

    /// A wire with both pins on the canvas, about to be drawn.
    struct ShownWire
    {
        const model::Wire* wire;
        uint64_t key;
        const Pin* out;
        const Pin* in;
        ImVec4 color;
        /// How much of the picture a live switcher takes through it (nodes::ShareThroughWire).
        double share{0.0};
    };

    /// A wire drawn this frame, in the order of m_wireLines.
    struct DrawnWire
    {
        uint64_t key;
        ImVec4 color;
        double share{0.0}; //!< As ShownWire::share.
    };

    /// A node being carried over the canvas, that could be dropped onto a wire.
    struct CarriedNode {
        const model::Graph* graph{nullptr}; //!< The scene's, with the node in it.
        std::string node;
        WireBox box; //!< Where it is.
        bool fromLibrary{false};
    };

    /// The scene with the file being dragged from the Library already added, to try wires with.
    struct LibraryNode {
        std::filesystem::path file;
        std::string scene;
        model::Performance show;
        std::string node;
    };

    /// The wire a carried node is over, and how letting go would wire it in.
    struct WireDrop {
        std::string node;
        model::Wire wire;
        model::Insertion pins;
        uint64_t key{0}; //!< The wire's link id.
        bool fromLibrary{false};
    };

    /// The pins of a wire being dragged: the one it started from, and the one under the pointer.
    struct DraggedPins
    {
        const Pin* start{nullptr};
        const Pin* target{nullptr};
        bool overPin{false};
    };

    // The frame and navigation (GraphEditor.cpp).
    auto CanvasFor(const std::string& sceneId) -> Canvas&;

    /// Drops every canvas when another show has been opened, so its scenes are fitted afresh even
    /// if their ids match the last show's.
    void ForgetCanvasesOfClosedShow(uint64_t showNumber);
    /// Forgets the canvases of deleted scenes once a few have piled up (undo brings a scene back with a fresh view).
    void ForgetDeletedSceneCanvases(const model::Performance& performance);
    /// The theme's colours and sizes, for the current canvas.
    static void StyleCanvas();
    /// Notes the scene being drawn and its canvas.
    void OpenSceneCanvas(const model::Performance& performance, int scene);
    /// The Editor view switch, Fit, Arrange, the zoom, Dim, Clean view, Mini-map, Fullscreen and
    /// the hint, above the canvas.
    void DrawToolbar(ShellState& state, AppActions& actions);
    void DrawFitButton();
    void DrawArrangeButton();
    static void DrawMiniMapToggle(Settings* settings, AppActions& actions);
    /// Takes the rest of the window for the canvas, and notes whether the mouse is over it.
    auto MeasureCanvasArea() -> CanvasArea;
    /// Takes the scroll from ImGui before the editor sees it, unless it's over a list inside a node; F fits.
    auto ReadViewInput(float pinch) -> ViewInput;
    /// The graph to edit, over `picture`, and what's dropped and pressed on it.
    void DrawIn2D(ShellState& state,
                  AppActions& actions,
                  int scene,
                  const CanvasArea& area,
                  const CanvasPicture& picture);
    /// The view, nodes, wires and mini-map over the picture, between ed::Begin and ed::End.
    void DrawGraphOverPicture(
        ShellState& state,
        AppActions& actions,
        int scene,
        const CanvasArea& area);
    /// Everything between ed::Begin and ed::End: the view, nodes, wires, the editor's requests
    /// and popups. Returns the mini-map to draw over the canvas afterwards, if it's on.
    auto DrawCanvasContents(ShellState& state,
                            AppActions& actions,
                            int scene,
                            const CanvasArea& area,
                            const ViewInput& input) -> std::optional<MiniMapFrame>;
    /// The mini-map's frame and its clicks, when it's on.
    auto ReadMiniMapInput(const ShellState& state, const CanvasArea& area)
        -> std::optional<MiniMapFrame>;
    /// Fits, scrolls or zooms the view, just after ed::Begin.
    void MoveView(const model::Graph& graph, ImVec2 size, const ViewInput& input, float pinch);
    /// Clears what's rebuilt every frame, and notes the zoom, the mouse and the live nodes.
    void StartCanvasFrame(const ShellState& state, int scene);
    /// Which preset and Video nodes of scene `scene` are on screen now.
    void NoteLiveNodes(const ShellState& state, int scene);
    /// The list a control in the Node settings pane opened, for node `node`.
    void DrawSettingsPopup(const graphview::NodeName& node, PaneNodeContext& context);
    /// Applies a FocusNode request for the scene being drawn, between ed::Begin and ed::End.
    void ApplyFocus(const model::Graph& graph, ImVec2 size);
    void FitView(const model::Graph& graph, ImVec2 size);
    /// Where `graph`'s nodes are on the canvas, for the mini-map.
    static auto NodeRects(const model::Graph& graph) -> std::vector<CanvasRect>;
    /// Pans by a scroll (two fingers or the wheel), or zooms at the screen point `mouse` when `zoom`.
    static void Scroll(EditorView& view, ImVec2 wheel, bool zoom, ImVec2 mouse);

    // The picture behind the graph (GraphEditorPicture.cpp).
    /// The one place that says which picture goes behind the graph: today, the live output.
    static auto PictureBehindGraph(const ShellState& state) -> CanvasPicture;
    /// `picture` letterboxed to fill the canvas, darkened by `dim` (0..1); the plain background
    /// without one.
    static void DrawPicture(const CanvasPicture& picture, const CanvasArea& area, float dim);
    /// Whose picture is behind the nodes, when it isn't scene `scene`'s.
    static void LabelPictureBehind(const ShellState& state,
                                   const CanvasPicture& picture,
                                   int scene,
                                   ImVec2 origin);
    /// The picture at full brightness, taking the clicks the hidden graph would get.
    static void DrawCleanView(const CanvasPicture& picture, const CanvasArea& area);
    /// Tab held or tapped over the canvas: peeks at, or keeps, the clean view.
    void ReadCleanViewKey();
    /// Whether Tab is the canvas's: its window has focus or the pointer, nothing is typed, no popup
    /// is open.
    static auto CanvasTakesTab() -> bool;
    static void DrawDimSlider(Settings* settings, AppActions& actions);
    void DrawCleanViewToggle();
    static void DrawFullscreenButton(AppActions& actions);

    // The editor view (GraphEditorView.cpp).
    static void DrawEditorViewToggle(ShellState& state);
    /// The rest of the bar above it.
    void DrawEditorViewBar(AppActions& actions);
    void DrawEditorView(ShellState& state, AppActions& actions, int scene, const CanvasArea& area);
    /// Fits, scrolls or zooms it, as on the graph.
    void MovePictureView(const ViewInput& input, float pinch, const ScreenBox& area);
    /// The scene's output, or `selected`'s own picture if that's where its handles are right.
    auto PictureToEdit(const ShellState& state,
                       int scene,
                       const std::string& selected,
                       NodeContext& context) -> EditedPicture;
    /// Selects only `node`, or nothing, here and on the graph when it's next drawn.
    void SelectInEditorView(const std::string& node);
    /// Applies a FocusNode request: a row of the Nodes pane was clicked. Returns whether there was
    /// one.
    auto SelectFocusedNode() -> bool;
    /// The only node selected, also one in a group.
    [[nodiscard]] auto SelectedAnywhere() const -> std::optional<graphview::NodeName>;
    /// The same as SelectInEditorView, also for one in a group.
    void SelectAnywhere(const std::optional<graphview::NodeName>& name);

    // The 3D graph (GraphEditor3D.cpp).
    /// Whether it's switched on (View > 3D Graph).
    static auto Wants3D(const ShellState& state) -> bool;
    /// Fit, Clean view and Fullscreen, and greyed what only the 2D graph has.
    void DrawToolbarFor3D(ShellState& state, AppActions& actions);
    void DrawIn3D(ShellState& state,
                  AppActions& actions,
                  int scene,
                  const CanvasArea& area,
                  const CanvasPicture& picture);
    /// Draws the pane with the selection the whole editor has, and takes on a click's. Returns
    /// whether the 2D graph was asked for.
    auto Draw3DSelecting(ShellState& state, NodeContext& context, Graph3DPlace place) -> bool;
    /// Whether blocks have screens (the Previews switch), and the shape of the scenes' pictures.
    static auto ScreensOnBlocks(const ShellState& state) -> BlockScreens;

    // Node previews (GraphEditorPreviews.cpp).
    /// What this frame's are planned from, in either graph.
    auto MakePreviewFrame(const ShellState& state, const NodeContext& context) const
        -> PreviewFrame;
    /// Before the nodes: which previews of scene `scene` this frame draws (NodePreviews::Plan).
    void PlanPreviews(ShellState& state, NodeContext& context, int scene);
    /// `node`'s preview under its title, if it shows one.
    void DrawNodePreview(const model::Node& node, NodeContext& context);
    /// A Number node's graphs (one per Number output) or an Audio node's meter, under its title.
    void DrawSignalPreview(const model::Node& node, NodeContext& context);
    /// One graph of the Number output `source`, `height` high; named when the node has several.
    void DrawOutputGraph(const model::Node& node,
                         const thumbnails::SignalSource& source,
                         float height,
                         NodeContext& context);
    /// The title bar's switch for `node`'s preview, after a field node's 2D or 3D badge.
    void DrawPreviewSwitch(const model::Node& node, NodeContext& context, float height);
    /// How wide DrawPreviewSwitch draws for `node`.
    [[nodiscard]] static auto PreviewSwitchWidth(const model::Node& node) -> float;
    void DrawFieldBadge(const model::Node& node, NodeContext& context, float height);
    static void DrawPreviewsToggle(Settings* settings, AppActions& actions);

    // What nodes cost (GraphEditorCosts.cpp).
    /// Before the nodes: what each node of `scene` costs live, if it's live.
    void ReadNodeCosts(const ShellState& state, int scene);
    /// The "x.x ms" badge over `node`'s top right corner (`corner`), if it costs over a ms.
    void DrawCostBadge(const model::Node& node, ImVec2 corner);

    // Nodes and pins (GraphEditorNodes.cpp).
    /// Every node, outlined in red when an error names it; notes the node under the mouse.
    void DrawNodes(const model::Graph& graph, NodeContext& context);
    // GraphEditorHelp.cpp: what's under the pointer, for the help box.
    void ExplainCanvas(const CanvasArea& area);
    void ExplainNode(const model::Node& node, NodeContext& context);
    void ExplainInputPin(const model::Node& node, const InputSpec& spec, ImVec2 min, ImVec2 max);
    void ExplainOutputPin(const model::Node& node, int output, ImVec2 min, ImVec2 max);
    void ExplainHoveredWire(const model::Graph& graph, NodeContext& context);
    /// The nodes named by the errors on show, or by the refused wire hovered last frame.
    [[nodiscard]] auto OutlinedNodes() const -> std::set<std::string>;
    /// Tells the editor where `node` is when it's new, undone, or moved by an edit.
    void PushNodePosition(const model::Node& node);
    void DrawNode(const model::Node& node, NodeContext& context);
    /// The title bar's colour, behind the node's contents (all of it when `titleOnly`).
    static void PaintTitleBar(const model::Node& node, bool titleOnly, float titleBottom);
    /// The title bar's row; returns its height, which grows to fit a pin's pill.
    auto DrawTitleRow(const model::Node& node, NodeContext& context, const std::vector<InputSpec>& inputs) -> float;
    [[nodiscard]] auto TitleRowHeight(const model::Node& node, const std::vector<InputSpec>& inputs) const -> float;
    static void DrawStatusDot(const model::Node& node, NodeContext& context, float height);
    static void DrawTitleText(const model::Node& node, NodeContext& context, ImVec2 start, float right, float height);
    static void DrawExpandArrow(const model::Node& node, NodeContext& context, float height);
    /// A node with several outputs: a row for each under the title, its name then its pin at the right edge.
    void DrawOutputRows(const model::Node& node, NodeContext& context);
    /// What the wires need to know of a pin, but for where it is: DrawPin finds that out.
    static auto MakePin(const model::Node& node,
                        bool output,
                        const InputSpec* spec,
                        model::PortKind kind,
                        int outputIndex) -> Pin;
    /// `node`'s input `spec`, or its output `outputIndex`.
    void DrawPin(const model::Node& node,
                 bool output,
                 const InputSpec* spec,
                 model::PortKind kind,
                 float height,
                 int outputIndex = 0);
    /// How many wires meet at `node`'s output `outputIndex`, or at its input `spec`.
    [[nodiscard]] auto
    WiresAt(const model::Node& node, bool output, const InputSpec* spec, int outputIndex = 0) const
        -> int;

    // Wires (GraphEditorWires.cpp).
    /// Whether `wire` goes into a param its node lost (an ISF input its file no longer has).
    static auto IntoLostParam(const model::Graph& graph, const model::Wire& wire) -> bool;
    /// The wires, as routed polylines (see WireRoute.hpp), and which one is under the pointer.
    void DrawWires(const model::Graph& graph, const NodeContext& context);
    /// The nodes, for the wires to route round; fills m_wireBox.
    auto CollectWireBoxes(const model::Graph& graph) -> std::vector<WireBox>;
    /// Gives the editor a hidden link per wire, and returns the wires with both pins on the canvas.
    auto CollectShownWires(const model::Graph& graph, const NodeContext& context)
        -> std::vector<ShownWire>;
    /// Each wire's ends (also into m_wireFrom), and in `drawn` the wires to draw, in the same order.
    auto PlaceWireEnds(const std::vector<ShownWire>& shown, std::vector<DrawnWire>& drawn) -> std::vector<WireEnds>;
    /// Routes the wires again, when a node or a wire changed.
    void RouteChangedWires(std::vector<WireBox> boxes, std::vector<WireEnds> ends);
    /// The wire under the pointer over bare canvas (its link id), or 0.
    [[nodiscard]] auto FindHoveredWire(const std::vector<DrawnWire>& drawn) const -> uint64_t;
    void PaintWires(const std::vector<DrawnWire>& drawn) const;
    /// One wire: its glow when selected or hovered, else a dark edge over a picture; then its
    /// colour.
    void PaintWire(ImDrawList* draw,
                   const std::vector<ImVec2>& line,
                   const DrawnWire& wire,
                   float thickness) const;
    /// The index of `node`'s box among the ones the wires route round, or -1.
    [[nodiscard]] auto WireBoxOf(const std::string& node) const -> int;
    /// Whether the pin being dragged (last frame) can be wired to `pin`; true when nothing is dragged.
    auto Accepts(const model::Graph& graph, const Pin& pin) -> bool;

    // Dropping a node on a wire (GraphEditorInsert.cpp).
    void FindCarriedNode(const ShellState& state, int scene, const model::Graph& graph);
    [[nodiscard]] auto FindDraggedNode(const model::Graph& graph) const
        -> std::optional<CarriedNode>;
    auto FindLibraryNode(const ShellState& state, int scene, const model::Graph& graph)
        -> std::optional<CarriedNode>;
    /// Makes m_libraryNode the one for `file`, unless it already is.
    void LoadLibraryNode(const ShellState& state, int scene, const std::filesystem::path& file);
    /// The carried node's index among the wires' boxes, or -1.
    [[nodiscard]] auto CarriedBoxIndex() const -> int;
    void ChooseWireDrop(const std::vector<DrawnWire>& drawn);
    void TellWireDrop(NodeContext& context);
    void MarkWireDropPins() const;
    void WireInDroppedNode(model::Graph& graph, const std::string& node) const;

    // Creating nodes and wires (GraphEditorCreate.cpp).
    /// The right-click Add menu: type to search, or browse its folders.
    void DrawAddMenu(AppActions& actions, const model::Graph& graph, int scene);
    /// The search field; returns whether Enter was pressed in it.
    auto DrawAddSearchField() -> bool;
    void DrawAddSearchResults(AppActions& actions, int scene, const std::vector<AddEntry>& entries, bool enter);
    /// The folders inside `parent`, or those of the menu itself, each a submenu.
    void DrawAddFolders(AppActions& actions,
                        int scene,
                        const std::vector<AddEntry>& entries,
                        std::optional<AddFolder> parent = std::nullopt);
    void DrawAddFolderItems(AppActions& actions,
                            int scene,
                            const std::vector<AddEntry>& entries,
                            AddFolder folder);
    /// Adds `entry`'s node at m_addAt.
    void AddEntryNode(AppActions& actions, int scene, const AddEntry& entry);
    void AddNodeAt(AppActions& actions, int scene, model::NodeType type, ImVec2 at, const std::function<void(model::Node&)>& configure = {});
    /// A wire dragged out of a pin: a new one, or one picked up by its input end.
    void TrackWireDrag(AppActions& actions, int scene, const model::Graph& graph);
    /// With a wire being dragged over a node's closed heading, says so, and opens it when let go,
    /// so the pins under it can be reached.
    void OpenFoldUnderWire();
    auto QueryDraggedPins() -> DraggedPins;
    void FollowDraggedPins(AppActions& actions, int scene, const model::Graph& graph, const DraggedPins& pins);
    /// Picks up `wire`, the one into the input being dragged from, and moves it.
    void PickUpWire(AppActions& actions, int scene, const model::Graph& graph, const model::Wire& wire, const DraggedPins& pins);
    /// A new wire from `start`: over `target`, it's checked and, when let go, made.
    void DragNewWire(AppActions& actions, int scene, const model::Graph& graph, const Pin& start, const Pin* target);
    static auto EndOf(const Pin& pin) -> WireEnd;
    /// A wire picked up by its input end: over `target` (an input or output), or over empty canvas.
    void MovePickedUpWire(AppActions& actions, int scene, const Pin* target);
    /// A picked-up wire over empty canvas: letting go disconnects it.
    void DisconnectOnRelease(AppActions& actions, int scene, const model::Wire& wire);
    /// Turns the wire being dragged red, says why, and keeps the reasons up if it's let go.
    void RefuseDraggedWire(std::vector<model::GraphError> errors);
    void ForgetWireDrag();
    void DrawMovingWire();
    /// A library file dropped on the canvas: onto a node it suits, it changes that node's file; else it adds one.
    void AcceptLibraryDrop(ShellState& state, AppActions& actions, int scene, const model::Graph& graph, ImVec2 min, ImVec2 max);
    /// Where dropped files' nodes go: under the pointer, or left of the scene's nodes.
    [[nodiscard]] auto DropPosition(const model::Graph& graph) const -> ImVec2;
    /// A node for each media file, from `at` down; returns how many were added.
    auto AddDroppedNodes(model::Performance& show,
                         int scene,
                         const std::vector<std::filesystem::path>& files,
                         ImVec2 at) const -> int;

    // Popups and errors (GraphEditorPopups.cpp).
    void DrawPopups(NodeContext& context, AppActions& actions, const model::Graph& graph, int scene);
    /// Opens the popup a right-click or a node asked for this frame.
    void OpenRequestedPopups();
    void DrawNodeContextMenu(NodeContext& context, AppActions& actions, const model::Graph& graph, int scene);
    void DrawCollapseMenuItem(NodeContext& context, const model::Node& node);
    void DrawDeleteMenuItem(AppActions& actions,
                            int scene,
                            const model::Graph& graph,
                            const model::Node& node);
    void DrawNodeOptionsPopup(NodeContext& context, const model::Graph& graph);
    void DrawCanvasTooltip();
    void ShowErrors(std::vector<model::GraphError> errors);
    void DrawErrors();
    /// Whether the errors on show have been up long enough, or the mouse moved away from them.
    [[nodiscard]] auto ErrorsExpired(ImVec2 mouse, std::chrono::steady_clock::time_point now) const -> bool;
    void DrawErrorList();

    // Selection and keyboard actions (GraphEditorActions.cpp).
    /// Selects the copies Duplicate made, once they're on the canvas.
    void SelectDuplicatedNodes(const model::Graph& graph);
    /// Selects what the editor view selected while the graph was hidden.
    void SelectNodesFromEditorView();
    /// Remembers what's selected, for SelectedNode, Backspace and Cmd+D.
    void ReadSelection();
    /// After ed::End: a click on the wire under the pointer selects it (Cmd or Ctrl: adds or removes it).
    void SelectClickedWire();
    /// Backspace deletes (the editor itself handles Delete); Cmd+D duplicates.
    void RunKeyboardShortcuts(AppActions& actions, int scene, const model::Graph& graph);
    /// Deletes what the editor's Delete key asked for, through the graph edit (which may refuse).
    void DeleteRequestedItems(AppActions& actions, int scene, const model::Graph& graph);
    /// Saves where the user dragged nodes to, as one undo step per drag.
    void SaveMovedNodes(AppActions& actions, int scene);
    [[nodiscard]] auto QueryMovedNodes() const -> std::vector<MovedNode>;
    /// The Arrange button: lays out the whole scene (model::ArrangeLayered) as one undo step, then fits.
    void Arrange(AppActions& actions, int scene, const model::Graph& graph);
    void Delete(AppActions& actions, int scene, const model::Graph& graph, const std::vector<std::string>& nodes, const std::vector<uint64_t>& links);
    /// Cmd+D: copies `nodes` (model::DuplicateNodes; not the viewport) a little down and to the right, as one
    /// undo step, and selects the copies on the next draw.
    void Duplicate(AppActions& actions, int scene, const model::Graph& graph, const std::vector<std::string>& nodes);

    // GraphEditorGroups.cpp: grouping.

    /// Cmd+G: puts `nodes` in one group (model::GroupNodes) as one undo step, and selects it. The viewport
    /// is refused, with the reason.
    void Group(AppActions& actions,
               int scene,
               const model::Graph& graph,
               const std::vector<std::string>& nodes);
    /// Shift+Cmd+G: puts the nodes of each group among `nodes` back (model::UngroupNode) as one undo step, and
    /// selects them.
    void Ungroup(AppActions& actions,
                 int scene,
                 const model::Graph& graph,
                 const std::vector<std::string>& nodes);
    /// The node menu's Group and Ungroup, for the selection if `node` is in it, else for `node`.
    void DrawGroupMenuItems(AppActions& actions,
                            int scene,
                            const model::Graph& graph,
                            const model::Node& node);

    // Ids: hashes of the model's names, so they're stable across frames, edits and undo (GraphEditor.cpp).
    static auto NodeKey(const std::string& node) -> uint64_t;
    static auto OutputKey(const std::string& node, int output = 0) -> uint64_t;
    /// The key of `pin`: OutputKey or InputKey.
    static auto PinKey(const Pin& pin) -> uint64_t;
    static auto InputKey(const std::string& node, int input, const std::string& texture) -> uint64_t;
    static auto WireKey(const model::Wire& wire) -> uint64_t;

    std::map<std::string, Canvas> m_canvases; //!< By scene id.
    uint64_t m_showNumber{0};                 //!< The show m_canvases belong to.
    Canvas* m_canvas{nullptr};                //!< The one being drawn.
    std::string m_sceneId;
    std::mt19937 m_random{std::random_device{}()}; //!< For the preset node's Random button.

    // Rebuilt every frame while drawing.
    std::map<uint64_t, Pin> m_pins;
    std::map<uint64_t, std::string> m_nodeIds;
    std::map<uint64_t, model::Wire> m_wires;
    std::map<uint64_t, bool> m_accepts; //!< Accepts() results this frame, by pin key.
    std::map<std::string, std::vector<std::string>> m_textures; //!< PresetTextures, by path.
    std::vector<thumbnails::Request> m_wantedThumbnails;
    std::vector<thumbnails::Request> m_keptThumbnails;
    std::vector<ScreenRect> m_wheelAreas;        //!< Lists inside nodes that take the scroll (NodeContext::Wheel).
    float m_areaWheel{0.f};                      //!< This frame's scroll, when it's over one of them.
    std::map<std::string, PresetBrowserState> m_browsers; //!< Preset nodes' browsers, by scene and node id.
    std::set<std::string> m_openFolds; //!< Nodes' open setting headings, by scene, node and name.
    std::vector<ClosedFoldRow> m_closedFoldRows; //!< Rebuilt every frame.
    std::string m_livePresetNode;
    std::set<std::string> m_liveVideoNodes;     //!< Those on screen, when this scene is live.
    std::vector<std::string> m_hoverErrorNodes; //!< Outlined while a refused wire is hovered.
    std::string m_hoverTooltip;
    std::string m_bodyTooltip;

    std::optional<Pin> m_dragStart; //!< The pin a wire is being dragged from (last frame).
    std::optional<model::Wire> m_moving;   //!< A wire picked up by its input end, while it's dragged.
    std::optional<model::Graph> m_dragGraph; //!< The graph without the picked-up wire, to check where it may go.
    ImVec4
        m_movingColor{}; //!< The wire being dragged: green or red over a pin it may or may not go to.
    ImVec2 m_dragEnd{0, 0};           //!< Where the wire being dragged ends: the pointer, or the pin under it.
    std::string m_dragEndNode;        //!< The node of the pin the wire being dragged is over, or empty.
    uint64_t m_hoveredWire{0};        //!< The wire under the pointer (its link id), or 0.
    std::optional<CarriedNode> m_carried;
    std::optional<LibraryNode> m_libraryNode;
    std::optional<WireDrop> m_wireDrop;
    std::map<uint64_t, std::optional<model::Insertion>> m_fits; //!< By wire, for m_carried.
    int m_wireCarried{-1};            //!< The box the wires were last routed under, or -1.
    std::vector<WireBox> m_wireBoxes; //!< What the wires were last routed round, and between: see RouteWires.
    std::vector<WireEnds> m_wireEnds;
    std::vector<std::vector<ImVec2>> m_wireLines; //!< The routes, in m_wireEnds' order.
    std::map<std::string, int> m_wireBox;         //!< Each node's index in m_wireBoxes.
    std::map<uint64_t, ImVec2> m_wireFrom;        //!< Where each wire (by link id) leaves its output's pin.
    ImVec2 m_canvasMin{0, 0}; //!< The canvas on screen.
    ImVec2 m_canvasMax{0, 0};
    std::string m_popupNode;        //!< The node whose popup is open, and which one.
    int m_popupKind{0};
    bool m_openNodePopup{false};
    ImVec2 m_addAt{0, 0};             //!< Canvas position for nodes from the add menu.
    std::string m_addSearch;          //!< What's typed in the add menu: it lists the items matching it.
    int m_addSelected{0};             //!< The search result Enter adds (the arrow keys move it).
    std::string m_contextNode;        //!< The node whose context menu is open.
    ImVec2 m_mouseCanvas{0, 0};       //!< The mouse in canvas coordinates, this frame.
    std::string m_nodeUnderMouse;     //!< Hit-tested ourselves (also during external drags).
    NodePreviews m_previews;          //!< The shown scene's node previews.
    ChainPreviews m_chainPreviews;    //!< Its picture nodes', copied out of the live frame.
    SignalPreviews m_signalPreviews;  //!< Its Number and Audio nodes' graphs and meters.
    std::map<std::string, LiveNodeCost> m_nodeCosts; //!< The shown scene's, while it's live.
    std::optional<ErrorNote> m_errors;
    bool m_errorsPending{false};
    std::vector<model::GraphError> m_pendingErrors;
    bool m_hovered{false};
    bool m_fitRequested{false};
    bool m_arrangeRequested{false};
    std::string m_focusScene; //!< FocusNode: the scene and node to focus on its next draw.
    std::string m_focusNode;
    std::vector<std::string>
        m_selectNodes; //!< Duplicate's copies, or what Group or Ungroup made: selected once on the canvas.
    bool m_pictureBehind{false}; //!< A picture is drawn behind the nodes this frame.
    PictureEditor m_pictureEditor;
    int m_settingsPopup{0};        //!< The control whose list is open in the Node settings pane.
    bool m_editorViewShown{false}; //!< The editor view is in the graph's place this frame.
    bool m_shows3D{false};         //!< The 3D graph is, unless the editor view is.
    Graph3DPane m_graph3D;
    Graph3DPreviews m_graph3DPreviews{m_previews, m_chainPreviews};
    CleanViewKey m_cleanView;    //!< Whether the graph is hidden, to see its picture clean.
    const model::Graph* m_graph{nullptr};
    float m_zoom{1.f};
};

} // namespace gv::app
