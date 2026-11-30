// A 3D View's graph compiled to shader text and uniforms (scene3d/Scene3dShader.hpp). That the text compiles:
// tests/gl/test_scene3d_shader.cpp.

#include "nodes/NodeTestKit.hpp"

#include "scene3d/Scene3dShader.hpp"

#include <algorithm>

using namespace gv;
using model::NodeType;

namespace {

constexpr int kShape = static_cast<int>(model::View3dInput::Shape);
constexpr int kCamera = static_cast<int>(model::View3dInput::Camera);

/// A scene with a 3D View, and a Terrain into its Shape and a Camera into its Camera as asked.
struct Scene3d
{
    explicit Scene3d(bool withTerrain, bool withCamera)
    {
        view = scene.Add(NodeType::View3d);
        if (withTerrain)
            model::Connect(scene.Graph(), terrain = scene.Add(NodeType::Terrain), view, kShape);
        if (withCamera)
            model::Connect(scene.Graph(), camera = scene.Add(NodeType::Camera), view, kCamera);
        REQUIRE(model::ValidateGraph(scene.Graph()).empty());
    }
    auto Shader() -> scene3d::SceneShader { return scene3d::GenerateShader(scene.Graph(), scene.Node(view)); }

    test::NodeScene scene;
    std::string view, terrain, camera;
};

auto Contains(const std::string& text, const std::string& part) -> bool
{
    return text.find(part) != std::string::npos;
}

/// Every param of `nodes`, as (node id, param name), in order.
auto ParamsOf(test::NodeScene& scene, const std::vector<std::string>& nodes) -> std::vector<std::pair<std::string, std::string>>
{
    std::vector<std::pair<std::string, std::string>> params;
    for (const auto& id : nodes)
    {
        for (const auto& param : model::ParamsFor(scene.Node(id)))
            params.emplace_back(id, param.name);
    }
    return params;
}

/// Each uniform is declared in the text once, and the uniforms are exactly `expected`'s params.
void CheckUniforms(const scene3d::SceneShader& shader, const std::vector<std::pair<std::string, std::string>>& expected)
{
    std::vector<std::pair<std::string, std::string>> listed;
    for (const auto& uniform : shader.uniforms)
    {
        listed.emplace_back(uniform.nodeId, uniform.param);
        const std::string declaration = "uniform float " + uniform.name + ";";
        CHECK(Contains(shader.text, declaration));
        CHECK(shader.text.find(declaration) == shader.text.rfind(declaration));
    }
    CHECK(listed == expected);
    for (const char* frame : scene3d::kFrameUniforms)
        CHECK(Contains(shader.text, std::string(" ") + frame + ";"));
}

} // namespace

TEST_CASE("3d shader: a Terrain into a 3D View, seen through the default camera", "[scene3d]")
{
    Scene3d scene(true, false);
    const auto shader = scene.Shader();
    CHECK(shader.text.starts_with("#version 410\n"));
    CHECK(Contains(shader.text, "float Shape0(vec3 p, float lod)\n{\n    return p.y - TerrainGround(p.xz, lod, u0_height, u0_roughness, u0_scale, u0_seed);"));
    CHECK(Contains(shader.text, "float Scene(vec3 p, float lod)\n{\n    return Shape0(p, lod);\n}"));
    CHECK(Contains(shader.text, "    gSway = 0.5;\n    gRide = 0.3;\n    gPitch = 0.0;\n    gYaw = 0.0;\n    gFov = 40.0;\n"));
    CheckUniforms(shader, ParamsOf(scene.scene, {scene.terrain}));
}

TEST_CASE("3d shader: a Terrain and a Camera into a 3D View", "[scene3d]")
{
    Scene3d scene(true, true);
    const auto shader = scene.Shader();
    CHECK(Contains(shader.text, "return Shape0(p, lod);"));
    CHECK(Contains(shader.text, "    gSway = u1_sway;\n    gRide = u1_height;\n    gPitch = u1_pitch;\n    gYaw = u1_yaw;\n    gFov = u1_fieldOfView;\n"));
    CheckUniforms(shader, ParamsOf(scene.scene, {scene.terrain, scene.camera}));
    CHECK(shader.uniforms.at(4) == scene3d::ShaderUniform{"u1_speed", scene.camera, "speed"});
}

TEST_CASE("3d shader: a 3D View with nothing wired in shows only the sky", "[scene3d]")
{
    Scene3d scene(false, false);
    const auto shader = scene.Shader();
    CHECK(Contains(shader.text, "float Scene(vec3 p, float lod)\n{\n    return 1e4;\n}"));
    CHECK_FALSE(Contains(shader.text, "Shape0"));
    CHECK(Contains(shader.text, "gFov = 40.0;"));
    CheckUniforms(shader, {});
}

TEST_CASE("3d shader: the text changes with the wiring only, never with a setting", "[scene3d]")
{
    Scene3d scene(true, true);
    const auto shader = scene.Shader();
    CHECK(scene.Shader().text == shader.text); // the same graph, the same text

    // Moving sliders changes the uniforms' values, not the text.
    auto& terrain = scene.scene.Node(scene.terrain);
    model::ParamsOf<model::TerrainParams>(terrain).height = 0.9f;
    model::ParamsOf<model::CameraParams>(scene.scene.Node(scene.camera)).fieldOfView = 90.f;
    const auto moved = scene.Shader();
    CHECK(moved.text == shader.text);
    CHECK(moved.uniforms == shader.uniforms);
    const auto values = scene3d::UniformValues(scene.scene.Graph(), moved, {});
    CHECK(values == std::vector<float>{0.9f, 0.5f, 1.f, 0.f, 0.4f, 0.5f, 0.3f, 0.f, 0.f, 90.f});

    // A Number wire moves its uniform: an LFO at its top, at full depth, takes Height to the end of its track.
    const std::string lfo = scene.scene.Add(NodeType::Lfo);
    REQUIRE(model::Connect(scene.scene.Graph(), lfo, scene.terrain, model::ParamInput(terrain, 0)));
    CHECK(scene.Shader().text == shader.text);
    CHECK(scene3d::UniformValues(scene.scene.Graph(), moved, {{lfo, 1.f}}).at(0) == 1.f);

    // The same scene with other ids (another show, say) is the same text, so it can share a compiled shader.
    Scene3d other(false, false);
    other.scene.Add(NodeType::Terrain); // terrain-1, unwired
    const std::string terrain2 = other.scene.Add(NodeType::Terrain);
    const std::string camera = other.scene.Add(NodeType::Camera);
    model::Connect(other.scene.Graph(), terrain2, other.view, kShape);
    model::Connect(other.scene.Graph(), camera, other.view, kCamera);
    CHECK(other.Shader().text == shader.text);

    // Unwiring the camera changes it.
    model::Disconnect(scene.scene.Graph(), scene.view, kCamera);
    CHECK(scene.Shader().text != shader.text);
}

TEST_CASE("3d shader: a uniform whose node is gone reads 0", "[scene3d]")
{
    Scene3d scene(true, false);
    const auto shader = scene.Shader();
    model::RemoveNode(scene.scene.Graph(), scene.terrain);
    CHECK(scene3d::UniformValues(scene.scene.Graph(), shader, {}) == std::vector<float>(4, 0.f));
}
