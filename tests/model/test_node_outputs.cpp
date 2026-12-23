// Nodes with several named outputs: wires from a chosen one, show files, values per output, and old
// shows saving unchanged.
#include "TwoOutputDef.hpp"

#include "model/Graph.hpp"
#include "model/PerformanceJson.hpp"
#include "model/nodes/NodeDef.hpp"

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include <fstream>
#include <set>
#include <sstream>
#include <string_view>

using namespace gv::model;
using gv::model::testing::TwoOutputLfo;

namespace {

auto ReadFile(const std::string& path) -> std::string
{
    std::ifstream in(path);
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
}

/// An LFO wired into two Contrast nodes' "contrast": from `first` and `second` of its outputs.
struct TwoContrasts {
    Graph graph;
    std::string lfo;
    std::string a;
    std::string b;
};

auto WireTwoContrasts(int first, int second) -> TwoContrasts
{
    TwoContrasts made;
    Graph& graph = made.graph;
    AddNode(graph, NodeType::Viewport, 0, 0);
    made.lfo = AddNode(graph, NodeType::Lfo, 0, 0);
    made.a = AddNode(graph, NodeType::Contrast, 0, 0);
    made.b = AddNode(graph, NodeType::Contrast, 0, 0);

    const int contrastInput =
        ParamInput(*graph.Find(made.a), ParamIndex(*graph.Find(made.a), "contrast"));
    Connect(graph, made.lfo, made.a, contrastInput, {}, first);
    Connect(graph, made.lfo, made.b, contrastInput, {}, second);
    return made;
}

auto ShowWith(const Graph& graph) -> Performance
{
    Performance performance;
    performance.scenes.push_back({.id = "s1", .name = "One", .graph = graph});
    return performance;
}

} // namespace

TEST_CASE("a node type has at most one output unless it lists several, each named once",
          "[outputs]")
{
    for (const NodeDef& def : NodeDefs())
    {
        Node node;
        node.type = def.type;
        node.params = def.defaults;
        const auto outputs = Outputs(node);
        INFO(def.jsonName);

        if (def.outputsFor == nullptr)
            REQUIRE(outputs.size() <= 1);

        std::set<std::string_view> names;
        for (const auto& output : outputs)
            CHECK(names.insert(output.name).second);

        if (!outputs.empty())
            CHECK(OutputKind(node) == outputs[0].kind);
    }
}

TEST_CASE("a wire from a node's second output keeps its name, and its value is keyed apart",
          "[outputs]")
{
    const TwoOutputLfo lfo;
    const auto made = WireTwoContrasts(0, 1);

    REQUIRE(made.graph.wires.size() == 2);
    const Wire* high = made.graph.WireInto(made.b, made.graph.wires[1].toInput);
    REQUIRE(high != nullptr);
    CHECK(high->fromOutput == 1);
    CHECK(high->outputName == "high");
    CHECK(SignalKey(*high) == made.lfo + ".1");
    CHECK(SignalKey(made.lfo, 0) == made.lfo);
    CHECK(ValidateGraph(made.graph).empty());
}

TEST_CASE("two outputs of one node drive two settings with their own values", "[outputs]")
{
    const TwoOutputLfo lfo;
    const auto made = WireTwoContrasts(0, 1);

    const SignalValues signals = EvaluateSignals(made.graph, {});
    CHECK(signals.at(made.lfo) == gv::model::testing::kLowValue);
    CHECK(signals.at(made.lfo + ".1") == gv::model::testing::kHighValue);

    const Node a = ModulatedNode(made.graph, *made.graph.Find(made.a), signals);
    const Node b = ModulatedNode(made.graph, *made.graph.Find(made.b), signals);
    const float set = ParamsOf<ContrastParams>(*made.graph.Find(made.a)).contrast;
    CHECK(ParamsOf<ContrastParams>(a).contrast < set);
    CHECK(ParamsOf<ContrastParams>(b).contrast > set);
}

TEST_CASE("a show saves a wire's output by name, and only from a node with several", "[outputs]")
{
    const TwoOutputLfo lfo;
    const auto made = WireTwoContrasts(1, 0);
    const std::string text = SerializePerformance(ShowWith(made.graph));

    CHECK(text.find("\"output\": \"high\"") != std::string::npos);
    CHECK(text.find("\"output\": \"low\"") != std::string::npos);

    const auto reopened = ParsePerformance(text);
    REQUIRE(reopened.ok);
    CHECK(reopened.performance.scenes[0].graph == made.graph);
    CHECK(SerializePerformance(reopened.performance) == text);
}

TEST_CASE("a wire with no output name comes from the first output", "[outputs]")
{
    const TwoOutputLfo lfo;
    const auto made = WireTwoContrasts(1, 1);
    auto show = nlohmann::json::parse(SerializePerformance(ShowWith(made.graph)));
    for (auto& wire : show["scenes"][0]["graph"]["wires"])
        wire.erase("output");

    const auto reopened = ParsePerformance(show.dump());
    REQUIRE(reopened.ok);
    for (const Wire& wire : reopened.performance.scenes[0].graph.wires)
        CHECK(wire.fromOutput == 0);
}

TEST_CASE("a wire follows its output by name when outputs are reordered, and goes when it does",
          "[outputs]")
{
    TwoContrasts made;
    {
        const TwoOutputLfo lfo;
        made = WireTwoContrasts(0, 1);
    }

    {
        const TwoOutputLfo reordered(true);
        Graph graph = made.graph;
        FollowWires(graph);
        REQUIRE(graph.wires.size() == 2);
        CHECK(graph.WireInto(made.a, graph.wires[0].toInput)->fromOutput == 1); // "low", now second
        CHECK(graph.WireInto(made.b, graph.wires[0].toInput)->fromOutput == 0); // "high", now first
    }

    const TwoOutputLfo onlyLow(false, true);
    Graph graph = made.graph;
    FollowWires(graph);
    REQUIRE(graph.wires.size() == 1);
    CHECK(graph.wires[0].toNode == made.a);
}

TEST_CASE("a show whose wire names an output its node doesn't have opens without that wire",
          "[outputs]")
{
    const TwoOutputLfo lfo;
    const auto made = WireTwoContrasts(0, 1);
    auto show = nlohmann::json::parse(SerializePerformance(ShowWith(made.graph)));
    for (auto& wire : show["scenes"][0]["graph"]["wires"])
    {
        if (wire.value("output", "") == "high")
            wire["output"] = "gone";
    }

    const auto reopened = ParsePerformance(show.dump());
    REQUIRE(reopened.ok);
    CHECK(reopened.performance.scenes[0].graph.wires.size() == 1);
    CHECK_FALSE(reopened.issues.empty());
}

TEST_CASE("a wire from an output a node doesn't have is an error", "[outputs]")
{
    auto made = WireTwoContrasts(0, 0);
    made.graph.wires[0].fromOutput = 1;
    const auto errors = ValidateGraph(made.graph);
    REQUIRE_FALSE(errors.empty());
    CHECK(errors[0].message.find("has no output 2") != std::string::npos);
}

TEST_CASE("old and example shows save the same each time, with no output names", "[outputs]")
{
    for (const std::string path :
         {std::string(GV_TEST_FIXTURES_DIR) + "/govtech-nov-6th.json",
          std::string(GV_EXAMPLES_DIR) + "/field-space/field-space.json",
          std::string(GV_EXAMPLES_DIR) + "/timeline-render/timeline-render.json"})
    {
        INFO(path);
        const auto opened = ParsePerformance(ReadFile(path));
        REQUIRE(opened.ok);
        const std::string saved = SerializePerformance(opened.performance);
        CHECK(saved.find("\"output\"") == std::string::npos);

        const auto reopened = ParsePerformance(saved);
        REQUIRE(reopened.ok);
        CHECK(SerializePerformance(reopened.performance) == saved);
    }
}
