// Colours on the blocks of the 3D graph: a click on a swatch opens the picker beside its block, and
// one on its row, or a wire let go there, opens the colour up to the settings it's made of.

#include "app/graph3d_bench.hpp"
#include "app/nodes/ColourPicker.hpp"
#include "graphview/FaceWords.hpp"
#include "model/Groups.hpp"
#include "model/nodes/NodeColours.hpp"

#include <catch2/generators/catch_generators_all.hpp>

#include <algorithm>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

using namespace gv;
using graphview::NodeName;
using model::NodeType;
using test::OpenShow;
using test::PaneIn3D;

namespace {

constexpr const char* kColour = "fold:Colour";

/// A Light, clear of the Viewport, and an LFO beside it.
struct LitDesk {
    test::NodeScene scene{};
    std::string light{scene.Add(NodeType::Light)};
    std::string lfo{scene.Add(NodeType::Lfo)};

    LitDesk()
    {
        scene.Node(light).x = 420.f;
        scene.Node(lfo).x = -300.f;
    }

    void WireGreen()
    {
        const model::Node& to = scene.Node(light);
        const int green = model::ParamInput(to, model::ParamIndex(to, "green"));
        REQUIRE(model::Connect(scene.Graph(), lfo, light, green));
    }
};

auto ColourOf(const model::Node& node, const char* name = "colour") -> model::Rgb
{
    return ReadColour(node, *model::FindColour(node, name));
}

/// On a colour's name.
auto OnName(const PaneIn3D& pane, const std::string& node) -> ImVec2
{
    const graphview::Node& on = pane.Find(node);
    const int row = PaneIn3D::RowOf(on, kColour);
    const graphview::Rect name = FrameOf(on, row, false);
    return pane.On(on, {name.left + 20.f, (name.bottom + name.top) * 0.5f, on.half.z});
}

auto RowOf(const PaneIn3D& pane, const std::string& node, const std::string& row)
    -> const graphview::Row&
{
    const graphview::Node& on = pane.Find(node);
    return on.rows[static_cast<std::size_t>(PaneIn3D::RowOf(on, row))];
}

auto HasRow(const PaneIn3D& pane, const std::string& node, const std::string& row) -> bool
{
    return std::ranges::count(pane.Find(node).rows, row, &graphview::Row::id) == 1;
}

/// The open picker, on the screen. Nullopt: it's closed.
auto PickerIn(const PaneIn3D& pane) -> std::optional<ImRect>
{
    const auto& popups = ImGui::GetCurrentContext()->OpenPopupStack;
    if (popups.empty() || popups.back().Window == nullptr)
        return std::nullopt;

    REQUIRE(pane.show.context.colourPicker.size.x > 0.f);
    return popups.back().Window->Rect();
}

/// In its square, this far from the picker's corner.
auto InSquare(const PaneIn3D& pane, ImVec2 off) -> ImVec2
{
    const std::optional<ImRect> picker = PickerIn(pane);
    REQUIRE(picker);
    return {picker->Min.x + off.x, picker->Min.y + off.y};
}

auto BlockIn(const PaneIn3D& pane, const std::string& id) -> ImRect
{
    const graphview::Node& node = pane.Find(id);
    const graphview::Vec3 half = node.half;
    return {pane.On(node, {-half.x, half.y, half.z}), pane.On(node, {half.x, -half.y, half.z})};
}

} // namespace

TEST_CASE("3D graph: a click on a colour's swatch opens the picker, and one drag is one undo step",
          "[graph3d][colours]")
{
    LitDesk desk;
    const bool isInGroup = GENERATE(false, true);
    const std::string group =
        isInGroup ? model::GroupNodes(desk.scene.Graph(), {desk.light}) : std::string();
    OpenShow show(desk.scene);
    PaneIn3D pane(show, false);
    if (isInGroup)
        pane.OpenGroup(group);
    const NodeName name{isInGroup ? std::vector{group} : std::vector<std::string>{}, desk.light};
    pane.ZoomTo(name, kColour, 1.f);
    const std::string before = show.File();
    const auto findLight = [&] {
        const model::Graph& graph = show.document.Get().scenes[0].graph;
        return *model::GraphInside(graph, name.path)->Find(desk.light);
    };

    pane.Click(pane.OnControl(desk.light, kColour, 0.5f));
    pane.Frame();
    REQUIRE(PickerIn(pane));
    CHECK(show.context.colourPicker.colour == "colour");
    CHECK_FALSE(RowOf(pane, desk.light, kColour).isOn); // it isn't opened up as well
    CHECK(show.File() == before);

    pane.Press(InSquare(pane, {60.f, 60.f}));
    pane.MoveTo(InSquare(pane, {120.f, 80.f}));
    const model::Rgb during = ColourOf(findLight());
    pane.MoveTo(InSquare(pane, {180.f, 100.f}));
    pane.LetGo();
    const model::Rgb after = ColourOf(findLight());
    CHECK_FALSE(during == after);
    CHECK(show.Steps() == 1);
    const graphview::Vec3 shown = RowOf(pane, desk.light, kColour).colour;
    CHECK((shown.x == after.red && shown.y == after.green && shown.z == after.blue));

    show.Undo();
    CHECK(show.File() == before);
}

TEST_CASE("3D graph: a click on a colour's name opens it up, and another closes it",
          "[graph3d][colours]")
{
    LitDesk desk;
    desk.scene.Node(desk.scene.Add(NodeType::Lfo)).y = 2000.f; // something to zoom out to
    OpenShow show(desk.scene);
    PaneIn3D pane(show, false);
    const float scale = GENERATE(1.f, 0.38f); // the smaller is too small for its own control
    pane.ZoomTo({.node = desk.light}, kColour, scale);
    REQUIRE(RowOf(pane, desk.light, kColour).isControlDrawn == (scale == 1.f));
    const std::string before = show.File();

    pane.Click(OnName(pane, desk.light));
    pane.Frame();
    CHECK(RowOf(pane, desk.light, kColour).isOn);
    for (const char* part : {"set:red", "set:green", "set:blue"})
        CHECK(HasRow(pane, desk.light, part));
    CHECK_FALSE(PickerIn(pane));

    pane.Frames(30); // else the next click is a double one
    pane.Click(OnName(pane, desk.light));
    pane.Frame();
    CHECK_FALSE(HasRow(pane, desk.light, "set:red"));
    CHECK(show.File() == before);
    CHECK(show.Steps() == 0);
}

TEST_CASE("3D graph: every colour of every type is a row, with all of its name",
          "[graph3d][colours]")
{
    const auto type = static_cast<NodeType>(GENERATE(range(0, model::kNodeTypeCount)));
    test::NodeScene scene;
    const std::string id = type == NodeType::Viewport ? "viewport" : scene.Add(type);
    OpenShow show(scene);
    show.context.everyFoldOpen = true;
    PaneIn3D pane(show, false);
    const graphview::Node& node = pane.Find(id);
    const std::vector<graphview::FaceWords> words = WordsOn(pane.artist.graph, node);

    for (const model::NodeColour& colour : ColoursOf(scene.Node(id)))
    {
        INFO(model::Def(type).displayName << ", " << colour.label);
        if (colour.inList < 0) // the ramp's are its own control's
            CHECK(std::ranges::count(words, "+ " + colour.label, &graphview::FaceWords::text) == 1);
    }
    for (const graphview::Row& row : node.rows)
        CHECK_FALSE(row.isPartOfColour); // no slider is out of its colour
}

TEST_CASE("3D graph: a wire let go on a colour opens it up, on its name and its swatch",
          "[graph3d][colours]")
{
    LitDesk desk;
    OpenShow show(desk.scene);
    PaneIn3D pane(show, false);
    const bool isOnSwatch = GENERATE(false, true);
    const ImVec2 to =
        isOnSwatch ? pane.OnControl(desk.light, kColour, 0.5f) : OnName(pane, desk.light);

    pane.Press(pane.OnPin(desk.lfo));
    pane.MoveTo(to);
    pane.Frame();
    CHECK(pane.artist.wireWords == "Let go to open Colour.");
    pane.LetGo();
    pane.Frame();
    CHECK(RowOf(pane, desk.light, kColour).isOn);
    CHECK_FALSE(PickerIn(pane));
    CHECK(show.document.Get().scenes[0].graph.wires.empty());

    // Now there are pins to wire.
    pane.Press(pane.OnPin(desk.lfo));
    pane.MoveTo(pane.OnPin(desk.light, "set:green"));
    pane.LetGo();
    pane.Frame();
    CHECK(show.document.Get().scenes[0].graph.wires.size() == 1);
}

TEST_CASE("3D graph: the picker opens beside its block, and in the pane", "[graph3d][colours]")
{
    LitDesk desk;
    const std::string field = desk.scene.Add(NodeType::DrawField);
    desk.scene.Node(field).x = 900.f;
    OpenShow show(desk.scene);
    PaneIn3D pane(show, false);
    pane.origin = {120.f, 60.f};
    pane.size = {1000.f, 700.f};
    pane.Frames(2);
    const auto [id, row, share] =
        GENERATE_COPY(std::tuple{desk.light, kColour, 0.5f}, std::tuple{field, "##ramp", 0.05f});
    const auto [across, down] =
        GENERATE(std::pair{0.f, 0.f}, std::pair{330.f, 0.f}, std::pair{-330.f, 0.f},
                 std::pair{0.f, 320.f}, std::pair{0.f, -320.f});
    CAPTURE(id, across, down);
    pane.ZoomTo({.node = id}, row, 1.f);
    const ImVec2 middle{pane.origin.x + 500.f, pane.origin.y + 350.f};
    pane.Scroll(middle, {middle.x + across, middle.y + down});

    pane.Click(pane.OnControl(id, row, share));
    pane.Frames(2);
    const std::optional<ImRect> picker = PickerIn(pane);
    REQUIRE(picker);
    CHECK_FALSE(picker->Overlaps(BlockIn(pane, id)));
    CHECK(ImRect(pane.origin, {pane.origin.x + pane.size.x, pane.origin.y + pane.size.y})
              .Contains(*picker));
}

TEST_CASE("3D graph: with its sliders hidden a block has no colour rows, but the pin of a wire",
          "[graph3d][colours]")
{
    LitDesk desk;
    desk.WireGreen();
    OpenShow show(desk.scene);
    PaneIn3D pane(show, GENERATE(true, false));
    CHECK_FALSE(RowOf(pane, desk.light, kColour).isHidden);
    CHECK_FALSE(RowOf(pane, desk.light, "set:green").isHidden);

    pane.hidesSliders = true;
    pane.Frames(2);
    CHECK(RowOf(pane, desk.light, kColour).isHidden);
    CHECK_FALSE(RowOf(pane, desk.light, kColour).isControlDrawn);
    CHECK(pane.PinOf(desk.light, "set:green").isInput);
}
