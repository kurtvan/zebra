// The colour picker (app/nodes/ColourPicker.hpp), opened from a node's swatch and used as a hand does.

#include "nodes/drawn_node.hpp"

#include "app/nodes/ColourPicker.hpp"
#include "model/Groups.hpp"
#include "model/nodes/NodeColours.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

using namespace gv;
using namespace gv::model;
using Catch::Approx;

namespace {

constexpr const char* kSquare = "Drag to pick: right is stronger, up is lighter.";
constexpr const char* kStrip = "Drag to pick the hue.";
constexpr const char* kLight = "How light it is: 0 is black.";
constexpr const char* kGreen = "How much green is in it.";
constexpr const char* kHexCode = "Type or paste a colour's code, such as FF8000.";

/// A node with the picker its swatches open.
struct NodeWithPicker : test::DrawnNode {
    int popup{0};

    explicit NodeWithPicker(test::SceneToDraw as)
        : DrawnNode(std::move(as))
    {
        alsoDraw = [this] { DrawPopup(); };
    }
    NodeWithPicker(const NodeWithPicker&) = delete; // `alsoDraw` is this one's
    auto operator=(const NodeWithPicker&) -> NodeWithPicker& = delete;

    void DrawPopup()
    {
        if (!Context().popups.empty())
        {
            popup = Context().popups.back();
            ImGui::OpenPopup("node-popup");
        }

        const app::NodePopup open("node-popup", popup, Context());
        if (open.IsOpen())
            app::DrawNodePopup(Node(Now()), popup, Context());
    }

    /// Clicks the swatch of the colour called `name`.
    void Open(const std::string& name = "colour")
    {
        const auto colour = FindColour(Now(), name);
        REQUIRE(colour);
        Click(On(colour->tooltip, 0.5f, 0.5f));
        Frame();
    }
    auto IsOpen() -> bool
    {
        return Has(kStrip);
    }
};

void CheckNear(const Rgb& a, const Rgb& b, double margin = 0.01)
{
    CHECK(a.red == Approx(b.red).margin(margin));
    CHECK(a.green == Approx(b.green).margin(margin));
    CHECK(a.blue == Approx(b.blue).margin(margin));
}

} // namespace

TEST_CASE("Colour picker: a drag in the square is followed as it goes, and one undo step",
          "[colour-picker]")
{
    NodeWithPicker light(test::SceneWith(NodeType::Light));
    const std::string before = light.show.File();
    light.Open();
    REQUIRE(light.IsOpen());
    CHECK(light.show.Steps() == 0); // opening it changes nothing

    light.Press(light.On(kSquare, 0.25f, 0.5f));
    CheckNear(light.Colour(), {0.5f, 0.375f, 0.375f});
    light.MoveTo(light.On(kSquare, 0.5f, 0.25f));
    CheckNear(light.Colour(), {0.75f, 0.375f, 0.375f});
    light.MoveTo(light.On(kSquare, 1.f, 0.f)); // past the edge is the edge
    light.LetGo();

    CheckNear(light.Colour(), {1.f, 0.f, 0.f});
    CHECK(light.show.Steps() == 1);

    light.Drag(light.On(kStrip, 0.1f, 0.5f), light.On(kStrip, 1.f / 3.f, 0.5f));
    CheckNear(light.Colour(), {0.f, 1.f, 0.f}, 0.03);
    CHECK(light.show.Steps() == 2);

    light.show.Undo();
    light.show.Undo();
    CHECK(light.show.File() == before);
}

TEST_CASE("Colour picker: through black and grey, the hue and strength are kept", "[colour-picker]")
{
    NodeWithPicker light(test::SceneWith(NodeType::Light));
    light.Open();
    light.Drag(light.On(kStrip, 0.2f, 0.5f), light.On(kStrip, 0.6f, 0.5f));
    CHECK(light.show.Steps() == 0); // white has no hue: there's nothing to change yet
    light.Drag(light.On(kSquare, 0.5f, 0.5f), light.On(kSquare, 0.8f, 0.2f));
    const Rgb blue = light.Colour();
    CHECK(blue.blue > blue.red + 0.3f);

    light.Drag(light.On(kLight, 0.8f, 0.5f), light.On(kLight, 0.f, 0.5f));
    CheckNear(light.Colour(), {0.f, 0.f, 0.f});
    light.Drag(light.On(kLight, 0.f, 0.5f), light.On(kLight, 0.8f, 0.5f));
    CheckNear(light.Colour(), blue, 0.05);

    light.Drag(light.On(kSquare, 0.8f, 0.2f), light.On(kSquare, 0.f, 0.2f)); // to grey
    CHECK(light.Colour().blue == light.Colour().red);
    light.Drag(light.On(kSquare, 0.f, 0.2f), light.On(kSquare, 0.8f, 0.2f));
    CheckNear(light.Colour(), blue, 0.05);
}

TEST_CASE("Colour picker: Esc closes it, and keeps what was picked", "[colour-picker]")
{
    NodeWithPicker light(test::SceneWith(NodeType::Light));
    light.Open();
    light.Click(light.On(kSquare, 0.75f, 0.5f));
    const Rgb picked = light.Colour();

    light.Key(ImGuiKey_Escape);
    CHECK_FALSE(light.IsOpen());
    CHECK(light.Colour() == picked);
}

TEST_CASE("Colour picker: a wired channel is left alone, and shows what its wire makes of it",
          "[colour-picker]")
{
    NodeWithPicker light(test::WiredLight({"green"}));
    light.Context().signals["lfo-1"] = 0.f;
    light.Open();
    CHECK(light.Has("A wire moves it."));
    CHECK_FALSE(light.Has(kGreen));

    light.Drag(light.On(kSquare, 0.5f, 0.5f), light.On(kSquare, 1.f, 0.5f));
    CHECK(light.Colour().green == 1.f);
    CHECK(light.Colour().red == Approx(0.5f).margin(0.01));
    CHECK(light.Colour().blue == 0.f);

    // Where it's let go it stays, though the setting of green doesn't fit it.
    const PickedColour picked = light.Context().colourPicker.picked;
    light.Frame();
    CHECK(light.Context().colourPicker.picked == picked);
}

TEST_CASE("Colour picker: with every channel wired it only follows the wires", "[colour-picker]")
{
    NodeWithPicker light(test::WiredLight({"red", "green", "blue"}));
    light.Context().signals["lfo-1"] = 0.5f;
    light.Open();
    const std::string before = light.show.File();

    light.Drag(light.On(kSquare, 0.5f, 0.5f), light.On(kSquare, 1.f, 0.5f));
    CHECK(light.show.File() == before);
    CHECK(light.Context().colourPicker.picked.light == Approx(1.0));

    light.Context().signals["lfo-1"] = 0.25f;
    light.Frame();
    CHECK(light.Context().colourPicker.picked.light == Approx(0.75));
}

TEST_CASE("Colour picker: a hex code can be typed, and the same one changes nothing",
          "[colour-picker]")
{
    NodeWithPicker light(test::SceneWith(NodeType::Light));
    light.show.Edit([](Graph& graph) {
        WriteColour(*graph.Find("light-1"), *FindColour(*graph.Find("light-1"), "colour"),
                    {0.123f, 0.456f, 0.789f});
    });
    const int steps = light.show.Steps();
    light.Open();

    light.Click(light.On(kHexCode, 0.5f, 0.5f));
    light.Type("1F74C9");
    light.Key(ImGuiKey_Enter);
    CHECK(light.Colour() == Rgb{0.123f, 0.456f, 0.789f});
    CHECK(light.show.Steps() == steps);

    light.Click(light.On(kHexCode, 0.5f, 0.5f));
    light.Type("#FF8000");
    CheckNear(light.Colour(), {1.f, 0.502f, 0.f}); // as soon as it's whole
    light.Key(ImGuiKey_Enter);
    CHECK(light.show.Steps() == steps + 1);

    light.Click(light.On(kHexCode, 0.5f, 0.5f));
    light.Type("0F0");
    CheckNear(light.Colour(), {1.f, 0.502f, 0.f}); // it could be the start of a longer one
    light.Key(ImGuiKey_Enter);
    CheckNear(light.Colour(), {0.f, 1.f, 0.f});
}

TEST_CASE("Colour picker: a Light's brightness goes past white and leaves the colour as it is",
          "[colour-picker]")
{
    constexpr const char* kBrightness = "How strong the light is; 0 is off.";
    NodeWithPicker light(test::SceneWith(NodeType::Light));
    light.Open();
    light.Click(light.On(kSquare, 0.75f, 0.5f));
    const Rgb picked = light.Colour();

    light.Drag(light.On(kBrightness, 0.1f, 0.5f), light.On(kBrightness, 0.5f, 0.5f));
    CHECK(ParamsOf<LightParams>(light.Now()).brightness == Approx(5.f).margin(0.3));
    CHECK(light.Colour() == picked);
    CHECK(light.show.Steps() == 2);
}

TEST_CASE("Colour picker: Colour key's has a hue and nothing else", "[colour-picker]")
{
    NodeWithPicker key(test::SceneWith(NodeType::ColourKey));
    const auto before = ParamsOf<ColourKeyParams>(key.Now());
    key.Open();
    CHECK_FALSE(key.Has(kSquare));
    CHECK_FALSE(key.Has(kHexCode));

    key.Drag(key.On(kStrip, 0.5f, 0.5f), key.On(kStrip, 0.75f, 0.5f));
    auto after = ParamsOf<ColourKeyParams>(key.Now());
    CHECK(after.hue == Approx(0.75f).margin(0.01));
    after.hue = before.hue;
    CHECK(after == before);
}

TEST_CASE("Colour picker: each colour of Draw field's ramp has its own", "[colour-picker]")
{
    NodeWithPicker field(test::SceneWith(NodeType::DrawField));
    field.Open("ramp 2"); // the last swatch drawn
    REQUIRE(field.IsOpen());
    CHECK(field.Context().colourPicker.colour == "ramp 2");

    field.Click(field.On(kSquare, 1.f, 0.f));
    CheckNear(field.Colour("ramp 1"), {0.f, 0.f, 0.f});
    CheckNear(field.Colour("ramp 2"), {1.f, 0.f, 0.f});

    // The colour it's for is taken out: it has nothing to show.
    field.Context().colourPicker.colour = "ramp 3";
    field.Frame();
    field.Frame();
    CHECK_FALSE(field.IsOpen());
}

TEST_CASE("Colour picker: a group's reaches the node inside", "[colour-picker]")
{
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::Group, [](Node& node) {
        auto& group = ParamsOf<GroupParams>(node);
        AddNode(*group.inner, NodeType::Material, 0.f, 0.f);
        for (const char* channel : {"red", "green", "blue"})
        {
            GroupPort shown;
            shown.node = "material-1";
            shown.param = channel;
            group.settings.push_back(shown);
        }
    });
    NodeWithPicker group({std::move(scene), id});
    group.Open("material-1/colour");
    group.Click(group.On(kSquare, 1.f, 0.f));

    const Node* material = ParamsOf<GroupParams>(group.Now()).inner->Find("material-1");
    CheckNear(ReadColour(*material, *FindColour(*material, "colour")), {1.f, 0.f, 0.f});
    CHECK(group.show.Steps() == 1);
}

TEST_CASE("Colour picker: it opens beside its swatch and all of it in the window",
          "[colour-picker]")
{
    NodeWithPicker light(test::SceneWith(NodeType::Light));
    const auto [min, max] = std::pair{ImVec2(300.f, 40.f), ImVec2(400.f, 60.f)};
    auto& picker = light.Context().colourPicker;

    const auto openBeside = [&](ImVec2 from, ImVec2 to) {
        picker.beside = {from.x, from.y, to.x, to.y};
        light.Open();
        const ImVec2 square = light.On(kSquare, 0.f, 0.f);
        light.Key(ImGuiKey_Escape);
        return square;
    };
    CHECK(openBeside(min, max).x > max.x);
    CHECK(openBeside({700.f, 40.f}, {790.f, 60.f}).x + 280.f < 700.f); // no room at its right

    const ImVec2 low = openBeside({300.f, 580.f}, {400.f, 595.f});
    CHECK(low.y + picker.size.y <= 600.f + 40.f);
    CHECK(low.y > 0.f);
}

TEST_CASE("Colour picker: over what it's beside only if neither side has room, and always inside",
          "[colour-picker]")
{
    const ScreenRect pane{100.f, 50.f, 900.f, 650.f};
    const ImVec2 size(250.f, 400.f);
    const auto place = [&](const ScreenRect& block) {
        const ImVec2 at = app::PlaceForPicker(block, pane, size);
        CHECK((at.x > pane.left && at.x + size.x < pane.right));
        CHECK((at.y > pane.top && at.y + size.y < pane.bottom));
        return at;
    };
    CHECK(place({300.f, 100.f, 500.f, 200.f}).x > 500.f);
    CHECK(place({300.f, 100.f, 500.f, 200.f}).y == 100.f); // their tops are level
    CHECK(place({500.f, 600.f, 800.f, 800.f}).x + size.x < 500.f);
    (void) place({0.f, 0.f, 1000.f, 700.f}); // a block bigger than the pane
}

TEST_CASE("Colour picker: closed under the hand, the next drag is an undo step of its own",
          "[colour-picker]")
{
    NodeWithPicker light(test::SceneWith(NodeType::Light));
    light.Open();
    light.Press(light.On(kSquare, 0.75f, 0.5f));
    ImGui::ClosePopupToLevel(0, false);
    light.Frame();
    light.Frame();
    light.LetGo();
    REQUIRE_FALSE(light.IsOpen());

    light.Open();
    light.Drag(light.On(kSquare, 0.2f, 0.2f), light.On(kSquare, 0.3f, 0.3f));
    CHECK(light.show.Steps() == 2);
}

TEST_CASE("Colour picker: a drag stays one undo step with another popup for it closed",
          "[colour-picker]")
{
    NodeWithPicker light(test::SceneWith(NodeType::Light));
    light.alsoDraw = [&light] // as the graph and the Node settings pane, once each has had it open
    {
        const app::NodePopup before("popup-before", app::kColourPopup, light.Context());
        light.DrawPopup();
        const app::NodePopup after("popup-after", app::kColourPopup, light.Context());
    };
    light.Open();

    light.Press(light.On(kSquare, 0.2f, 0.2f));
    for (const float along : {0.4f, 0.6f, 0.8f})
        light.MoveTo(light.On(kSquare, along, 0.2f));
    light.LetGo();
    CHECK(light.Colour().green < 0.5f);
    CHECK(light.show.Steps() == 1);
}

TEST_CASE("Colour picker: colours used lately and those of the scene are a click away",
          "[colour-picker]")
{
    test::SceneToDraw scene = test::SceneWith(NodeType::Light);
    const std::string material = scene.scene.Add(NodeType::Material);
    Node& other = scene.scene.Node(material);
    WriteColour(other, *FindColour(other, "colour"), {0.f, 0.f, 1.f});
    NodeWithPicker light(std::move(scene));
    const auto& atHand = light.Context().colourPicker.atHand;

    light.Open();
    CHECK(atHand.lately.empty());
    CHECK(atHand.inScene == std::vector<Rgb>{{1.f, 1.f, 1.f}, {0.f, 0.f, 1.f}});
    light.Click(light.On(kSquare, 1.f, 0.f));
    REQUIRE(atHand.lately == std::vector<Rgb>{{1.f, 0.f, 0.f}});

    // Drawn last with these words: the Material's, in this scene.
    light.Click(light.On("Click it to use this colour.", 0.5f, 0.5f));
    CHECK(light.Colour() == Rgb{0.f, 0.f, 1.f});
    CHECK(light.show.Steps() == 2);
    CHECK(atHand.lately == std::vector<Rgb>{{0.f, 0.f, 1.f}, {1.f, 0.f, 0.f}});
    CHECK(atHand.inScene == std::vector<Rgb>{{0.f, 0.f, 1.f}});
}

TEST_CASE("Colour picker: the colours at hand stay as they are during a drag", "[colour-picker]")
{
    NodeWithPicker light(test::SceneWith(NodeType::Light));
    const auto& atHand = light.Context().colourPicker.atHand;
    light.Open();

    light.Press(light.On(kSquare, 0.5f, 0.5f));
    light.MoveTo(light.On(kSquare, 0.75f, 0.5f));
    CHECK(atHand.lately.empty());
    CHECK(atHand.inScene == std::vector<Rgb>{{1.f, 1.f, 1.f}});
    light.LetGo();
    CHECK(atHand.lately == std::vector<Rgb>{light.Colour()});
    CHECK(atHand.inScene == std::vector<Rgb>{light.Colour()});
}

TEST_CASE("Colour picker: the last twelve are remembered, each once", "[colour-picker]")
{
    std::vector<Rgb> lately;
    for (int i = 0; i < 20; ++i)
        app::RememberColour(lately, {static_cast<float>(i) / 20.f, 0.f, 0.f});
    REQUIRE(lately.size() == 12);
    CHECK(lately.front().red == 0.95f);

    const std::vector<Rgb> before = lately;
    app::RememberColour(lately, lately[5]);
    CHECK(lately == before); // it doesn't jump away from under the hand
}
