// The Join objects node: model/nodes/JoinObjectsNode.cpp, app/nodes/JoinObjectsNode.cpp, and how many objects
// a Camera sees through it (model/SceneObjects.hpp). Where they end up: scene3d/test_transforms.cpp.

#include "nodes/NodeTestKit.hpp"

#include "model/SceneObjects.hpp"

using namespace gv;
using model::JoinObjectsParams;
using model::NodeType;
using model::ObjectCount;

namespace {

/// Wires `from` into the first `inputs` inputs of `to`.
void WireRepeatedly(test::NodeScene& scene,
                    const std::string& from,
                    const std::string& to,
                    int inputs)
{
    for (int input = 0; input < inputs; ++input)
        REQUIRE(model::Connect(scene.Graph(), from, to, input));
}

} // namespace

TEST_CASE("join objects: 3D objects in, always with a free input, one 3D object out",
          "[node:joinObjects]")
{
    test::NodeScene scene;
    const std::string join = scene.Add(NodeType::JoinObjects);
    CHECK(join == "join-1");
    CHECK(model::OutputKind(scene.Node(join)) == model::PortKind::Scene3D);
    CHECK(model::InputCount(scene.Node(join)) == 1);

    REQUIRE(model::Connect(scene.Graph(), scene.Add(NodeType::Box), join, 0));
    REQUIRE(model::Connect(scene.Graph(), scene.Add(NodeType::Light), join, 1));
    CHECK(model::ParamsOf<JoinObjectsParams>(scene.Node(join)).slots == 3);
    CHECK(model::ValidateGraph(scene.Graph()).empty());

    test::FakeNodeContext context(scene);
    const auto rows = app::NodeInputs(scene.Node(join), context);
    REQUIRE(rows.size() == 3);
    CHECK(rows[2].label == "Object 3");

    // Saved and opened again, wires and all.
    const auto loaded = model::ParsePerformance(model::SerializePerformance(scene.performance));
    REQUIRE(loaded.ok);
    CHECK(loaded.performance.scenes.at(0).graph == scene.Graph());
}

TEST_CASE("join objects: takes 64 objects, and no more", "[node:joinObjects]")
{
    test::NodeScene scene;
    const std::string join = scene.Add(NodeType::JoinObjects);
    const std::string box = scene.Add(NodeType::Box);
    WireRepeatedly(scene, box, join, 64);
    CHECK(model::ValidateGraph(scene.Graph()).empty());
    CHECK(test::Messages(model::ConnectErrors(scene.Graph(), box, join, 64)) ==
          std::vector<std::string>{"Join objects: it takes at most 64 3D objects."});
}

TEST_CASE("join objects: a Camera counts every object that reaches it, and refuses more than 1000",
          "[node:joinObjects]")
{
    test::NodeScene scene;
    const std::string camera = scene.Add(NodeType::Camera);
    const std::string join = scene.Add(NodeType::JoinObjects);
    const std::string transform = scene.Add(NodeType::Transform);
    WireRepeatedly(scene, scene.Add(NodeType::Box), join, 2);
    REQUIRE(model::Connect(scene.Graph(), scene.Add(NodeType::Light), join, 2));
    REQUIRE(model::Connect(scene.Graph(), join, transform, 0));
    WireRepeatedly(scene, transform, camera, 3);
    CHECK(model::CountObjects(scene.Graph(), scene.Node(camera)) == ObjectCount{6, 3});
    CHECK(model::ValidateGraph(scene.Graph()).empty());

    // 64 of 64 of them: far too many, and counted without walking to each.
    const std::string many = scene.Add(NodeType::JoinObjects);
    const std::string more = scene.Add(NodeType::JoinObjects);
    WireRepeatedly(scene, transform, many, 64);
    WireRepeatedly(scene, many, more, 64);
    CHECK(model::ValidateGraph(scene.Graph()).empty()); // no Camera sees them yet
    CHECK(test::Messages(model::ConnectErrors(scene.Graph(), more, camera, 3)) ==
          std::vector<std::string>{"Camera: more than 1000 3D objects reach it, counting each way "
                                   "one is wired in. Wire in fewer."});
}
