// What every node type must have, checked for each one. A new node type (a NodeType, its NodeDef in
// model/nodes/, its NodeUi in app/nodes/) fails here until it's complete, has its own tests in
// tests/nodes/test_<type>.cpp and, if it's an effect, a shader test in tests/gl/test_effect_nodes.cpp.

#include "nodes/NodeTestKit.hpp"

#include "app/BlockRows.hpp"
#include "engine/RenderPlan.hpp"
#include "model/PerformanceJson.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <set>

using namespace gv;
using model::NodeType;

namespace {

auto AllTypes() -> std::vector<NodeType>
{
    std::vector<NodeType> types;
    for (int i = 0; i < model::kNodeTypeCount; ++i)
        types.push_back(static_cast<NodeType>(i));
    return types;
}

/// "lumaGate" -> "luma_gate"
auto Snake(const std::string& camel) -> std::string
{
    std::string snake;
    for (char c : camel)
    {
        if (std::isupper(static_cast<unsigned char>(c)))
        {
            snake += '_';
            snake += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        else
        {
            snake += c;
        }
    }
    return snake;
}

/// A graph with a node of `type` (default settings) and, unless it's the viewport, the viewport.
struct Lone
{
    explicit Lone(NodeType type)
    {
        if (type == NodeType::Viewport)
            id = "viewport";
        else
            id = scene.Add(type);
    }
    test::NodeScene scene;
    std::string id;
};

} // namespace

TEST_CASE("every node type has a definition and a canvas definition, at its own index", "[node-types]")
{
    CHECK(model::NodeDefs().size() == static_cast<size_t>(model::kNodeTypeCount));
    CHECK(app::NodeUis().size() == static_cast<size_t>(model::kNodeTypeCount));
    for (NodeType type : AllTypes())
    {
        CHECK(model::Def(type).type == type);
        CHECK(app::Ui(type).type == type);
    }
}

TEST_CASE("every node type has its own names, a unique show-file name, and its own kind of settings", "[node-types]")
{
    std::set<std::string> jsonNames;
    std::set<std::string> prefixes;
    std::set<size_t> settings;
    for (NodeType type : AllTypes())
    {
        const auto& def = model::Def(type);
        INFO(def.displayName);
        CHECK(std::string(def.displayName).size() > 0);
        CHECK(jsonNames.insert(def.jsonName).second);
        for (const char* former : def.formerJsonNames)
        {
            CHECK(jsonNames.insert(former).second);
            CHECK(model::NodeTypeFromJson(former) == type);
        }
        CHECK(prefixes.insert(def.idPrefix).second);
        CHECK(settings.insert(def.defaults.index()).second);
        CHECK(model::NodeTypeFromJson(def.jsonName) == type);
    }
}

TEST_CASE("every node type has a test file", "[node-types]")
{
    const std::string files = GV_NODE_TEST_FILES;
    for (NodeType type : AllTypes())
    {
        const std::string expected = "nodes/test_" + Snake(model::Def(type).jsonName) + ".cpp";
        INFO("expected " << expected << " in GV_NODE_TESTS (tests/CMakeLists.txt)");
        CHECK(files.find(expected) != std::string::npos);
    }
}

TEST_CASE("every node type's ports are consistent", "[node-types]")
{
    for (NodeType type : AllTypes())
    {
        const auto& def = model::Def(type);
        INFO(def.displayName);
        Lone lone(type);
        const model::Node& node = lone.scene.Node(lone.id);
        const int inputs = model::InputCount(node);
        CHECK(inputs >= 0);
        if (model::ParamInput(node, 0) > 0) // inputs before its modulation inputs
            CHECK(def.inputKind != nullptr);
        for (int i = 0; i < inputs; ++i)
            CHECK(model::InputKind(node, i).has_value());
        CHECK_FALSE(model::InputKind(node, inputs).has_value());
        CHECK_FALSE(model::InputKind(node, -1).has_value());
        // Settings' inputs go by their setting's name instead.
        const auto namedInputs = static_cast<size_t>(model::ParamInput(node, 0));
        CHECK((def.inputNames.empty() || def.inputNames.size() == namedInputs));
        CHECK(def.textureInput < inputs);
        const bool outputs = def.output != nullptr || def.outputsFor != nullptr;
        CHECK((outputs || inputs > 0)); // a node with neither does nothing
    }
}

TEST_CASE("every effect is one video in, one video out, with a pass and a shader; nothing else has those", "[node-types]")
{
    for (NodeType type : AllTypes())
    {
        const auto& def = model::Def(type);
        INFO(def.displayName);
        Lone lone(type);
        const model::Node& node = lone.scene.Node(lone.id);
        if (def.effect)
        {
            CHECK(model::OutputKind(node) == model::PortKind::Picture);
            CHECK(model::InputCount(node) == 1 + static_cast<int>(def.params.size())); // and a modulation input per param
            CHECK(model::InputKind(node, 0) == model::PortKind::Picture);
            REQUIRE(def.pass != nullptr);
            CHECK(def.pass(node).type == type);
            CHECK(def.shader != nullptr);
        }
        else
        {
            CHECK(def.pass == nullptr);
            CHECK(def.shader == nullptr);
        }
    }
}

TEST_CASE("every param has a range, get and set, a modulation input, and a slider with its pin", "[node-types]")
{
    for (NodeType type : AllTypes())
    {
        const auto& def = model::Def(type);
        INFO(def.displayName);
        Lone lone(type);
        const model::Node& node = lone.scene.Node(lone.id);
        for (int param = 0; param < static_cast<int>(def.params.size()); ++param)
        {
            const auto& p = def.params[static_cast<size_t>(param)];
            CHECK(p.low < p.high);
            REQUIRE(p.get != nullptr);
            REQUIRE(p.set != nullptr);
            CHECK(model::InputKind(node, model::ParamInput(node, param)) == model::PortKind::Number);
            CHECK(std::string(p.undo).size() > 0);
            // Its row, once among the node's controls (none while it's hidden and not wired).
            test::FakeNodeContext context(lone.scene);
            context.everyFoldOpen = true;
            context.OpenColours(node);
            const bool hasWhatItNeeds = !p.shownWithInput; // nothing is wired here
            const bool shown = hasWhatItNeeds && (p.visible == nullptr || p.visible(node));
            CHECK(std::ranges::count(app::NodeControls(node, context), param, &app::Control::param) == (shown ? 1 : 0));
        }
    }
}

namespace {

/// Node types that still have sliders of their own, not params, and why. Each is a follow-up, so this list
/// only ever shrinks; an entry whose node no longer has such a slider fails below.
const std::map<NodeType, const char*> kSlidersNotParamsYet = {
    {NodeType::Switcher, "the switcher clock doesn't follow its interval and fade as params yet"},
    {NodeType::VideoSource,
     "its start picks the video's player: a wire moving it would keep jumping the video back"},
};

/// A scene with a `type` node whose param `param` is at the middle of its range, at depth 0.5, with an LFO
/// wired into its modulation input. Effects also sit in a video chain, so they're in the render plan.
struct WiredParam
{
    WiredParam(NodeType type, int param)
        : def(model::Def(type).params[static_cast<size_t>(param)])
    {
        node = scene.Add(type, [&](model::Node& n) {
            def.set(n, def, (def.low + def.high) * 0.5f);
            n.depths[def.name] = 0.5f;
        });
        lfo = scene.Add(NodeType::Lfo);
        model::Connect(scene.Graph(), lfo, node, model::ParamInput(scene.Node(node), param));
        if (model::IsEffect(type))
        {
            const std::string preset = scene.AddPreset();
            model::Connect(scene.Graph(), scene.Add(NodeType::VideoSource), node, 0);
            model::Connect(scene.Graph(), node, preset, 0);
            model::Connect(scene.Graph(), preset, "viewport", 0);
        }
        REQUIRE(test::Messages(model::ValidateGraph(scene.Graph())).empty());
    }
    const model::ParamDef& def;
    test::NodeScene scene;
    std::string node, lfo;
};

} // namespace

namespace {

/// What a param's row says while it's wired.
auto WiredTooltip(model::ParamKind kind) -> const char*
{
    switch (kind)
    {
        case model::ParamKind::Checkbox:
            return "The wire switches it: on when its number is 0.5 or more, off below.";
        case model::ParamKind::Choice:
            return "The wire picks the option: 0 is the first, 1 is the last, and the others "
                   "are spread between.";
        default:
            return "How far the wire moves the setting, either side of the slider. Below 0 it "
                   "moves it the other way.";
    }
}

} // namespace

TEST_CASE("every slider on every node type is a param, so a Number wire can move it", "[node-types]")
{
    for (NodeType type : AllTypes())
    {
        INFO(model::DisplayName(type));
        Lone lone(type);
        test::FakeNodeContext context(lone.scene);
        const auto controls = app::NodeControls(lone.scene.Node(lone.id), context);
        const bool handSliders = std::ranges::any_of(controls, [](const app::Control& c) { return c.kind == app::Control::Kind::Slider && c.param < 0; });
        if (const auto it = kSlidersNotParamsYet.find(type); it != kSlidersNotParamsYet.end())
        {
            INFO("not a param yet: " << it->second);
            if (app::Ui(type).controlsFor == nullptr) // a node whose sliders come from its file has none by default
                CHECK(handSliders);
            continue;
        }
        INFO("declare the slider as a ParamDef in NodeDef::params, and put a Params control where its row goes");
        CHECK_FALSE(handSliders);
    }
}

TEST_CASE("every param has its pin, a depth that's saved, and moves with its wire on the canvas and in the engine", "[node-types]")
{
    for (NodeType type : AllTypes())
    {
        for (int param = 0; param < static_cast<int>(model::Def(type).params.size()); ++param)
        {
            WiredParam wired(type, param);
            const auto& def = wired.def;
            INFO(model::DisplayName(type) << ": " << def.name);
            if (def.kind == model::ParamKind::Event)
                continue; // no setting to move or save (a Particles node's Burst): its node's tests
            if (def.passThrough)
                continue; // the wire's number is the setting, with no depth (a Threshold's input): its node's tests
            const model::Node& node = wired.scene.Node(wired.node);
            const int input = model::ParamInput(node, param);

            // The canvas: the pin, and while wired the depth (a checkbox and a choice follow their
            // wire outright: no depth).
            const bool followsWire = def.kind != model::ParamKind::Slider;
            test::FakeNodeContext context(wired.scene);
            context.signals[wired.lfo] = 1.f;
            test::HeadlessUi ui;
            ui.Frame(context, wired.node);
            CHECK(std::ranges::count(context.paramPins, app::InputSpec{input, {}, model::PortKind::Number, def.label}) == 1);
            CHECK(context.itemRects.contains(WiredTooltip(def.kind)));
            CHECK(context.edits.empty());

            // Saved and read back: the wire and the depth.
            const auto loaded = model::ParsePerformance(model::SerializePerformance(wired.scene.performance));
            REQUIRE(loaded.ok);
            CHECK(loaded.performance.scenes.at(0).graph == wired.scene.Graph());

            // The modulated value: the middle, plus half the depth of the track at a full signal (of
            // the range on a linear slider; evenly by ratio on a logarithmic one). A checkbox is on
            // at a full signal, and a choice at its last option.
            const float middle = def.get(node, def);
            const float slid =
                def.logarithmic
                    ? model::ValueAtPosition(
                          def, model::SliderPosition(def, middle, middle) + 0.5f * 0.5f, middle)
                    : std::clamp(middle + 0.5f * 0.5f * (def.high - def.low), def.low, def.high);
            const float want = followsWire ? def.high : slid;
            const std::vector<std::pair<int, std::string>> signals{{param, wired.lfo}};
            CHECK(std::abs(def.get(model::ModulatedNode(node, signals, {{wired.lfo, 1.f}}), def) - want) <= 1e-5f * std::max(1.f, want));
            CHECK(def.get(model::ModulatedNode(node, signals, {}), def) == middle); // no value yet: the slider's

            // The engine renders effects from the modulated copy: into a preset, and straight onto the
            // viewport with no preset.
            if (model::IsEffect(type))
            {
                model::Node expected = node;
                def.set(expected, def, want);
                for (const bool preset : {true, false})
                {
                    INFO((preset ? "into a preset" : "no preset"));
                    if (!preset)
                        model::Connect(wired.scene.Graph(), wired.node, "viewport", 0);
                    const auto plan =
                        engine::LanePlanOf(engine::CompileProgram(wired.scene.Graph()), {});
                    REQUIRE(plan.branches.size() == 1);
                    CHECK(plan.presetNode.empty() == !preset);
                    const auto& step = plan.branches[0].steps.at(0);
                    REQUIRE(step.modulations.size() == 1);
                    CHECK(step.modulations[0].signals == signals);
                    CHECK(engine::Modulated(plan.branches[0].steps, {{wired.lfo, 1.f}})[0].effects[0] == model::Def(type).pass(expected));
                }
            }
        }
    }
}

TEST_CASE("every node type is valid with its default settings", "[node-types]")
{
    for (NodeType type : AllTypes())
    {
        INFO(model::DisplayName(type));
        Lone lone(type);
        CHECK(test::Messages(model::ValidateGraph(lone.scene.Graph())).empty());
    }
}

TEST_CASE("every node type is saved and read back unchanged, alone and in a show file", "[node-types]")
{
    for (NodeType type : AllTypes())
    {
        INFO(model::DisplayName(type));
        Lone lone(type);
        auto& node = lone.scene.Node(lone.id);
        node.x = 120.5f;
        node.y = -40.f;
        node.expanded = false;
        CHECK(test::RoundTrip(node) == node);

        // A show file reads it back exactly; the only problems are the ones the node itself reports (a
        // preset node with no file, say), and that nothing is wired to the output. Only an error stops the
        // show from loading.
        lone.scene.performance.scenes[0].cc20Value = 1;
        std::vector<model::ShowProblem> problems;
        if (const auto& def = model::Def(type); def.checkInShow != nullptr)
            def.checkInShow(lone.scene.performance, node, problems);
        const auto loaded = model::ParsePerformance(model::SerializePerformance(lone.scene.performance));
        CHECK(loaded.issues.size() == problems.size() + 1); // nothing on the viewport
        CHECK(loaded.ok == std::ranges::none_of(problems, &model::ShowProblem::error));
        REQUIRE(loaded.performance.scenes.size() == 1);
        CHECK(loaded.performance.scenes[0].graph == lone.scene.Graph());
    }
}

TEST_CASE("every node type's controls are complete and stay within its valid settings", "[node-types]")
{
    for (NodeType type : AllTypes())
    {
        INFO(model::DisplayName(type));
        std::set<std::string> ids;
        bool showsInputs = false;
        Lone shown(type);
        test::FakeNodeContext context(shown.scene);
        context.everyFoldOpen = true;
        for (const auto& control : app::NodeControls(shown.scene.Node(shown.id), context)) // with the param sliders
        {
            INFO("control " << control.id << " " << control.param);
            using Kind = app::Control::Kind;
            CHECK(control.kind != Kind::Params);
            if (control.kind != Kind::Inputs && control.kind != Kind::Text && control.param < 0)
                CHECK(ids.insert(app::RowIdOf(shown.scene.Node(shown.id), control)).second);
            showsInputs |= control.kind == Kind::Inputs;
            switch (control.kind)
            {
                case Kind::Slider:
                case Kind::Checkbox:
                case Kind::Choice:
                {
                    REQUIRE(control.get != nullptr);
                    REQUIRE(control.set != nullptr);
                    CHECK(std::string(control.undo).size() > 0);
                    // Every value the control can set is a valid setting.
                    std::vector<double> values;
                    if (control.kind == Kind::Slider)
                    {
                        CHECK(control.min < control.max);
                        CHECK(control.field != nullptr);
                        const double middle = (control.min + control.max) * 0.5;
                        values = {control.min, control.max, control.integer ? std::floor(middle) : middle};
                    }
                    else if (control.kind == Kind::Checkbox)
                    {
                        CHECK(control.label != nullptr);
                        values = {0.0, 1.0};
                    }
                    else
                    {
                        CHECK_FALSE(control.options.empty());
                        for (size_t i = 0; i < control.options.size(); ++i)
                            values.push_back(static_cast<double>(i));
                    }
                    for (double value : values)
                    {
                        Lone lone(type);
                        model::Node& node = lone.scene.Node(lone.id);
                        control.set(node, value);
                        INFO("set to " << value);
                        CHECK(std::abs(control.get(node) - value) <= 1e-6 * std::max(1.0, std::abs(value))); // some keep doubles
                        CHECK(test::Messages(model::ValidateGraph(lone.scene.Graph())).empty());
                    }
                    break;
                }
                case Kind::Text:
                    CHECK((control.text != nullptr || control.label != nullptr)); // an event: its name
                    break;
                case Kind::Custom:
                    CHECK(control.draw != nullptr);
                    break;
                case Kind::Fold:
                    CHECK(control.label != nullptr);
                    break;
                case Kind::Colour: // test_colour_rows.cpp
                case Kind::Inputs:
                case Kind::Params:
                    break;
            }
        }
        // A node with inputs shows them, so they can be wired.
        Lone lone(type);
        if (model::ParamInput(lone.scene.Node(lone.id), 0) > 0) // modulation inputs sit on their slider rows
            CHECK(showsInputs);
    }
}

TEST_CASE("a whole-number slider shows its value", "[node-types]")
{
    test::HeadlessUi ui;
    int checked = 0;

    for (NodeType type : AllTypes())
    {
        Lone shown(type);
        model::Node& node = shown.scene.Node(shown.id);
        test::FakeNodeContext context(shown.scene);
        context.everyFoldOpen = true;

        for (const auto& control : app::NodeControls(node, context))
        {
            const bool visible = !control.visible || control.visible(node);
            if (control.kind != app::Control::Kind::Slider || !control.integer || !visible)
                continue;

            INFO(model::DisplayName(type) << " " << control.format);
            const double middle = std::floor((control.min + control.max) * 0.5);
            control.set(node, middle);

            const std::string whole = std::to_string(static_cast<int>(middle));
            std::string expected = control.format;
            const size_t number = expected.find("%.0f");
            REQUIRE(number != std::string::npos);
            expected.replace(number, 4, whole);

            CHECK(ui.TextOf(context, shown.id).find(expected) != std::string::npos);
            ++checked;
        }
    }

    CHECK(checked >= 5);
}

TEST_CASE("every node type draws headless in its default state, with its input rows", "[node-types]")
{
    for (NodeType type : AllTypes())
    {
        INFO(model::DisplayName(type));
        Lone lone(type);
        test::FakeNodeContext context(lone.scene);
        test::HeadlessUi ui;
        ui.Frame(context, lone.id);
        ui.Frame(context, lone.id); // and a second frame, as the canvas draws every frame
        const auto inputs = app::NodeInputs(lone.scene.Node(lone.id), context);
        CHECK(context.inputRows.size() == inputs.size() * 2);
        CHECK(context.edits.empty());
        CHECK(context.popups.empty());
        CHECK_FALSE(app::NodeTitle(lone.scene.Node(lone.id), context).empty());
        for (const auto& input : inputs)
            CHECK(model::InputKind(lone.scene.Node(lone.id), input.input) == input.kind);
    }
}

TEST_CASE("every node type can be added from the Add menu, as a valid node", "[node-types]")
{
    for (NodeType type : AllTypes())
    {
        const auto& ui = app::Ui(type);
        INFO(model::DisplayName(type));
        CHECK_FALSE(ui.addItems.empty());
        CHECK(ui.width > 0.f);
        for (const auto& item : ui.addItems)
        {
            INFO(item.label);
            test::NodeScene scene;
            model::Graph& graph = scene.Graph();
            if (type == NodeType::Viewport)
                graph = model::Graph{};
            if (item.available != nullptr && !item.available(graph))
                continue;
            const std::string id = model::AddNode(graph, type, 0.f, 0.f);
            if (item.configure != nullptr)
                item.configure(*graph.Find(id));
            CHECK(test::Messages(model::ValidateGraph(graph)).empty());
        }
    }
}
