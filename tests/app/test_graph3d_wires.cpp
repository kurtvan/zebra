// Wires dragged in the 3D graph change the show (app/Graph3DWires.hpp): the same edits as today's
// graph makes (app/WireEdits.hpp), one undo step each, and the same words when it can't be.

#include "app/BlockRows.hpp"
#include "app/Graph3DEdits.hpp"
#include "app/ReadSceneBlocks.hpp"
#include "app/graph3d_bench.hpp"
#include "graphview/LayOut.hpp"
#include "model/Groups.hpp"

#include <catch2/generators/catch_generators_all.hpp>

using namespace gv;
using model::NodeType;
using test::OpenShow;
using test::PaneIn3D;

namespace {

using Change = std::function<void(model::Graph&)>;

constexpr int kTryingPins = 60; // frames in which at least one pin is tried

/// An LFO, a noise and its octaves, drawn, with a Viewport: none of them wired yet.
struct Unwired {
    test::NodeScene scene{};
    std::string lfo{Add(NodeType::Lfo, 0.f, 260.f)};
    std::string noise{Add(NodeType::Noise, 0.f, 0.f)};
    std::string octaves{Add(NodeType::Octaves, 260.f, 0.f)};
    std::string draw{Add(NodeType::DrawField, 520.f, 0.f)};

    Unwired()
    {
        scene.Node("viewport").x = 780.f;
    }

    auto Add(NodeType type, float x, float y) -> std::string
    {
        const std::string id = scene.Add(type);
        scene.Node(id).x = x;
        scene.Node(id).y = y;
        return id;
    }

    void Wire()
    {
        model::Connect(scene.Graph(), noise, octaves, 0);
        model::Connect(scene.Graph(), octaves, draw, 0);
        model::Connect(scene.Graph(), draw, "viewport", 0);
    }

    /// The show file after `change`, made as today's graph makes it.
    auto FileAfter(const Change& change) const -> std::string
    {
        model::Document document(scene.performance, {});
        REQUIRE(model::TryEditGraph(document, 0, change, "").empty());
        return model::SerializePerformance(document.Get());
    }

    auto Setting(const std::string& node, int param) const -> int
    {
        return model::ParamInput(*scene.performance.scenes[0].graph.Find(node), param);
    }
};

/// `act` is one undo step called `label`, gives the file `wanted`, and undo brings the old back.
void CheckOneStep(OpenShow& show,
                  const std::string& wanted,
                  const char* label,
                  const std::function<void()>& act)
{
    const std::string before = show.File();
    const int steps = show.Steps();
    act();
    CHECK(show.File() == wanted);
    CHECK(show.Steps() == steps + 1);
    CHECK(show.document.UndoLabel() == label);
    CHECK(show.context.refused.empty());

    model::Document undone = show.document;
    undone.Undo();
    CHECK(model::SerializePerformance(undone.Get()) == before);
}

auto IsTipShown() -> bool
{
    const ImGuiWindow* tip = ImGui::FindWindowByName("##Tooltip_00");
    return tip != nullptr && tip->Active;
}

} // namespace

TEST_CASE("3D graph edits: a scene is wired from nodes that are there", "[graph3d]")
{
    Unwired patch;
    OpenShow show(patch.scene);
    PaneIn3D pane(show, GENERATE(false, true));
    const bool isBackwards = GENERATE(false, true);
    const std::vector<std::string> chain{patch.noise, patch.octaves, patch.draw, "viewport"};
    std::vector<Change> done;
    for (std::size_t i = 0; i + 1 < chain.size(); ++i)
    {
        done.push_back(
            [&, i](model::Graph& graph) { model::Connect(graph, chain[i], chain[i + 1], 0); });
        const std::string wanted = patch.FileAfter([&](model::Graph& graph) {
            for (const Change& change : done)
                change(graph);
        });
        const ImVec2 out = pane.OnPin(chain[i]);
        const ImVec2 in = pane.OnPin(chain[i + 1], "in:0");
        CheckOneStep(show, wanted, "Connect",
                     [&] { pane.Drag(isBackwards ? in : out, isBackwards ? out : in); });
    }
    CHECK_FALSE(pane.artist.wire);
    CHECK(pane.artist.graph.levels[0].wires.size() == 3); // on the screen in the same frame
}

TEST_CASE("3D graph edits: a wire is replaced, moved and unplugged", "[graph3d]")
{
    Unwired patch;
    patch.Wire();
    const std::string second = patch.Add(NodeType::Noise, 0.f, -200.f);
    const int scale = patch.Setting(patch.noise, 0);
    const int gain = patch.Setting(patch.octaves, 0);
    model::Connect(patch.scene.Graph(), patch.lfo, patch.noise, scale);
    const std::string scaleId =
        "set:" + std::string(model::ParamsFor(patch.scene.Node(patch.noise))[0].name);
    const std::string gainId =
        "set:" + std::string(model::ParamsFor(patch.scene.Node(patch.octaves))[0].name);
    OpenShow show(patch.scene);
    PaneIn3D pane(show, GENERATE(false, true));

    SECTION("replaced")
    {
        const std::string wanted = patch.FileAfter(
            [&](model::Graph& graph) { model::Connect(graph, second, patch.octaves, 0); });
        CheckOneStep(show, wanted, "Connect",
                     [&] { pane.Drag(pane.OnPin(second), pane.OnPin(patch.octaves, "in:0")); });
    }
    SECTION("moved")
    {
        const std::string wanted = patch.FileAfter([&](model::Graph& graph) {
            model::Disconnect(graph, patch.noise, scale, {});
            model::Connect(graph, patch.lfo, patch.octaves, gain);
        });
        CheckOneStep(show, wanted, "Move Wire", [&] {
            pane.Drag(pane.OnPin(patch.noise, scaleId), pane.OnPin(patch.octaves, gainId));
        });
    }
    SECTION("unplugged")
    {
        const std::string wanted = patch.FileAfter(
            [&](model::Graph& graph) { model::Disconnect(graph, patch.noise, scale, {}); });
        CheckOneStep(show, wanted, "Disconnect Wire", [&] {
            pane.Press(pane.OnPin(patch.noise, scaleId));
            CHECK(pane.artist.wireWords.empty()); // still in its pin
            pane.MoveTo({600.f, 800.f});
            pane.Frame(); // a tooltip shows from its second frame
            CHECK(pane.artist.wireWords == "Let go to disconnect.");
            CHECK(IsTipShown());
            pane.LetGo();
        });
    }
}

TEST_CASE("3D graph edits: wires that go nowhere new leave the show as it was", "[graph3d]")
{
    Unwired patch;
    patch.Wire();
    OpenShow show(patch.scene);
    const std::string before = show.File();
    PaneIn3D pane(show);
    const ImVec2 in = pane.OnPin(patch.octaves, "in:0");
    const ImVec2 out = pane.OnPin(patch.octaves);
    const ImVec2 nowhere{600.f, 800.f};
    pane.Drag(in, in);       // a click on its input
    pane.Drag(out, out);     // and on an output
    pane.Drag(out, nowhere); // a new wire, dropped
    pane.Press(in);          // there and back
    pane.MoveTo(nowhere);
    pane.MoveTo(in);
    pane.LetGo();
    pane.Press(in); // Esc
    pane.MoveTo(nowhere);
    ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, true);
    pane.Frame();
    ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, false);
    pane.LetGo();
    pane.Press(in); // a menu
    pane.MoveTo(nowhere);
    pane.opensMenu = true;
    pane.Frame();
    pane.LetGo();
    CHECK(show.File() == before);
    CHECK(show.Steps() == 0);
    CHECK(show.context.refused.empty());
}

TEST_CASE("3D graph edits: what a pin won't have is refused, in today's words", "[graph3d]")
{
    Unwired patch;
    patch.Wire();
    OpenShow show(patch.scene);
    const std::string before = show.File();
    PaneIn3D pane(show);
    struct Try {
        std::string from, fromPin, to, toPin, words;
    };
    const model::Graph& graph = patch.scene.Graph();
    const std::string kind =
        model::ConnectErrors(graph, patch.lfo, patch.draw, 0, {}, 0).at(0).message;
    const std::string loop =
        model::ConnectErrors(graph, patch.octaves, patch.octaves, 0, {}, 0).at(0).message;
    const std::string setting =
        "set:" + std::string(model::ParamsFor(patch.scene.Node(patch.noise))[0].name);
    const std::vector<Try> tries{
        {patch.lfo, "", patch.draw, "in:0", kind},
        {patch.draw, "in:0", patch.lfo, "",
         "Drop the wire on an input, or on empty canvas to "
         "disconnect it."},
        {patch.octaves, "", patch.octaves, "in:0", loop},
        {patch.lfo, "", patch.noise, "",
         "Both ends are outputs: wire an output (right) to an input (left)."},
        {patch.noise, setting, patch.octaves, "in:0",
         "Both ends are inputs: wire an output (right) to an input (left)."},
    };
    for (const Try& each : tries)
    {
        CAPTURE(each.from, each.to, each.toPin);
        const std::size_t refused = show.context.refused.size();
        pane.Press(pane.OnPin(each.from, each.fromPin));
        pane.MoveTo(pane.OnPin(each.to, each.toPin));
        CHECK(pane.artist.wireWords == each.words);
        pane.LetGo();
        REQUIRE(show.context.refused.size() == refused + 1);
        CHECK(app::JoinErrorMessages(show.context.refused.back()) == each.words);
    }
    CHECK(show.File() == before);
    CHECK(show.Steps() == 0);
}

TEST_CASE("3D graph edits: the pins that stand out are those today's rules allow", "[graph3d]")
{
    // One of every type, beside each other.
    test::NodeScene scene;
    for (int type = 0; type < model::kNodeTypeCount; ++type)
    {
        const auto added = static_cast<NodeType>(type);
        if (added == NodeType::Viewport || added == NodeType::Group)
            continue;
        const std::string id = scene.Add(added);
        scene.Node(id).x = static_cast<float>(type % 8) * 300.f;
        scene.Node(id).y = static_cast<float>(type / 8) * 700.f;
    }
    OpenShow show(scene);
    graphview::Graph graph = graphview::LayOut(app::ReadSceneBlocks(show.context));
    graphview::View view;
    graphview::Hands hands(graph, view);
    const graphview::Level& level = graph.levels[0];
    const auto endOf = [&](const graphview::Pin& pin) {
        const std::string& id = level.nodes[static_cast<std::size_t>(pin.node)].id;
        const std::string name = NameOf(graph, 0, pin).pin;
        INFO(id << " " << name);
        const auto end = app::FindPin(scene.Node(id), name, pin.isInput);
        REQUIRE(end);
        return *end;
    };

    hands.SetWindow(12000.f, 8000.f); // every pin is big enough to press
    view.Jump(LookAtLevel(graph, view, 0));
    for (int node = 0; node < static_cast<int>(level.nodes.size()); ++node)
    {
        const std::vector<graphview::Pin> pins = PinsOf(level, node);
        if (pins.empty() || pins.front().isInput)
            continue;

        hands.PoseWire(node, pins.front().row, {5.f, 5.f});
        app::Graph3DWires{}.Guide(hands, scene.Graph(), 1e6);
        REQUIRE(hands.WireHeld());
        const std::vector<graphview::Pin> takers = hands.WireHeld()->takers;
        hands.PutBack();
        const app::WireEnd out = endOf(pins.front());
        for (int other = 0; other < static_cast<int>(level.nodes.size()); ++other)
        {
            for (const graphview::Pin& pin : PinsOf(level, other))
            {
                const app::WireEnd in = endOf(pin);
                const bool isAllowed =
                    pin.isInput && model::ConnectErrors(scene.Graph(), out.node, in.node, in.index,
                                                        in.texture, out.index)
                                       .empty();
                INFO(out.node << " into " << in.node << " " << in.index);
                CHECK((std::ranges::find(takers, pin) != takers.end()) == isAllowed);
            }
        }
    }
}

TEST_CASE("3D graph edits: each wire has its own pins stand out", "[graph3d]")
{
    Unwired patch;
    OpenShow show(patch.scene);
    PaneIn3D pane(show);
    const auto takesField = [&](const std::string& from) {
        pane.Press(pane.OnPin(from));
        pane.Frames(kTryingPins);
        const std::vector<graphview::Pin> takers = pane.artist.wire->takers;
        pane.LetGo();
        CHECK_FALSE(takers.empty());
        return std::ranges::find(takers, pane.PinOf(patch.draw, "in:0")) != takers.end();
    };
    CHECK(takesField(patch.noise));
    CHECK_FALSE(takesField(patch.lfo));
}

TEST_CASE("3D graph edits: a pin stops standing out once its wire would be a loop", "[graph3d]")
{
    Unwired patch;
    const std::string other = patch.Add(NodeType::Octaves, 260.f, 420.f);
    OpenShow show(patch.scene);
    PaneIn3D pane(show);
    const auto standsOut = [&] {
        const std::vector<graphview::Pin>& takers = pane.artist.wire->takers;
        return std::ranges::find(takers, pane.PinOf(other, "in:0")) != takers.end();
    };

    pane.Press(pane.OnPin(patch.octaves));
    pane.Frames(kTryingPins);
    CHECK(standsOut());

    show.Edit([&](model::Graph& graph) { model::Connect(graph, other, patch.octaves, 0); });
    pane.Frames(kTryingPins);
    CHECK_FALSE(standsOut());
}

TEST_CASE("3D graph edits: a wire in hand lives through frames, until its pin goes", "[graph3d]")
{
    Unwired patch;
    patch.Wire();
    OpenShow show(patch.scene);
    PaneIn3D pane(show);
    const ImVec2 to = pane.OnPin(patch.octaves, "in:0");
    const bool isPickedUp = GENERATE(false, true);
    pane.Press(isPickedUp ? pane.OnPin(patch.draw, "in:0") : pane.OnPin(patch.noise));
    pane.MoveTo({600.f, 800.f});
    for (int frame = 0; frame < 30; ++frame)
    {
        show.context.signals[patch.lfo] = 0.03f * static_cast<float>(frame);
        pane.MoveTo({600.f + static_cast<float>(frame), 790.f});
        REQUIRE(pane.artist.wire);
        CHECK_FALSE(pane.artist.wire->takers.empty());
    }

    // A node that's added meanwhile can take it too.
    std::string added;
    show.Edit([&](model::Graph& graph) {
        added = model::AddNode(graph, NodeType::Octaves, 0.f, -200.f);
    });
    pane.Frames(kTryingPins);
    const std::vector<graphview::Pin>& takers = pane.artist.wire->takers;
    CHECK((std::ranges::find(takers, pane.PinOf(added, "in:0")) != takers.end()));

    const int gone = GENERATE(0, 1, 2);
    CAPTURE(gone, isPickedUp);
    if (gone == 0) // the node the wire comes from
    {
        const std::string source = isPickedUp ? patch.octaves : patch.noise;
        show.Edit([&](model::Graph& graph) { model::RemoveNode(graph, source); });
    }
    if (gone == 1)
        pane.scene = "another";
    if (gone == 2 && isPickedUp) // as an undo would
        show.Edit([&](model::Graph& graph) { model::Disconnect(graph, patch.draw, 0, {}); });
    if (gone == 2 && !isPickedUp) // it can come back: then the wire goes on
        show.Edit([&](model::Graph& graph) { model::RemoveNode(graph, patch.lfo); });
    pane.Frame();
    const bool goesOn = gone == 2 && !isPickedUp;
    CHECK(pane.artist.wire.has_value() == goesOn);
    if (goesOn)
        return;

    pane.scene = "scene";
    const std::string left = show.File();
    const int steps = show.Steps();
    pane.MoveTo(to);
    pane.LetGo();
    pane.Frames(2);
    CHECK(show.File() == left);
    CHECK(show.Steps() == steps);
}

TEST_CASE("3D graph edits: wires in groups in groups, and at a group's edge", "[graph3d]")
{
    Unwired patch;
    patch.Wire();
    const std::string rate =
        "set:" + std::string(model::ParamsFor(patch.scene.Node(patch.octaves))[0].name);
    const int rateInput = patch.Setting(patch.octaves, 0);
    model::Connect(patch.scene.Graph(), patch.lfo, patch.octaves, patch.Setting(patch.octaves, 1));
    const std::string fed =
        "set:" + std::string(model::ParamsFor(patch.scene.Node(patch.octaves))[1].name);
    const std::string spare = patch.Add(NodeType::Lfo, 0.f, 500.f);
    const std::string inner =
        model::GroupNodes(patch.scene.Graph(), {patch.noise, patch.octaves, spare});
    REQUIRE_FALSE(inner.empty());
    const std::string outer = model::GroupNodes(patch.scene.Graph(), {inner, patch.draw});
    REQUIRE_FALSE(outer.empty());

    OpenShow show(patch.scene);
    const std::vector<std::string> path{outer, inner};
    const auto pin = [&](const std::string& node, const std::string& id, bool isInput) {
        return graphview::PinName{{path, node}, id, isInput};
    };
    const auto inside = [&](const Change& change) {
        return patch.FileAfter(
            [&](model::Graph& graph) { change(*model::GraphInside(graph, path)); });
    };
    const model::Node& source = *model::GraphInside(show.scene.Graph(), path)->Find(spare);
    const graphview::PinName out =
        pin(spare, app::OutputPinId(model::Outputs(source).front()), false);

    SECTION("wired, and unplugged")
    {
        const std::string wanted = inside(
            [&](model::Graph& graph) { model::Connect(graph, spare, patch.octaves, rateInput); });
        CheckOneStep(show, wanted, "Connect", [&] {
            app::CarryOut({graphview::ConnectWish{out, pin(patch.octaves, rate, true)}},
                          show.context);
        });
        const std::string without =
            inside([&](model::Graph& graph) { model::Disconnect(graph, patch.octaves, 0, {}); });
        show.Undo();
        CheckOneStep(show, without, "Disconnect Wire", [&] {
            app::CarryOut({graphview::RewireWish{pin(patch.octaves, "in:0", true), {}}},
                          show.context);
        });
    }
    SECTION("the group's own pins are refused")
    {
        const std::string before = show.File();
        const graphview::PinName fromGroup = pin(graphview::kInputsNode, "any", false);
        const graphview::PinName toGroup = pin(graphview::kOutputsNode, "any", true);
        const std::vector<graphview::Wish> wishes{
            graphview::ConnectWish{fromGroup, pin(patch.octaves, rate, true)},
            graphview::ConnectWish{out, toGroup},
            graphview::ConnectWish{out, pin(patch.octaves, fed, true)}, // the LFO outside has it
            graphview::RewireWish{pin(patch.octaves, fed, true), {}},
            graphview::RewireWish{toGroup, {}},
            graphview::RewireWish{pin(patch.octaves, "in:0", true), toGroup},
            graphview::RewireWish{pin(patch.octaves, "in:0", true), pin(patch.octaves, fed, true)},
        };
        for (std::size_t i = 0; i < wishes.size(); ++i)
        {
            CAPTURE(i);
            app::CarryOut({wishes[i]}, show.context);
            REQUIRE(show.context.refused.size() == i + 1);
            CHECK(app::JoinErrorMessages(show.context.refused.back()) ==
                  "A group's own pins can't be changed in here yet. Ungroup it in the 2D graph to "
                  "wire them another way.");
        }
        CHECK(show.File() == before);
        CHECK(show.Steps() == 0);
    }
    SECTION("what's gone by then is left alone")
    {
        app::CarryOut({graphview::ConnectWish{out, pin("gone", "in:0", true)},
                       graphview::ConnectWish{out, pin(patch.octaves, "in:lots", true)},
                       graphview::RewireWish{pin(patch.octaves, rate, true), {}}},
                      show.context);
        CHECK(show.Steps() == 0);
        CHECK(show.context.refused.empty());
    }
}

TEST_CASE("3D graph edits: a big scene's pins are tried a few in each frame", "[graph3d]")
{
    Unwired patch;
    OpenShow show(patch.scene);
    graphview::Graph graph = graphview::LayOut(app::ReadSceneBlocks(show.context));
    graphview::View view;
    graphview::Hands hands(graph, view);
    hands.SetWindow(1200.f, 800.f);
    view.Jump(LookAtLevel(graph, view, 0));
    hands.PoseWire(1, -1, {5.f, 5.f}); // the LFO's
    app::Graph3DWires wires;
    app::Graph3DWires atOnce;
    atOnce.Guide(hands, patch.scene.Graph(), 1e6);
    const std::vector<graphview::Pin> all = hands.WireHeld()->takers;
    REQUIRE(all.size() > 3);

    std::size_t before = 0;
    int frames = 0;
    for (; hands.WireHeld()->takers != all || frames == 0; ++frames)
    {
        REQUIRE(frames < 200);
        wires.Guide(hands, patch.scene.Graph(), 0.0);
        const std::size_t now = hands.WireHeld()->takers.size();
        CHECK(now >= before);
        CHECK(now <= before + 1);
        before = now;
    }
    CHECK(frames >= static_cast<int>(all.size()));
}
