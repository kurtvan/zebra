// A node let go over a wire of the 3D graph (app/Graph3DWireDrops.hpp) goes in between: one that's
// dragged there, or a file from the Library. The same edits as on today's canvas, in groups too.

#include "app/MediaDrops.hpp"
#include "app/graph3d_bench.hpp"
#include "model/Groups.hpp"

#include <catch2/generators/catch_generators_all.hpp>

using namespace gv;
using model::NodeType;
using test::OpenShow;
using test::PaneIn3D;

namespace {

using Path = std::vector<std::string>;

const std::filesystem::path kShader =
    std::filesystem::path(GV_TEST_FIXTURES_DIR) / "isf/invert.fs"; // a picture in, and one out

/// A video wired to a Contrast, with another far below: in a group, or in the scene.
struct Patch {
    test::NodeScene scene{};
    std::string video{Add(NodeType::VideoSource, 0.f, 0.f)};
    std::string after{Add(NodeType::Contrast, 1100.f, 0.f)};
    std::string contrast{Add(NodeType::Contrast, 200.f, 900.f)};
    Path path{};

    explicit Patch(bool isInside)
    {
        scene.Node("viewport").x = 1600.f;
        model::Connect(scene.Graph(), video, after, 0);
        model::Connect(scene.Graph(), after, "viewport", 0);
        if (isInside)
            path = {model::GroupNodes(scene.Graph(), {video, after, contrast})};
    }

    auto Add(NodeType type, float x, float y) -> std::string
    {
        const std::string id = scene.Add(type);
        scene.Node(id).x = x;
        scene.Node(id).y = y;
        return id;
    }
};

struct WireDesk {
    Patch patch;
    OpenShow show{patch.scene};
    PaneIn3D pane{show};
    std::string before{};
    model::Document document{show.document};

    explicit WireDesk(bool isInside)
        : patch(isInside)
    {
        if (isInside)
            pane.OpenGroup(patch.path.front());
        before = show.File();
    }

    auto Level() const -> const model::Graph&
    {
        return *model::GraphInside(show.scene.performance.scenes[0].graph, patch.path);
    }

    /// Halfway along the wire from the video to the first Contrast.
    auto OnWire() const -> ImVec2
    {
        const ImVec2 from = pane.OnPin(patch.video);
        const ImVec2 to = pane.OnPin(patch.after, "in:0");
        return {(from.x + to.x) * 0.5f, (from.y + to.y) * 0.5f};
    }

    /// Drags the node by its title until its middle is there, and holds it.
    void CarryTo(const std::string& id, ImVec2 to)
    {
        const graphview::Node& node = pane.Find(id);
        const ImVec2 title = pane.On(node, TitleAt(node) + graphview::Vec3{4.f, 4.f, 0.f});
        const ImVec2 middle = pane.On(node, {});
        pane.Press(title);
        pane.MoveTo({title.x + to.x - middle.x, title.y + to.y - middle.y});
        pane.Frame();
    }

    /// The show file after `change` as today's canvas does it: to the whole show, then one edit.
    auto FileEditedIn2D(const std::function<void(model::Graph&)>& change) const -> std::string
    {
        model::Document in2D = document;
        model::Performance edited = in2D.Get();
        change(*model::GraphInside(edited.scenes[0].graph, patch.path));
        in2D.Edit(std::move(edited), "In 2D");
        return model::SerializePerformance(in2D.Get());
    }

    auto WiresOf(const std::string& id) const -> int
    {
        return static_cast<int>(std::ranges::count_if(Level().wires, [&](const model::Wire& wire) {
            return wire.fromNode == id || wire.toNode == id;
        }));
    }
};

} // namespace

TEST_CASE("3D graph: a node let go over a wire goes in between", "[graph3d][wire-drops]")
{
    const bool isInside = GENERATE(false, true);
    CAPTURE(isInside);
    WireDesk desk(isInside);
    const std::string& contrast = desk.patch.contrast;
    const model::Wire wire = *desk.Level().WireInto(desk.patch.after, 0);

    desk.CarryTo(contrast, desk.OnWire());
    REQUIRE(desk.pane.artist.lit);
    CHECK(desk.pane.artist.lit->pins.size() == 2);
    const graphview::Level& level =
        desk.pane.artist.graph.levels[static_cast<std::size_t>(desk.pane.artist.lit->level)];
    const graphview::Wire& lit = level.wires[static_cast<std::size_t>(desk.pane.artist.lit->wire)];
    CHECK(level.nodes[static_cast<std::size_t>(lit.to)].id == desk.patch.after);
    CHECK(desk.show.File() == desk.before); // not yet

    desk.pane.LetGo();
    desk.pane.Frame();
    CHECK_FALSE(desk.pane.artist.lit);
    const model::Node& node = *desk.Level().Find(contrast);
    CHECK(desk.show.File() == desk.FileEditedIn2D([&](model::Graph& graph) {
        const auto pins = model::FindInsertion(desk.document.Get().scenes[0].graph, desk.patch.path,
                                               contrast, wire);
        REQUIRE(pins);
        app::MoveAndWireIn(graph, {contrast, node.x, node.y}, {contrast, wire, *pins});
    }));
    CHECK(desk.WiresOf(contrast) == 2);
    CHECK(desk.show.context.edits.back().label == "Wire In Node");
    CHECK(desk.show.Steps() == 1);

    desk.show.Undo();
    CHECK(desk.show.File() == desk.before);
}

TEST_CASE("3D graph: a node over a wire is only moved with Cmd held, or if it doesn't fit",
          "[graph3d][wire-drops]")
{
    WireDesk desk(false);
    std::string carried = desk.patch.contrast;
    SECTION("Cmd")
    {
        ImGui::GetIO().AddKeyEvent(ImGuiMod_Super, true);
    }
    SECTION("its pins are taken")
    {
        desk.show.Edit([&](model::Graph& graph) {
            const std::string other = model::AddNode(graph, NodeType::VideoSource, 0.f, 1300.f);
            model::Connect(graph, other, desk.patch.contrast, 0);
        });
        desk.pane.Frames(2);
    }
    SECTION("it takes no picture")
    {
        desk.show.Edit([&](model::Graph& graph) {
            carried = model::AddNode(graph, NodeType::Lfo, 600.f, 900.f);
        });
        desk.pane.Frames(2);
    }
    const auto wires = desk.Level().wires;

    desk.CarryTo(carried, desk.OnWire());
    CHECK_FALSE(desk.pane.artist.lit);
    desk.pane.LetGo();
    ImGui::GetIO().AddKeyEvent(ImGuiMod_Super, false);
    desk.pane.Frame();
    CHECK(desk.Level().wires == wires);
    CHECK(desk.show.context.edits.back().label == "Move Node");
}

TEST_CASE("3D graph: a node that a group's own pin is wired to doesn't go on a wire",
          "[graph3d][wire-drops]")
{
    // The Contrast's wire leaves the group, whose inside has none for it.
    const bool comesIn = GENERATE(false, true);
    CAPTURE(comesIn);
    Patch patch(false);
    if (comesIn)
    {
        const std::string outside = patch.Add(NodeType::VideoSource, -400.f, 0.f);
        model::Connect(patch.scene.Graph(), outside, patch.contrast, 0);
    }
    else
    {
        const std::string outside = patch.Add(NodeType::Contrast, 1600.f, 500.f);
        model::Connect(patch.scene.Graph(), patch.contrast, outside, 0);
    }
    const std::string group =
        model::GroupNodes(patch.scene.Graph(), {patch.video, patch.after, patch.contrast});
    OpenShow show(patch.scene);
    PaneIn3D pane(show);
    pane.OpenGroup(group);
    const ImVec2 from = pane.OnPin(patch.video);
    const ImVec2 to = pane.OnPin(patch.after, "in:0");
    const graphview::Node& node = pane.Find(patch.contrast);
    const ImVec2 middle = pane.On(node, {});
    const ImVec2 title = pane.On(node, TitleAt(node) + graphview::Vec3{4.f, 4.f, 0.f});

    pane.Press(title);
    pane.MoveTo(
        {title.x + (from.x + to.x) * 0.5f - middle.x, title.y + (from.y + to.y) * 0.5f - middle.y});
    pane.Frame();
    CHECK(pane.artist.isCarrying);
    CHECK_FALSE(pane.artist.lit);
}

TEST_CASE("3D graph: a drag that starts on a node's own control carries nothing over a wire",
          "[graph3d][wire-drops]")
{
    test::NodeScene scene;
    const std::string video = scene.Add(NodeType::VideoSource);
    const std::string blend = scene.Add(NodeType::Blend); // has a list, and fits on the wire
    scene.Node(blend).x = 350.f;
    scene.Node(blend).y = 260.f;
    scene.Node("viewport").x = 750.f;
    model::Connect(scene.Graph(), video, "viewport", 0);
    OpenShow show(scene);
    PaneIn3D pane(show, false);
    const std::string before = show.File();

    std::string control;
    for (const graphview::Row& row : pane.Find(blend).rows)
    {
        if (control.empty() && row.isControlDrawn)
            control = row.id;
    }
    REQUIRE_FALSE(control.empty());
    const ImVec2 from = pane.OnPin(video);
    const ImVec2 to = pane.OnPin("viewport", "in:0");
    const ImVec2 onWire{(from.x + to.x) * 0.5f, (from.y + to.y) * 0.5f};

    pane.Press(pane.OnControl(blend, control, 0.5f));
    pane.MoveTo(onWire);
    CHECK_FALSE(pane.artist.isCarrying);
    CHECK_FALSE(pane.artist.lit);
    pane.LetGo();
    pane.Frame();
    CHECK(show.File() == before);

    // By its title it does go there.
    const graphview::Node& node = pane.Find(blend);
    pane.Press(pane.On(node, TitleAt(node) + graphview::Vec3{4.f, 4.f, 0.f}));
    pane.MoveTo({onWire.x - 60.f, onWire.y - 40.f}); // so its middle is on it
    CHECK(pane.artist.isCarrying);
    CHECK(pane.artist.lit);
}

TEST_CASE("3D graph: whether a node fits on a wire is looked at again when the scene changes",
          "[graph3d][wire-drops]")
{
    WireDesk desk(false);
    desk.CarryTo(desk.patch.contrast, desk.OnWire());
    REQUIRE(desk.pane.artist.lit);

    desk.show.Edit([&](model::Graph& graph) { // its picture now comes from elsewhere
        const std::string other = model::AddNode(graph, NodeType::VideoSource, 0.f, 1300.f);
        model::Connect(graph, other, desk.patch.contrast, 0);
    });
    desk.pane.Frames(2);
    CHECK_FALSE(desk.pane.artist.lit);
}

TEST_CASE("3D graph: a node taken back over open ground isn't wired in", "[graph3d][wire-drops]")
{
    WireDesk desk(false);
    desk.CarryTo(desk.patch.contrast, desk.OnWire());
    REQUIRE(desk.pane.artist.lit);

    desk.pane.MoveTo({desk.pane.origin.x + 300.f, desk.pane.origin.y + 700.f});
    CHECK_FALSE(desk.pane.artist.lit);
    desk.pane.LetGo();
    desk.pane.Frame();
    CHECK(desk.WiresOf(desk.patch.contrast) == 0);
    CHECK(desk.show.context.edits.back().label == "Move Node");
}

TEST_CASE("3D graph: a file from the Library goes on the wire it's let go over",
          "[graph3d][wire-drops]")
{
    const bool isInside = GENERATE(false, true);
    const bool justAdds = GENERATE(false, true);
    CAPTURE(isInside, justAdds);
    WireDesk desk(isInside);
    const model::Wire wire = *desk.Level().WireInto(desk.patch.after, 0);

    ImGui::GetIO().AddKeyEvent(ImGuiMod_Super, justAdds);
    desk.pane.DragFromLibrary(kShader, desk.OnWire());
    CHECK(desk.pane.artist.lit.has_value() != justAdds);
    CHECK(desk.show.File() == desk.before);
    desk.pane.LetGo();
    ImGui::GetIO().AddKeyEvent(ImGuiMod_Super, false);
    desk.pane.Frame();

    REQUIRE(desk.pane.selected);
    const std::string added = desk.pane.selected->node;
    const model::Node& node = *desk.Level().Find(added);
    CHECK(node.type == NodeType::IsfShader);
    CHECK(desk.WiresOf(added) == (justAdds ? 0 : 2));
    CHECK(desk.show.File() == desk.FileEditedIn2D([&](model::Graph& graph) {
        app::AddDroppedFiles(graph, {kShader}, node.x, node.y);
        if (!justAdds)
            model::InsertOnWire(graph, added, wire, {0, 0});
    }));
    CHECK(desk.show.context.edits.back().label == "Drop File");
    CHECK(desk.show.Steps() == 1);

    desk.show.Undo();
    CHECK(desk.show.File() == desk.before);
}
