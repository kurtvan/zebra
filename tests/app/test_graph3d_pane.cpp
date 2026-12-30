// The 3D graph in the Graph pane, without a window (app/Graph3DPane.hpp): it shows the scene
// whole, and looking never changes the show. Its picture is in gl/test_graph3d_pane_gl.cpp.

#include "app/Graph3DPane.hpp"
#include "app/Settings.hpp"
#include "nodes/NodeTestKit.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <filesystem>
#include <fstream>

#include <unistd.h>

using namespace gv;
using namespace gv::graphview;

namespace {

/// Notes what it's asked to draw.
class NotingArtist final : public app::GraphArtist
{
public:
    bool canDraw{true};
    int drawn{0};
    int width{0}, height{0};
    std::size_t nodes{0};
    bool isAllInView{false};

    auto CanDraw() -> bool override
    {
        return canDraw;
    }

    auto DrawGraph(const app::GraphToDraw& wanted) -> unsigned int override
    {
        ++drawn;
        width = wanted.width;
        height = wanted.height;
        nodes = wanted.graph.levels.front().nodes.size();
        isAllInView = true;
        for (const Node& node : wanted.graph.levels.front().nodes)
        {
            for (const Vec3 corner : {node.centre - node.half, node.centre + node.half})
            {
                const Vec3 seen = wanted.view.InWindow(corner);
                isAllInView &= std::abs(seen.x) < 1.f && std::abs(seen.y) < 1.f;
            }
        }
        return 7;
    }
};

/// A window with the pane in it.
struct Screen3D {
    test::HeadlessUi ui;
    test::NodeScene scene;
    test::FakeNodeContext context{scene};
    app::Graph3DPane pane;
    NotingArtist artist;
    ImVec2 size{600.f, 400.f};
    bool wants2D{false};

    Screen3D()
    {
        scene.Node(scene.Add(model::NodeType::Lfo)).x = 900.f;
        scene.Node(scene.Add(model::NodeType::Opacity)).y = 700.f;
    }

    void Frames(int count)
    {
        for (int i = 0; i < count; ++i)
        {
            ImGui::GetIO().DeltaTime = 1.f / 60.f;
            ImGui::NewFrame();
            ImGui::SetNextWindowPos({0.f, 0.f});
            ImGui::SetNextWindowSize({800.f, 600.f});
            ImGui::Begin("Graph", nullptr, ImGuiWindowFlags_NoDecoration);
            wants2D = pane.Draw(context, artist, {.origin = {20.f, 30.f}, .size = size});
            ImGui::End();
            ImGui::Render();
        }
    }

    void Click(ImVec2 at)
    {
        ImGuiIO& io = ImGui::GetIO();
        io.AddMousePosEvent(at.x, at.y);
        io.AddMouseButtonEvent(0, true);
        Frames(2);
        io.AddMouseButtonEvent(0, false);
        Frames(1);
    }
};

} // namespace

TEST_CASE("3D graph pane: it shows the whole scene, however big it is")
{
    Screen3D screen;
    for (const ImVec2 size : {ImVec2(600.f, 400.f), ImVec2(120.f, 500.f), ImVec2(50.f, 50.f)})
    {
        INFO(size.x << " x " << size.y);
        screen.size = size;
        screen.Frames(1);
        CHECK(screen.artist.nodes == 3);
        CHECK(screen.artist.isAllInView);
        CHECK(screen.artist.width == static_cast<int>(size.x));
        CHECK(screen.artist.height == static_cast<int>(size.y));
    }

    // On Retina, in the screen's own pixels.
    ImGui::GetIO().DisplayFramebufferScale = ImVec2(2.f, 2.f);
    screen.Frames(1);
    CHECK(screen.artist.width == 100);
}

TEST_CASE("3D graph pane: a scene with no nodes is an empty place")
{
    Screen3D screen;
    screen.scene.Graph() = {};
    screen.Frames(2);
    CHECK(screen.artist.drawn == 2);
    CHECK(screen.artist.nodes == 0);
}

TEST_CASE("3D graph pane: looking leaves the show as it was")
{
    Screen3D screen;
    const std::string before = model::SerializePerformance(screen.scene.performance);
    screen.Frames(2);
    screen.Click({320.f, 230.f});
    for (const ImGuiKey key : {ImGuiKey_Backspace, ImGuiKey_Delete, ImGuiKey_Enter})
    {
        ImGui::GetIO().AddKeyEvent(key, true);
        screen.Frames(1);
        ImGui::GetIO().AddKeyEvent(key, false);
        screen.Frames(1);
    }

    CHECK(model::SerializePerformance(screen.scene.performance) == before);
    CHECK(screen.context.edits.empty()); // so there's no undo step, and nothing to save
}

TEST_CASE("3D graph pane: where it can't be drawn, there's a way back to the 2D graph")
{
    Screen3D screen;
    screen.artist.canDraw = false;
    screen.Frames(2);
    CHECK(screen.artist.drawn == 0);
    CHECK_FALSE(screen.wants2D);

    // The button, under the words.
    bool wanted = false;
    for (float y = 40.f; y < 120.f && !wanted; y += 6.f)
    {
        screen.Click({60.f, y});
        wanted = screen.wants2D;
    }
    CHECK(wanted);
}

TEST_CASE("3D graph pane: it's off until it's switched on, and that's remembered")
{
    const auto file = std::filesystem::temp_directory_path() /
                      ("gv-graph3d-" + std::to_string(getpid()) + ".json");
    std::ofstream(file) << "{}"; // as an older settings file
    CHECK_FALSE(app::Settings::Load(file).graph3D);

    app::Settings settings;
    CHECK_FALSE(settings.graph3D);
    settings.graph3D = true;
    REQUIRE(settings.Save(file).empty());
    CHECK(app::Settings::Load(file).graph3D);
    std::filesystem::remove(file);
}
