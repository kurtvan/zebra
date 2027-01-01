// The 3D graph in the Graph pane, really drawn: Graph3DPane with the App's own artist
// (app/AppGraphArtist.hpp), and Dear ImGui showing its picture.

#include "app/AppGraphArtist.hpp"
#include "gl/GlCheckup.hpp"
#include "gl/GlTestContext.hpp"
#include "nodes/NodeTestKit.hpp"

#include <catch2/catch_test_macros.hpp>
#include <imgui_impl_opengl3.h>

#include <array>
#include <cstdint>
#include <vector>

using namespace gv;

namespace {

constexpr int kWide = 600;
constexpr int kTall = 400;

/// A pane that fills a window of 600 by 400, drawn into a picture.
struct Window {
    test::HeadlessUi ui;
    test::NodeScene scene;
    test::FakeNodeContext context{scene};
    app::Graph3DPane pane;
    graphview::Backdrop behind{};
    GLuint picture{test::Texture(kWide, kTall, {})};
    GLuint frame{0};

    Window()
    {
        ImGui_ImplOpenGL3_Init("#version 410 core");
        ImGui::GetIO().DisplaySize = ImVec2(kWide, kTall);
        ImGui::GetStyle().WindowPadding = ImVec2(0.f, 0.f);
        ImGui::GetStyle().WindowBorderSize = 0.f;
        glGenFramebuffers(1, &frame);
        glBindFramebuffer(GL_FRAMEBUFFER, frame);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, picture, 0);
    }
    ~Window()
    {
        ImGui_ImplOpenGL3_Shutdown();
        glDeleteFramebuffers(1, &frame);
        glDeleteTextures(1, &picture);
    }
    Window(const Window&) = delete;
    auto operator=(const Window&) -> Window& = delete;

    /// Returns whether the 2D graph was asked for.
    auto Draw(app::GraphArtist& artist) -> bool
    {
        ImGui_ImplOpenGL3_NewFrame();
        ImGui::GetIO().DeltaTime = 1.f / 60.f;
        ImGui::NewFrame();
        ImGui::SetNextWindowPos({0.f, 0.f});
        ImGui::SetNextWindowSize({kWide, kTall});
        ImGui::Begin("Graph", nullptr, ImGuiWindowFlags_NoDecoration);
        const bool wants2D =
            pane.Draw("scene", context, artist,
                      {.origin = {0.f, 0.f}, .size = {kWide, kTall}, .behind = behind});
        ImGui::End();
        ImGui::Render();

        glBindFramebuffer(GL_FRAMEBUFFER, frame);
        glViewport(0, 0, kWide, kTall);
        glClearColor(1.f, 0.f, 0.f, 1.f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        return wants2D;
    }

    /// How bright the window is at a place, counted from its top left.
    auto BrightnessAt(int x, int y) const -> int
    {
        std::array<std::uint8_t, 4> pixel{};
        glBindFramebuffer(GL_FRAMEBUFFER, frame);
        glReadPixels(x, kTall - 1 - y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
        return pixel[0] + pixel[1] + pixel[2];
    }

    auto HasInkIn(std::array<int, 2> from, std::array<int, 2> to) const -> bool
    {
        for (int y = from[1]; y < to[1]; y += 2)
        {
            for (int x = from[0]; x < to[0]; x += 2)
            {
                if (BrightnessAt(x, y) < 150)
                    return true;
            }
        }
        return false;
    }
};

} // namespace

TEST_CASE("3D graph pane: the scene shows in the window, the right way up")
{
    REQUIRE_GL();
    Window window; // its Viewport at the top left, and an LFO at the bottom right
    model::Node& lfo = window.scene.Node(window.scene.Add(model::NodeType::Lfo));
    lfo.x = 900.f;
    lfo.y = 700.f;
    app::AppGraphArtist artist(nullptr);
    CHECK_FALSE(window.Draw(artist));
    artist.Release();
    const int before = test::CountObjects(); // Dear ImGui has its own by now

    for (int frame = 0; frame < 3; ++frame)
        CHECK_FALSE(window.Draw(artist));

    CHECK(window.BrightnessAt(2, 2) == 3 * 255); // plain ground, to the edges
    CHECK(window.BrightnessAt(kWide - 3, kTall - 3) == 3 * 255);
    CHECK(window.BrightnessAt(46, 46) < 150); // the trail, at the top left
    CHECK(window.HasInkIn({0, 0}, {kWide / 2, kTall / 2}));
    CHECK(window.HasInkIn({kWide / 2, kTall / 2}, {kWide, kTall}));
    CHECK_FALSE(window.HasInkIn({kWide * 2 / 3, 0}, {kWide, kTall / 3}));
    CHECK_FALSE(window.HasInkIn({0, kTall * 2 / 3}, {kWide / 3, kTall}));
    window.behind.ground = {0.2f, 0.2f, 0.2f, 1.f};
    CHECK_FALSE(window.Draw(artist));
    CHECK(window.BrightnessAt(2, 2) == 3 * 51); // what's behind reaches the picture
    CHECK(glGetError() == GL_NO_ERROR);

    artist.Release();
    CHECK(test::CountObjects() == before);
}
