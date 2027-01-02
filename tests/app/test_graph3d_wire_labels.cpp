// The label on a selected wire in the 3D graph: where what's in the wire comes from, also through
// groups, the pictures that are asked for, and that there's nothing without a wire.

#include "app/BlockRows.hpp"
#include "app/WireSource.hpp"
#include "app/graph3d_several_desk.hpp"

#include <catch2/generators/catch_generators_all.hpp>
#include <imgui_internal.h>

#include <cstring>
#include <map>
#include <utility>

using namespace gv;
using graphview::PinName;
using model::NodeType;
using test::SeveralDesk;

namespace {

/// The labels and the bar, by a part of their windows' names.
auto BoxesOf(const char* part) -> std::vector<ImRect>
{
    std::vector<ImRect> found;
    for (const ImGuiWindow* window : ImGui::GetCurrentContext()->Windows)
    {
        if (window->WasActive && std::strstr(window->Name, part) != nullptr)
            found.push_back(window->Rect());
    }
    return found;
}

/// Whether a label has this texture on it.
auto IsOnLabel(unsigned int texture) -> bool
{
    for (const ImGuiWindow* window : ImGui::GetCurrentContext()->Windows)
    {
        if (!window->WasActive || std::strstr(window->Name, "wire-label") == nullptr)
            continue;
        for (const ImDrawCmd& drawn : window->DrawList->CmdBuffer)
        {
            if (drawn.ElemCount > 0 && drawn.TexRef._TexID == static_cast<ImTextureID>(texture))
                return true;
        }
    }
    return false;
}

/// The desk, with what it asks pictures of kept.
struct LabelDesk : SeveralDesk {
    std::vector<std::string> asked{};
    std::map<std::string, unsigned int> textures{};

    explicit LabelDesk(bool inGroup = false)
        : SeveralDesk(inGroup)
    {
        pane.picturesOf = [this](const graphview::PicturesSeen& seen) {
            asked.clear();
            graphview::ScreenPictures pictures;
            for (const graphview::PictureSeen& place : seen.places)
            {
                asked.push_back(place.picture);
                pictures.byId[place.picture].texture = TextureOf(place.picture);
            }
            return pictures;
        };
    }

    /// Made up, and a different one for each picture.
    auto TextureOf(const std::string& picture) -> unsigned int
    {
        constexpr unsigned int kFirst = 7000;
        const auto next = static_cast<unsigned int>(textures.size());
        return textures.try_emplace(picture, kFirst + next).first->second;
    }

    /// Clicks the wire out of a node, and waits until its ends have turned.
    void ClickWireFrom(const std::string& node)
    {
        const ImVec2 pin = pane.OnPin(node);
        Click({pin.x + 24.f, pin.y + 3.f});
        pane.Frames(40);
    }

    auto AskedFor(const std::string& picture) const -> bool
    {
        return std::ranges::find(asked, picture) != asked.end();
    }
};

} // namespace

TEST_CASE("3D graph: a clicked wire has a label, which asks for its source's picture",
          "[graph3d][label]")
{
    LabelDesk desk(GENERATE(false, true));
    desk.pane.Frames(2);
    CHECK(BoxesOf("wire-label").empty());

    desk.ClickWireFrom(desk.video);
    const std::vector<ImRect> labels = BoxesOf("wire-label");
    REQUIRE(labels.size() == 1);
    CHECK(desk.AskedFor(desk.video)); // though it has turned away
    CHECK_FALSE(desk.AskedFor(desk.middle));
    REQUIRE_FALSE(BoxesOf("selection-bar").empty());
    for (const ImRect& bar : BoxesOf("selection-bar"))
        CHECK_FALSE(labels.front().Overlaps(bar));

    desk.pane.PressKey(ImGuiKey_Escape);
    desk.pane.Frames(40);
    CHECK(BoxesOf("wire-label").empty());
}

TEST_CASE("3D graph: a label draws the picture of a video, a field or a 3D object",
          "[graph3d][label]")
{
    LabelDesk desk;
    test::NodeScene& scene = desk.show.scene;
    const auto [from, to] = GENERATE(std::pair{NodeType::VideoSource, NodeType::Contrast},
                                     std::pair{NodeType::Noise, NodeType::DrawField},
                                     std::pair{NodeType::Box, NodeType::Camera});
    const std::string source = scene.Add(from);
    const std::string taker = scene.Add(to);
    scene.Node(source).y = scene.Node(taker).y = 700.f; // on either side of the LFO
    scene.Node(taker).x = 1000.f;
    REQUIRE(model::Connect(scene.Graph(), source, taker, 0));
    desk.pane.Frames(2);
    CHECK_FALSE(IsOnLabel(desk.TextureOf(source)));

    desk.ClickWireFrom(source);
    REQUIRE(BoxesOf("wire-label").size() == 1);
    CHECK(IsOnLabel(desk.TextureOf(source)));
    CHECK_FALSE(IsOnLabel(desk.TextureOf(taker)));
}

TEST_CASE("3D graph: a click goes through a wire's label", "[graph3d][label]")
{
    LabelDesk desk;
    desk.ClickWireFrom(desk.video);
    REQUIRE(BoxesOf("wire-label").size() == 1);
    desk.Click(BoxesOf("wire-label").front().GetCenter());
    desk.pane.Frames(40);
    CHECK(BoxesOf("wire-label").empty()); // it was on the ground
}

TEST_CASE("3D graph: with previews off, a label has no picture", "[graph3d][label]")
{
    LabelDesk desk;
    desk.pane.hasPreviews = false;
    desk.pane.Frames(2);
    desk.ClickWireFrom(desk.video);
    CHECK(BoxesOf("wire-label").size() == 1);
    CHECK(desk.asked.empty());
}

TEST_CASE("Wire source: the node that makes it, also in and out of groups", "[graph3d][label]")
{
    test::NodeScene scene;
    const std::string lfo = scene.Add(NodeType::Lfo);
    const std::string beat = scene.Add(NodeType::Beat);
    const std::string math = scene.Add(NodeType::Math);
    const std::string last = scene.Add(NodeType::Math);
    model::Graph& graph = scene.Graph();
    const auto setting = [&](const std::string& node) {
        return model::ParamInput(scene.Node(node), 0);
    };
    model::Connect(graph, lfo, math, setting(math));
    model::Connect(graph, math, last, setting(last));

    const auto pinOf = [&](const std::string& node, int output) {
        return app::OutputPinId(model::Outputs(scene.Node(node))[static_cast<size_t>(output)]);
    };
    const auto second = app::FindWireSource(graph, {}, {{{}, beat}, pinOf(beat, 1)});
    REQUIRE(second);
    CHECK((second->id == beat && second->output == 1));
    CHECK_FALSE(app::FindWireSource(graph, {}, {{{}, "gone"}, "out:"}));

    const std::string intoGroup = app::SettingPinId(model::ParamsFor(scene.Node(math))[0].name);
    const std::string group = model::GroupNodes(graph, {math});
    REQUIRE_FALSE(group.empty());
    const model::FlatGraph flatGraph = model::FlattenGroups(graph);
    const std::string flat = model::FlatIdOf(flatGraph, std::vector<std::string>{group, math});

    const auto fromGroup = app::FindWireSource(graph, flatGraph, {{{}, group}, pinOf(group, 0)});
    REQUIRE(fromGroup);
    CHECK((fromGroup->id == flat && fromGroup->node->type == NodeType::Math));

    const auto& sliders = model::ParamsOf<model::GroupParams>(scene.Node(group)).settings;
    REQUIRE(sliders.size() == 1);
    CHECK(app::SettingPinId(sliders.front().param) == intoGroup);
    const PinName inside{{{group}, graphview::kInputsNode},
                         app::SettingPinId(model::SettingName(sliders.front()))};
    const auto fromOutside = app::FindWireSource(graph, flatGraph, inside);
    REQUIRE(fromOutside);
    CHECK(fromOutside->id == lfo);
}

TEST_CASE("Wire source: what's in the wire is only what's known", "[graph3d][label]")
{
    test::NodeScene scene;
    const auto sourceOf = [&](NodeType type, int output = 0) {
        const std::string id = scene.Add(type);
        return app::WireSource{&scene.Node(id), id, output};
    };
    const model::SignalValues none;
    const app::RecentValues recentOf = [](const std::string&, int) { return std::vector{0.5f}; };

    const app::WireSource beat = sourceOf(NodeType::Beat, 1);
    const model::SignalValues signals{{beat.id, 0.9f}, {model::SignalKey(beat.id, 1), 0.25f}};
    CHECK(ReadContents(beat, {signals, none, recentOf}).number == 0.25f);
    CHECK(ReadContents(beat, {signals, none, recentOf}).recent.size() == 1);
    CHECK_FALSE(ReadContents(beat, {none, none, {}}).number);

    const app::WireSource sound = sourceOf(NodeType::AudioIn);
    CHECK(ReadContents(sound, {none, {{sound.id, 0.3f}}, {}}).level == 0.3f);
    CHECK_FALSE(ReadContents(sound, {none, none, {}}).level);

    for (const NodeType type : {NodeType::Noise, NodeType::Invert, NodeType::Box})
    {
        const app::WireSource source = sourceOf(type);
        CHECK(ReadContents(source, {none, none, {}}).picture == source.id);
        CHECK(ReadContents(source, {none, none, {}, false}).picture.empty());
    }
}

TEST_CASE("3D graph: pointing at a pin has a tip", "[graph3d][label]")
{
    SeveralDesk desk;
    const auto says = [&](ImVec2 at) {
        desk.pane.MoveTo(at);
        desk.pane.Frame();
        const ImGuiWindow* tip = ImGui::FindWindowByName("##Tooltip_00");
        return tip != nullptr && tip->WasActive;
    };
    CHECK(says(desk.pane.OnPin(desk.video)));
    CHECK_FALSE(says({25.f, 35.f}));
}
