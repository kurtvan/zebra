// Sliders in the 3D graph change the show (app/Graph3DEdits.hpp, Graph3DTyping.hpp), held against
// the same drags on today's nodes: the same show file, byte for byte, and one undo step each.

#include "app/Graph3DEdits.hpp"
#include "app/ReadSceneBlocks.hpp"
#include "app/graph3d_bench.hpp"
#include "model/Groups.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/generators/catch_generators_all.hpp>

using namespace gv;
using Catch::Approx;
using graphview::BlockRow;
using graphview::SliderName;
using model::NodeType;
using test::NodeIn2D;
using test::OpenShow;
using test::PaneIn3D;

namespace {

/// The sliders on `node`'s block that can be slid, with the amounts under them, top to bottom.
auto SlidersOn(OpenShow& show, const std::string& node) -> std::vector<SliderName>
{
    std::vector<SliderName> sliders;
    const graphview::SceneBlocks scene = app::ReadSceneBlocks(show.context);
    for (const BlockRow& row : FindBlock(scene.levels.front(), node)->rows)
    {
        const bool isWired = row.pin && row.pin->wires > 0;
        const bool isWiresNumber = isWired && row.setting && !row.setting->amount;
        if (row.kind != BlockRow::Kind::Slider || isWiresNumber)
            continue;

        sliders.push_back({{{}, node}, row.id, false});
        if (row.setting->amount)
            sliders.push_back({{{}, node}, row.id, true});
    }
    return sliders;
}

/// Drags the `index`th slider in both graphs, and holds the two shows against each other.
void DragInBoth(NodeIn2D& today, OpenShow& show, std::size_t index, float from, float to)
{
    today.Frame();
    const std::vector<SliderName> sliders = SlidersOn(show, today.node);
    REQUIRE(sliders.size() == today.sliders.size());
    CAPTURE(today.node, sliders[index].row, sliders[index].isAmount, to);

    const std::string before = show.File();
    const int steps = show.Steps();
    const float share = today.ShareAt(index, today.At(index, to));
    today.Drag(today.At(index, from), today.At(index, to));
    app::CarryOut({graphview::SlideWish{sliders[index], share}, graphview::EndDrag{}},
                  show.context);
    CHECK(show.File() == today.show.File());

    const bool isChanged = show.File() != before;
    CHECK(show.Steps() == steps + (isChanged ? 1 : 0));
    CHECK(show.Steps() == today.show.Steps());
    if (isChanged)
    {
        CHECK(show.document.UndoLabel() == today.show.document.UndoLabel());
        model::Document undone = show.document;
        undone.Undo();
        CHECK(model::SerializePerformance(undone.Get()) == before);
    }
}

/// Every slider of `node` to its low end, partway and its high end.
void DragEverySlider(const test::NodeScene& scene, const std::string& node)
{
    OpenShow show2D(scene);
    OpenShow show3D(scene);
    show2D.context.everyFoldOpen = show3D.context.everyFoldOpen = true; // the folded ones too
    NodeIn2D today{show2D, node};
    today.Frame();
    const std::size_t count = SlidersOn(show3D, node).size();
    for (std::size_t index = 0; index < count; ++index)
    {
        DragInBoth(today, show3D, index, 0.5f, -2.f);
        DragInBoth(today, show3D, index, 0.7f, 0.37f);
        DragInBoth(today, show3D, index, 0.7f, 3.f);
    }
}

/// An LFO's rate and an opacity it moves.
struct Wired {
    test::NodeScene scene{};
    std::string lfo{scene.Add(NodeType::Lfo)};
    std::string opacity{scene.Add(NodeType::Opacity)};

    Wired()
    {
        scene.Node(opacity).x = 400.f;
        const model::Node& node = scene.Node(opacity);
        model::Connect(scene.Graph(), lfo, opacity, model::ParamInput(node, 0));
    }
};

auto OpacityIn(const OpenShow& show, const std::string& node) -> float
{
    return model::ParamsOf<model::OpacityParams>(*show.document.Get().scenes[0].graph.Find(node))
        .opacity;
}

} // namespace

TEST_CASE("3D graph edits: every slider of every node type goes where today's does", "[graph3d]")
{
    const int type = GENERATE(Catch::Generators::range(0, model::kNodeTypeCount));
    test::NodeScene scene;
    const std::string node = scene.Add(static_cast<NodeType>(type));
    DragEverySlider(scene, node);
}

TEST_CASE("3D graph edits: wired sliders and their amounts go where today's do", "[graph3d]")
{
    const int type = GENERATE(Catch::Generators::range(0, model::kNodeTypeCount));
    test::NodeScene scene;
    const std::string lfo = scene.Add(NodeType::Lfo);
    const std::string id = scene.Add(static_cast<NodeType>(type));
    const model::Node node = scene.Node(id);
    for (int param = 0; param < static_cast<int>(model::ParamsFor(node).size()); ++param)
    {
        const int input = model::ParamInput(node, param);
        REQUIRE(model::ConnectErrors(scene.Graph(), lfo, id, input).empty());
        model::Connect(scene.Graph(), lfo, id, input);
    }

    DragEverySlider(scene, id);
}

TEST_CASE("3D graph edits: a slider dragged in the pane is live, and one undo step", "[graph3d]")
{
    Wired wired;
    OpenShow show(wired.scene);
    const std::string before = show.File();
    PaneIn3D pane(show);

    pane.Press(pane.OnSlider(wired.opacity, "set:opacity", 0.1f));
    CHECK(show.Steps() == 0); // it was only clicked, so far
    const float below = pane.OnSlider(wired.opacity, "set:opacity", 0.1f).y; // its preview
    for (const float share : {0.2f, 0.3f, 0.5f, 0.75f})
    {
        // Its wire moves it meanwhile.
        show.context.signals[wired.lfo] = share;
        pane.MoveTo(pane.OnSlider(wired.opacity, "set:opacity", share));
        CHECK(OpacityIn(show, wired.opacity) == Approx(share).margin(0.011));
        CHECK(pane.SettingOf(wired.opacity, "set:opacity").value ==
              OpacityIn(show, wired.opacity)); // on the screen in the same frame
        CHECK(pane.OnSlider(wired.opacity, "set:opacity", share).y == below);
    }
    pane.LetGo();
    CHECK(show.Steps() == 1);

    pane.Drag(pane.OnSlider(wired.opacity, "set:opacity", 0.3f),
              pane.OnSlider(wired.opacity, "set:opacity", 0.5f));
    CHECK(show.Steps() == 2); // the next drag is another
    pane.Drag(pane.OnSlider(wired.opacity, "set:opacity", 0.9f, true),
              pane.OnSlider(wired.opacity, "set:opacity", 0.75f, true));
    CHECK(show.document.UndoLabel() == "Change Amount");
    CHECK(show.scene.Node(wired.opacity).depths.at("opacity") == Approx(0.5f).margin(0.011));
    for (int step = 0; step < 3; ++step)
        show.Undo();
    CHECK(show.File() == before);
}

TEST_CASE("3D graph edits: undo during a slider drag, as in today's graph", "[graph3d]")
{
    Wired wired;
    OpenShow show2D(wired.scene);
    OpenShow show(wired.scene);
    const std::string before = show.File();
    const auto dragUndoAndHold = [&](OpenShow& on, auto& graph, ImVec2 from, ImVec2 to) {
        test::PointAt(from);
        graph.Frame();
        test::HoldButton(true);
        graph.Frame();
        test::PointAt(to);
        graph.Frame();
        REQUIRE(on.Steps() == 1);
        on.Undo();
        CHECK(on.File() == before);
        graph.Frame();
        CHECK(on.File() != before); // the hand still has it
        graph.Frame();
        CHECK(on.Steps() == 1);
        test::HoldButton(false);
        graph.Frame();
        on.Undo();
        graph.Frame();
        CHECK(on.File() == before);
    };

    {
        NodeIn2D today{show2D, wired.opacity};
        today.Frame();
        dragUndoAndHold(show2D, today, today.At(0, 0.1f), today.At(0, 0.5f));
    }
    PaneIn3D pane(show);
    dragUndoAndHold(show, pane, pane.OnSlider(wired.opacity, "set:opacity", 0.1f),
                    pane.OnSlider(wired.opacity, "set:opacity", 0.5f));
}

TEST_CASE("3D graph edits: a slider drag ends cleanly when its node or scene goes", "[graph3d]")
{
    Wired wired;
    OpenShow show(wired.scene);
    PaneIn3D pane(show);
    const ImVec2 at = pane.OnSlider(wired.opacity, "set:opacity", 0.1f);
    const ImVec2 further = pane.OnSlider(wired.opacity, "set:opacity", 0.8f);
    pane.Press(at);
    pane.MoveTo(pane.OnSlider(wired.opacity, "set:opacity", 0.5f));
    const int ended = show.context.endedEdits;

    const bool isDeleted = GENERATE(true, false);
    if (isDeleted)
        show.Edit([&](model::Graph& graph) { model::RemoveNode(graph, wired.opacity); });
    else
        pane.scene = "another";
    pane.Frame();
    CHECK(show.context.endedEdits == ended + 1);

    const std::string left = show.File();
    pane.scene = "scene";
    pane.MoveTo(further);
    pane.LetGo();
    pane.Frames(2);
    CHECK(show.File() == left);
    CHECK(show.context.endedEdits == ended + 1);
}

TEST_CASE("3D graph edits: a click on a slider is for typing its number", "[graph3d]")
{
    Wired wired;
    const bool clicksAway = GENERATE(false, true);
    const auto [typed, isAmount] = GENERATE(table<const char*, bool>(
        {{"0.4", false}, {"40", false}, {"0,25", true}, {"-9", true}, {"lots", false}}));
    CAPTURE(typed, isAmount, clicksAway);

    OpenShow show2D(wired.scene);
    NodeIn2D today{show2D, wired.opacity};
    today.Frame();
    const ImVec2 slider = today.At(isAmount ? 1 : 0, 0.3f);
    today.Drag(slider, slider);
    const auto type = [&](auto& graph, const char* number) {
        graph.Frame();
        graph.Frame();
        CHECK(ImGui::GetIO().WantTextInput);
        ImGui::GetIO().AddInputCharactersUTF8(number);
        graph.Frame();
        if (clicksAway)
        {
            graph.Drag({22.f, 780.f}, {22.f, 780.f});
        }
        else
        {
            ImGui::GetIO().AddKeyEvent(ImGuiKey_Enter, true);
            graph.Frame();
            ImGui::GetIO().AddKeyEvent(ImGuiKey_Enter, false);
        }
        graph.Frame();
        graph.Frame();
        CHECK_FALSE(ImGui::GetIO().WantTextInput);
    };
    type(today, typed);
    today.Drag(slider, slider);
    type(today, "0.6");

    OpenShow show(wired.scene);
    PaneIn3D pane(show);
    const ImVec2 at = pane.OnSlider(wired.opacity, "set:opacity", 0.3f, isAmount);
    pane.Drag(at, at);
    type(pane, typed);
    CHECK_FALSE(pane.artist.isTyping);
    pane.Drag(at, at);
    type(pane, "0.6");
    CHECK(show.File() == show2D.File());
    CHECK(show.Steps() == show2D.Steps());
}

TEST_CASE("3D graph edits: a number that's typed but not confirmed changes nothing", "[graph3d]")
{
    Wired wired;
    OpenShow show(wired.scene);
    const std::string before = show.File();
    PaneIn3D pane(show);
    const ImVec2 at = pane.OnSlider(wired.opacity, "set:opacity", 0.3f);
    pane.Drag(at, at);
    pane.Frames(2);
    ImGui::GetIO().AddInputCharactersUTF8("0.4");
    pane.Frame();
    ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, true);
    pane.Frames(2);
    ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, false);
    pane.Frames(2);
    CHECK(show.File() == before);
    CHECK_FALSE(ImGui::GetIO().WantTextInput);

    // Its node can go while it's typed into.
    pane.Drag(at, at);
    pane.Frames(2);
    REQUIRE(ImGui::GetIO().WantTextInput);
    show.Edit([&](model::Graph& graph) { model::RemoveNode(graph, wired.opacity); });
    pane.Frames(3);
    CHECK_FALSE(ImGui::GetIO().WantTextInput);
}

TEST_CASE("3D graph edits: sliders in groups in groups", "[graph3d]")
{
    Wired wired;
    const std::string second = wired.scene.Add(NodeType::Opacity);
    const std::string inner = model::GroupNodes(wired.scene.Graph(), {second, wired.opacity});
    const std::string outer = model::GroupNodes(wired.scene.Graph(), {inner});
    OpenShow show(wired.scene);
    const std::string before = show.File();
    const std::vector<std::string> path{outer, inner};
    const auto slide = [&](const std::string& node, float share) {
        app::CarryOut({graphview::SlideWish{{{path, node}, "set:opacity", false}, share}},
                      show.context);
    };

    slide(wired.opacity, 0.9f);
    slide(wired.opacity, 0.5f);
    slide(second, 0.25f);
    model::Document same(wired.scene.performance, {});
    const auto set = [&](model::Graph& graph) {
        model::Graph& inside = *model::GraphInside(graph, path);
        model::ParamsOf<model::OpacityParams>(*inside.Find(wired.opacity)).opacity = 0.5f;
        model::ParamsOf<model::OpacityParams>(*inside.Find(second)).opacity = 0.25f;
    };
    REQUIRE(model::TryEditGraph(same, 0, set, "").empty());
    CHECK(show.File() == model::SerializePerformance(same.Get()));
    CHECK(show.Steps() == 2); // one for each slider
    show.Undo();
    show.Undo();
    CHECK(show.File() == before);

    // One that's gone by the time it's asked for is left alone.
    for (const std::vector<std::string>& gone :
         {std::vector<std::string>{outer, "gone"}, {"gone", inner}, {outer, inner, second}})
    {
        const graphview::SlideWish slide{{{gone, wired.opacity}, "set:opacity", false}, 0.5f};
        CHECK_FALSE(app::CarryOut({slide}, show.context).isChanged);
    }
    CHECK(show.Steps() == 0);
}

TEST_CASE("3D graph edits: Esc lets go of a slider, and a menu does too", "[graph3d]")
{
    Wired wired;
    OpenShow show(wired.scene);
    PaneIn3D pane(show);
    const bool isEsc = GENERATE(true, false);
    pane.Press(pane.OnSlider(wired.opacity, "set:opacity", 0.1f));
    pane.MoveTo(pane.OnSlider(wired.opacity, "set:opacity", 0.5f));
    const std::string slid = show.File();
    const int ended = show.context.endedEdits;

    if (isEsc)
        ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, true);
    else
        pane.opensMenu = true;
    pane.Frame();
    CHECK(show.context.endedEdits == ended + 1);
    ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, false);
    pane.MoveTo(pane.OnSlider(wired.opacity, "set:opacity", 0.9f));
    pane.LetGo();
    pane.Frames(2);
    CHECK(show.File() == slid);
}
