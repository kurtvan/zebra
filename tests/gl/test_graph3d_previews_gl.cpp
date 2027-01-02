// The pictures on the 3D graph's blocks, really drawn: they're the 2D graph's, pixel for pixel and
// in every style, and a Noise shows the very noise a landscape made of it is made of.

#include "app/Graph3DPreviews.hpp"
#include "app/ReadSceneBlocks.hpp"
#include "app/Widgets.hpp"
#include "gl/FieldPatch.hpp"
#include "gl/GlTestContext.hpp"
#include "graphview/LayOut.hpp"
#include "graphview/draw/GraphPainter.hpp"
#include "nodes/NodeTestKit.hpp"
#include "thumbnails/PreviewRenderer.hpp"
#include "thumbnails/PreviewTriggers.hpp"

#include <catch2/catch_test_macros.hpp>
#include <imgui_impl_opengl3.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <thread>
#include <vector>

using namespace gv;
using model::NodeType;

namespace {

constexpr int kWide = 800;
constexpr int kTall = 600;
/// The scene's: whole pixels in the 2D graph, which draws a 16:9 picture a pixel flatter.
constexpr float kShape = 1.6f;

using Pixels = std::vector<std::array<std::uint8_t, 4>>; //!< kWide x kTall, the bottom row first.

/// In pixels, from the window's top left.
struct Box {
    int left{0}, top{0}, wide{0}, tall{0};
};

/// One node's block in the middle of the window, with its preview made and placed as in the app.
struct Desk {
    test::HeadlessUi ui;
    test::NodeScene scene;
    test::FakeNodeContext context{scene};
    std::string node;
    thumbnails::PreviewRenderer renderer;
    app::NodePreviews fields;
    app::ChainPreviews chain;
    app::SignalPreviews signals;
    app::Graph3DPreviews previews{fields, chain, signals};
    graphview::Graph graph{};
    graphview::View view{};
    graphview::GraphPainter painter{};
    double now{0.0};
    bool on{true};
    graphview::PicturesSeen seen{.places = {{node, {}}}};

    explicit Desk(NodeType type)
        : node(scene.Add(type))
    {
        scene.Node(node).x = 5000.f; // nothing beside it
        view.SetShape(static_cast<float>(kWide) / kTall);
        REQUIRE(renderer.Start());
    }
    ~Desk()
    {
        renderer.Stop();
    }

    auto Cover() const -> graphview::Rect
    {
        const auto seen = graphview::SeePictures(graph, view, kTall);
        const auto mine = std::ranges::find(seen, node, &graphview::PictureSeen::picture);
        REQUIRE(mine != seen.end());
        const graphview::Rect& at = mine->inWindow;
        return {(at.left + 1.f) * 0.5f * kWide, (at.bottom + 1.f) * 0.5f * kTall,
                (at.right + 1.f) * 0.5f * kWide, (at.top + 1.f) * 0.5f * kTall};
    }

    /// Zooms until its screen is `pixels` wide, and starts on a whole one. 0: at the graph's own
    /// size, where the chequer is as big as on the 2D graph.
    auto LookAt(float pixels) -> Box
    {
        graph = graphview::LayOut(
            app::ReadSceneBlocks(context, {.areOn = true, .pictureShape = kShape}));
        auto& nodes = graph.levels[0].nodes;
        const auto here = std::ranges::find(nodes, node, &graphview::Node::id);
        here->title.clear(); // only its picture is looked at here, not what's written on it
        here->rows.clear();
        const graphview::Rect screen = graphview::FaceOf(*here);
        const float wide = screen.right - screen.left;
        pixels = pixels > 0.f ? pixels : wide;

        graphview::Look look{here->centre, 500.f};
        look.at.y += (screen.top + screen.bottom) * 0.5f;
        for (int i = 0; i < 20; ++i)
        {
            view.Jump(look);
            const graphview::Rect cover = Cover();
            look.distance *= (cover.right - cover.left) / pixels;
            look.at.x += (cover.left - std::round(cover.left)) * wide / pixels;
            look.at.y += (cover.top - std::round(cover.top)) * wide / pixels;
        }
        const graphview::Rect cover = Cover();
        const auto whole = [](float at) { return static_cast<int>(std::lround(at)); };
        return {whole(cover.left), kTall - whole(cover.top), whole(cover.right - cover.left),
                whole(cover.top - cover.bottom)};
    }

    auto Show() -> graphview::ScreenPictures
    {
        now += 1.0;
        return previews.Show(seen, {.frame = {.renderer = &renderer,
                                              .graph = &scene.Graph(),
                                              .sceneId = "scene",
                                              .signals = context.signals,
                                              .on = on,
                                              .now = now},
                                    .context = context});
    }

    /// Once the previews' own thread has drawn what was asked for.
    auto ShowSettled() -> graphview::ScreenPictures
    {
        for (int i = 0; i < 40; ++i)
        {
            Show();
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        return Show();
    }

    auto Draw(const graphview::ScreenPictures& pictures, int bigPixel = 1) -> Pixels
    {
        const GLuint picture = painter.Draw({.graph = graph,
                                             .view = view,
                                             .width = kWide,
                                             .height = kTall,
                                             .bigPixel = bigPixel,
                                             .pictures = pictures});
        Pixels pixels(static_cast<std::size_t>(kWide) * kTall);
        glBindTexture(GL_TEXTURE_2D, picture);
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        return pixels;
    }
};

/// What the 2D graph would draw there: `draw` is called in a window as big as all of it.
template<typename DrawIt>
auto DrawAsIn2D(const Box& box, const DrawIt& draw) -> Pixels
{
    ImGui_ImplOpenGL3_Init("#version 410 core");
    ImGui_ImplOpenGL3_NewFrame();
    ImGui::GetIO().DisplaySize = ImVec2(kWide, kTall);
    ImGui::GetIO().DeltaTime = 1.f / 60.f;
    ImGui::NewFrame();
    ImGui::SetNextWindowPos({0.f, 0.f});
    ImGui::SetNextWindowSize({kWide, kTall});
    ImGui::Begin("2D", nullptr, ImGuiWindowFlags_NoDecoration);
    ImGui::SetCursorScreenPos(ImVec2(static_cast<float>(box.left), static_cast<float>(box.top)));
    draw();
    ImGui::End();
    ImGui::Render();

    const GLuint picture = test::Texture(kWide, kTall, {});
    GLuint frame = 0;
    glGenFramebuffers(1, &frame);
    glBindFramebuffer(GL_FRAMEBUFFER, frame);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, picture, 0);
    glViewport(0, 0, kWide, kTall);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    Pixels pixels(static_cast<std::size_t>(kWide) * kTall);
    glReadPixels(0, 0, kWide, kTall, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &frame);
    glDeleteTextures(1, &picture);
    ImGui_ImplOpenGL3_Shutdown();
    return pixels;
}

auto At(const Pixels& pixels, int x, int fromTop) -> const std::array<std::uint8_t, 4>&
{
    return pixels[static_cast<std::size_t>((kTall - 1 - fromTop) * kWide + x)];
}

/// The most a colour differs, of 255, over all of `box` but `edge` pixels at its sides, where the
/// two graphs have lines of their own, and the corner with the mark that folds the block up.
auto MostApart(const Pixels& one, const Pixels& other, const Box& box, int edge) -> int
{
    int most = 0;
    for (int y = box.top + edge; y < box.top + box.tall - edge; ++y)
    {
        for (int x = box.left + edge; x < box.left + box.wide - edge; ++x)
        {
            const bool isAtMark =
                x > box.left + box.wide * 7 / 8 && y < box.top + box.tall * 3 / 16;
            for (std::size_t channel = 0; channel < 3 && !isAtMark; ++channel)
                most = std::max(most, std::abs(At(one, x, y)[channel] - At(other, x, y)[channel]));
        }
    }
    return most;
}

/// A picture no two parts of which are alike, as big as a node's own.
auto Colourful(bool isSeeThrough) -> GLuint
{
    constexpr int kAcross = 240, kUp = 150;
    std::vector<std::uint8_t> pixels;
    for (int i = 0; i < kAcross * kUp; ++i)
    {
        const int x = i % kAcross, y = i / kAcross;
        const int alpha = isSeeThrough ? (x * 3 + y) % 256 : 255;
        for (const int value : {x, y * 255 / kUp, (x / 8 + y / 8) % 2 * 255, alpha})
            pixels.push_back(static_cast<std::uint8_t>(value));
    }
    return test::Texture(kAcross, kUp, pixels);
}

/// The ground as high as `noise` says, seen from straight above in a small picture: -1..1 of it.
void DrawGround(test::DrawnCamera& drawn,
                const model::Graph& graph,
                const std::string& noise,
                const model::SignalValues& signals)
{
    constexpr float kUp = 40.f;
    test::Patch patch;
    patch.graph = graph;
    scene3d::Scene scene;
    scene.camera.position = {0.f, kUp, 0.f};
    scene.camera.tilt = -90.f;
    scene.camera.fieldOfView = 2.f * std::atan(1.f / kUp) * 180.f / 3.14159265f;
    scene.lights.push_back({.direction = {0.f, 1.f, 0.f}});
    scene.objects.push_back(patch.Ground(noise, 2.f));
    scene3d::ObjectField& field = *scene.objects.back().field;
    field.uniforms = field::UniformValues(field.program, patch.graph, signals);
    field.ground->low = -1.f; // colours for all of the noise's heights
    DrawFields(drawn, scene);
}

/// How much a field's picture in `box` goes up and down with the ground's heights, by their
/// correlation: 1 always, 0 not at all.
auto Likeness(const Pixels& pixels, const Box& box, const test::CameraPicture& ground) -> float
{
    constexpr int kSide = test::kPictureSize;
    float a = 0.f, b = 0.f, aa = 0.f, bb = 0.f, ab = 0.f;
    for (int i = 0; i < kSide * kSide; ++i)
    {
        // From above, the field's y goes down the picture, and the block shows more to the sides.
        const test::Vec3 colour = ground.At(i % kSide, i / kSide);
        const float across = (static_cast<float>(i % kSide) + 0.5f) / kSide - 0.5f;
        const float down = (static_cast<float>(i / kSide) + 0.5f) / kSide;
        const float x = across * 9.f / 16.f + 0.5f;
        const float height = colour[1] / (colour[0] + colour[1]); // red below, green above
        const float shown = At(pixels, box.left + static_cast<int>(x * box.wide),
                               box.top + static_cast<int>(down * box.tall))[0];
        a += height, b += shown;
        aa += height * height, bb += shown * shown, ab += height * shown;
    }
    const float count = kSide * kSide;
    return (ab - a * b / count) / std::sqrt((aa - a * a / count) * (bb - b * b / count));
}

} // namespace

TEST_CASE("3D graph previews: a picture is the 2D graph's, pixel for pixel, in every style",
          "[gl][previews]")
{
    REQUIRE_GL();
    Desk desk(NodeType::Invert);
    const GLuint old = Colourful(false);
    for (const bool isSeeThrough : {false, true})
    {
        const GLuint own = Colourful(isSeeThrough);
        const app::NodePictureView alone{.texture = own,
                                         .aspect = kShape,
                                         .seeThrough = isSeeThrough}; // from when it played
        app::NodePictureView fading = alone;
        fading.drawnNow = true;
        fading.fadingFrom = old, fading.mix = 0.4f;
        for (const app::NodePictureView& picture : {alone, fading})
        {
            desk.context.pictures[desk.node] = picture;
            const Box box = desk.LookAt(isSeeThrough ? 0.f : 320.f);
            const Pixels in2D = DrawAsIn2D(box, [&] {
                // The 2D graph's box is 16:9, whatever its picture's shape.
                desk.context.width = static_cast<float>(box.tall) * 16.f / 9.f;
                const int aside = (static_cast<int>(desk.context.width) - box.wide) / 2;
                ImGui::SetCursorPosX(static_cast<float>(box.left - aside));
                app::DrawNodePicture(desk.scene.Node(desk.node), desk.context);
            });
            for (const int bigPixel : {1, 2, 4})
            {
                CAPTURE(isSeeThrough, picture.mix, bigPixel);
                const int edge = 3 + 2 * bigPixel;
                CHECK(MostApart(desk.Draw(desk.Show(), bigPixel), in2D, box, edge) <= 2);
            }
        }
        glDeleteTextures(1, &own);
    }
    glDeleteTextures(1, &old);
}

TEST_CASE("3D graph previews: a Noise is the 2D graph's, made once it's seen, freed by Previews",
          "[gl][previews]")
{
    REQUIRE_GL();
    Desk desk(NodeType::Noise);
    const Box box = desk.LookAt(320.f);
    const auto isMade = [&] {
        return desk.renderer.Get(thumbnails::PreviewKey("scene", desk.node)).texture != 0;
    };
    desk.seen.places.clear();
    desk.ShowSettled();
    CHECK_FALSE(isMade());
    desk.seen.places = {{desk.node, {}}};
    CHECK(desk.Show().byId.at(desk.node).words == "...");
    const graphview::ScreenPictures shown = desk.ShowSettled();
    const GLuint texture = shown.byId.at(desk.node).texture;
    REQUIRE(texture != 0);

    const Pixels in2D = DrawAsIn2D(box, [&] {
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const ImVec2 corner(at.x + static_cast<float>(box.wide),
                            at.y + static_cast<float>(box.tall));
        app::PresetPicture(ImGui::GetWindowDrawList(), at, corner, texture, "", {}, 0);
    });
    CHECK(MostApart(desk.Draw(shown), in2D, box, 5) <= 2);

    desk.seen.places.clear();
    desk.ShowSettled();
    CHECK(isMade()); // kept, to be there at once on coming back
    desk.on = false;
    desk.ShowSettled();
    CHECK_FALSE(isMade());
}

TEST_CASE("3D graph previews: a field node's other outputs have pictures of their own",
          "[gl][previews]")
{
    REQUIRE_GL();
    Desk desk(NodeType::Cells);
    const std::string other = app::PictureOfOutput(desk.node, 2);
    const Box box = desk.LookAt(320.f);
    desk.seen.places.push_back({other, {}});
    graphview::ScreenPictures shown = desk.ShowSettled();
    const Pixels own = desk.Draw(shown);
    shown.byId[desk.node] = shown.byId.at(other);
    REQUIRE(shown.byId.at(other).texture != 0);
    CHECK(MostApart(desk.Draw(shown), own, box, 5) > 100);
}

TEST_CASE("3D graph previews: a Noise shows the noise of the ground it makes, as it is now",
          "[gl][previews]")
{
    REQUIRE_GL();
    Desk desk(NodeType::Noise);
    model::Graph& graph = desk.scene.Graph();
    const std::string lfo = desk.scene.Add(NodeType::Lfo);
    const std::string ground = desk.scene.Add(NodeType::FieldGround);
    model::Node& noise = desk.scene.Node(desk.node);
    model::ParamsOf<model::NoiseParams>(noise).scale = 0.6f;
    noise.depths["scale"] = 0.3f;
    model::Connect(graph, desk.node, ground, 0);
    model::Connect(graph, lfo, desk.node, model::ParamInput(noise, 0));

    const Box box = desk.LookAt(512.f);
    for (const double moment : {0.1, 0.6})
    {
        const auto signalsAt = [&](double seconds) {
            return model::EvaluateSignals(graph, {.seconds = seconds});
        };
        desk.context.signals = signalsAt(moment);
        const Pixels onBlock = desk.Draw(desk.ShowSettled());
        const auto likenessTo = [&](const model::Graph& other, double seconds) {
            test::DrawnCamera ground;
            DrawGround(ground, other, desk.node, signalsAt(seconds));
            return Likeness(onBlock, box, ground.picture);
        };
        model::Graph otherSeed = graph;
        model::ParamsOf<model::NoiseParams>(*otherSeed.Find(desk.node)).seed += 1.f;
        CHECK(likenessTo(graph, moment) > 0.99f);
        CHECK(likenessTo(graph, moment + 0.25) < 0.9f);
        CHECK(likenessTo(otherSeed, moment) < 0.6f);
    }
}
