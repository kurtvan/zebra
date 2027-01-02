// What the pointer does in the 3D graph's pane, in the picture that the App's own artist
// (app/AppGraphArtist.hpp) really draws. Each part of a frame that the pane hands on
// (graphview::GraphFrame) shows here: one that's left out fails a test.

#include "app/AppGraphArtist.hpp"
#include "app/graph3d_bench.hpp"
#include "gl/GlTestContext.hpp"
#include "model/Groups.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <set>
#include <vector>

using namespace gv;
using model::NodeType;

namespace {

using Colour = std::array<std::uint8_t, 4>;

/// A square round a point of the screen.
struct Spot {
    ImVec2 middle{};
    float reach{0.f};
};

/// The pane with a mouse, drawn as in Zebra. Without a scene of its own, it's over an Audio In
/// wired to a Band, and an LFO.
struct DrawnPane {
    test::OpenShow show;
    app::AppGraphArtist artist{nullptr};
    test::PaneIn3D pane{show};
    std::vector<Colour> pixels{}; //!< The bottom row first.

    explicit DrawnPane(test::NodeScene scene = MakeScene())
        : show(std::move(scene))
    {
        pane.artist.painting = &artist;
        Draw();
    }
    ~DrawnPane()
    {
        artist.Release();
    }
    DrawnPane(const DrawnPane&) = delete;
    auto operator=(const DrawnPane&) -> DrawnPane& = delete;

    static auto MakeScene() -> test::NodeScene
    {
        test::NodeScene scene;
        const auto add = [&](NodeType type, float x, float y) {
            const std::string id = scene.Add(type);
            scene.Node(id).x = x;
            scene.Node(id).y = y;
            return id;
        };
        scene.Node("viewport").x = 1100.f;
        const std::string audio = add(NodeType::AudioIn, 0.f, 0.f);
        const std::string band = add(NodeType::Band, 500.f, 0.f);
        scene.Graph().wires.push_back({.fromNode = audio, .toNode = band});
        add(NodeType::Lfo, 0.f, 500.f);
        return scene;
    }

    auto IdOf(NodeType type) const -> std::string
    {
        const auto& nodes = show.scene.performance.scenes[0].graph.nodes;
        return std::ranges::find(nodes, type, &model::Node::type)->id;
    }

    /// A frame of the pane, and its picture.
    void Draw()
    {
        pane.Frame();
        ReadPicture();
    }

    void ReadPicture()
    {
        const auto count = static_cast<std::size_t>(pane.artist.wide * pane.artist.tall);
        REQUIRE(count > 0);
        REQUIRE(pane.artist.picture != 0);
        pixels.assign(count, {});
        glBindTexture(GL_TEXTURE_2D, pane.artist.picture);
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        glBindTexture(GL_TEXTURE_2D, 0);
    }

    /// How many pixels a point is.
    auto Sharpness() const -> float
    {
        return static_cast<float>(pane.artist.wide) / pane.size.x;
    }

    /// Of the picture, from its top left.
    auto At(int x, int y) const -> const Colour&
    {
        const int row = pane.artist.tall - 1 - y;
        return pixels.at(static_cast<std::size_t>(row * pane.artist.wide + x));
    }

    /// Row by row, from the top.
    auto Cut(const Spot& spot) const -> std::vector<Colour>
    {
        const auto inPixels = [&](float points) {
            return static_cast<int>(std::lround(points * Sharpness()));
        };
        const int left = inPixels(spot.middle.x - pane.origin.x - spot.reach);
        const int top = inPixels(spot.middle.y - pane.origin.y - spot.reach);
        const int across = inPixels(spot.reach * 2.f);
        std::vector<Colour> cut;
        for (int y = std::max(top, 0); y < std::min(top + across, pane.artist.tall); ++y)
        {
            for (int x = std::max(left, 0); x < std::min(left + across, pane.artist.wide); ++x)
                cut.push_back(At(x, y));
        }
        return cut;
    }

    /// The share of a spot that isn't bare ground.
    auto CoveredShare(const Spot& spot) const -> double
    {
        const std::vector<Colour> cut = Cut(spot);
        const auto bare = std::ranges::count(cut, Colour{255, 255, 255, 255});
        return 1.0 - static_cast<double>(bare) / static_cast<double>(cut.size());
    }
};

} // namespace

TEST_CASE("3D graph's picture: a wire being dragged, and the pins that would take it",
          "[graph3d][frame]")
{
    REQUIRE_GL();
    DrawnPane drawn;
    test::PaneIn3D& pane = drawn.pane;
    const std::string lfo = drawn.IdOf(NodeType::Lfo);
    const std::string band = drawn.IdOf(NodeType::Band);
    drawn.show.context.openFolds.insert(band + ":more"); // its sliders, under its display
    drawn.Draw();
    const ImVec2 out = pane.OnPin(lfo);
    const Spot hand{{out.x + 260.f, out.y + 60.f}, 10.f};
    REQUIRE(drawn.CoveredShare(hand) == 0.0); // bare ground

    std::string setting; // the first of the band's that a signal can move
    for (const graphview::Row& row : pane.Find(band).rows)
    {
        if (setting.empty() && row.id.starts_with("set:"))
            setting = row.id;
    }
    const Spot taker{pane.OnPin(band, setting), 12.f};
    const auto takerBefore = drawn.Cut(taker);

    pane.Press(out);
    pane.MoveTo(hand.middle);
    drawn.Draw();
    REQUIRE(pane.artist.wire);
    CHECK(drawn.CoveredShare(hand) > 0.02);
    CHECK_FALSE(drawn.Cut(taker) == takerBefore);

    pane.LetGo();
    drawn.Draw();
    CHECK(drawn.CoveredShare(hand) == 0.0);
    CHECK((drawn.Cut(taker) == takerBefore));
}

TEST_CASE("3D graph's picture: the wire that a node in the hand would go on", "[graph3d][frame]")
{
    REQUIRE_GL();
    test::NodeScene scene;
    const std::string video = scene.Add(NodeType::VideoSource);
    const std::string contrast = scene.Add(NodeType::Contrast);
    scene.Node("viewport").x = 1100.f;
    scene.Node(contrast).y = 600.f;
    model::Connect(scene.Graph(), video, "viewport", 0);
    DrawnPane drawn(std::move(scene));
    test::PaneIn3D& pane = drawn.pane;
    const app::Theme& theme = app::CurrentTheme();
    const auto inBytes = [](float share) {
        return static_cast<std::uint8_t>(std::lround(share * 255.f));
    };
    const Colour green{inBytes(theme.ok.x), inBytes(theme.ok.y), inBytes(theme.ok.z), 255};

    const ImVec2 out = pane.OnPin(video);
    const Spot wire{{out.x + 20.f, out.y}, 8.f};
    const graphview::Node& node = pane.Find(contrast);
    const ImVec2 title = pane.On(node, TitleAt(node) + graphview::Vec3{4.f, 4.f, 0.f});
    const auto countGreen = [&](const Spot& spot) {
        drawn.Draw();
        return std::ranges::count(drawn.Cut(spot), green);
    };
    CHECK(countGreen(wire) == 0);

    pane.Press(title);
    pane.MoveTo({title.x + (out.x + pane.OnPin("viewport", "in:0").x) * 0.5f - pane.On(node, {}).x,
                 title.y + out.y - pane.On(node, {}).y});
    CHECK(countGreen(wire) > 20);
    CHECK(countGreen({pane.OnPin(contrast, "in:0"), 8.f}) > 20);

    pane.MoveTo(title);
    CHECK(countGreen(wire) == 0);
}

TEST_CASE("3D graph's picture: the node that's clicked is marked", "[graph3d][frame]")
{
    REQUIRE_GL();
    DrawnPane drawn;
    test::PaneIn3D& pane = drawn.pane;
    const graphview::Node& node = pane.Find(drawn.IdOf(NodeType::Lfo));
    const Spot corner{pane.On(node, {-node.half.x, node.half.y, 0.f}), 12.f};
    const auto before = drawn.Cut(corner);

    const ImVec2 title = pane.On(node, TitleAt(node) + graphview::Vec3{4.f, 4.f, 0.f});
    pane.Press(title);
    pane.LetGo();
    pane.Frames(30); // it's put down again
    drawn.ReadPicture();
    CHECK_FALSE(drawn.Cut(corner) == before);

    pane.Press({pane.origin.x + 5.f, pane.origin.y + pane.size.y - 5.f}); // on nothing
    pane.LetGo();
    pane.Frames(30);
    drawn.ReadPicture();
    CHECK((drawn.Cut(corner) == before));
}

TEST_CASE("3D graph's picture: a box that's dragged, and the nodes in it", "[graph3d][frame]")
{
    REQUIRE_GL();
    DrawnPane drawn;
    test::PaneIn3D& pane = drawn.pane;
    const auto cornerOf = [&](NodeType type) {
        const graphview::Node& node = pane.Find(drawn.IdOf(type));
        return Spot{pane.On(node, {-node.half.x, node.half.y, 0.f}), 12.f};
    };
    const Spot audio = cornerOf(NodeType::AudioIn);
    const Spot band = cornerOf(NodeType::Band);
    const Spot lfo = cornerOf(NodeType::Lfo);
    const auto audioBefore = drawn.Cut(audio);
    const auto bandBefore = drawn.Cut(band);
    const auto lfoBefore = drawn.Cut(lfo);

    // To just inside the Band, on ground between it and the LFO.
    const ImVec2 from{audio.middle.x - 30.f, audio.middle.y - 30.f};
    const ImVec2 to{band.middle.x + 25.f, lfo.middle.y - 25.f};
    const Spot edge{{from.x, (from.y + to.y) * 0.5f}, 6.f};
    const Spot inside{{from.x + 14.f, (from.y + to.y) * 0.5f}, 6.f};
    REQUIRE(drawn.CoveredShare(edge) == 0.0);
    pane.Press(from);
    pane.MoveTo(to);
    drawn.Draw();

    const std::vector<Colour> line = drawn.Cut(edge);
    const std::set<Colour> colours(line.begin(), line.end());
    CHECK(colours.size() == 2); // bare ground, and one flat colour
    CHECK(drawn.CoveredShare(edge) > 0.1);
    CHECK(drawn.CoveredShare(edge) < 0.25); // thin
    CHECK(drawn.CoveredShare(inside) == 0.0);
    CHECK_FALSE(drawn.Cut(audio) == audioBefore);
    CHECK_FALSE(drawn.Cut(band) == bandBefore);
    CHECK((drawn.Cut(lfo) == lfoBefore));

    pane.LetGo();
    drawn.Draw();
    CHECK(drawn.CoveredShare(edge) == 0.0);
    CHECK_FALSE(drawn.Cut(audio) == audioBefore);
    CHECK_FALSE(drawn.Cut(band) == bandBefore);
}

TEST_CASE("3D graph's picture: the pin near the pointer grows, also on a tiny node",
          "[graph3d][frame]")
{
    REQUIRE_GL();
    test::NodeScene scene = DrawnPane::MakeScene();
    scene.Node(scene.Add(NodeType::Contrast)).x = 6000.f; // so that the view can go far enough
    DrawnPane drawn(std::move(scene));
    test::PaneIn3D& pane = drawn.pane;
    const std::string lfo = drawn.IdOf(NodeType::Lfo);
    const float pointsWide = GENERATE(200.f, 34.f); // 34: its pins aren't drawn
    const bool isTiny = pointsWide < 50.f;
    CAPTURE(pointsWide);

    const auto widthNow = [&] {
        return pane.ScaleOf(pane.Find(lfo)) * pane.Find(lfo).half.x * 2.f;
    };
    pane.MoveTo(pane.On(pane.Find(lfo), {}));
    pane.pinch = pointsWide / widthNow();
    pane.Frames(3);
    REQUIRE(std::abs(widthNow() - pointsWide) < 1.f);

    const ImVec2 pin = pane.OnPin(lfo);
    const Spot outside{{pin.x + 8.f, pin.y}, 5.f}; // the node itself isn't in it
    pane.MoveTo({pin.x + 200.f, pin.y + 90.f});
    drawn.Draw();
    const double before = drawn.CoveredShare(outside);
    const std::vector<Colour> pinBefore = drawn.Cut({pin, 2.f});
    const Spot another{pane.OnPin(drawn.IdOf(NodeType::Band)), 5.f};
    const std::vector<Colour> anotherBefore = drawn.Cut(another);

    pane.MoveTo({pin.x + 12.f, pin.y});
    drawn.Draw();
    REQUIRE(pane.artist.lit);
    CHECK(drawn.CoveredShare(outside) > before + 0.2);

    const std::vector<Colour> pinLit = drawn.Cut({pin, 2.f});
    const Colour colour = pinLit.at(pinLit.size() / 2);
    const bool wasDrawn = std::ranges::find(pinBefore, colour) != pinBefore.end();
    CHECK(wasDrawn != isTiny);
    CHECK((drawn.Cut(another) == anotherBefore)); // only the one that's lit
}

TEST_CASE("3D graph's picture: the beat runs along a wire of audio", "[graph3d][frame]")
{
    REQUIRE_GL();
    DrawnPane drawn;
    test::PaneIn3D& pane = drawn.pane;
    const Spot wire{pane.OnPin(drawn.IdOf(NodeType::Band), "in:0"), 40.f};

    std::set<std::vector<Colour>> seen;
    for (int frame = 0; frame < 60; ++frame) // a second
    {
        drawn.Draw();
        seen.insert(drawn.Cut(wire));
    }
    CHECK(seen.size() > 2);
}

TEST_CASE("3D graph's picture: the turn button says which side shows", "[graph3d][frame]")
{
    REQUIRE_GL();
    DrawnPane drawn;
    test::PaneIn3D& pane = drawn.pane;
    const ImVec2 corner(pane.origin.x + pane.size.x, pane.origin.y + pane.size.y);
    const Spot button{{corner.x - 100.f, corner.y - 40.f}, 40.f};
    const auto front = drawn.Cut(button);
    REQUIRE(drawn.CoveredShare(button) > 0.05);

    pane.PressKey(ImGuiKey_R);
    pane.Frames(60);
    drawn.ReadPicture();
    CHECK_FALSE(drawn.Cut(button) == front);
}

TEST_CASE("3D graph's picture: the trail says which group is open", "[graph3d][frame]")
{
    REQUIRE_GL();
    DrawnPane drawn;
    test::PaneIn3D& pane = drawn.pane;
    const Spot trail{{pane.origin.x + 180.f, pane.origin.y + 46.f}, 40.f}; // past "Scene"
    REQUIRE(drawn.CoveredShare(trail) < 0.2);

    std::string group;
    const std::string lfo = drawn.IdOf(NodeType::Lfo);
    drawn.show.Edit([&](model::Graph& graph) { group = model::GroupNodes(graph, {lfo}); });
    pane.Frames(2);
    pane.OpenGroup(group);
    pane.Frames(60);
    drawn.ReadPicture();
    CHECK(drawn.CoveredShare(trail) > 0.2);
}

TEST_CASE("3D graph's picture: big pixels are two points, and signs a size of their own",
          "[graph3d][frame]")
{
    REQUIRE_GL();
    DrawnPane drawn;
    test::PaneIn3D& pane = drawn.pane;
    const Spot trail{{pane.origin.x + 60.f, pane.origin.y + 60.f}, 60.f};
    const double covered = drawn.CoveredShare(trail);
    REQUIRE(covered > 0.1);

    // On a Retina screen it has twice the pixels, and looks the same size.
    ImGui::GetIO().DisplayFramebufferScale = ImVec2(2.f, 2.f);
    pane.Frames(2);
    drawn.ReadPicture();
    CHECK(pane.artist.wide == 2400);
    CHECK(std::abs(drawn.CoveredShare(trail) - covered) < 0.05);

    // Nodes move by whole big pixels, which are two of the screen's here.
    ImGui::GetIO().DisplayFramebufferScale = ImVec2(1.f, 1.f);
    std::set<int> places; // where a node's left edge lies in a grid of four pixels
    for (int step = 0; step < 6; ++step)
    {
        ImGui::GetIO().AddMouseWheelEvent(-0.05f, 0.f);
        pane.Frames(20);
        drawn.ReadPicture();
        const graphview::Node& node = pane.Find(drawn.IdOf(NodeType::Lfo));
        const ImVec2 edge = pane.On(node, {-node.half.x, 0.f, 0.f});
        const int y = static_cast<int>(edge.y - pane.origin.y);
        int x = static_cast<int>(edge.x - pane.origin.x) - 30;
        while (drawn.At(x, y) == Colour{255, 255, 255, 255})
            ++x;
        CHECK(x % 2 == 0);
        places.insert(x % 4);
    }
    CHECK(places.size() == 2);
}

TEST_CASE("3D graph's picture: what the app has for a node's screen is on it", "[graph3d][frame]")
{
    REQUIRE_GL();
    const Colour green{20, 230, 40, 255};
    const GLuint texture = test::Texture(1, 1, {green.begin(), green.end()});
    DrawnPane drawn;
    drawn.pane.picturesOf = [&](const graphview::PicturesSeen& seen) {
        graphview::ScreenPictures pictures;
        for (const auto& place : seen.places)
            pictures.byId[place.picture] = {.texture = texture};
        return pictures;
    };
    CHECK(std::ranges::count(drawn.pixels, green) == 0);
    drawn.Draw();
    CHECK(std::ranges::count(drawn.pixels, green) > 100);
    glDeleteTextures(1, &texture);
}
