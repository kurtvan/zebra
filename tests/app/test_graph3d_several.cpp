// Several nodes or wires selected in the 3D graph, by clicks and with a box, and what's done with
// them: the same edit as today's graph makes, in one undo step.

#include "app/Deleting.hpp"
#include "app/NodeMoves.hpp"
#include "app/SelectionEdits.hpp"
#include "app/graph3d_bench.hpp"
#include "model/Groups.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/generators/catch_generators_all.hpp>
#include <catch2/matchers/catch_matchers_range_equals.hpp>

using namespace gv;
using Catch::Approx;
using graphview::NodeName;
using model::NodeType;
using test::OpenShow;
using test::PaneIn3D;

namespace {

/// A video through two Contrasts and on to the Viewport, and an LFO by itself. In a group, or not.
struct SeveralDesk {
    test::NodeScene scene{};
    std::string video{Add(NodeType::VideoSource, 0.f)};
    std::string middle{Add(NodeType::Contrast, 500.f)};
    std::string last{Add(NodeType::Contrast, 1000.f)};
    std::string lfo{Add(NodeType::Lfo, 500.f, 700.f)};
    std::vector<std::string> path{};
    OpenShow show;
    PaneIn3D pane{show};
    std::string before{show.File()};

    explicit SeveralDesk(bool inGroup = false)
        : path(Build(inGroup))
        , show(scene)
    {
        if (inGroup)
            pane.OpenGroup(path.front());
    }

    auto Add(NodeType type, float x, float y = 0.f) -> std::string
    {
        const std::string id = scene.Add(type);
        scene.Node(id).x = x;
        scene.Node(id).y = y;
        return id;
    }

    auto Build(bool inGroup) -> std::vector<std::string>
    {
        scene.Node("viewport").x = 1500.f;
        model::Connect(scene.Graph(), video, middle, 0);
        model::Connect(scene.Graph(), middle, last, 0);
        model::Connect(scene.Graph(), last, "viewport", 0);
        if (!inGroup)
            return {};
        return {model::GroupNodes(scene.Graph(), {video, middle, last, lfo})};
    }

    auto Level() const -> const model::Graph&
    {
        return *model::GraphInside(show.scene.performance.scenes[0].graph, path);
    }

    auto Named(const std::string& id) const -> NodeName
    {
        return {path, id};
    }

    auto OnTitle(const std::string& id) const -> ImVec2
    {
        const graphview::Node& node = pane.Find(id);
        return pane.On(node, TitleAt(node) + graphview::Vec3{4.f, 4.f, 0.f});
    }

    void Click(ImVec2 at, ImGuiKey with = ImGuiKey_None)
    {
        if (with != ImGuiKey_None)
            pane.HoldKey(with);
        pane.Click(at);
        if (with != ImGuiKey_None)
            pane.HoldKey(with, false);
    }

    /// Clicks one, and then the others with Shift.
    void Select(const std::vector<std::string>& nodes)
    {
        for (const std::string& id : nodes)
            Click(OnTitle(id), id == nodes.front() ? ImGuiKey_None : ImGuiMod_Shift);
    }

    /// Cmd and a key, and with Shift if it's to be.
    void PressCommand(ImGuiKey key, bool withShift = false)
    {
        pane.HoldKey(ImGuiMod_Super);
        if (withShift)
            pane.HoldKey(ImGuiMod_Shift);
        pane.PressKey(key);
        pane.HoldKey(ImGuiMod_Shift, false);
        pane.HoldKey(ImGuiMod_Super, false);
        pane.Frame();
    }

    /// That the last edit was one step, which leaves `file`, and goes back.
    void CheckOneStep(const std::string& file, const char* label)
    {
        CHECK(show.File() == file);
        CHECK(show.File() != before);
        REQUIRE_FALSE(show.context.edits.empty());
        CHECK(show.context.edits.back().label == label);
        CHECK(show.Steps() == 1);
        show.Undo();
        CHECK(show.File() == before);
    }

    /// From a node's top left to another's bottom right, and a bit round them.
    void BoxRound(const std::string& first, const std::string& second)
    {
        constexpr float kRound = 12.f;
        const graphview::Node& from = pane.Find(first);
        const graphview::Node& to = pane.Find(second);
        const ImVec2 start = pane.On(from, {-from.half.x, from.half.y, 0.f});
        const ImVec2 end = pane.On(to, {to.half.x, -to.half.y, 0.f});
        pane.Drag({start.x - kRound, start.y - kRound}, {end.x + kRound, end.y + kRound});
    }

    /// The show file after `change` to this level, made as today's graph makes it.
    auto FileAfter(const std::function<void(model::Graph&)>& change) const -> std::string
    {
        model::Performance edited = scene.performance;
        change(*model::GraphInside(edited.scenes[0].graph, path));
        return model::SerializePerformance(edited);
    }
};

} // namespace

TEST_CASE("3D graph: Shift or Cmd and a click select several", "[graph3d][several]")
{
    const bool isInside = GENERATE(false, true);
    const ImGuiKey key = GENERATE(ImGuiMod_Shift, ImGuiMod_Super);
    CAPTURE(isInside, key);
    SeveralDesk desk(isInside);

    desk.Click(desk.OnTitle(desk.video));
    desk.Click(desk.OnTitle(desk.last), key);
    CHECK(desk.pane.allSelected == std::vector{desk.Named(desk.video), desk.Named(desk.last)});
    CHECK(desk.pane.artist.seenPicked.nodes.size() == 2);
    desk.pane.Frames(3);
    CHECK(desk.pane.allSelected.size() == 2); // the app gives them back every frame

    desk.Click(desk.OnTitle(desk.video), key);
    CHECK(desk.pane.allSelected == std::vector{desk.Named(desk.last)});
    CHECK(desk.show.File() == desk.before);
}

TEST_CASE("3D graph: a box selects the nodes it's dragged over", "[graph3d][several]")
{
    const bool isInside = GENERATE(false, true);
    CAPTURE(isInside);
    SeveralDesk desk(isInside);

    desk.BoxRound(desk.middle, desk.last);
    CHECK(desk.pane.allSelected == std::vector{desk.Named(desk.middle), desk.Named(desk.last)});
    CHECK_FALSE(desk.pane.artist.box);

    // Only as it's let go: the panes beside it don't flicker meanwhile.
    const ImVec2 corner{desk.pane.origin.x + 5.f, desk.pane.origin.y + desk.pane.size.y - 5.f};
    desk.Click(corner);
    REQUIRE(desk.pane.allSelected.empty());
    desk.pane.Press(corner);
    desk.pane.MoveTo({desk.pane.origin.x + desk.pane.size.x - 5.f, desk.pane.origin.y + 80.f});
    CHECK(desk.pane.artist.box);
    CHECK(desk.pane.artist.seenPicked.nodes.size() == desk.Level().nodes.size());
    CHECK(desk.pane.allSelected.empty());
    desk.pane.PressKey(ImGuiKey_Escape);
    CHECK_FALSE(desk.pane.artist.box);
    desk.pane.LetGo();
    CHECK(desk.pane.allSelected.empty());
    CHECK(desk.show.File() == desk.before);
}

TEST_CASE("3D graph: with Option a box selects only wires", "[graph3d][several]")
{
    const bool isInside = GENERATE(false, true);
    SeveralDesk desk(isInside);
    CAPTURE(isInside);
    desk.Click(desk.OnTitle(desk.lfo));

    desk.pane.HoldKey(ImGuiMod_Alt);
    desk.BoxRound(desk.middle, desk.last);
    desk.pane.HoldKey(ImGuiMod_Alt, false);
    desk.pane.MoveTo({desk.pane.origin.x + 5.f, desk.pane.origin.y + desk.pane.size.y - 5.f});
    CHECK(desk.pane.allSelected.empty());
    CHECK(desk.pane.artist.litCount == 3); // into both, and out of the last
}

TEST_CASE("3D graph: what's selected moves together, in one step", "[graph3d][several]")
{
    const bool isInside = GENERATE(false, true);
    CAPTURE(isInside);
    SeveralDesk desk(isInside);
    desk.Click(desk.OnTitle(desk.video));
    desk.Click(desk.OnTitle(desk.lfo), ImGuiMod_Shift);
    const ImVec2 from = desk.OnTitle(desk.lfo);
    const float scale = desk.pane.ScaleOf(desk.pane.Find(desk.lfo));
    desk.pane.Drag(from, {from.x + 40.f, from.y + 60.f});

    const model::Node& moved = *desk.Level().Find(desk.lfo);
    const graphview::CanvasPlace by = graphview::OnCanvas({40.f / scale, -60.f / scale, 0.f});
    CHECK(moved.x == Approx(500.f + by.x).margin(1.5));
    CHECK(moved.y == Approx(700.f + by.y).margin(1.5));
    const float across = moved.x - 500.f;
    const float down = moved.y - 700.f;
    CHECK(desk.show.File() == desk.FileAfter([&](model::Graph& graph) {
        app::MoveNodes(graph, {{desk.video, across, down}, {desk.lfo, moved.x, moved.y}});
    }));
    CHECK(desk.show.context.edits.back().label == app::MoveLabel(2));
    CHECK(desk.show.Steps() == 1);
    CHECK(desk.pane.allSelected.size() == 2);
    desk.show.Undo();
    CHECK(desk.show.File() == desk.before);
}

TEST_CASE("3D graph: moving about keeps what's selected", "[graph3d][several]")
{
    SeveralDesk desk;
    desk.BoxRound(desk.video, desk.middle);
    const std::vector<NodeName> selected = desk.pane.allSelected;
    REQUIRE(selected.size() == 2);
    const ImVec2 ground{desk.pane.origin.x + 5.f, desk.pane.origin.y + desk.pane.size.y - 5.f};
    const ImVec2 before = desk.OnTitle(desk.last);

    // Space and drag, from the ground and from a node.
    const ImVec2 onTitle = desk.OnTitle(desk.lfo);
    const ImVec2 from = GENERATE_COPY(ground, onTitle);
    CAPTURE(from.x, from.y);
    desk.pane.SpaceDrag(from, {from.x + 30.f, from.y - 20.f});
    CHECK(desk.OnTitle(desk.last).x == Approx(before.x + 30.f).margin(2.5));
    CHECK(desk.OnTitle(desk.last).y == Approx(before.y - 20.f).margin(2.5));
    CHECK(desk.pane.allSelected == selected);

    desk.pane.Scroll(ground, {ground.x + 50.f, ground.y});
    desk.pane.pinch = 1.3f;
    desk.pane.Frames(2);
    CHECK(desk.pane.allSelected == selected);
    CHECK(desk.show.File() == desk.before);
}

TEST_CASE("3D graph: using a control or a slider of one of several keeps them selected",
          "[graph3d][several]")
{
    SeveralDesk desk;
    desk.Click(desk.OnTitle(desk.lfo));
    desk.Click(desk.OnTitle(desk.video), ImGuiMod_Shift);
    const std::vector<NodeName> selected = desk.pane.allSelected;

    const ImVec2 slider = desk.pane.OnSlider(desk.lfo, "set:phase", 0.5f);
    desk.pane.Click(slider);
    desk.pane.Frames(2);
    CHECK(desk.pane.artist.isTyping);
    CHECK(desk.pane.allSelected == selected);

    const graphview::Rect mark = CollapseMarkBox(desk.pane.Find(desk.lfo));
    const graphview::Vec3 onMark{(mark.left + mark.right) * 0.5f, (mark.bottom + mark.top) * 0.5f,
                                 desk.pane.Find(desk.lfo).half.z};
    desk.pane.Click(desk.pane.On(desk.pane.Find(desk.lfo), onMark));
    desk.pane.Frame();
    CHECK_FALSE(desk.Level().Find(desk.lfo)->expanded);
    CHECK(desk.pane.allSelected == selected);

    desk.pane.Click(desk.OnTitle(desk.lfo));
    CHECK(desk.pane.allSelected == std::vector{desk.Named(desk.lfo)});
}

namespace {

/// Close by, on an LFO's list of shapes: a control the app draws. The LFO isn't selected.
struct ByControl : SeveralDesk {
    ImVec2 control{};

    ByControl()
    {
        ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard; // as in Zebra
        pane.ZoomTo({.node = lfo}, "##shape", 1.f);
        Select({video, last});
        control = pane.OnControl(lfo, "##shape", 0.9f);
    }

    void Select(const std::vector<std::string>& ids)
    {
        pane.allSelected.clear();
        for (const std::string& id : ids)
            pane.allSelected.push_back(Named(id));
        pane.selected.reset(); // not only one
        pane.Frame();
        REQUIRE(pane.artist.seenPicked.nodes.size() == ids.size());
    }

    static auto IsListOpen() -> bool
    {
        return !ImGui::GetCurrentContext()->OpenPopupStack.empty();
    }
};

} // namespace

TEST_CASE("3D graph: pressing an app's control on one of several keeps them selected",
          "[graph3d][several]")
{
    ByControl desk;
    const bool isPicked = GENERATE(true, false);
    CAPTURE(isPicked);
    if (isPicked)
        desk.Select({desk.video, desk.lfo});
    const std::vector<NodeName> selected = desk.pane.allSelected;

    // One that isn't selected takes the selection, but not with Shift.
    desk.Click(desk.control, isPicked ? ImGuiKey_None : ImGuiMod_Shift);
    CHECK(desk.IsListOpen());
    CHECK(desk.pane.allSelected == selected);
}

TEST_CASE("3D graph: Space moves about from a control, and never presses one", "[graph3d][several]")
{
    ByControl desk;
    const ImVec2 before = desk.OnTitle(desk.lfo);
    desk.pane.SpaceDrag(desk.control, {desk.control.x + 30.f, desk.control.y - 20.f});
    CHECK_FALSE(desk.IsListOpen());
    CHECK(desk.OnTitle(desk.lfo).x == Approx(before.x + 30.f).margin(2.5));
    CHECK(desk.pane.allSelected.size() == 2);
    CHECK(desk.pane.plays == 0); // nor the show

    // Nor the one that was used last, as Dear ImGui would.
    desk.Click(desk.pane.OnControl(desk.lfo, "##shape", 0.9f));
    REQUIRE(desk.IsListOpen());
    desk.pane.PressKey(ImGuiKey_Escape);
    desk.pane.Frames(2);
    REQUIRE_FALSE(desk.IsListOpen());
    ImGui::SetNavCursorVisible(true); // as after an arrow key
    desk.pane.HoldKey(ImGuiKey_Space);
    desk.pane.HoldKey(ImGuiKey_Space, false);
    desk.pane.Frames(2);
    CHECK_FALSE(desk.IsListOpen());
    CHECK(desk.pane.plays == 1); // a tap still plays
}

TEST_CASE("Space plays from anywhere, but over the 3D graph only once it's let go", "[graph3d]")
{
    app::SpaceKey space;
    const bool isOver = GENERATE(false, true);
    CAPTURE(isOver);

    // A tap.
    CHECK(space.PlaysNow({.isPressed = true, .isDown = true, .isOverGraph = isOver}) == !isOver);
    CHECK_FALSE(space.PlaysNow({.isDown = true, .isOverGraph = isOver}));
    CHECK(space.PlaysNow({.isLetGo = true, .isOverGraph = isOver}) == isOver);
    CHECK_FALSE(space.PlaysNow({.isOverGraph = isOver}));

    // Another app takes the keys meanwhile.
    CHECK_FALSE(space.PlaysNow({.isPressed = true, .isDown = true, .isOverGraph = true}));
    CHECK_FALSE(space.PlaysNow({.isOverGraph = true}));
    CHECK_FALSE(space.PlaysNow({.isLetGo = true, .isOverGraph = true}));

    // A drag over the graph, which is let go of before or after the key.
    const bool isMouseLetGoFirst = GENERATE(false, true);
    CHECK_FALSE(space.PlaysNow({.isPressed = true, .isDown = true, .isOverGraph = true}));
    CHECK_FALSE(space.PlaysNow({.isDown = true, .isMouseDown = true, .isOverGraph = true}));
    CHECK_FALSE(space.PlaysNow({.isDown = isMouseLetGoFirst,
                                .isLetGo = !isMouseLetGoFirst,
                                .isMouseDown = !isMouseLetGoFirst}));
    CHECK_FALSE(space.PlaysNow({.isLetGo = isMouseLetGoFirst}));

    // A text field gets its spaces.
    CHECK_FALSE(space.PlaysNow(
        {.isPressed = true, .isDown = true, .isTyping = true, .isOverGraph = isOver}));
    CHECK_FALSE(space.PlaysNow({.isLetGo = true, .isOverGraph = isOver}));
}

TEST_CASE("3D graph: Shift and a click select several wires, which all light up",
          "[graph3d][several]")
{
    SeveralDesk desk;
    const auto onWireBetween = [&](const std::string& from, const std::string& to) {
        const ImVec2 start = desk.pane.OnPin(from);
        const ImVec2 end = desk.pane.OnPin(to, "in:0");
        return ImVec2{(start.x + end.x) * 0.5f, (start.y + end.y) * 0.5f};
    };
    desk.Click(onWireBetween(desk.video, desk.middle));
    desk.Click(onWireBetween(desk.middle, desk.last), ImGuiMod_Shift);
    desk.pane.MoveTo({desk.pane.origin.x + 5.f, desk.pane.origin.y + 700.f});

    CHECK(desk.pane.artist.seenPicked.wires.size() == 2);
    CHECK(desk.pane.artist.litCount == 2);
    CHECK(desk.pane.allSelected.empty());
}

// --- What's done with them -----------------------------------------------------------------------

TEST_CASE("3D graph: Backspace deletes all the nodes that are selected", "[graph3d][several]")
{
    SeveralDesk desk(GENERATE(false, true));
    const app::Deletion both{.nodes = {desk.middle, desk.lfo}};

    desk.Select(both.nodes);
    desk.pane.PressKey(ImGuiKey_Backspace);

    CHECK(desk.pane.allSelected.empty());
    CHECK(desk.show.context.refused.empty());
    desk.CheckOneStep(desk.FileAfter([&](model::Graph& level) { app::DeleteFrom(level, both); }),
                      "Delete Nodes");
}

TEST_CASE("3D graph: Backspace deletes all the wires that are selected", "[graph3d][several]")
{
    SeveralDesk desk(GENERATE(false, true));
    const app::Deletion both{
        .wires = {*desk.Level().WireInto(desk.middle, 0), *desk.Level().WireInto(desk.last, 0)}};

    for (const std::string& from : {desk.video, desk.middle})
    {
        const ImVec2 pin = desk.pane.OnPin(from);
        desk.Click({pin.x + 24.f, pin.y + 3.f},
                   from == desk.video ? ImGuiKey_None : ImGuiMod_Shift);
    }
    REQUIRE(desk.pane.artist.seenPicked.wires.size() == 2);
    desk.pane.PressKey(ImGuiKey_Backspace);

    desk.CheckOneStep(desk.FileAfter([&](model::Graph& level) { app::DeleteFrom(level, both); }),
                      "Delete Wires");
}

TEST_CASE("3D graph: Backspace deletes what can go, and names what stays", "[graph3d][several]")
{
    const bool inGroup = GENERATE(false, true);
    SeveralDesk desk(inGroup);
    const std::string stays = inGroup ? desk.last : "viewport"; // the group's pin leads to the last
    const std::string title = app::NodeTitle(*desk.Level().Find(stays), desk.show.context);
    const app::Deletion goes{.nodes = {desk.lfo}};

    desk.Select({desk.lfo, stays});
    desk.pane.PressKey(ImGuiKey_Backspace);

    REQUIRE(desk.show.context.refused.size() == 1);
    const std::string said = desk.show.context.refused[0].front().message;
    CHECK(said.find(inGroup ? title : "The viewport") != std::string::npos);
    CHECK(desk.pane.allSelected == std::vector{desk.Named(stays)});
    desk.CheckOneStep(desk.FileAfter([&](model::Graph& level) { app::DeleteFrom(level, goes); }),
                      "Delete Node");
}

TEST_CASE("3D graph: Cmd+D copies what's selected, and selects the copies", "[graph3d][several]")
{
    SeveralDesk desk(GENERATE(false, true));
    std::vector<std::string> copies;
    const std::string file = desk.FileAfter(
        [&](model::Graph& level) { copies = app::CopyBeside(level, {desk.video, desk.middle}); });

    desk.Select({desk.video, desk.middle});
    desk.PressCommand(ImGuiKey_D);

    CHECK(desk.pane.allSelected == std::vector{desk.Named(copies[0]), desk.Named(copies[1])});
    const model::Node& copy = *desk.Level().Find(copies[0]);
    CHECK(copy.x == desk.Level().Find(desk.video)->x + 30.f); // beside it, not on it
    desk.CheckOneStep(file, "Duplicate Nodes");
}

TEST_CASE("3D graph: Cmd+G groups what's selected, and Shift+Cmd+G ungroups it",
          "[graph3d][several]")
{
    SeveralDesk desk(GENERATE(false, true));
    std::string group;
    const std::string grouped = desk.FileAfter(
        [&](model::Graph& level) { group = model::GroupNodes(level, {desk.middle, desk.lfo}); });

    desk.Select({desk.middle, desk.lfo});
    desk.PressCommand(ImGuiKey_G);
    CHECK(desk.show.File() == grouped);
    CHECK(desk.pane.allSelected == std::vector{desk.Named(group)});

    desk.PressCommand(ImGuiKey_G, true);
    CHECK(desk.show.context.edits.back().label == "Ungroup");
    CHECK(desk.show.Steps() == 2);
    CHECK(desk.Level().Find(group) == nullptr);
    CHECK(desk.pane.allSelected.size() == 2);

    desk.show.Undo();
    desk.CheckOneStep(grouped, "Ungroup"); // and the grouping is a step of its own
}

TEST_CASE("3D graph: a group takes all that's selected, or says why not", "[graph3d][several]")
{
    const bool inGroup = GENERATE(false, true);
    SeveralDesk desk(inGroup);

    desk.Select({desk.lfo, inGroup ? desk.last : "viewport"});
    desk.PressCommand(ImGuiKey_G);

    CHECK(desk.show.File() == desk.before);
    CHECK(desk.show.context.refused.size() == 1);
    CHECK(desk.pane.allSelected.size() == 2);
}

TEST_CASE("3D graph: a group's own pins can't be grouped, and it says so", "[graph3d][several]")
{
    SeveralDesk desk(true);

    desk.Click(desk.OnTitle(graphview::kOutputsNode));
    desk.PressCommand(ImGuiKey_G);

    CHECK(desk.show.File() == desk.before);
    REQUIRE(desk.show.context.refused.size() == 1);
    CHECK(desk.show.context.refused[0].front().message.find("own pins") != std::string::npos);
}

TEST_CASE("3D graph: Cmd+A selects all the nodes here, but not a group's own pins",
          "[graph3d][several]")
{
    const bool inGroup = GENERATE(false, true);
    SeveralDesk desk(inGroup);

    desk.PressCommand(ImGuiKey_A);

    std::vector<NodeName> all;
    for (const model::Node& node : desk.Level().nodes)
        all.push_back(desk.Named(node.id));
    CHECK_THAT(desk.pane.allSelected, Catch::Matchers::UnorderedRangeEquals(all));
    CHECK(desk.show.File() == desk.before);
}

TEST_CASE("3D graph: the keys for what's selected go nowhere else", "[graph3d][several]")
{
    SeveralDesk desk;
    desk.Select({desk.middle, desk.lfo});
    const std::vector<NodeName> selected = desk.pane.allSelected;

    SECTION("while another pane has the focus")
    {
        ImGui::SetWindowFocus(nullptr);
    }
    SECTION("while a node is held")
    {
        desk.pane.Press(desk.OnTitle(desk.middle));
    }
    SECTION("while something is typed")
    {
        std::string slider;
        for (const graphview::Row& row : desk.pane.Find(desk.middle).rows)
        {
            if (slider.empty() && row.setting >= 0)
                slider = row.id;
        }
        desk.pane.Click(desk.pane.OnSlider(desk.middle, slider, 0.5f));
        desk.pane.Frames(2);
        REQUIRE(desk.pane.artist.isTyping);
    }
    for (const ImGuiKey key : {ImGuiKey_A, ImGuiKey_D, ImGuiKey_G})
        desk.PressCommand(key);
    desk.pane.PressKey(ImGuiKey_Backspace);

    CHECK(desk.show.File() == desk.before);
    CHECK(desk.pane.allSelected == selected);
}
