// The editor view with real presses, drags and keys, headless: what they do to the nodes and the
// selection (app/PictureEditor).

#include "../nodes/NodeTestKit.hpp"
#include "app/PictureEditor.hpp"
#include "model/PicturePlacement.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

using namespace gv;
using namespace gv::app;
using Catch::Approx;
using gv::test::FakeNodeContext;
using gv::test::HeadlessUi;
using gv::test::NodeScene;
using model::FramePoint;
using model::NodeType;
using model::PlacePictureParams;

namespace {

constexpr float kWide = 9.f / 16.f;
constexpr float kPixel = 0.006f; //!< The pointer is on whole pixels: one, at the smaller size.

/// Two videos over each other: "back", as big as the frame, and "front", in a corner of it.
class TwoPictures
{
public:
    explicit TwoPictures(ImVec2 size = ImVec2(700.f, 500.f))
        : m_area{ImVec2(0.f, 0.f), size}
    {
        const std::string blend = scene.Add(NodeType::Blend);
        model::Connect(scene.Graph(), blend, scene.Graph().Viewport()->id, 0);
        back = AddPlaced(blend, 0, {});
        front = AddPlaced(blend, 1, {.moveX = 0.2f, .moveY = 0.2f, .scale = 0.4f});
        picture.height = kWide;
    }

    void Draw()
    {
        ImGui::GetIO().DeltaTime = 1.f / 60.f;
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(0.f, 0.f));
        ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f));
        ImGui::Begin("view", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                         ImGuiWindowFlags_NoSavedSettings);
        selected = editor.Draw(m_area, picture, selected, clean, context);
        cursor = ImGui::GetMouseCursor();
        ImGui::End();
        ImGui::PopStyleVar();
        ImGui::Render();
    }

    void MoveTo(FramePoint point)
    {
        const ImVec2 at = editor.zoom.Place(m_area, kWide).ToScreen(point);
        ImGui::GetIO().AddMousePosEvent(at.x, at.y);
        Draw();
    }

    void Press(FramePoint point)
    {
        MoveTo(point);
        ImGui::GetIO().AddMouseButtonEvent(0, true);
        Draw();
    }

    void Release()
    {
        ImGui::GetIO().AddMouseButtonEvent(0, false);
        Draw();
        Draw();
    }

    void Click(FramePoint point)
    {
        Press(point);
        Release();
    }

    void Hold(ImGuiKey key, bool down)
    {
        ImGui::GetIO().AddKeyEvent(key, down);
    }

    auto Settings(const std::string& node) -> PlacePictureParams&
    {
        return model::ParamsOf<PlacePictureParams>(scene.Node(node));
    }

    /// The top right corner of `node`, where its sliders put it.
    auto TopRight(const std::string& node) -> FramePoint
    {
        return model::CornersOf(model::PlacePicture(Settings(node), kWide), kWide)[2];
    }

    HeadlessUi ui;
    NodeScene scene;
    FakeNodeContext context{scene};
    PictureEditor editor;
    EditedPicture picture;
    std::string selected;
    std::string back;
    std::string front;
    bool clean{false};
    ImGuiMouseCursor cursor{ImGuiMouseCursor_Arrow};

private:
    auto AddPlaced(const std::string& blend, int input, const PlacePictureParams& settings)
        -> std::string
    {
        const std::string placed =
            scene.Add(NodeType::PlacePicture, [&](model::Node& n) { n.params = settings; });
        model::Connect(scene.Graph(), scene.Add(NodeType::VideoSource), placed, 0);
        model::Connect(scene.Graph(), placed, blend, input);
        return placed;
    }

    ScreenBox m_area;
};

constexpr FramePoint kOnBoth{0.25f, 0.25f};
constexpr FramePoint kOnBack{-0.3f, -0.3f};

} // namespace

TEST_CASE("editor view: a click selects the picture in front, then the one behind", "[editor-view]")
{
    TwoPictures view;
    view.Click(kOnBoth);
    CHECK(view.selected == view.front);
    view.Click(kOnBoth);
    CHECK(view.selected == view.back);
    view.Click(kOnBoth);
    CHECK(view.selected == view.front);
    view.Click({0.2f, 0.2f}); // on its cross
    CHECK(view.selected == view.back);
    view.Click({0.55f, 0.f}); // beside the frame
    CHECK(view.selected.empty());
    CHECK(view.context.edits.empty());
}

TEST_CASE("editor view: a press selects and drags in one go, as one undo step", "[editor-view]")
{
    TwoPictures view(GENERATE(ImVec2(700.f, 500.f), ImVec2(360.f, 420.f)));
    view.Hold(ImGuiMod_Super, true); // nothing snaps
    view.Press(kOnBoth);
    view.MoveTo({0.15f, 0.2f});
    view.MoveTo({-0.05f, 0.1f});
    CHECK(view.editor.IsDragging());
    CHECK(view.cursor == ImGuiMouseCursor_ResizeAll);
    CHECK(view.context.endedEdits == 0);
    view.Release();

    CHECK(view.selected == view.front);
    CHECK(view.Settings(view.front).moveX == Approx(-0.1f).margin(kPixel));
    CHECK(view.Settings(view.front).moveY == Approx(0.05f).margin(kPixel));
    CHECK(view.context.endedEdits == 1);
    REQUIRE(view.context.edits.size() == 2);

    // The same undo name and the same field each time, so they join as a slider's do.
    CHECK(view.context.edits[0].label == "Move Picture");
    CHECK(view.context.edits[0].coalesce == view.context.edits[1].coalesce);
    CHECK_FALSE(view.context.edits[0].coalesce.empty());
}

TEST_CASE("editor view: a corner sizes it, and Shift keeps its shape with Scale", "[editor-view]")
{
    TwoPictures view(GENERATE(ImVec2(700.f, 500.f), ImVec2(360.f, 420.f)));
    view.selected = view.front;
    view.Hold(ImGuiMod_Super, true);
    view.Press(view.TopRight(view.front));
    view.MoveTo({0.45f, 0.3f});
    CHECK(view.TopRight(view.front).x == Approx(0.45f).margin(kPixel));
    CHECK(view.TopRight(view.front).y == Approx(0.3f).margin(kPixel));

    view.Hold(ImGuiMod_Shift, true); // halfway through the drag
    view.MoveTo({0.46f, 0.4f});
    view.Release();
    CHECK(view.Settings(view.front).width == 1.f);
    CHECK(view.Settings(view.front).height == 1.f);
    CHECK(view.Settings(view.front).scale > 0.4f);
}

TEST_CASE("editor view: it snaps to the other picture, unless Cmd or Ctrl is held", "[editor-view]")
{
    TwoPictures view;
    view.Press(kOnBoth);
    view.MoveTo({0.352f, 0.25f}); // its right side a hair past the frame's
    CHECK(view.Settings(view.front).moveX == Approx(0.3f));

    view.Hold(GENERATE(ImGuiMod_Super, ImGuiMod_Ctrl), true);
    view.MoveTo({0.356f, 0.25f});
    CHECK(view.Settings(view.front).moveX > 0.3005f);
    view.Release();
}

TEST_CASE("editor view: with a wire into it, a drag moves the slider's own value", "[editor-view]")
{
    TwoPictures view;
    const std::string lfo = view.scene.Add(NodeType::Lfo);
    const int moveX = model::ParamIndex(view.scene.Node(view.front), "moveX");
    model::Connect(view.scene.Graph(), lfo, view.front,
                   model::ParamInput(view.scene.Node(view.front), moveX));
    view.scene.Node(view.front).depths["moveX"] = 0.2f;
    view.context.signals[lfo] = 0.f; // 0.2 to the left of its slider

    const auto nodes = PictureEditor::FindPlacedNodes(view.front, kWide, view.context);
    REQUIRE(nodes.size() == 2);
    CHECK(nodes[1].placed.middleX == Approx(0.2f));
    CHECK(nodes[1].now.middleX == Approx(0.f).margin(1e-5));

    view.selected = view.front;
    view.Hold(ImGuiMod_Super, true);
    view.Press({-0.1f, 0.1f}); // where it's seen
    view.MoveTo({0.f, 0.1f});
    view.Release();
    CHECK(view.Settings(view.front).moveX == Approx(0.3f).margin(kPixel));
    CHECK(view.scene.Node(view.front).depths["moveX"] == 0.2f);
}

TEST_CASE("editor view: Esc puts a drag back", "[editor-view]")
{
    TwoPictures view;
    const PlacePictureParams before = view.Settings(view.front);
    view.Press(kOnBoth);
    view.MoveTo({-0.1f, 0.f});
    view.Hold(ImGuiKey_Escape, true);
    view.Draw();
    view.Hold(ImGuiKey_Escape, false);
    view.MoveTo({-0.2f, 0.f});
    view.Release();
    CHECK(view.Settings(view.front) == before);
    CHECK(view.context.endedEdits == 1);
}

TEST_CASE("editor view: a picture picked from behind another is the one a press drags",
          "[editor-view]")
{
    TwoPictures view;
    view.Click(kOnBoth);
    view.Click(kOnBoth);
    REQUIRE(view.selected == view.back);
    view.Press(kOnBoth);
    view.MoveTo({0.15f, 0.25f});
    view.Release();
    CHECK(view.Settings(view.back).moveX == Approx(-0.1f).margin(kPixel));
    CHECK(view.Settings(view.front).moveX == 0.2f);

    // Picked where nothing covers it, it doesn't stand in the way of the one in front.
    TwoPictures plain;
    plain.Click(kOnBack);
    plain.Press(kOnBoth);
    plain.Release();
    CHECK(plain.selected == plain.front);
}

TEST_CASE("editor view: another scene under a drag ends it, even a copy of this one",
          "[editor-view]")
{
    TwoPictures view;
    view.picture.scene = "scene";
    view.Press(kOnBoth);
    view.picture.scene = "copy"; // its nodes have the same ids
    view.Settings(view.front).scale = 0.3f;
    view.MoveTo(kOnBack);
    CHECK_FALSE(view.editor.IsDragging());
    CHECK(view.Settings(view.front) ==
          PlacePictureParams{.moveX = 0.2f, .moveY = 0.2f, .scale = 0.3f});
    view.Release();
}

TEST_CASE("editor view: a node deleted under a drag ends it", "[editor-view]")
{
    TwoPictures view;
    view.Press(kOnBoth);
    model::RemoveNode(view.scene.Graph(), view.front);
    view.MoveTo(kOnBack);
    CHECK_FALSE(view.editor.IsDragging());
    view.Release();
}

TEST_CASE("editor view: one selected elsewhere is the one a press drags", "[editor-view]")
{
    TwoPictures view;
    view.Click(kOnBack);
    view.MoveTo(kOnBoth);
    CHECK(view.cursor == ImGuiMouseCursor_Arrow); // a press would take the one in front

    const bool onTheGraph = GENERATE(false, true);

    if (onTheGraph) // the view isn't drawn meanwhile
    {
        ImGui::NewFrame();
        ImGui::Render();
    }
    else // in the Nodes pane
    {
        view.selected = view.front;
        view.Draw();
        view.selected = view.back;
    }

    view.Press(kOnBoth);
    CHECK(view.selected == view.back);
    CHECK(view.cursor == ImGuiMouseCursor_ResizeAll);
}

TEST_CASE("editor view: a picture that goes into another node is dragged on its own",
          "[editor-view]")
{
    TwoPictures view;
    const std::string preset = view.scene.Add(NodeType::MilkdropPreset);
    const std::string inside = view.scene.Add(NodeType::PlacePicture);
    model::Connect(view.scene.Graph(), inside, preset, 0);
    CHECK(PictureEditor::IsOffOutput(inside, view.context));
    CHECK_FALSE(PictureEditor::IsOffOutput(view.front, view.context));
    CHECK_FALSE(PictureEditor::IsOffOutput(preset, view.context));

    view.selected = inside;
    view.picture.onItsOwn = true;
    view.Hold(ImGuiMod_Super, true);
    view.Click(kOnBoth);
    CHECK(view.selected == inside); // the others aren't there to pick
    view.Press(kOnBoth);
    view.MoveTo({0.15f, 0.25f});
    view.Release();
    CHECK(view.Settings(inside).moveX == Approx(-0.1f).margin(kPixel));
}

TEST_CASE("editor view: seen clean, nothing is picked or dragged", "[editor-view]")
{
    TwoPictures view;
    view.clean = true;
    view.Press(kOnBoth);
    view.MoveTo(kOnBack);
    view.Release();
    CHECK(view.selected.empty());
    CHECK(view.context.edits.empty());
}
