// Dropping a node on a wire (model/WireInsert.hpp): which pins it takes, and what the edit keeps.

#include "model/Document.hpp"
#include "model/Groups.hpp"
#include "model/WireInsert.hpp"
#include "model/nodes/NodeDef.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>

using namespace gv::model;

namespace {

/// A graph with a viewport, and a helper to add and wire nodes.
struct Patch {
    Graph graph;
    std::string viewport{AddNode(graph, NodeType::Viewport, 0.f, 0.f)};

    auto Add(NodeType type) -> std::string
    {
        return AddNode(graph, type, 0.f, 0.f);
    }

    /// Wires `from` into `to`'s input, and returns the wire.
    auto Wire(const std::string& from, const std::string& to, int input = 0) -> gv::model::Wire
    {
        REQUIRE(Connect(graph, from, to, input));
        return *graph.WireInto(to, input);
    }

    /// The input of `node`'s setting `name`.
    auto Setting(const std::string& node, const char* name) -> int
    {
        const Node& found = *graph.Find(node);
        return ParamInput(found, ParamIndex(found, name));
    }

    /// Drops `node` on `wire`, and checks it ends up in between.
    void CheckInserts(const std::string& node, const gv::model::Wire& wire, Insertion expected)
    {
        const auto pins = FindInsertion(graph, node, wire);
        REQUIRE(pins);
        CHECK(*pins == expected);

        InsertOnWire(graph, node, wire, *pins);
        CHECK(ValidateGraph(graph).empty());

        const auto* in = graph.WireInto(node, expected.input);
        REQUIRE(in);
        CHECK(in->fromNode == wire.fromNode);

        const auto* out = graph.WireInto(wire.toNode, WireInput(graph, wire));
        REQUIRE(out);
        CHECK(out->fromNode == node);
        CHECK(out->fromOutput == expected.output);
    }
};

} // namespace

TEST_CASE("a node in a group goes on a wire in there, checked with the scene round it")
{
    Patch patch;
    const std::string video = patch.Add(NodeType::VideoSource);
    const std::string first = patch.Add(NodeType::Contrast);
    const std::string contrast = patch.Add(NodeType::Contrast);
    patch.Wire(video, first);
    patch.Wire(first, patch.viewport);
    const std::vector<std::string> path{GroupNodes(patch.graph, {video, first, contrast})};
    const Graph& inside = *GraphInside(patch.graph, path);
    const gv::model::Wire wire = *inside.WireInto(first, 0);

    CHECK(FindInsertion(patch.graph, path, contrast, wire) == Insertion{0, 0});
    CHECK_FALSE(FindInsertion(inside, contrast, wire)); // on its own it has no viewport
    CHECK_FALSE(FindInsertion(patch.graph, std::vector<std::string>{"gone"}, contrast, wire));
}

TEST_CASE("a Blend takes a picture wire in A, before its Amount setting's pin")
{
    Patch patch;
    const auto video = patch.Add(NodeType::VideoSource);
    const auto blend = patch.Add(NodeType::Blend);

    patch.CheckInserts(blend, patch.Wire(video, patch.viewport), {0, 0});
}

TEST_CASE("a node goes in between on a 3D wire and on a field wire")
{
    Patch patch;
    const auto box = patch.Add(NodeType::Box);
    const auto camera = patch.Add(NodeType::Camera);
    const auto transform = patch.Add(NodeType::Transform);
    patch.CheckInserts(transform, patch.Wire(box, camera), {0, 0});

    const auto position = patch.Add(NodeType::Position);
    const auto draw = patch.Add(NodeType::DrawField);
    const auto maths = patch.Add(NodeType::FieldMath);
    patch.CheckInserts(maths, patch.Wire(position, draw), {0, 0});
}

TEST_CASE("a number wire into a setting takes a node in between, keeping the setting's amount")
{
    Patch patch;
    const auto lfo = patch.Add(NodeType::Lfo);
    const auto video = patch.Add(NodeType::VideoSource);
    const auto contrast = patch.Add(NodeType::Contrast);
    const auto maths = patch.Add(NodeType::Math);
    patch.Wire(video, contrast);
    const int amount = patch.Setting(contrast, "contrast");
    const auto wire = patch.Wire(lfo, contrast, amount);
    patch.graph.Find(contrast)->depths["contrast"] = 0.25f;

    patch.CheckInserts(maths, wire, {0, 0});

    CHECK(patch.graph.Find(contrast)->depths.at("contrast") == 0.25f);
    CHECK(patch.graph.WireInto(contrast, amount)->param == "contrast");
    CHECK(patch.graph.Find(maths)->depths.empty()); // the usual starting amount
}

TEST_CASE("an audio node goes in between on an audio wire")
{
    Patch patch;
    const auto audio = patch.Add(NodeType::AudioIn);
    const auto listener = patch.Add(NodeType::Band);
    const auto band = patch.Add(NodeType::Band);

    patch.CheckInserts(band, patch.Wire(audio, listener), {0, 0});
}

TEST_CASE("a node doesn't go on a wire of a kind it doesn't take")
{
    Patch patch;
    const auto video = patch.Add(NodeType::VideoSource);
    const auto transform = patch.Add(NodeType::Transform);
    const auto picture = patch.Wire(video, patch.viewport);
    CHECK_FALSE(FindInsertion(patch.graph, transform, picture));

    // An Envelope hears audio but gives a number, which the audio's destination doesn't take.
    const auto audio = patch.Add(NodeType::AudioIn);
    const auto listener = patch.Add(NodeType::Band);
    const auto envelope = patch.Add(NodeType::Envelope);
    const auto heard = patch.Wire(audio, listener);
    CHECK_FALSE(FindInsertion(patch.graph, envelope, heard));
}

TEST_CASE("a node that would make a loop doesn't go on the wire")
{
    Patch patch;
    const auto video = patch.Add(NodeType::VideoSource);
    const auto contrast = patch.Add(NodeType::Contrast);
    const auto blend = patch.Add(NodeType::Blend);
    const auto wire = patch.Wire(video, contrast);
    patch.Wire(contrast, patch.viewport);
    patch.Wire(contrast, blend, 1); // the Blend's B comes from after the wire

    CHECK(CanTakeWire(patch.graph, blend));
    CHECK_FALSE(FindInsertion(patch.graph, blend, wire));
}

TEST_CASE("a node that's already wired where it would go only moves")
{
    Patch patch;
    const auto video = patch.Add(NodeType::VideoSource);
    const auto other = patch.Add(NodeType::VideoSource);
    const auto contrast = patch.Add(NodeType::Contrast);
    const auto blend = patch.Add(NodeType::Blend);
    const auto wire = patch.Wire(video, patch.viewport);

    patch.Wire(other, blend, 0); // A is taken: B isn't used instead
    CHECK_FALSE(FindInsertion(patch.graph, blend, wire));

    patch.Wire(contrast, blend, 1); // its output is taken
    CHECK_FALSE(FindInsertion(patch.graph, contrast, wire));
    CHECK_FALSE(CanTakeWire(patch.graph, contrast));

    CHECK_FALSE(FindInsertion(patch.graph, patch.viewport, wire));
    CHECK_FALSE(FindInsertion(patch.graph, video, wire));
}

TEST_CASE("a node with only a setting wired still goes in, and keeps that wire")
{
    Patch patch;
    const auto lfo = patch.Add(NodeType::Lfo);
    const auto video = patch.Add(NodeType::VideoSource);
    const auto contrast = patch.Add(NodeType::Contrast);
    const auto saturation = patch.Add(NodeType::Saturation);
    const int amount = patch.Setting(contrast, "contrast");
    patch.Wire(lfo, contrast, amount);
    const auto wire = patch.Wire(video, patch.viewport);
    patch.Wire(video, saturation); // another wire from the same source

    patch.CheckInserts(contrast, wire, {0, 0});

    CHECK(patch.graph.WireInto(contrast, amount)->fromNode == lfo);
    CHECK(patch.graph.WireInto(saturation, 0)->fromNode == video);
    CHECK(patch.graph.wires.size() == 4);
}

TEST_CASE("a switcher's inputs keep their places when a node goes in on one")
{
    Patch patch;
    const auto first = patch.Add(NodeType::VideoSource);
    const auto second = patch.Add(NodeType::VideoSource);
    const auto switcher = patch.Add(NodeType::Switcher);
    const auto contrast = patch.Add(NodeType::Contrast);
    patch.Wire(first, switcher, 0);
    const auto wire = patch.Wire(second, switcher, 1);
    patch.Wire(switcher, patch.viewport);

    patch.CheckInserts(contrast, wire, {0, 0});

    CHECK(patch.graph.WireInto(switcher, 0)->fromNode == first);
    CHECK(patch.graph.WireInto(switcher, 1)->fromNode == contrast);
}

TEST_CASE("moving a node onto a wire is one undo step")
{
    Patch patch;
    const auto video = patch.Add(NodeType::VideoSource);
    const auto contrast = patch.Add(NodeType::Contrast);
    const auto wire = patch.Wire(video, patch.viewport);
    Performance performance;
    performance.scenes.resize(1);
    performance.scenes[0].graph = patch.graph;
    Document document(performance, "");

    const auto errors = TryEditGraph(
        document, 0,
        [&](Graph& graph) {
            graph.Find(contrast)->x = 100.f;
            InsertOnWire(graph, contrast, wire, {0, 0});
        },
        "Wire In Node");

    REQUIRE(errors.empty());
    CHECK(document.Get().scenes[0].graph.wires.size() == 2);

    document.Undo();

    CHECK(document.Get().scenes[0].graph == patch.graph);
    CHECK_FALSE(document.CanUndo());
}
