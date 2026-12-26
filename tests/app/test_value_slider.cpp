// The slider every setting uses (app/nodes/ValueSlider.cpp): drag it, or click it and type. Its
// rules as plain functions, then the real widget with a headless ImGui.

#include "app/Help.hpp"
#include "app/nodes/SliderText.hpp"
#include "app/nodes/ValueSlider.hpp"
#include "nodes/NodeTestKit.hpp"

#include <catch2/catch_approx.hpp>
#include <imgui_canvas.h>
#include <imgui_internal.h>

using namespace gv;
using app::SliderPress;
using Catch::Approx;

namespace {

/// One window with a button, a slider and a second slider below it, drawn frame by frame.
class SliderBench
{
public:
    SliderBench()
    {
        ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        Frame();
    }

    app::ValueSliderSpec spec{.id = "##value", .min = 0.0, .max = 1.0, .format = "at %.2f"};
    double value{0.25};
    double other{0.5};
    int changes{0};  //!< Frames on which the slider said its value changed.
    int ends{0};     //!< Undo steps ended.
    float zoom{1.f}; //!< Of the canvas the slider is in.
    bool inPopup{false};
    ImVec2 min, max; //!< The slider, on screen.
    ImVec2 otherMin, otherMax;
    ImVec2 buttonAt; //!< On the button drawn before the slider.

    void Frame()
    {
        ImGui::GetIO().DeltaTime = 1.f / 60.f;
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(0.f, 0.f));
        ImGui::SetNextWindowSize(ImVec2(800.f, 600.f));
        ImGui::Begin("bench", nullptr, ImGuiWindowFlags_NoDecoration);

        if (inPopup)
            DrawInPopup();
        else
            DrawInCanvas();

        ImGui::End();
        ImGui::Render();
    }

    /// A point `part` of the way along the slider.
    auto At(float part) const -> ImVec2
    {
        return ImVec2(min.x + (max.x - min.x) * part, (min.y + max.y) * 0.5f);
    }

    void Move(ImVec2 to)
    {
        ImGui::GetIO().AddMousePosEvent(to.x, to.y);
        Frame();
    }

    void Button(bool down)
    {
        ImGui::GetIO().AddMouseButtonEvent(0, down);
        Frame();
    }

    void Click(ImVec2 at)
    {
        Move(at);
        Button(true);
        Button(false);
        Frame();
    }

    void Press(ImGuiKey key)
    {
        ImGui::GetIO().AddKeyEvent(key, true);
        Frame();
        ImGui::GetIO().AddKeyEvent(key, false);
        Frame();
        Frame();
    }

    void Type(const char* text)
    {
        ImGui::GetIO().AddInputCharactersUTF8(text);
        Frame();
        Frame();
    }

    /// Clicks the slider, types `text` over the number and presses Enter.
    void Enter(const char* text)
    {
        Click(At(0.5f));
        Type(text);
        Press(ImGuiKey_Enter);
    }

    static auto IsTyping() -> bool
    {
        return ImGui::GetIO().WantTextInput;
    }

private:
    /// `point` of what's being drawn, on screen.
    auto ToScreen(ImVec2 point) const -> ImVec2
    {
        return inPopup ? point : canvas.FromLocal(point);
    }

    void DrawSliders()
    {
        ImGui::Button("elsewhere");
        buttonAt =
            ToScreen(ImVec2(ImGui::GetItemRectMin().x + 5.f, ImGui::GetItemRectMin().y + 5.f));
        ImGui::SetNextItemWidth(200.f);
        changes += app::DrawValueSlider(spec, value) ? 1 : 0;
        ends += ImGui::IsItemDeactivatedAfterEdit() ? 1 : 0;
        min = ToScreen(ImGui::GetItemRectMin());
        max = ToScreen(ImGui::GetItemRectMax());

        ImGui::SetNextItemWidth(200.f);
        app::DrawValueSlider({.id = "##other", .min = 0.0, .max = 1.0, .format = "%.2f"}, other);
        otherMin = ToScreen(ImGui::GetItemRectMin());
        otherMax = ToScreen(ImGui::GetItemRectMax());
    }

    void DrawInCanvas()
    {
        if (!canvas.Begin("canvas", ImVec2(800.f, 600.f)))
            return;

        canvas.SetView(ImVec2(0.f, 0.f), zoom);
        DrawSliders();
        canvas.End();
    }

    void DrawInPopup()
    {
        if (!opened)
            ImGui::OpenPopup("menu");

        opened = true;

        if (!ImGui::BeginPopup("menu"))
            return;

        DrawSliders();
        ImGui::EndPopup();
    }

    test::HeadlessUi ui;
    ImGuiEx::Canvas canvas;
    bool opened{false};
};

} // namespace

TEST_CASE("slider: a press waits, a drag slides, a release without dragging types", "[slider]")
{
    CHECK(app::ReadSliderPress(true, false, false) == SliderPress::Waiting);
    CHECK(app::ReadSliderPress(true, false, true) == SliderPress::Waiting);
    CHECK(app::ReadSliderPress(true, true, true) == SliderPress::Drag);
    CHECK(app::ReadSliderPress(false, false, true) == SliderPress::Click);
    CHECK(app::ReadSliderPress(false, true, true) == SliderPress::None);
    CHECK(app::ReadSliderPress(false, false, false) == SliderPress::None);
}

TEST_CASE("slider: the box shows the full number", "[slider]")
{
    CHECK(app::WriteTypedNumber(static_cast<double>(0.1f), false) == "0.1");
    CHECK(app::WriteTypedNumber(static_cast<double>(0.12345f), false) == "0.12345");
    CHECK(app::WriteTypedNumber(-2.0, false) == "-2");
    CHECK(app::WriteTypedNumber(36000.0, false) == "36000");
    CHECK(app::WriteTypedNumber(7.0, true) == "7");
}

TEST_CASE("slider: a typed number may carry the slider's words and nothing else", "[slider]")
{
    CHECK(app::ReadTypedNumber("0.75", "at %.2f") == 0.75);
    CHECK(app::ReadTypedNumber(" at 0.75 ", "at %.2f") == 0.75);
    CHECK(app::ReadTypedNumber("440 Hz", "low %.0f Hz") == 440.0);
    CHECK(app::ReadTypedNumber("low 440hz", "low %.0f Hz") == 440.0);
    CHECK(app::ReadTypedNumber("50%", "Dim %.0f%%") == 50.0);
    CHECK(app::ReadTypedNumber("90°", "turn %.0f°") == 90.0);
    CHECK(app::ReadTypedNumber("2x", "%.2fx") == 2.0);
    CHECK(app::ReadTypedNumber("1.5 s", "%.3g s") == 1.5);
    CHECK(app::ReadTypedNumber("0,5", "%.2f") == 0.5);
    CHECK(app::ReadTypedNumber("1e-3", "%.3f") == 0.001);

    for (const char* nonsense : {"", "abc", "1abc", "1 2", "inf", "nan", "0x10", "--1", "1+2"})
    {
        INFO(nonsense);
        CHECK_FALSE(app::ReadTypedNumber(nonsense, "%.2f"));
    }

    CHECK_FALSE(app::ReadTypedNumber("3 Hz", "%.2f s"));
}

TEST_CASE("slider: a typed number is held to the range and rounded", "[slider]")
{
    CHECK(app::FitToSlider(5.0, 0.0, 1.0, false) == 1.0);
    CHECK(app::FitToSlider(-5.0, -1.0, 1.0, false) == -1.0);
    CHECK(app::FitToSlider(2.6, 1.0, 16.0, true) == 3.0);
    CHECK(app::FitToSlider(99.0, 1.0, 16.0, true) == 16.0);
}

TEST_CASE("slider: a press changes nothing until the pointer moves a few pixels", "[slider]")
{
    SliderBench bench;
    bench.Move(bench.At(0.8f));
    bench.Button(true);
    bench.Move(ImVec2(bench.At(0.8f).x + 3.f, bench.At(0.8f).y));
    CHECK(bench.value == 0.25);
    CHECK(bench.changes == 0);

    bench.Move(bench.At(0.9f));
    CHECK(bench.value == Approx(0.9).margin(0.03));

    bench.Button(false);
    bench.Frame();
    CHECK(bench.ends == 1);
    CHECK_FALSE(SliderBench::IsTyping()); // a drag doesn't open the box
}

TEST_CASE("slider: the few pixels are on screen, however far the canvas is zoomed", "[slider]")
{
    for (const float zoom : {0.5f, 1.f, 3.f})
    {
        INFO("zoom " << zoom);
        SliderBench bench;
        bench.zoom = zoom;
        bench.Frame();
        const ImVec2 start = bench.At(0.8f);

        bench.Click(start);
        CHECK(SliderBench::IsTyping());
        bench.Press(ImGuiKey_Escape);

        bench.Move(start);
        bench.Button(true);
        bench.Move(ImVec2(start.x + 4.f, start.y));
        CHECK(bench.value == 0.25);
        bench.Move(ImVec2(start.x + 9.f, start.y));
        CHECK(bench.value != 0.25);
    }
}

TEST_CASE("slider: click, type, Enter: one change, once it's confirmed", "[slider]")
{
    SliderBench bench;
    bench.Click(bench.At(0.8f));
    CHECK(SliderBench::IsTyping());
    CHECK(bench.value == 0.25);

    bench.Type("0.75");
    CHECK(bench.value == 0.25);
    CHECK(bench.changes == 0);

    bench.Press(ImGuiKey_Enter);
    CHECK(bench.value == 0.75);
    CHECK(bench.changes == 1);
    CHECK(bench.ends == 1);
    CHECK_FALSE(SliderBench::IsTyping());
}

TEST_CASE("slider: Tab and a click elsewhere keep the number, Esc drops it", "[slider]")
{
    SliderBench bench;

    SECTION("Tab")
    {
        bench.Click(bench.At(0.5f));
        bench.Type("0.75");
        bench.Press(ImGuiKey_Tab);
        CHECK(bench.value == 0.75);
        CHECK(bench.ends == 1);
        CHECK_FALSE(SliderBench::IsTyping());
    }

    SECTION("a click on empty space")
    {
        bench.Click(bench.At(0.5f));
        bench.Type("0.75");
        bench.Click(ImVec2(600.f, 400.f));
        CHECK(bench.value == 0.75);
        CHECK(bench.ends == 1);
        CHECK_FALSE(SliderBench::IsTyping());
    }

    SECTION("a click on a widget drawn before the slider")
    {
        bench.Click(bench.At(0.5f));
        bench.Type("0.75");
        bench.Click(bench.buttonAt);
        CHECK(bench.value == 0.75);
        CHECK(bench.changes == 1);
        CHECK(bench.ends == 1);
        CHECK_FALSE(SliderBench::IsTyping());
    }

    SECTION("a drag of the next slider")
    {
        bench.Click(bench.At(0.5f));
        bench.Type("0.75");
        const ImVec2 next((bench.otherMin.x + bench.otherMax.x) * 0.5f,
                          (bench.otherMin.y + bench.otherMax.y) * 0.5f);
        bench.Move(next);
        bench.Button(true);
        bench.Move(ImVec2(next.x + 60.f, next.y));
        bench.Button(false);
        CHECK(bench.value == 0.75);
        CHECK(bench.ends == 1);
        CHECK(bench.other > 0.6);
    }

    SECTION("Esc")
    {
        bench.Click(bench.At(0.5f));
        bench.Type("0.75");
        bench.Press(ImGuiKey_Escape);
        CHECK(bench.value == 0.25);
        CHECK(bench.changes == 0);
        CHECK(bench.ends == 0);
        CHECK_FALSE(SliderBench::IsTyping());
    }
}

TEST_CASE("slider: nothing changes when nothing new is confirmed", "[slider]")
{
    SliderBench bench;

    SECTION("Enter straight away")
    {
        bench.Click(bench.At(0.5f));
        bench.Press(ImGuiKey_Enter);
    }

    SECTION("the same number again")
    {
        bench.Enter("0.250");
    }

    SECTION("nonsense")
    {
        bench.Enter("banana");
    }

    CHECK(bench.value == 0.25);
    CHECK(bench.changes == 0);
    CHECK(bench.ends == 0);
}

TEST_CASE("slider: a typed number is held to the slider's range and kind", "[slider]")
{
    SliderBench bench;

    SECTION("over the top")
    {
        bench.Enter("12");
        CHECK(bench.value == 1.0);
    }

    SECTION("with the slider's word")
    {
        bench.Enter("at 0.5");
        CHECK(bench.value == 0.5);
    }

    SECTION("a whole number")
    {
        bench.spec.max = 16.0;
        bench.spec.format = "%.0f";
        bench.spec.integer = true;
        bench.value = 2.0;
        bench.Enter("6.6");
        CHECK(bench.value == 7.0);
    }

    SECTION("a logarithmic slider takes exactly what's typed")
    {
        bench.spec.min = 0.01;
        bench.spec.max = 100.0;
        bench.spec.flags = ImGuiSliderFlags_Logarithmic;
        bench.value = 1.0;
        bench.Enter("0.0375");
        CHECK(bench.value == Approx(0.0375));
    }
}

TEST_CASE("slider: Cmd+click types too, with the same rules", "[slider]")
{
    SliderBench bench;
    // The Mac's Cmd key, as SDL reports it.
    ImGui::GetIO().AddKeyEvent(ImGuiMod_Super, true);
    bench.Click(bench.At(0.8f));
    ImGui::GetIO().AddKeyEvent(ImGuiMod_Super, false);
    bench.Frame();
    CHECK(SliderBench::IsTyping());
    bench.Type("12");
    bench.Press(ImGuiKey_Enter);
    CHECK(bench.value == 1.0);
}

TEST_CASE("slider: in a menu, a click outside keeps the number", "[slider]")
{
    SliderBench bench;
    bench.inPopup = true;
    bench.Frame();
    bench.Frame();
    bench.Click(bench.At(0.5f));
    bench.Type("0.75");
    bench.Click(ImVec2(700.f, 500.f));
    CHECK(bench.value == 0.75);
    CHECK(bench.ends == 1);
}

TEST_CASE("slider: a node's typed setting is one undo step", "[slider]")
{
    test::NodeScene scene;
    const std::string id = scene.Add(model::NodeType::Opacity);
    test::FakeNodeContext context(scene);
    test::HeadlessUi ui;
    ui.Frame(context, id);
    const auto rect = context.itemRects.at("(slider)");
    const ImVec2 centre((rect.first.x + rect.second.x) * 0.5f,
                        (rect.first.y + rect.second.y) * 0.5f);

    ui.Click(context, id, centre);
    ui.Frame(context, id);
    ImGui::GetIO().AddInputCharactersUTF8("0.4");
    ui.Frame(context, id);
    ui.Frame(context, id);
    CHECK(context.edits.empty());

    ImGui::GetIO().AddKeyEvent(ImGuiKey_Enter, true);
    ui.Frame(context, id);
    ImGui::GetIO().AddKeyEvent(ImGuiKey_Enter, false);
    ui.Frame(context, id);

    CHECK(context.edits.size() == 1);
    CHECK(context.endedEdits == 1);
    CHECK(model::ParamsOf<model::OpacityParams>(scene.Node(id)).opacity == 0.4f);
}

TEST_CASE("slider: what explains a slider says how to type, and only a slider's", "[slider]")
{
    test::HeadlessUi ui;
    float value = 0.f;
    ImGui::NewFrame();
    ImGui::Begin("hint");
    app::DrawValueSlider("Gain", value, 0.f, 1.f, "%.2f");
    CHECK(app::AddSliderHint("Loud.") == "Loud.\nClick to type a number, or drag to slide.");
    CHECK(app::AddSliderHint("") == "Click to type a number, or drag to slide.");
    ImGui::Button("Other");
    CHECK(app::AddSliderHint("Loud.") == "Loud.");
    ImGui::End();
    ImGui::Render();
}
