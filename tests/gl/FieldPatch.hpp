#pragma once

// Field patches built node by node as a Camera's objects, and drawing them: for the tests of field objects.

#include "field/FieldCompiler.hpp"
#include "gl/CameraPicture.hpp"
#include "model/nodes/FieldMathNode.hpp"

#include <catch2/catch_test_macros.hpp>

#include <memory>

namespace gv::test {

using model::NodeType;

/// A field patch, built node by node.
struct Patch {
    auto Add(NodeType type, const std::vector<std::string>& inputs = {}) -> std::string
    {
        const std::string id = model::AddNode(graph, type, 0.f, 0.f);
        Wire(inputs, id);
        return id;
    }
    auto Maths(model::FieldOp op, const std::vector<std::string>& inputs) -> std::string
    {
        const std::string id = model::AddNode(graph, NodeType::FieldMath, 0.f, 0.f);
        graph.Find(id)->params = model::FieldMathDefaults(op); // before its wires, which it records
        Wire(inputs, id);
        return id;
    }
    void Wire(const std::vector<std::string>& inputs, const std::string& id)
    {
        for (size_t i = 0; i < inputs.size(); ++i)
            model::Connect(graph, inputs[i], id, static_cast<int>(i));
    }
    auto Position(model::Axis axis) -> std::string
    {
        const std::string id = Add(NodeType::Position);
        model::ParamsOf<model::PositionParams>(*graph.Find(id)).axis = axis;
        return id;
    }
    auto Constant(float value) -> std::string
    {
        const std::string id = Add(NodeType::Constant);
        model::ParamsOf<model::ConstantParams>(*graph.Find(id)).value = value;
        return id;
    }
    /// The distance from the origin: a ball, its radius the shape's level.
    auto Ball() -> std::string
    {
        return Maths(model::FieldOp::Length, {Position(model::Axis::X), Position(model::Axis::Y),
                                              Position(model::Axis::Z)});
    }
    /// `field` with noise added: bumps `height` high.
    auto Bumpy(const std::string& field, float height) -> std::string
    {
        const std::string noise = Add(NodeType::Noise);
        auto& params = model::ParamsOf<model::NoiseParams>(*graph.Find(noise));
        params.threeD = true;
        params.scale = 0.4f; // big enough not to fade 5 from the camera in so small a picture
        const std::string bumps = Maths(model::FieldOp::Multiply, {noise, Constant(height)});
        return Maths(model::FieldOp::Add, {field, bumps});
    }
    /// The space where `field` is below `level` as an object, in colour.
    auto Shape(const std::string& field, float level, Vec3 at = {}, Vec3 colour = {1.f, 0.f, 0.f})
        -> scene3d::DrawnObject
    {
        scene3d::DrawnObject object;
        object.field = scene3d::ObjectField{field::Compile(graph, field), {}, level};
        REQUIRE(object.field->program.error.empty());
        object.field->uniforms = field::UniformValues(object.field->program, graph, {});
        std::copy(at.begin(), at.end(), object.transform.begin() + 12);
        object.material.colour = colour;
        return object;
    }
    /// The ground as high as `field`, red when low, green when high, blue where it's steep.
    auto Ground(const std::string& field, float ceiling) -> scene3d::DrawnObject
    {
        scene3d::DrawnObject object = Shape(field, 0.f);
        object.field->ground = scene3d::GroundSurface{.ceiling = ceiling,
                                                      .low = 0.f,
                                                      .high = 1.f,
                                                      .lowColour = {1.f, 0.f, 0.f},
                                                      .highColour = {0.f, 1.f, 0.f},
                                                      .steepColour = {0.f, 0.f, 1.f},
                                                      .steepness = 0.9f};
        return object;
    }
    model::Graph graph;
};

/// Draws `scene` with a shader of its own.
inline void DrawFields(DrawnCamera& drawn, scene3d::Scene& scene)
{
    scene.surfacesGlsl = scene3d::SurfacesGlsl(scene.objects);
    auto shader = std::make_shared<scene3d::FieldSurfacesShader>(scene.surfacesGlsl);
    INFO(shader->Error());
    REQUIRE(shader->Ok());
    drawn.camera.UseFieldShader(std::move(shader));
    drawn.Draw(scene);
}

inline constexpr Vec3 kBackground{0.f, 0.f, 1.f}; // LookingAtOrigin's
inline constexpr int kMiddle = kPictureSize / 2;

} // namespace gv::test
