#pragma once

// A small patch of 3D object nodes, for the tests of their previews.

#include "nodes/NodeTestKit.hpp"

namespace gv::test {

/// Box -> red Material -> Transform -> Camera, and a Sphere on its own.
struct ObjectPatch {
    ObjectPatch()
    {
        model::Graph& graph = scene.Graph();
        model::ParamsOf<model::MaterialParams>(scene.Node(material)).green = 0.f;
        model::ParamsOf<model::MaterialParams>(scene.Node(material)).blue = 0.f;
        model::Connect(graph, box, material, model::kMaterialObjectInput);
        model::Connect(graph, material, transform, 0);
        model::Connect(graph, transform, camera, 0);
        model::FollowWires(graph);
    }

    NodeScene scene;
    std::string box{scene.Add(model::NodeType::Box)};
    std::string material{scene.Add(model::NodeType::Material)};
    std::string transform{scene.Add(model::NodeType::Transform)};
    std::string camera{scene.Add(model::NodeType::Camera)};
    std::string sphere{scene.Add(model::NodeType::Sphere)};
};

} // namespace gv::test
