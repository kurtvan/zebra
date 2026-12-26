// The Material node: model/nodes/MaterialNode.cpp, app/nodes/MaterialNode.cpp. Which objects it
// paints: scene3d/test_materials.cpp. What it looks like: gl/test_material_draw.cpp.

#include "nodes/NodeTestKit.hpp"

#include "app/nodes/AddMenu.hpp"

using namespace gv;
using model::MaterialParams;
using model::NodeType;

TEST_CASE("material: a 3D object and a picture in, a 3D object out, all settings modulatable",
          "[node:material]")
{
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::Material);
    const auto& node = scene.Node(id);
    CHECK(id == "material-1");
    CHECK(model::OutputKind(node) == model::PortKind::Scene3D);
    CHECK(model::InputKind(node, model::kMaterialObjectInput) == model::PortKind::Scene3D);
    CHECK(model::InputKind(node, model::kMaterialPictureInput) == model::PortKind::Picture);
    CHECK(app::Ui(NodeType::Material).folder == app::AddFolder::Scene3D);

    for (const char* setting :
         {"red", "green", "blue", "glow", "unlit", "tileX", "tileY", "offsetX", "offsetY"})
        CHECK(model::ParamIndex(node, setting) >= 0);

    test::FakeNodeContext context(scene);
    const auto rows = app::NodeInputs(node, context);
    REQUIRE(rows.size() == 2);
    CHECK(rows[1].label == "Picture");
    CHECK(rows[0].label == "Object");
    CHECK(std::string(model::InputHelp(scene.Node(material), rows[0].input))
              .find("nearest an object wins") != std::string::npos);
}

TEST_CASE("material: paints objects, several at once too, but not a light on its own",
          "[node:material]")
{
    test::NodeScene scene;
    const std::string material = scene.Add(NodeType::Material);
    for (NodeType type : {NodeType::Box, NodeType::Transform, NodeType::Material})
        CHECK(model::ConnectErrors(scene.Graph(), scene.Add(type), material, 0).empty());

    const std::vector<std::string> refused{"Material: a Light has no surface to paint. Its colour "
                                           "is a setting of the Light."};
    const std::string light = scene.Add(NodeType::Light);
    const std::string moved = scene.Add(NodeType::Transform);
    REQUIRE(model::Connect(scene.Graph(), light, moved, 0));
    CHECK(test::Messages(model::ConnectErrors(scene.Graph(), light, material, 0)) == refused);
    CHECK(test::Messages(model::ConnectErrors(scene.Graph(), moved, material, 0)) == refused);

    // Joined to other objects, or about to be, a light passes through.
    const std::string join = scene.Add(NodeType::JoinObjects);
    REQUIRE(model::Connect(scene.Graph(), light, join, 0));
    CHECK(model::ConnectErrors(scene.Graph(), join, material, 0).empty());
}

TEST_CASE("material: its settings' ranges, and saved and read back", "[node:material]")
{
    CHECK(test::ParamErrors(NodeType::Material,
                            [](model::Node& node) {
                                auto& params = model::ParamsOf<MaterialParams>(node);
                                params.red = 1.5f;
                                params.glow = -1.f;
                                params.tileX = 0.f;
                                params.offsetY = 2.f;
                            }) ==
          std::vector<std::string>{"Material: red must be between 0 and 1.",
                                   "Material: glow must be between 0 and 5.",
                                   "Material: tile X must be between 0.1 and 100.",
                                   "Material: offset Y must be between -1 and 1."});

    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::Material, [](model::Node& node) {
        model::ParamsOf<MaterialParams>(node) = {.red = 0.1f,
                                                 .green = 0.2f,
                                                 .blue = 0.3f,
                                                 .glow = 2.f,
                                                 .unlit = true,
                                                 .tileX = 3.f,
                                                 .tileY = 4.f,
                                                 .offsetX = 0.5f,
                                                 .offsetY = -0.5f};
    });
    CHECK(test::RoundTrip(scene.Node(id)) == scene.Node(id));

    const auto [read, issues] = test::ReadNode(NodeType::Material, {{"glow", 1}, {"unlit", true}});
    CHECK(model::ParamsOf<MaterialParams>(read) == MaterialParams{.glow = 1.f, .unlit = true});
    CHECK(issues.empty());
}

TEST_CASE("material: takes any picture, and its wires are saved by name", "[node:material]")
{
    test::NodeScene scene;
    const std::string material = scene.Add(NodeType::Material);
    REQUIRE(model::Connect(scene.Graph(), scene.Add(NodeType::Box), material, 0));

    for (NodeType type :
         {NodeType::MilkdropPreset, NodeType::VideoSource, NodeType::Image, NodeType::DrawField,
          NodeType::Blend, NodeType::Contrast, NodeType::Switcher, NodeType::Camera})
        CHECK(model::ConnectErrors(scene.Graph(), scene.Add(type), material, 1).empty());

    REQUIRE(model::Connect(scene.Graph(), scene.Add(NodeType::Image), material, 1));
    const std::string saved = model::SerializePerformance(scene.performance);
    CHECK(saved.find("\"picture\"") != std::string::npos);

    const auto loaded = model::ParsePerformance(saved);
    REQUIRE(loaded.ok);
    CHECK(loaded.performance.scenes.at(0).graph == scene.Graph());
}
