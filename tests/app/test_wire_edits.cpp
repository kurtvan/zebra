// What dragging a wire does to a graph, for both graphs (app/WireEdits.hpp): the model's own
// changes and errors, and the words for a wire that can't be.

#include "app/WireEdits.hpp"
#include "nodes/NodeTestKit.hpp"

using namespace gv;
using namespace gv::app;
using model::NodeType;

TEST_CASE("wire edits: they connect, move and disconnect as the model does", "[graph3d]")
{
    test::NodeScene scene;
    const std::string noise = scene.Add(NodeType::Noise);
    const std::string octaves = scene.Add(NodeType::Octaves);
    const std::string draw = scene.Add(NodeType::DrawField);
    const WireEnd out{noise, true, 0, {}};
    const WireEnd in{octaves, false, 0, {}};
    model::Graph wired = scene.Graph();
    model::Connect(wired, noise, octaves, 0);

    model::Graph graph = scene.Graph();
    CHECK(WhyNot(ConnectPins(in, out), graph).empty()); // whichever was first
    CHECK(ConnectPins(in, out).change(graph));
    CHECK(graph == wired);

    const model::Wire wire = graph.wires.front();
    model::Graph moved = scene.Graph();
    model::Connect(moved, noise, draw, 0);
    CHECK(MoveWire(wire, {draw, false, 0, {}}).change(graph));
    CHECK(graph == moved);
    CHECK(DisconnectWire(graph.wires.front()).change(graph));
    CHECK(graph == scene.Graph());
}

TEST_CASE("wire edits: a wire to a node that's gone is refused, and isn't lost", "[graph3d]")
{
    test::NodeScene scene;
    const std::string noise = scene.Add(NodeType::Noise);
    const std::string octaves = scene.Add(NodeType::Octaves);
    model::Connect(scene.Graph(), noise, octaves, 0);
    const WireEnd gone{"gone", false, 0, {}};
    const auto words = [&](const WireEdit& edit) {
        return JoinErrorMessages(WhyNot(edit, scene.Graph()));
    };

    CHECK(words(ConnectPins({noise, true, 0, {}}, gone)) == "That node isn't there any more.");
    CHECK(words(MoveWire(scene.Graph().wires.front(), gone)) == "That node isn't there any more.");
}
