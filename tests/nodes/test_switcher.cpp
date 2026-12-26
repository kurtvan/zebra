// The Switcher node (switches videos or Milkdrop presets, whichever is wired into it): model/nodes/SwitcherNode.cpp, app/nodes/SwitcherNode.cpp.

#include "nodes/NodeTestKit.hpp"

#include "engine/RenderPlan.hpp"

#include <algorithm>

using namespace gv;
using model::IntervalUnit;
using model::NodeType;
using model::SwitcherParams;

namespace {

auto Params(const model::Node& node) -> const SwitcherParams&
{
    return model::ParamsOf<SwitcherParams>(node);
}

} // namespace

TEST_CASE("switcher: every 30 seconds, in order, with one free input", "[node:switcher]")
{
    test::NodeScene scene;
    const auto& node = scene.Node(scene.Add(NodeType::Switcher));
    CHECK(node.id == "switcher-1");
    CHECK(Params(node).unit == IntervalUnit::Seconds);
    CHECK(Params(node).intervalSeconds == 30.0);
    CHECK_FALSE(Params(node).shuffle);
    CHECK(model::InputCount(node) == 1);
    CHECK(model::Label(node) == "Switcher");
}

TEST_CASE("switcher: it takes and gives pictures", "[node:switcher]")
{
    test::NodeScene scene;
    auto& node = scene.Node(scene.Add(NodeType::Switcher));
    CHECK(model::OutputKind(node) == model::PortKind::Picture);
    CHECK(model::InputKind(node, 0) == model::PortKind::Picture);
}

TEST_CASE("switcher: what's wired into it decides where it can go, not a setting", "[node:switcher]")
{
    test::NodeScene scene;
    const std::string switcher = scene.Add(NodeType::Switcher);
    const std::string video = scene.Add(NodeType::VideoSource);
    const std::string preset = scene.Add(NodeType::MilkdropPreset);
    const std::string opacity = scene.Add(NodeType::Opacity);

    // Empty, a video or a preset can go in, and its output can go anywhere.
    CHECK(model::ConnectErrors(scene.Graph(), video, switcher, 0).empty());
    CHECK(model::ConnectErrors(scene.Graph(), preset, switcher, 0).empty());
    CHECK(model::ConnectErrors(scene.Graph(), switcher, "viewport", 0).empty());
    CHECK(model::ConnectErrors(scene.Graph(), switcher, opacity, 0).empty());

    // Switching videos: no presets in; on the viewport, or into an effect.
    model::Connect(scene.Graph(), video, switcher, 0);
    CHECK(model::SwitchesVideos(scene.Graph(), scene.Node(switcher)));
    CHECK(test::Messages(model::ConnectErrors(scene.Graph(), preset, switcher, 1)) ==
          std::vector<std::string>{"Switcher: it switches videos or presets, not both (not supported yet)."});
    CHECK(model::ConnectErrors(scene.Graph(), switcher, "viewport", 0).empty());
    CHECK(model::ConnectErrors(scene.Graph(), switcher, opacity, 0).empty());

    // Switching presets instead: on the viewport, or into an effect on the way there.
    model::Disconnect(scene.Graph(), switcher, 0);
    model::Connect(scene.Graph(), preset, switcher, 0);
    CHECK_FALSE(model::SwitchesVideos(scene.Graph(), scene.Node(switcher)));
    CHECK(model::ConnectErrors(scene.Graph(), switcher, "viewport", 0).empty());
    CHECK(model::ConnectErrors(scene.Graph(), switcher, opacity, 0).empty());
}

TEST_CASE("switcher: with nothing wired in, it switches videos if it feeds a preset", "[node:switcher]")
{
    test::NodeScene scene;
    const std::string frames = scene.Add(NodeType::Switcher);
    model::Connect(scene.Graph(), frames, "viewport", 0);
    CHECK_FALSE(model::SwitchesVideos(scene.Graph(), scene.Node(frames)));
    const std::string videos = scene.Add(NodeType::Switcher);
    model::Connect(scene.Graph(), videos, scene.Add(NodeType::MilkdropPreset), 0);
    CHECK(model::SwitchesVideos(scene.Graph(), scene.Node(videos)));
    CHECK(model::ValidateGraph(scene.Graph()).empty());
}

TEST_CASE("switcher: a show file's old kind is ignored", "[node:switcher]")
{
    // Saved as a video switcher, but wired between presets and the viewport: it opens as its wires say.
    const auto loaded = model::ParsePerformance(R"({"version": 3, "scenes": [{"id": "a", "midi": {"cc20Value": 0}, "graph": {
        "nodes": [{"id": "s", "type": "switcher", "kind": "video"}, {"id": "p", "type": "milkdropPreset", "path": "/x.milk"},
                  {"id": "v", "type": "viewport"}],
        "wires": [{"from": "s", "to": "v", "input": 0}, {"from": "p", "to": "s", "input": 0}]}}]})");
    REQUIRE(loaded.ok);
    CHECK(loaded.issues.empty());
    const auto& graph = loaded.performance.scenes[0].graph;
    CHECK(graph.wires.size() == 3); // and the old show's preset now hears Audio In
    CHECK(model::ValidateGraph(graph).empty());
}

TEST_CASE("switcher: always one free input after the last wired one, never renumbered", "[node:switcher]")
{
    test::NodeScene scene;
    const std::string switcher = scene.Add(NodeType::Switcher);
    const std::string a = scene.Add(NodeType::MilkdropPreset);
    const std::string b = scene.Add(NodeType::MilkdropPreset);
    auto count = [&] { return model::InputCount(scene.Node(switcher)); };
    model::Connect(scene.Graph(), a, switcher, 0);
    CHECK(count() == 2);
    model::Connect(scene.Graph(), b, switcher, 1);
    CHECK(count() == 3);
    model::Disconnect(scene.Graph(), switcher, 0);
    CHECK(count() == 3); // input 2 keeps its number
    CHECK(scene.Graph().WireInto(switcher, 1) != nullptr);
    model::Disconnect(scene.Graph(), switcher, 1);
    CHECK(count() == 1);
}

TEST_CASE("switcher: interval and input limits", "[node:switcher]")
{
    auto with = [](const std::function<void(SwitcherParams&)>& change) {
        return [change](model::Node& node) { change(model::ParamsOf<SwitcherParams>(node)); };
    };
    CHECK(test::ParamErrors(NodeType::Switcher, with([](auto& p) { p.intervalSeconds = 1.0; })).empty());
    CHECK(test::ParamErrors(NodeType::Switcher, with([](auto& p) { p.intervalSeconds = 0.5; })) ==
          std::vector<std::string>{"Switcher: the interval must be between 1 and 3600 seconds."});
    // Counting beats, the seconds don't matter, the count does.
    CHECK(test::ParamErrors(NodeType::Switcher, with([](auto& p) {
              p.unit = IntervalUnit::Beats;
              p.intervalSeconds = 0.0;
          })).empty());
    CHECK(test::ParamErrors(NodeType::Switcher, with([](auto& p) {
              p.unit = IntervalUnit::Bars;
              p.intervalCount = 0;
          })) == std::vector<std::string>{"Switcher: the interval must be between 1 and 256."});
    CHECK(test::ParamErrors(NodeType::Switcher, with([](auto& p) { p.inputCount = model::kMaxPlaylistCount + 2; })) ==
          std::vector<std::string>{"Switcher: it can have at most 256 inputs."});
}

TEST_CASE("switcher: can't be fed by another switcher, even through an effect", "[node:switcher]")
{
    test::NodeScene scene;
    const std::string top = scene.Add(NodeType::Switcher);
    const std::string inner = scene.Add(NodeType::Switcher);
    CHECK(test::Messages(model::ConnectErrors(scene.Graph(), inner, top, 0)) ==
          std::vector<std::string>{"A switcher can't be fed by another switcher."});
    const std::string contrast = scene.Add(NodeType::Contrast);
    model::Connect(scene.Graph(), inner, contrast, 0);
    CHECK(test::Messages(model::ConnectErrors(scene.Graph(), contrast, top, 0)) ==
          std::vector<std::string>{"A switcher can't be fed by another switcher."});

    // A video switcher further up, through a preset, is fine.
    const std::string preset = scene.Add(NodeType::MilkdropPreset);
    const std::string videos = scene.Add(NodeType::Switcher);
    model::Connect(scene.Graph(), scene.Add(NodeType::VideoSource), videos, 0);
    model::Connect(scene.Graph(), videos, preset, 0);
    CHECK(model::ConnectErrors(scene.Graph(), preset, top, 0).empty());
}

TEST_CASE("switcher: saved with its timing and no kind, and read back; unknown units are errors", "[node:switcher]")
{
    test::NodeScene scene;
    auto& node = scene.Node(scene.Add(NodeType::Switcher, [](model::Node& n) {
        auto& p = model::ParamsOf<SwitcherParams>(n);
        p.unit = IntervalUnit::Bars;
        p.intervalCount = 8;
        p.shuffle = true;
    }));
    nlohmann::json object = nlohmann::json::object();
    model::Def(NodeType::Switcher).write(node, object);
    CHECK_FALSE(object.contains("kind"));
    CHECK(Params(test::RoundTrip(node)) == Params(node));

    // An old file's kind, whatever it says, is ignored.
    auto [bad, issues] = test::ReadNode(NodeType::Switcher, {{"kind", "audio"}, {"intervalUnit", "minutes"}});
    REQUIRE(issues.size() == 1);
    CHECK(issues[0].path == "/node/intervalUnit");
}

TEST_CASE("switcher: the plan follows the selected input, else the first wired one", "[node:switcher]")
{
    test::NodeScene scene;
    const std::string switcher = scene.Add(NodeType::Switcher);
    const std::string a = scene.Add(NodeType::MilkdropPreset, [](model::Node& n) { model::ParamsOf<model::MilkdropPresetParams>(n).path = "/a.milk"; });
    const std::string b = scene.Add(NodeType::MilkdropPreset, [](model::Node& n) { model::ParamsOf<model::MilkdropPresetParams>(n).path = "/b.milk"; });
    model::Connect(scene.Graph(), switcher, "viewport", 0);
    model::Connect(scene.Graph(), a, switcher, 1);
    model::Connect(scene.Graph(), b, switcher, 2);
    CHECK(engine::CompileProgram(scene.Graph()).TopPresetNode() == a);
    CHECK(engine::CompileProgram(scene.Graph(), {{switcher, 2}}).TopPresetNode() == b);
    // Input 1 is free.
    CHECK(engine::CompileProgram(scene.Graph(), {{switcher, 0}}).TopPresetNode() == a);
    CHECK(engine::SelectionForItem(scene.Graph(), 1) == engine::SwitcherSelection{{switcher, 2}});
}

namespace {

/// A switcher of three of `type`, on the canvas.
struct OnCanvas {
    explicit OnCanvas(NodeType type)
        : switcher(scene.Add(NodeType::Switcher))
        , context(scene)
    {
        for (int i = 0; i < 3; ++i)
            model::Connect(scene.Graph(), scene.Add(type), switcher, i);
    }

    auto Inputs() -> std::vector<app::InputSpec>
    {
        return app::NodeInputs(scene.Node(switcher), context);
    }

    auto Labels() -> std::vector<std::string>
    {
        std::vector<std::string> labels;
        for (const auto& spec : Inputs())
            labels.push_back(spec.label);
        return labels;
    }

    /// Its scene is live, and the switcher is doing `state`.
    void GoLive(const engine::SwitcherState& state)
    {
        context.live = true;
        context.switchers[switcher] = state;
    }

    test::NodeScene scene;
    std::string switcher;
    test::FakeNodeContext context;
};

constexpr const char* kHoldTooltip = "Click to show this input and hold it.";

} // namespace

TEST_CASE("switcher: on the canvas, numbered inputs with the free one marked", "[node:switcher]")
{
    OnCanvas canvas(NodeType::MilkdropPreset);
    CHECK(app::NodeTitle(canvas.scene.Node(canvas.switcher), canvas.context) == "Switcher");
    CHECK(canvas.Labels() == std::vector<std::string>{"1", "2", "3", "4  (free)"});

    const auto inputs = canvas.Inputs();
    CHECK(inputs[0].clickable);
    CHECK(inputs[0].share == 0.0);
    CHECK_FALSE(inputs[3].clickable);
}

TEST_CASE(
    "switcher: live, the input showing is marked with how long it has left, and the next one too",
    "[node:switcher]")
{
    OnCanvas canvas(NodeType::MilkdropPreset);

    canvas.GoLive({.passing = 1, .next = 2, .secondsToNext = 11.2});
    CHECK(canvas.Labels() == std::vector<std::string>{"1", "2  on, 12 s", "3  next", "4  (free)"});
    CHECK(canvas.Inputs()[1].share == 1.0);
    CHECK(canvas.Inputs()[0].share == 0.0);
    CHECK(canvas.Inputs()[2].share == 0.0);

    canvas.GoLive({.passing = 0, .next = 1, .beatsToNext = 1.0});
    CHECK(canvas.Labels()[0] == "1  on, 1 beat");
    canvas.GoLive({.passing = 0, .next = 1, .beatsToNext = 6.5});
    CHECK(canvas.Labels()[0] == "1  on, 7 beats");
    canvas.GoLive({.passing = 2, .next = 0, .waitingForClock = true});
    CHECK(canvas.Labels()[2] == "3  on, no clock");
}

TEST_CASE("switcher: a held input says so, also while it's still loading", "[node:switcher]")
{
    OnCanvas canvas(NodeType::MilkdropPreset);

    canvas.GoLive({.passing = 0, .next = 2, .held = 2});
    CHECK(canvas.Labels() ==
          std::vector<std::string>{"1  on", "2", "3  held, loading", "4  (free)"});
    CHECK(canvas.Inputs()[2].held);
    CHECK(canvas.Inputs()[2].share == 0.0);

    canvas.GoLive({.passing = 2, .held = 2});
    CHECK(canvas.Labels() == std::vector<std::string>{"1", "2", "3  held", "4  (free)"});
    CHECK(canvas.Inputs()[2].share == 1.0);
}

TEST_CASE("switcher: the wire into the input showing is the one that's lit", "[node:switcher]")
{
    OnCanvas canvas(NodeType::VideoSource);
    const auto shares = [&] {
        std::vector<double> result;
        for (const auto& wire : canvas.scene.Graph().wires)
        {
            if (wire.toNode == canvas.switcher)
                result.push_back(app::nodes::ShareThroughWire(wire, canvas.context));
        }
        return result;
    };

    CHECK(shares() == std::vector<double>{0.0, 0.0, 0.0});
    canvas.GoLive({.passing = 1, .next = 2, .secondsToNext = 4.0});
    CHECK(shares() == std::vector<double>{0.0, 1.0, 0.0});
}

TEST_CASE("switcher: a click on an input holds it, a double-click only once, a free one never",
          "[node:switcher]")
{
    OnCanvas canvas(NodeType::VideoSource);
    canvas.GoLive({.passing = 0, .next = 1, .secondsToNext = 9.0});
    test::HeadlessUi ui;
    ui.Frame(canvas.context, canvas.switcher);
    const ImVec2 third = test::HeadlessUi::Centre(canvas.context, kHoldTooltip); // the last with it

    ui.Click(canvas.context, canvas.switcher, third);
    const std::vector<std::pair<std::string, int>> once{{canvas.switcher, 2}};
    CHECK(canvas.context.holds == once);

    ui.Click(canvas.context, canvas.switcher, third); // straight after: a double-click
    CHECK(canvas.context.holds == once);
    CHECK(canvas.context.wentLive.empty());
    CHECK(canvas.context.edits.empty()); // no undo step

    const ImVec2 free(third.x,
                      third.y + ImGui::GetTextLineHeight() + 4.f + ImGui::GetStyle().ItemSpacing.y);
    ui.Click(canvas.context, canvas.switcher, free);
    CHECK(canvas.context.holds == once);
}

TEST_CASE("switcher: during a fade both inputs show how much of the picture they are",
          "[node:switcher]")
{
    OnCanvas canvas(NodeType::MilkdropPreset);
    canvas.GoLive({.passing = 1, .next = 2, .secondsToNext = 9.0, .fadingOut = 0, .mix = 0.4});
    CHECK(canvas.Labels() == std::vector<std::string>{"1  fading out, 60%", "2  fading in, 40%",
                                                      "3  next", "4  (free)"});
    CHECK(canvas.Inputs()[0].share == 0.6);
    CHECK(canvas.Inputs()[1].share == 0.4);

    const auto& wires = canvas.scene.Graph().wires;
    const auto out = std::ranges::find_if(wires, [&](const model::Wire& wire) {
        return wire.toNode == canvas.switcher && wire.toInput == 0;
    });
    REQUIRE(out != wires.end());
    CHECK(app::nodes::ShareThroughWire(*out, canvas.context) == 0.6);

    canvas.GoLive({.passing = 1, .held = 1, .fadingOut = 0, .mix = 0.4});
    CHECK(canvas.Labels()[1] == "2  held, fading in");
}

TEST_CASE("switcher: the fade counts as the interval does, and never shows more than it",
          "[node:switcher]")
{
    OnCanvas canvas(NodeType::MilkdropPreset);
    const auto shown = [&](const std::string& id) -> std::optional<app::Control> {
        const auto& switcher = canvas.scene.Node(canvas.switcher);

        for (const auto& control : app::NodeControls(switcher, canvas.context))
        {
            if (control.id == id && control.visible(switcher))
                return control;
        }

        return std::nullopt;
    };
    auto& node = canvas.scene.Node(canvas.switcher);
    auto& params = model::ParamsOf<model::SwitcherParams>(node);
    params.intervalSeconds = 5.0;
    params.fadeSeconds = 8.0;

    const auto seconds = shown("##fadeseconds");
    REQUIRE(seconds.has_value());
    CHECK_FALSE(shown("##fadebeats").has_value());
    CHECK(seconds->maxFor(node) == 5.0);
    CHECK(seconds->get(node) == 5.0);
    CHECK(params.fadeSeconds == 8.0); // kept for a longer interval
    CHECK(std::string(seconds->formatFor(0.0)) == "cut");

    params.unit = model::IntervalUnit::Bars;
    params.intervalCount = 2;
    const auto beats = shown("##fadebeats");
    REQUIRE(beats.has_value());
    CHECK(beats->maxFor(node) == 8.0);
    beats->set(node, 3.0);
    CHECK(params.fadeBeats == 3.0);
    CHECK(params.fadeSeconds == 8.0);
}

TEST_CASE("switcher: Resume shows while an input is held, and lets go", "[node:switcher]")
{
    OnCanvas canvas(NodeType::MilkdropPreset);
    const std::string tooltip =
        "Lets it move on again, after showing this one for its full time. Holding is only for "
        "trying things out: it isn't saved with the show.";
    canvas.GoLive({.passing = 1, .next = 2, .secondsToNext = 9.0});
    test::HeadlessUi ui;
    ui.Frame(canvas.context, canvas.switcher);
    CHECK_FALSE(canvas.context.itemRects.contains(tooltip));

    canvas.GoLive({.passing = 1, .held = 1});
    ui.Frame(canvas.context, canvas.switcher);
    ui.Click(canvas.context, canvas.switcher, test::HeadlessUi::Centre(canvas.context, tooltip));
    CHECK(canvas.context.resumes == std::vector<std::string>{canvas.switcher});
    CHECK(canvas.context.holds.empty());
}

TEST_CASE("switcher: in a scene that isn't live, a click does nothing and says so",
          "[node:switcher]")
{
    test::HeadlessUi ui;

    OnCanvas presets(NodeType::MilkdropPreset);
    CHECK(
        presets.Inputs()[1].clickNow ==
        "This scene isn't live, so a click does nothing. Double-click to go live on this preset.");
    presets.context.doubleClickedInputs = {1};
    ui.Frame(presets.context, presets.switcher);
    CHECK(presets.context.holds.empty());
    CHECK(presets.context.wentLive ==
          std::vector<std::pair<std::string, int>>{{presets.switcher, 1}});

    OnCanvas videos(NodeType::VideoSource);
    CHECK(videos.Inputs()[1].clickNow == "This scene isn't live, so a click does nothing.");
    ui.Frame(videos.context, videos.switcher);
    ui.Click(videos.context, videos.switcher,
             test::HeadlessUi::Centre(videos.context, videos.Inputs()[1].clickNow));
    CHECK(videos.context.holds.empty());
}

TEST_CASE("switcher: one that isn't in the live picture says so", "[node:switcher]")
{
    OnCanvas canvas(NodeType::MilkdropPreset);
    canvas.context.live = true; // but the engine runs no such switcher

    CHECK(canvas.Inputs()[1].clickNow ==
          "This switcher isn't in the picture, so a click does nothing.");
    canvas.context.doubleClickedInputs = {1};
    test::HeadlessUi ui;
    ui.Frame(canvas.context, canvas.switcher);
    CHECK(canvas.context.holds.empty());
    CHECK(canvas.context.wentLive.empty());
}

TEST_CASE("switcher: seconds get a seconds slider, beats and bars a count; both stay in range", "[node:switcher]")
{
    const auto& seconds = test::ControlById(NodeType::Switcher, "##seconds");
    const auto& count = test::ControlById(NodeType::Switcher, "##count");
    CHECK(seconds.min == model::kMinPlaylistInterval);
    CHECK(seconds.max == model::kMaxPlaylistInterval);
    CHECK(count.integer);
    CHECK(count.min == 1);
    CHECK(count.max == model::kMaxPlaylistCount);
    CHECK(std::string(seconds.field) == "interval");
    model::Node node;
    node.type = NodeType::Switcher;
    node.params = SwitcherParams{};
    CHECK(seconds.visible(node));
    CHECK_FALSE(count.visible(node));
    model::ParamsOf<SwitcherParams>(node).unit = IntervalUnit::Beats;
    CHECK_FALSE(seconds.visible(node));
    CHECK(count.visible(node));
}

TEST_CASE("switcher: the unit button lists seconds, beats and bars", "[node:switcher]")
{
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::Switcher);
    test::FakeNodeContext context(scene);
    test::HeadlessUi ui;
    ui.Frame(context, id);
    ui.Click(context, id,
             test::HeadlessUi::Centre(context, "What Every counts in. Beats and "
                                               "bars follow the MIDI clock."));
    const int list = test::IndexOf(NodeType::Switcher, test::ControlById(NodeType::Switcher, "##unit"));
    REQUIRE(context.popups == std::vector<int>{list});

    ui.Frame(context, id, list);
    ui.Click(context, id, test::HeadlessUi::PopupRow(1), list);
    CHECK(Params(scene.Node(id)).unit == IntervalUnit::Beats);
    CHECK(context.LastEdit() == "Change Interval Unit");
    const size_t edits = context.edits.size();
    ui.Click(context, id, test::HeadlessUi::PopupRow(1), list); // the unit it already has: no edit
    CHECK(context.edits.size() == edits);
}

TEST_CASE("switcher: Shuffle on and off", "[node:switcher]")
{
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::Switcher);
    test::FakeNodeContext context(scene);
    test::HeadlessUi ui;
    ui.Frame(context, id);
    const ImVec2 shuffle = test::HeadlessUi::Centre(context, "On: in a random order, never the "
                                                             "same one twice in a row. Off: "
                                                             "from top to bottom.");
    ui.Click(context, id, shuffle);
    CHECK(Params(scene.Node(id)).shuffle);
    CHECK(context.LastEdit() == "Shuffle");
    ui.Click(context, id, shuffle);
    CHECK(context.LastEdit() == "Play in Order");
}

TEST_CASE("switcher: the Add menu has one Switcher, for videos or presets", "[node:switcher]")
{
    const auto& items = app::Ui(NodeType::Switcher).addItems;
    REQUIRE(items.size() == 1);
    CHECK(std::string(items[0].label) == "Switcher");
    CHECK(items[0].configure == nullptr);
}

TEST_CASE("switcher: its preview shows the picture of the preset it passes", "[node:switcher]")
{
    constexpr unsigned int kPicture = 77;
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::Switcher);
    test::FakeNodeContext context(scene);
    context.pictures[id] = {.texture = kPicture, .file = "/a.milk", .drawnNow = true};
    test::HeadlessUi ui;
    ui.Frame(context, id);

    const auto showsPicture = [](const ImDrawList* list) {
        return std::ranges::any_of(list->CmdBuffer,
                                   [](const ImDrawCmd& cmd) { return cmd.GetTexID() == kPicture; });
    };
    CHECK(std::ranges::any_of(ImGui::GetDrawData()->CmdLists, showsPicture));
}
