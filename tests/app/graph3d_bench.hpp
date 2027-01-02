#pragma once

// For the tests of what the 3D graph changes (app/Graph3DEdits.hpp): a show with undo, the 3D graph
// in a pane over it, and one of today's nodes to make the same edit on.

#include "app/BlockRows.hpp"
#include "app/Graph3DPane.hpp"
#include "app/SpaceKey.hpp"
#include "app/Widgets.hpp"
#include "graphview/LayOut.hpp"
#include "graphview/Seen.hpp"
#include "library/Library.hpp"
#include "model/Document.hpp"
#include "nodes/NodeTestKit.hpp"

#include <catch2/catch_approx.hpp>

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace gv::test {

/// `scene`, open with undo as in Zebra.
struct OpenShow {
    NodeScene scene;
    model::Document document{scene.performance, {}};
    FakeNodeContext context{scene};

    explicit OpenShow(NodeScene as)
        : scene(std::move(as))
    {
        context.document = &document;
    }

    /// The show file it would save.
    auto File() const -> std::string
    {
        return model::SerializePerformance(document.Get());
    }

    void Undo()
    {
        document.Undo();
        scene.performance = document.Get();
    }

    void Edit(const std::function<void(model::Graph&)>& change)
    {
        REQUIRE(model::TryEditGraph(document, 0, change, "Another edit").empty());
        scene.performance = document.Get();
    }

    auto Steps() const -> int
    {
        model::Document undone = document;
        int steps = 0;
        for (; undone.CanUndo(); ++steps)
            undone.Undo();
        return steps;
    }
};

inline void PointAt(ImVec2 at)
{
    ImGui::GetIO().AddMousePosEvent(at.x, at.y);
}

inline void HoldButton(bool isDown, int button = 0)
{
    ImGui::GetIO().AddMouseButtonEvent(button, isDown);
}

/// One of today's nodes, in a window tall enough for all of it.
struct NodeIn2D {
    OpenShow& show;
    std::string node;
    HeadlessUi ui{};
    std::vector<DrawnItem> sliders{}; //!< And the amounts under them, top to bottom.

    void Frame()
    {
        ImGui::GetIO().DeltaTime = 1.f / 60.f;
        ImGui::GetIO().DisplaySize = ImVec2(400.f, 4000.f);
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(0.f, 0.f));
        ImGui::SetNextWindowSize(ImVec2(400.f, 4000.f));
        ImGui::Begin("node", nullptr, ImGuiWindowFlags_NoDecoration);
        show.context.dragged.clear();
        const model::Node copy = show.scene.Node(node);
        const std::vector<app::Control> controls = app::NodeControls(copy, show.context);
        app::DrawNodeBody(copy, show.context);
        sliders = show.context.dragged;
        std::erase_if(sliders, [&](const DrawnItem& item) {
            const app::Control& control = controls.at(static_cast<std::size_t>(item.control));
            return control.kind != app::Control::Kind::Slider;
        });
        ImGui::End();
        ImGui::Render();
    }

    /// About `share` of the way along the slider drawn as the `index`th: Dear ImGui's pointer is
    /// on whole points.
    auto At(std::size_t index, float share) const -> ImVec2
    {
        const DrawnItem& item = sliders.at(index);
        return ImVec2(std::floor(StartOf(index) + share * LengthOf(index)),
                      std::floor((item.min.y + item.max.y) * 0.5f));
    }

    /// How far along Dear ImGui has it there.
    auto ShareAt(std::size_t index, ImVec2 at) const -> float
    {
        return std::clamp((at.x - StartOf(index)) / LengthOf(index), 0.f, 1.f);
    }

    auto StartOf(std::size_t index) const -> float
    {
        return sliders.at(index).min.x + 2.f + ImGui::GetStyle().GrabMinSize * 0.5f;
    }

    auto LengthOf(std::size_t index) const -> float
    {
        const DrawnItem& item = sliders.at(index);
        return item.max.x - item.min.x - 4.f - ImGui::GetStyle().GrabMinSize;
    }

    void Drag(ImVec2 from, ImVec2 to)
    {
        PointAt(from);
        Frame();
        HoldButton(true);
        Frame();
        PointAt(to);
        Frame();
        HoldButton(false);
        Frame();
    }
};

/// Keeps what it's asked to draw.
class KeepingArtist final : public app::GraphArtist
{
public:
    graphview::Graph graph{};
    graphview::View view{};
    bool isTyping{false};
    std::optional<graphview::WireInHand> wire{};
    std::string wireWords{}; //!< What's said about it.
    std::optional<graphview::NodeName> picked{}; //!< If it's the only one.
    graphview::Picks seenPicked{};               //!< With what a box is round just now.
    std::optional<graphview::Rect> box{};        //!< In points from the pane's bottom left.
    std::optional<graphview::LitWire> lit{};     //!< The first, if there are several.
    std::size_t litCount{0};
    bool isCarrying{false}; //!< A node.
    const model::Performance* show{nullptr};
    app::GraphArtist* painting{nullptr}; //!< The App's own, to have it really drawn too.
    unsigned int picture{7};
    int wide{0}, tall{0}; //!< The picture, in pixels.

    auto CanDraw() -> bool override
    {
        return painting == nullptr || painting->CanDraw();
    }

    auto DrawGraph(const app::GraphToDraw& wanted) -> unsigned int override
    {
        graph = wanted.graph;
        view = wanted.view;
        isTyping = wanted.hands.Typing().has_value();
        wire = wanted.hands.WireHeld();
        const std::vector<graphview::NodeName> names = wanted.hands.PickedNames();
        picked = names.size() == 1 ? std::optional(names.front()) : std::nullopt;
        seenPicked = wanted.hands.PicksSeen();
        box = wanted.hands.BoxSeen();
        const auto& allLit = wanted.hands.Lit();
        litCount = allLit.size();
        lit = allLit.empty() ? std::nullopt : std::optional(allLit.front());
        isCarrying = wanted.hands.NodeCarried().has_value();
        wireWords = app::WordsForWire(wanted.hands, show->scenes[0].graph);
        wide = wanted.width;
        tall = wanted.height;
        if (painting != nullptr)
            picture = painting->DrawGraph(wanted);
        return picture;
    }
};

/// The 3D graph of `show`, in a window, with a mouse.
struct PaneIn3D {
    OpenShow& show;
    HeadlessUi ui{};
    app::Graph3DPane pane{};
    KeepingArtist artist{};
    std::string scene{"scene"};
    bool opensMenu{false}; //!< In the next frame.
    bool hasPreviews{true}; //!< They move rows down.
    std::optional<graphview::NodeName> selected{}; //!< The only one. Set it to select another.
    std::vector<graphview::NodeName> allSelected{};
    bool showsSelected{false}; //!< In the next frame.
    bool showsAll{false};      //!< The toolbar's Fit is, in the next frame.
    bool hidesSliders{false};  //!< On every block: the app's setting.
    bool arranges{false};      //!< The toolbar's Arrange is pressed in the next frame.
    app::SpaceKey space{};
    int plays{0};              //!< How often Space played or paused the timeline.
    float pinch{1.f};          //!< In the next frame.
    std::function<graphview::ScreenPictures(const graphview::PicturesSeen&)> picturesOf{};
    app::RecentValues recentOf{};
    /// Drawn in the corner beside the graph, to be dragged as from the Library. Empty: none.
    std::filesystem::path libraryFile{};
    std::optional<graphview::Rect> outlined{}; //!< What's drawn in green over it, on the screen.
    ImVec2 origin{20.f, 30.f};
    ImVec2 size{1200.f, 800.f};

    explicit PaneIn3D(OpenShow& of, bool withPreviews = true)
        : show(of)
        , hasPreviews(withPreviews)
    {
        artist.show = &of.scene.performance;
        ImGui::GetIO().DisplaySize = ImVec2(1300.f, 900.f);
        PointAt({25.f, 35.f});
        Frame();
        Frame();
    }

    void Frame()
    {
        ImGui::GetIO().DeltaTime = 1.f / 60.f;
        ImGui::NewFrame();
        plays += space.Read(pane.IsPointerOver()) ? 1 : 0; // before the panes, as the Shell does
        ImGui::SetNextWindowPos({0.f, 0.f});
        ImGui::SetNextWindowSize({1300.f, 900.f});
        ImGui::Begin("Graph", nullptr, ImGuiWindowFlags_NoDecoration);
        if (std::exchange(opensMenu, false))
            ImGui::OpenPopup("menu");
        if (ImGui::BeginPopup("menu"))
            ImGui::EndPopup();
        DrawLibraryFile();
        if (selected != OnlySelected())
            allSelected = selected ? std::vector{*selected} : std::vector<graphview::NodeName>{};
        (void) pane.Draw(scene, show.context, artist,
                         {.origin = origin,
                          .size = size,
                          .pinch = std::exchange(pinch, 1.f),
                          .showsAll = std::exchange(showsAll, false),
                          .arranges = std::exchange(arranges, false),
                          .selected = &allSelected,
                          .showsSelected = std::exchange(showsSelected, false),
                          .screens = {.areOn = hasPreviews,
                                      .leaveRoomForControls = true,
                                      .hideSliders = hidesSliders},
                          .hideSlidersOnAll =
                              [this](bool hides) {
                                  app::ForgetSlidersButtons(show.context.openFolds);
                                  hidesSliders = hides;
                              },
                          .picturesOf = picturesOf,
                          .recentOf = recentOf});
        selected = OnlySelected();
        outlined = FindOutlined(*ImGui::GetWindowDrawList());
        ImGui::End();
        ImGui::Render();
    }

    auto OnlySelected() const -> std::optional<graphview::NodeName>
    {
        return allSelected.size() == 1 ? std::optional(allSelected.front()) : std::nullopt;
    }

    void DrawLibraryFile() const
    {
        if (libraryFile.empty())
            return;

        const std::string extension = libraryFile.extension().string();
        const char* type = extension == ".milk" ? library::kPresetType
                           : extension == ".fs" ? library::kShaderType
                                                : library::kVideoType;
        ImGui::SetCursorScreenPos({2.f, 2.f});
        ImGui::Button("##library-file", {14.f, 14.f});
        app::MediaDragSource(type, libraryFile, "a file");
    }

    static auto FindOutlined(const ImDrawList& drawn) -> std::optional<graphview::Rect>
    {
        const ImU32 green = ImGui::GetColorU32(app::kGreen);
        std::optional<graphview::Rect> box;
        for (const ImDrawVert& corner : drawn.VtxBuffer)
        {
            if (corner.col != green)
                continue;
            if (!box)
                box = graphview::Rect{corner.pos.x, corner.pos.y, corner.pos.x, corner.pos.y};
            box = graphview::Rect{
                std::min(box->left, corner.pos.x), std::max(box->bottom, corner.pos.y),
                std::max(box->right, corner.pos.x), std::min(box->top, corner.pos.y)};
        }
        return box;
    }

    /// Takes `file` from the Library and holds it there.
    void DragFromLibrary(const std::filesystem::path& file, ImVec2 to)
    {
        libraryFile = file;
        Press({9.f, 9.f});
        MoveTo({15.f, 25.f}); // far enough to be a drag
        MoveTo(to);
        Frame();
    }

    void Frames(int count)
    {
        for (int i = 0; i < count; ++i)
            Frame();
    }

    void MoveTo(ImVec2 at)
    {
        PointAt(at);
        Frame();
    }

    void Press(ImVec2 at)
    {
        MoveTo(at);
        HoldButton(true);
        Frame();
    }

    void LetGo()
    {
        HoldButton(false);
        Frame();
    }

    void Drag(ImVec2 from, ImVec2 to)
    {
        Press(from);
        MoveTo(to);
        LetGo();
    }

    /// Moves the view, with Space held.
    void SpaceDrag(ImVec2 from, ImVec2 to)
    {
        HoldKey(ImGuiKey_Space);
        Drag(from, to);
        HoldKey(ImGuiKey_Space, false);
    }

    /// Points in one of its units.
    auto ScaleOf(const graphview::Node& node) const -> float
    {
        return (On(node, {1.f, 0.f, 0.f}).x - On(node, {}).x);
    }

    /// What's at `from` goes to `to`.
    void Scroll(ImVec2 from, ImVec2 to)
    {
        constexpr float kPointsPerStep = 10.f;
        ImGui::GetIO().AddMouseWheelEvent((to.x - from.x) / kPointsPerStep,
                                          (to.y - from.y) / kPointsPerStep);
        Frames(3);
    }

    /// Brings a node to the middle of the pane, and then this `row` of it, at this `scale`.
    void ZoomTo(const graphview::NodeName& name, const std::string& row, float scale)
    {
        selected = name;
        showsSelected = true;
        Frames(40);
        const ImVec2 middle{origin.x + size.x * 0.5f, origin.y + size.y * 0.5f};
        MoveTo(middle);
        pinch = scale / ScaleOf(Find(name.node));
        Frames(2);

        Scroll(OnControl(name.node, row, 0.5f), middle);
        CHECK(ScaleOf(Find(name.node)) == Catch::Approx(scale).epsilon(0.01));
    }

    /// `share` of the way across the control on a row, on its first line, or this one of them.
    auto OnControl(const std::string& id, const std::string& row, float share, int line = 0) const
        -> ImVec2
    {
        const float down = 10.f + static_cast<float>(line) * 26.f; // to a line's middle
        const graphview::Node& node = Find(id);
        const graphview::Rect box = ControlBoxOf(node, RowOf(node, row));
        return On(node, {graphview::Mix(box.left, box.right, share), box.top - down, node.half.z});
    }

    void Click(ImVec2 at)
    {
        Press(at);
        LetGo();
    }

    /// The right button, let go at `to`.
    void RightDrag(ImVec2 from, ImVec2 to)
    {
        MoveTo(from);
        HoldButton(true, 1);
        Frame();
        MoveTo(to);
        HoldButton(false, 1);
        Frame();
    }

    void RightClick(ImVec2 at)
    {
        RightDrag(at, at);
        Frame(); // a menu shows from the next one
    }

    static auto IsMenuOpen() -> bool
    {
        return ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId);
    }

    void Type(const char* text)
    {
        ImGui::GetIO().AddInputCharactersUTF8(text);
        Frame();
    }

    /// Holds a key down, or lets it go: ImGuiMod_Shift, ImGuiKey_Space.
    void HoldKey(ImGuiKey key, bool isDown = true)
    {
        ImGui::GetIO().AddKeyEvent(key, isDown);
        Frame();
    }

    void PressKey(ImGuiKey key)
    {
        ImGui::GetIO().AddKeyEvent(key, true);
        Frame();
        ImGui::GetIO().AddKeyEvent(key, false);
        Frame();
    }

    /// Picks the first item the Add menu finds for `search`, where the ground is right-clicked.
    /// Returns the new node, which it selects.
    auto Add(ImVec2 at, const char* search) -> std::string
    {
        RightClick(at);
        REQUIRE(IsMenuOpen());
        Frame(); // the search field gets the keys
        Type(search);
        PressKey(ImGuiKey_Enter);
        Frames(2);
        REQUIRE(selected);
        return selected->node;
    }

    /// Into a group, and the flight there.
    void OpenGroup(const std::string& group)
    {
        const graphview::Node& node = Find(group);
        const ImVec2 at = On(node, TitleAt(node) + graphview::Vec3{4.f, 4.f, 0.f});
        for (int click = 0; click < 2; ++click)
        {
            Press(at);
            LetGo();
        }
        Frames(30);
    }

    /// Where a place of the show is on the screen, on the level in hand.
    auto OnGround(graphview::CanvasPlace place) const -> ImVec2
    {
        return OnScreen(graphview::PointAt(PlacedHere().frame, graphview::OnLevel(place)));
    }

    auto PlacedHere() const -> graphview::PlacedLevel
    {
        return LevelInHand(PlaceNodes(artist.graph, artist.view));
    }

    auto OnScreen(graphview::Vec3 world) const -> ImVec2
    {
        const graphview::Vec3 at = artist.view.InWindow(world);
        return {origin.x + (at.x + 1.f) * 0.5f * size.x, origin.y + (1.f - at.y) * 0.5f * size.y};
    }

    /// The node called `id` on the level in hand.
    auto Find(const std::string& id) const -> const graphview::Node&
    {
        const auto& nodes = artist.graph.levels[static_cast<std::size_t>(PlacedHere().level)].nodes;
        const auto found = std::ranges::find(nodes, id, &graphview::Node::id);
        INFO(id);
        REQUIRE(found != nodes.end());
        return *found;
    }

    /// A point of a node in its own units, on the screen.
    auto On(const graphview::Node& node, graphview::Vec3 point) const -> ImVec2
    {
        const graphview::PlacedLevel placed = PlacedHere();
        const auto& nodes = artist.graph.levels[static_cast<std::size_t>(placed.level)].nodes;
        return OnScreen(
            PointAt(placed.nodes[static_cast<std::size_t>(&node - nodes.data())].body, point));
    }

    /// The pin with this id: `in:0`, `set:rate`, `out:Picture`. With no id: the first output.
    auto PinOf(const std::string& id, const std::string& pin) const -> graphview::Pin
    {
        const int place = PlacedHere().level;
        const graphview::Level& level = artist.graph.levels[static_cast<std::size_t>(place)];
        const int node = static_cast<int>(&Find(id) - level.nodes.data());
        for (const graphview::Pin& each : PinsOf(level, node))
        {
            const bool isIt = NameOf(artist.graph, place, each).pin == pin;
            if (isIt || (pin.empty() && !each.isInput))
                return each;
        }
        FAIL(id << " has no pin " << pin);
        return {};
    }

    auto OnPin(const std::string& id, const std::string& pin = {}) const -> ImVec2
    {
        const graphview::PlacedLevel placed = PlacedHere();
        const graphview::Vec3 at =
            PlaceOf(SeeLevel(artist.graph, placed, artist.view), PinOf(id, pin));
        return OnScreen(graphview::PointAt(placed.frame, at));
    }

    static auto RowOf(const graphview::Node& node, const std::string& row) -> int
    {
        const auto found = std::ranges::find(node.rows, row, &graphview::Row::id);
        INFO(node.id << " " << row);
        REQUIRE(found != node.rows.end());
        return static_cast<int>(found - node.rows.begin());
    }

    /// `share` of the way along a slider, or the amount under it.
    auto OnSlider(const std::string& id,
                  const std::string& row,
                  float share,
                  bool isAmount = false) const -> ImVec2
    {
        const graphview::Node& node = Find(id);
        const int place = RowOf(node, row);
        const graphview::Rect groove =
            isAmount ? AmountGrooveOf(node, place) : GrooveOf(node, place);
        return On(node, {graphview::Mix(groove.left, groove.right, share),
                         (groove.bottom + groove.top) * 0.5f, node.half.z});
    }

    auto SettingOf(const std::string& id, const std::string& row) const -> const graphview::Setting&
    {
        const graphview::Node& node = Find(id);
        const int setting = node.rows[static_cast<std::size_t>(RowOf(node, row))].setting;
        return artist.graph.settings.at(static_cast<std::size_t>(setting));
    }
};

} // namespace gv::test
