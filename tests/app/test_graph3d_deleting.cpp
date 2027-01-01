// Deleting in the 3D graph: the node or the wire that was clicked, with the same edit as in today's
// graph (app/Deleting.hpp), in groups too. What can't be deleted says why.

#include "app/Deleting.hpp"
#include "app/graph3d_bench.hpp"
#include "model/Groups.hpp"

#include <catch2/generators/catch_generators_all.hpp>

using namespace gv;
using model::NodeType;
using test::OpenShow;
using test::PaneIn3D;

namespace {

using Path = std::vector<std::string>;

/// A video through two Contrasts, in the scene or in a group. The last goes on to the Viewport.
struct DeleteDesk {
    test::NodeScene scene{};
    std::string video{Add(NodeType::VideoSource, 0.f)};
    std::string middle{Add(NodeType::Contrast, 500.f)};
    std::string last{Add(NodeType::Contrast, 1000.f)};
    Path path{Build()};
    OpenShow show{scene};
    PaneIn3D pane{show};
    std::string before{show.File()};
    model::Document document{show.document};
    bool isInside{false};

    explicit DeleteDesk(bool inGroup = false)
        : isInside(inGroup)
    {
        if (!isInside)
        {
            show.Edit([&](model::Graph& graph) { model::UngroupNode(graph, path.front()); });
            show.document = model::Document(show.document.Get(), {});
            path.clear();
            pane.Frames(2);
            PressKey(ImGuiKey_F);
            before = show.File();
            document = show.document;
            return;
        }
        pane.OpenGroup(path.front());
    }

    auto Add(NodeType type, float x) -> std::string
    {
        const std::string id = scene.Add(type);
        scene.Node(id).x = x;
        return id;
    }

    auto Build() -> Path
    {
        scene.Node("viewport").x = 1500.f;
        model::Connect(scene.Graph(), video, middle, 0);
        model::Connect(scene.Graph(), middle, last, 0);
        model::Connect(scene.Graph(), last, "viewport", 0);
        return {model::GroupNodes(scene.Graph(), {video, middle, last})};
    }

    auto Level() const -> const model::Graph&
    {
        return *model::GraphInside(show.scene.performance.scenes[0].graph, path);
    }

    void ClickNode(const std::string& id)
    {
        const graphview::Node& node = pane.Find(id);
        Click(pane.On(node, TitleAt(node) + graphview::Vec3{4.f, 4.f, 0.f}));
    }

    /// The wire into a node's picture input, just outside the pin it comes from.
    void ClickWireFrom(const std::string& id)
    {
        const ImVec2 pin = pane.OnPin(id);
        Click({pin.x + 24.f, pin.y + 3.f}); // not quite on it
    }

    void Click(ImVec2 at)
    {
        pane.Press(at);
        pane.LetGo();
        pane.Frame();
    }

    void PressKey(ImGuiKey key)
    {
        pane.PressKey(key);
        pane.Frames(40);
    }

    /// The show file after deleting it as today's canvas does.
    auto FileEditedIn2D(const app::Deletion& deletion) const -> std::string
    {
        model::Document in2D = document;
        model::Performance edited = in2D.Get();
        app::DeleteFrom(*model::GraphInside(edited.scenes[0].graph, path), deletion);
        in2D.Edit(std::move(edited), "In 2D");
        return model::SerializePerformance(in2D.Get());
    }

    void CheckOneStep(const app::Deletion& deletion, const char* label)
    {
        CHECK(show.File() == FileEditedIn2D(deletion));
        CHECK(show.File() != before);
        CHECK(show.context.edits.back().label == label);
        CHECK(show.Steps() == 1);
        show.Undo();
        CHECK(show.File() == before);
    }
};

} // namespace

TEST_CASE("3D graph: Backspace deletes the node that was clicked, and its wires",
          "[graph3d][deleting]")
{
    const bool isInside = GENERATE(false, true);
    const ImGuiKey key = GENERATE(ImGuiKey_Backspace, ImGuiKey_Delete);
    CAPTURE(isInside, key);
    DeleteDesk desk(isInside);

    desk.ClickNode(desk.middle);
    REQUIRE(desk.pane.selected);
    desk.pane.PressKey(key);
    CHECK(desk.Level().Find(desk.middle) == nullptr);
    CHECK_FALSE(desk.Level().WireInto(desk.last, 0)); // nothing is wired together again
    CHECK_FALSE(desk.pane.selected);
    desk.CheckOneStep({.nodes = {desk.middle}}, "Delete Node");
}

TEST_CASE("3D graph: Backspace deletes the wire that was clicked", "[graph3d][deleting]")
{
    const bool isInside = GENERATE(false, true);
    CAPTURE(isInside);
    DeleteDesk desk(isInside);
    const model::Wire wire = *desk.Level().WireInto(desk.last, 0);

    desk.ClickNode(desk.video);
    REQUIRE(desk.pane.selected);
    desk.ClickWireFrom(desk.middle);
    CHECK_FALSE(desk.pane.selected); // it's one or the other
    REQUIRE(desk.pane.artist.lit);
    desk.pane.MoveTo({desk.pane.origin.x + 5.f, desk.pane.origin.y + 700.f});
    CHECK(desk.pane.artist.lit); // still, with the pointer elsewhere

    desk.pane.PressKey(ImGuiKey_Backspace);
    CHECK_FALSE(desk.Level().WireInto(desk.last, 0));
    CHECK(desk.Level().WireInto(desk.middle, 0));
    CHECK_FALSE(desk.pane.artist.lit);
    desk.CheckOneStep({.wires = {wire}}, "Delete Wire");
}

TEST_CASE("3D graph: a wire lights up under the pointer, and is let go of", "[graph3d][deleting]")
{
    DeleteDesk desk;
    const ImVec2 pin = desk.pane.OnPin(desk.middle);
    const ImVec2 onWire{pin.x + 24.f, pin.y + 3.f};
    const ImVec2 ground{desk.pane.origin.x + 300.f, desk.pane.origin.y + 700.f};
    const auto deletesNothing = [&] {
        desk.pane.PressKey(ImGuiKey_Backspace);
        CHECK(desk.show.File() == desk.before);
    };

    desk.pane.MoveTo(ground);
    CHECK_FALSE(desk.pane.artist.lit);
    desk.pane.MoveTo(onWire);
    REQUIRE(desk.pane.artist.lit);
    const graphview::Vec3 hovered = desk.pane.artist.lit->colour;
    deletesNothing(); // pointing at it isn't picking it

    desk.Click(onWire);
    REQUIRE(desk.pane.artist.lit);
    CHECK_FALSE(desk.pane.artist.lit->colour == hovered);

    SECTION("by a click on nothing")
    {
        desk.Click(ground);
    }
    SECTION("but not by moving the view")
    {
        desk.pane.SpaceDrag(ground, {ground.x + 50.f, ground.y});
        CHECK(desk.pane.artist.lit);
        desk.Click(ground);
    }
    SECTION("by a click on a node, which is what's picked then")
    {
        desk.ClickNode(desk.video);
        desk.pane.MoveTo(ground);
        CHECK_FALSE(desk.pane.artist.lit);
        desk.Click(ground);
    }
    SECTION("by a node picked in another pane")
    {
        desk.pane.selected = graphview::NodeName{{}, "viewport"};
        desk.pane.Frame();
        desk.pane.selected.reset();
        desk.pane.Frame();
    }
    desk.pane.MoveTo(ground);
    CHECK_FALSE(desk.pane.artist.lit);
    deletesNothing();
}

TEST_CASE("3D graph: a wire can't be picked through what lies over it", "[graph3d][deleting]")
{
    DeleteDesk desk;
    const ImVec2 pin = desk.pane.OnPin(desk.video);
    ImVec2 onWire{pin.x + 24.f, pin.y + 3.f};
    const auto isWireLit = [&] {
        return desk.pane.artist.lit && desk.pane.artist.lit->wire >= 0; // else it's only a pin
    };

    SECTION("a pin")
    {
        onWire = pin;
    }
    SECTION("a node, which the wire can't go round")
    {
        std::string lfo;
        desk.show.Edit([&](model::Graph& graph) {
            const float right = graph.Find(desk.video)->x + 130.f;
            lfo = model::AddNode(graph, NodeType::Lfo, right, 0.f);
        });
        desk.pane.Frames(2);
        for (float up = -0.95f; up < 1.f; up += 0.1f)
        {
            const graphview::Node& over = desk.pane.Find(lfo);
            desk.pane.MoveTo(desk.pane.On(over, {over.half.x * 0.8f, over.half.y * up, 0.f}));
            CHECK_FALSE(isWireLit());
        }
    }
    SECTION("the trail")
    {
        const ImVec2 trail{desk.pane.origin.x + 46.f, desk.pane.origin.y + 46.f};
        const ImVec2 ground{desk.pane.origin.x + 700.f, desk.pane.origin.y + 750.f};
        desk.pane.SpaceDrag(ground, {ground.x + trail.x - onWire.x, ground.y + trail.y - onWire.y});
        const ImVec2 moved = desk.pane.OnPin(desk.video);
        onWire = {moved.x + 24.f, moved.y + 3.f};
        CHECK(std::abs(onWire.x - trail.x) + std::abs(onWire.y - trail.y) < 4.f);
    }
    desk.pane.MoveTo(onWire);
    CHECK_FALSE(isWireLit());
    desk.pane.MoveTo({onWire.x, onWire.y + 200.f});
    CHECK_FALSE(isWireLit());
}

TEST_CASE("3D graph: what can't be deleted stays, and says why", "[graph3d][deleting]")
{
    SECTION("the Viewport")
    {
        DeleteDesk desk;
        desk.ClickNode("viewport");
        desk.pane.PressKey(ImGuiKey_Backspace);
        CHECK(desk.show.File() == desk.before);
        REQUIRE(desk.show.context.refused.size() == 1);
        CHECK(desk.show.context.refused[0].front().message ==
              "The viewport can't be deleted: it's what the scene shows.");
    }
    SECTION("a node that the group's own pin leads to")
    {
        DeleteDesk desk(true);
        desk.ClickNode(desk.last);
        desk.pane.PressKey(ImGuiKey_Backspace);
        CHECK(desk.show.File() == desk.before);
        REQUIRE(desk.show.context.refused.size() == 1);
        CHECK(desk.show.context.refused[0].front().message.find("lead there") != std::string::npos);
    }
    SECTION("the group's own pins, and never the whole group from inside")
    {
        DeleteDesk desk(true);
        desk.ClickNode(graphview::kOutputsNode);
        desk.pane.PressKey(ImGuiKey_Backspace);
        CHECK(desk.show.File() == desk.before);
        REQUIRE(desk.show.context.refused.size() == 1);
        CHECK(desk.show.context.refused[0].front().message.find("group's own pins") !=
              std::string::npos);
    }
    SECTION("the wire to the group's own pin")
    {
        DeleteDesk desk(true);
        desk.ClickWireFrom(desk.last);
        REQUIRE(desk.pane.artist.lit);
        desk.pane.PressKey(ImGuiKey_Backspace);
        CHECK(desk.show.File() == desk.before);
        CHECK(desk.show.context.refused.size() == 1);
    }
}

TEST_CASE("3D graph: Backspace only deletes what's picked where you are", "[graph3d][deleting]")
{
    SECTION("not the group you've gone into")
    {
        DeleteDesk desk(true); // the double-click picked it
        desk.pane.PressKey(ImGuiKey_Backspace);
        CHECK(desk.show.File() == desk.before);
        CHECK(desk.show.context.refused.empty());

        desk.PressKey(ImGuiKey_Escape);
        desk.ClickNode(desk.path.front());
        desk.pane.PressKey(ImGuiKey_Backspace);
        CHECK(desk.show.scene.performance.scenes[0].graph.nodes.size() == 1); // out here, it goes
    }
    SECTION("not what's in the hand")
    {
        DeleteDesk desk;
        const graphview::Node& node = desk.pane.Find(desk.middle);
        desk.pane.Press(desk.pane.On(node, TitleAt(node) + graphview::Vec3{4.f, 4.f, 0.f}));
        desk.pane.PressKey(ImGuiKey_Backspace);
        CHECK(desk.show.File() == desk.before);
    }
    SECTION("not while a number is typed")
    {
        DeleteDesk desk;
        desk.ClickNode(desk.middle);
        std::string slider;
        for (const graphview::Row& row : desk.pane.Find(desk.middle).rows)
        {
            if (slider.empty() && row.setting >= 0)
                slider = row.id;
        }
        desk.Click(desk.pane.OnSlider(desk.middle, slider, 0.5f));
        desk.pane.Frames(2);
        REQUIRE(desk.pane.artist.isTyping);
        desk.pane.PressKey(ImGuiKey_Backspace);
        CHECK(desk.Level().Find(desk.middle) != nullptr);
    }
}

TEST_CASE("3D graph: Backspace is for the pane with the focus, not the one pointed at",
          "[graph3d][deleting]")
{
    DeleteDesk desk;
    const bool isWire = GENERATE(false, true);
    if (isWire)
    {
        const ImVec2 pin = desk.pane.OnPin(desk.video);
        desk.Click({pin.x + 24.f, pin.y + 3.f});
        REQUIRE(desk.pane.artist.lit);
    }
    else
    {
        desk.ClickNode(desk.middle);
        REQUIRE(desk.pane.selected);
    }

    ImGui::SetWindowFocus(nullptr);
    desk.pane.PressKey(ImGuiKey_Backspace);
    CHECK(desk.show.File() == desk.before);

    ImGui::SetWindowFocus("Graph");
    desk.pane.PressKey(ImGuiKey_Backspace);
    CHECK(desk.show.File() != desk.before);
}

TEST_CASE("3D graph: Backspace in a node's own control isn't for the node", "[graph3d][deleting]")
{
    test::NodeScene scene;
    const std::string expression = scene.Add(NodeType::Expression);
    const std::string blend = scene.Add(NodeType::Blend);
    scene.Node(blend).x = 400.f;
    scene.Node("viewport").x = 800.f;
    OpenShow show(scene);
    PaneIn3D pane(show, false);
    const ImGuiKey key = GENERATE(ImGuiKey_Backspace, ImGuiKey_Delete);

    SECTION("a formula that's typed")
    {
        pane.Click(pane.OnControl(expression, "##formula-row", 0.5f));
        pane.Frame();
        REQUIRE(pane.selected == graphview::NodeName{{}, expression});
        pane.PressKey(key);
        CHECK(show.scene.Graph().Find(expression) != nullptr);
    }
    SECTION("a button that's held")
    {
        std::string control;
        for (const graphview::Row& row : pane.Find(blend).rows)
        {
            if (control.empty() && row.isControlDrawn)
                control = row.id;
        }
        REQUIRE_FALSE(control.empty());
        pane.Press(pane.OnControl(blend, control, 0.5f));
        REQUIRE(pane.selected == graphview::NodeName{{}, blend});
        pane.PressKey(key);
        CHECK(show.scene.Graph().Find(blend) != nullptr);
    }
}

TEST_CASE("3D graph: a wire under an open preset browser isn't pointed at", "[graph3d][deleting]")
{
    test::NodeScene scene;
    const std::string preset = scene.Add(NodeType::MilkdropPreset);
    const std::string video = scene.Add(NodeType::VideoSource);
    scene.Node(video).x = 250.f; // under where it opens
    scene.Node("viewport").x = 800.f;
    model::Connect(scene.Graph(), video, "viewport", 0);
    const library::Library none;
    OpenShow show(scene);
    show.context.presetLibrary = &none;
    PaneIn3D pane(show, false);
    const ImVec2 pin = pane.OnPin(video);

    pane.MoveTo({pin.x + 24.f, pin.y + 3.f});
    CHECK(pane.artist.lit);
    show.context.browsers[preset].open = true;
    pane.Frames(3);
    CHECK_FALSE(pane.artist.lit);
}
