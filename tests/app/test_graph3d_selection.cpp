// Selecting in the 3D graph: a click marks a node for the Node settings pane, and one selected
// elsewhere is marked and shown. And the nodes that pane draws, also deep in groups, with the edits
// they make there (app/LevelEditor.hpp).

#include "app/LevelEditor.hpp"
#include "app/graph3d_several_desk.hpp"
#include "model/Groups.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/generators/catch_generators_all.hpp>

using namespace gv;
using Catch::Approx;
using graphview::NodeName;
using model::NodeType;
using test::OpenShow;
using test::PaneIn3D;

namespace {

/// A node in a group in a group, between two LFOs.
struct Nested {
    test::NodeScene scene{};
    std::string lfo{Add(NodeType::Lfo, 0.f)};
    std::string deep;
    std::string other{Add(NodeType::Lfo, 900.f)};
    std::string inner{};
    std::string outer{};

    explicit Nested(NodeType type = NodeType::Lfo)
        : deep(Add(type, 300.f))
    {
        scene.Node("viewport").x = 1300.f;
        inner = model::GroupNodes(scene.Graph(), {deep});
        outer = model::GroupNodes(scene.Graph(), {inner});
    }

    auto Add(NodeType type, float x) -> std::string
    {
        const std::string id = scene.Add(type);
        scene.Node(id).preview = false; // a picture would fill its face
        scene.Node(id).x = x;
        return id;
    }

    auto Deep() const -> NodeName
    {
        return {.path = {outer, inner}, .node = deep};
    }
};

auto OnTitle(const PaneIn3D& pane, const std::string& id) -> ImVec2
{
    const graphview::Node& node = pane.Find(id);
    return pane.On(node, TitleAt(node) + graphview::Vec3{4.f, 4.f, 0.f});
}

/// Into the group and its flight there.
void Open(PaneIn3D& pane, const std::string& group)
{
    const ImVec2 at = OnTitle(pane, group);
    for (int click = 0; click < 2; ++click)
    {
        pane.Press(at);
        pane.LetGo();
    }
    pane.Frames(30);
}

} // namespace

TEST_CASE("a click on a node selects it", "[graph3d][selection]")
{
    const Nested nested;
    OpenShow show(nested.scene);
    PaneIn3D pane(show);
    const std::string before = show.File();
    CHECK_FALSE(pane.selected);

    pane.Press(OnTitle(pane, nested.lfo));
    CHECK(pane.selected == NodeName{.node = nested.lfo});
    pane.LetGo();
    CHECK(pane.artist.picked == pane.selected);

    // One of its sliders' knobs is on it too, and so is a click with a slip.
    const ImVec2 slider = pane.OnSlider(nested.other, "set:phase", 0.5f);
    pane.Drag(slider, {slider.x + 3.f, slider.y + 2.f});
    CHECK(pane.selected == NodeName{.node = nested.other});

    // A pin isn't: a wire is started from it, and what's selected stays.
    pane.Press(pane.OnPin(nested.lfo));
    pane.LetGo();
    CHECK(pane.selected == NodeName{.node = nested.other});

    // Nor does moving about let go of it. A click on nothing does.
    const ImVec2 nothing{pane.origin.x + 4.f, pane.origin.y + pane.size.y - 4.f};
    const graphview::Look look = pane.artist.view.Now();
    pane.SpaceDrag(nothing, {nothing.x + 40.f, nothing.y - 30.f});
    CHECK_FALSE(pane.artist.view.Now().at == look.at);
    CHECK(pane.selected == NodeName{.node = nested.other});
    CHECK(pane.artist.picked == pane.selected);

    pane.Press(nothing);
    pane.LetGo();
    CHECK_FALSE(pane.selected);
    CHECK_FALSE(pane.artist.picked);
    CHECK(show.File() == before);
    CHECK(show.Steps() == 0);
}

TEST_CASE("a node in a group in a group is selected by its groups", "[graph3d][selection]")
{
    const Nested nested;
    OpenShow show(nested.scene);
    PaneIn3D pane(show);

    Open(pane, nested.outer);
    Open(pane, nested.inner);
    pane.Press(OnTitle(pane, nested.deep));
    pane.LetGo();

    CHECK(pane.selected == nested.Deep());
    CHECK(pane.artist.picked == nested.Deep());
}

TEST_CASE("a click on what comes into a group selects the group", "[graph3d][selection]")
{
    test::NodeScene scene;
    const std::string from = scene.Add(NodeType::Lfo);
    const std::string into = scene.Add(NodeType::Lfo);
    const model::Node& node = scene.Node(into);
    const int phase = model::ParamInput(node, model::ParamIndex(node, "phase"));
    scene.Node(into).x = 400.f;
    REQUIRE(model::Connect(scene.Graph(), from, into, phase));
    const std::string group = model::GroupNodes(scene.Graph(), {into});

    OpenShow show(scene);
    PaneIn3D pane(show);
    Open(pane, group);
    pane.Press(OnTitle(pane, into));
    pane.LetGo();
    REQUIRE(pane.selected == NodeName{.path = {group}, .node = into});

    pane.Press(OnTitle(pane, graphview::kInputsNode));
    pane.LetGo();
    CHECK(pane.selected == NodeName{.node = group});
}

TEST_CASE("a node selected elsewhere is marked, and brought to the middle", "[graph3d][selection]")
{
    const Nested nested;
    OpenShow show(nested.scene);
    PaneIn3D pane(show);
    const bool startsInGroup = GENERATE(false, true);
    const std::string wanted = GENERATE_COPY(nested.other, nested.outer);
    CAPTURE(startsInGroup, wanted);
    if (startsInGroup)
        Open(pane, nested.outer);

    pane.selected = NodeName{.node = wanted};
    pane.Frame();
    CHECK(pane.artist.picked == pane.selected);

    pane.showsSelected = true;
    pane.Frames(30);
    REQUIRE(pane.PlacedHere().level == 0); // also a group: it stays closed
    const ImVec2 middle = pane.On(pane.Find(wanted), {});
    CHECK(middle.x == Approx(pane.origin.x + pane.size.x * 0.5f).margin(1.f));
    CHECK(middle.y == Approx(pane.origin.y + pane.size.y * 0.5f).margin(1.f));

    // Gone, it's marked no more. Nobody clicked, so the app still knows it: an undo brings it back.
    show.Edit([&](model::Graph& graph) { model::RemoveNode(graph, wanted); });
    pane.Frame();
    CHECK_FALSE(pane.artist.picked);
    show.Undo();
    pane.Frame();
    CHECK(pane.artist.picked == NodeName{.node = wanted});
}

TEST_CASE("controls of a node deep in groups edit the show there", "[graph3d][selection]")
{
    const auto type = static_cast<NodeType>(GENERATE(range(0, model::kNodeTypeCount)));
    if (type == NodeType::Viewport || type == NodeType::Group)
        return;

    const Nested nested(type);
    OpenShow show(nested.scene);
    CAPTURE(model::Def(type).jsonName);
    const std::vector<std::string> path{nested.outer, nested.inner};
    app::SceneNodes nodes(show.context);

    const bool isThere =
        nodes.With(nested.Deep(), [&](const model::Node& node, app::NodeContext& context) {
            for (const app::Control& control : app::NodeControls(node, context))
            {
                const bool isSetting = control.kind == app::Control::Kind::Checkbox ||
                                       control.kind == app::Control::Kind::Choice ||
                                       control.kind == app::Control::Kind::Slider;
                if (!isSetting)
                    continue;

                CAPTURE(control.id, control.undo);
                const std::string before = show.File();
                const int steps = show.Steps();
                const double other = control.get(node) == control.min ? control.max : control.min;
                const auto change = [&](model::Node& edited) { control.set(edited, other); };

                model::Document expected = show.document;
                const auto inPlace = [&](model::Graph& graph) {
                    change(*model::GraphInside(graph, path)->Find(nested.deep));
                };
                const auto refused = model::TryEditGraph(expected, 0, inPlace, "The same");

                if (control.kind == app::Control::Kind::Slider)
                    app::SetSlider(node, control, other, context);
                else
                    context.EditOnce(node, control.undo, change);
                context.EndEdit();

                CHECK(show.File() == model::SerializePerformance(expected.Get()));
                if (!refused.empty() || show.File() == before)
                    continue;

                CHECK(show.Steps() == steps + 1);
                show.Undo();
                CHECK(show.File() == before);
            }
        });
    CHECK(isThere);
    CHECK_FALSE(nodes.With({.path = path, .node = "gone"}, [](const auto&, auto&) { FAIL(); }));
    CHECK_FALSE(
        nodes.With({.path = {"gone"}, .node = nested.deep}, [](const auto&, auto&) { FAIL(); }));
}

TEST_CASE("3D graph: F shows what's selected, as in the 2D graph, and the Fit button all of it",
          "[graph3d][selection]")
{
    test::SeveralDesk desk(GENERATE(false, true));
    const auto middleOf = [&](const std::string& id) {
        return desk.pane.On(desk.pane.Find(id), {});
    };
    const ImVec2 middle{desk.pane.origin.x + desk.pane.size.x * 0.5f,
                        desk.pane.origin.y + desk.pane.size.y * 0.5f};
    const auto press = [&](bool withShift) {
        desk.pane.HoldKey(ImGuiMod_Shift, withShift);
        desk.pane.PressKey(ImGuiKey_F);
        desk.pane.HoldKey(ImGuiMod_Shift, false);
        desk.pane.Frames(40);
    };
    const float whole = desk.pane.ScaleOf(desk.pane.Find(desk.middle));
    const ImVec2 home = middleOf(desk.middle);

    desk.Select({desk.middle, desk.last});
    press(false);
    const float between = (middleOf(desk.middle).x + middleOf(desk.last).x) * 0.5f;
    CHECK(between == Catch::Approx(middle.x).margin(3.f));
    CHECK(desk.pane.ScaleOf(desk.pane.Find(desk.middle)) == Catch::Approx(whole).epsilon(0.02));

    press(true);
    CHECK(desk.pane.ScaleOf(desk.pane.Find(desk.middle)) > whole * 1.3f);
    CHECK(middleOf(desk.middle).x > desk.pane.origin.x);
    CHECK(desk.pane.allSelected.size() == 2);

    SECTION("the button")
    {
        desk.pane.showsAll = true;
    }
    SECTION("with nothing selected")
    {
        desk.pane.allSelected.clear();
        desk.pane.selected.reset();
        press(false);
    }
    desk.pane.Frames(40);
    CHECK(middleOf(desk.middle).x == Catch::Approx(home.x).margin(3.f));
    CHECK(desk.pane.ScaleOf(desk.pane.Find(desk.middle)) == Catch::Approx(whole).epsilon(0.02));
}
