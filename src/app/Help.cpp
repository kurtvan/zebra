// The help box: which keys show it, what the pointer is over, and drawing it (see Help.hpp).

#include "app/Help.hpp"

#include "app/HelpKey.hpp"
#include "app/HelpPlacement.hpp"
#include "app/Theme.hpp"

#include <imgui_internal.h>

#include <cstdarg>
#include <optional>
#include <vector>

namespace gv::app {

namespace {

constexpr float kTextWidth = 380.f; //!< Longer lines wrap.
constexpr float kTextScale = 1.1f;  //!< Larger than the editor's text, to read at a glance.
constexpr float kPartGap = 6.f;     //!< Between the name, the text and the lines under it.
constexpr float kTipWidthInLetters = 35.f; //!< A tooltip's lines wrap after this many font sizes.

/// The thing under the pointer, with its own copy of the words.
struct Explained {
    std::string name;
    std::string what;
    std::string next;
    std::string shortcut;
    std::string now;
    HelpRect rect;
};

struct HelpState {
    HelpKey key;
    std::optional<Explained> explained; //!< This frame's.
    ImGuiID typableSlider{0};           //!< The last slider drawn that takes a typed number.
};

auto State() -> HelpState&
{
    static HelpState state;
    return state;
}

/// Whether a key that isn't Option went down this frame, or another modifier is down.
auto OtherKeyPressed() -> bool
{
    const ImGuiIO& io = ImGui::GetIO();

    if (io.KeyCtrl || io.KeySuper || io.KeyShift)
        return true;

    // The named keys up to the gamepad's and the mouse's: the keyboard.
    for (int key = ImGuiKey_NamedKey_BEGIN; key < ImGuiKey_GamepadStart; ++key)
    {
        const bool option = key == ImGuiKey_LeftAlt || key == ImGuiKey_RightAlt;
        if (!option && ImGui::IsKeyPressed(static_cast<ImGuiKey>(key), false))
            return true;
    }
    return false;
}

auto ReadHelpInput() -> HelpInput
{
    const ImGuiIO& io = ImGui::GetIO();
    const bool command = io.KeyCtrl || io.KeySuper;

    HelpInput input;
    input.seconds = ImGui::GetTime();
    input.optionHeld = io.KeyAlt;
    input.otherKeyPressed = OtherKeyPressed();
    input.mouseHeld = ImGui::IsAnyMouseDown();
    input.typing = io.WantTextInput;
    input.questionPressed =
        io.KeyShift && !command && !io.KeyAlt && ImGui::IsKeyPressed(ImGuiKey_Slash, false);
    return input;
}

/// A piece of the help box: its words, colour and size.
struct Part {
    const std::string* text;
    ImVec4 colour;
};

/// What the box says, top to bottom. The shortcut isn't here: it shares the name's line.
auto PartsOf(const Explained& explained) -> std::vector<Part>
{
    const Theme& theme = CurrentTheme();
    std::vector<Part> parts;

    for (const Part& part :
         {Part{&explained.name, theme.accent}, Part{&explained.what, theme.text},
          Part{&explained.next, theme.dimText}, Part{&explained.now, theme.warning}})
    {
        if (!part.text->empty())
            parts.push_back(part);
    }
    return parts;
}

auto MeasurePart(const std::string& text) -> ImVec2
{
    const float size = ImGui::GetFontSize() * kTextScale;
    return ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, kTextWidth, text.c_str());
}

/// The room the shortcut takes at the end of the first line.
auto MeasureShortcut(const Explained& explained) -> float
{
    if (explained.shortcut.empty())
        return 0.f;

    return MeasurePart(explained.shortcut).x + 2.f * ImGui::GetFontSize();
}

auto MeasureBox(const Explained& explained, const std::vector<Part>& parts) -> ImVec2
{
    ImVec2 inside(0.f, 0.f);

    for (const Part& part : parts)
    {
        const ImVec2 size = MeasurePart(*part.text);
        const bool sharesLine = part.text == parts.front().text;
        inside.x = std::max(inside.x, size.x + (sharesLine ? MeasureShortcut(explained) : 0.f));
        inside.y += size.y + (inside.y > 0.f ? kPartGap : 0.f);
    }

    const ImVec2 padding = CurrentTheme().windowPadding;
    return ImVec2(inside.x + 2.f * padding.x, inside.y + 2.f * padding.y);
}

void DrawParts(ImDrawList* draw,
               const Explained& explained,
               const std::vector<Part>& parts,
               ImVec2 at,
               ImVec2 box)
{
    const ImVec2 padding = CurrentTheme().windowPadding;
    const float size = ImGui::GetFontSize() * kTextScale;
    ImVec2 cursor(at.x + padding.x, at.y + padding.y);

    if (!explained.shortcut.empty())
    {
        const float right = at.x + box.x - padding.x - MeasurePart(explained.shortcut).x;
        draw->AddText(ImGui::GetFont(), size, ImVec2(right, cursor.y),
                      ImGui::GetColorU32(CurrentTheme().dimText), explained.shortcut.c_str());
    }

    for (const Part& part : parts)
    {
        draw->AddText(ImGui::GetFont(), size, cursor, ImGui::GetColorU32(part.colour),
                      part.text->c_str(), nullptr, kTextWidth);
        cursor.y += MeasurePart(*part.text).y + kPartGap;
    }
}

/// The last item in the help box, if the pointer is on it. A slider also says how to type a number.
void ExplainHoveredItem(const HelpText& help)
{
    if (!ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        return;

    const std::string next = AddSliderHint(help.next);
    HelpText hinted = help;
    hinted.next = next;

    ExplainArea(hinted, ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
}

/// A tooltip that wraps long lines.
void DrawWrappedTooltip(const std::string& text)
{
    if (!ImGui::BeginTooltip())
        return;

    ImGui::PushTextWrapPos(ImGui::GetFontSize() * kTipWidthInLetters);
    ImGui::TextUnformatted(text.c_str());
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
}

} // namespace

void StartHelp()
{
    HelpState& state = State();
    state.explained.reset();
    state.key.Step(ReadHelpInput());

    // ImGui would move the keyboard to the tab bar when Option is tapped. Option only asks for help here.
    ImGui::GetCurrentContext()->NavWindowingToggleLayer = false;
}

auto HelpIsShowing() -> bool
{
    return State().key.IsShowing();
}

auto HelpStaysOn() -> bool
{
    return State().key.StaysOn();
}

void ToggleHelp()
{
    State().key.Toggle();
}

void NoteTypableSlider()
{
    State().typableSlider = ImGui::GetItemID();
}

auto AddSliderHint(std::string_view text) -> std::string
{
    std::string hinted(text);

    if (ImGui::GetItemID() == 0 || ImGui::GetItemID() != State().typableSlider)
        return hinted;

    if (!hinted.empty())
        hinted += "\n";

    return hinted + "Click to type a number, or drag to slide.";
}

void ShowTip(const char* format, ...)
{
    va_list args;
    va_start(args, format);
    ImGuiTextBuffer text;
    text.appendfv(format, args);
    va_end(args);

    const std::string tip = AddSliderHint(text.c_str());

    if (HelpIsShowing())
        ExplainArea({.what = tip}, ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    else
        ImGui::SetTooltip("%s", tip.c_str());
}

auto PlainTip(const HelpText& help) -> std::string
{
    std::string text(help.what);

    if (!help.shortcut.empty())
        text += " (" + std::string(help.shortcut) + ")";

    for (const std::string_view line : {help.next, help.now})
    {
        if (!line.empty())
            text += "\n" + std::string(line);
    }

    return text;
}

auto IsHoveredForTip(const HelpText& help) -> bool
{
    return ImGui::IsItemHovered(help.now.empty() ? 0 : ImGuiHoveredFlags_AllowWhenDisabled);
}

void ExplainItem(const HelpText& help)
{
    if (HelpIsShowing())
        ExplainHoveredItem(help);
    else if (IsHoveredForTip(help))
        DrawWrappedTooltip(AddSliderHint(PlainTip(help)));
}

void ExplainItemWithOption(const HelpText& help)
{
    if (HelpIsShowing())
        ExplainHoveredItem(help);
}

void ExplainArea(const HelpText& help, ImVec2 min, ImVec2 max)
{
    if (!HelpIsShowing())
        return;

    State().explained =
        Explained{std::string(help.name),     std::string(help.what), std::string(help.next),
                  std::string(help.shortcut), std::string(help.now),  {min, max}};
}

void ExplainPane(const HelpText& help)
{
    if (!HelpIsShowing())
        return;

    // Right after Begin, the last item is the pane's tab.
    if (ImGui::IsItemHovered())
        return ExplainArea(help, ImGui::GetItemRectMin(), ImGui::GetItemRectMax());

    if (!ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows))
        return;

    const ImVec2 min = ImGui::GetWindowPos();
    const ImVec2 size = ImGui::GetWindowSize();
    ExplainArea(help, min, ImVec2(min.x + size.x, min.y + size.y));
}

auto ExplainedNow() -> std::string
{
    const auto& explained = State().explained;
    if (!explained)
        return {};

    std::string all;
    for (const std::string* part : {&explained->name, &explained->what, &explained->next,
                                    &explained->shortcut, &explained->now})
    {
        if (!part->empty())
            all += (all.empty() ? "" : "\n") + *part;
    }
    return all;
}

void DrawHelp()
{
    const auto& explained = State().explained;
    if (!explained || !HelpIsShowing())
        return;

    const Theme& theme = CurrentTheme();
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const HelpRect window{viewport->Pos, ImVec2(viewport->Pos.x + viewport->Size.x,
                                                viewport->Pos.y + viewport->Size.y)};

    const std::vector<Part> parts = PartsOf(*explained);
    const ImVec2 box = MeasureBox(*explained, parts);
    const ImVec2 at = PlaceHelpBox(explained->rect, ImGui::GetMousePos(), box, window);
    const ImVec2 corner(at.x + box.x, at.y + box.y);

    // On top of every window, popup and menu, and out of the pointer's way: it's only drawn.
    ImDrawList* draw = ImGui::GetForegroundDrawList();
    draw->AddRect(explained->rect.min, explained->rect.max, ImGui::GetColorU32(theme.accent),
                  theme.frameRounding);
    draw->AddRectFilled(at, corner, ImGui::GetColorU32(theme.popup), theme.popupRounding);
    draw->AddRect(at, corner, ImGui::GetColorU32(theme.accent), theme.popupRounding);
    DrawParts(draw, *explained, parts, at, box);
}

} // namespace gv::app
