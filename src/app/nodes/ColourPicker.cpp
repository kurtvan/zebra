// Draws the colour picker, and changes the node as it's used. See ColourPicker.hpp.

#include "app/nodes/ColourPicker.hpp"

#include "app/WireLook.hpp"
#include "app/nodes/ColourRow.hpp"
#include "app/nodes/ValueSlider.hpp"

#include <imgui_internal.h>

#include <algorithm>
#include <cstdio>
#include <string>
#include <utility>

namespace gv::app {

using model::Channels;
using model::PickedColour;
using model::Rgb;

namespace {

constexpr float kWidth = 280.f;
constexpr float kSquareHeight = 150.f;
constexpr float kStripHeight = 18.f;
constexpr size_t kMostInScene = 24;
constexpr const char* kChannelNames[] = {"red", "green", "blue"};

/// The picker in this frame. `node` is a copy: an edit replaces the one it was drawn for.
struct Picker {
    const model::Node node;
    const model::NodeColour colour;
    const Channels unwired;
    ColourPickerState& state;
    NodeContext& context;

    [[nodiscard]] auto CanPick() const -> bool
    {
        return std::ranges::any_of(unwired, [](bool isUnwired) { return isUnwired; });
    }
    /// What the picker shows: the setting, or all wired, where the wires have it.
    [[nodiscard]] auto ColourNow() const -> Rgb
    {
        if (CanPick())
            return ReadColour(node, colour);

        return nodes::ColourNow(node, colour, context);
    }
    [[nodiscard]] auto IsAllUnwired() const -> bool
    {
        return unwired == model::kEveryChannel;
    }
};

// Not the theme's: what the picker shows are true colours.
constexpr Rgb kWhite{1.f, 1.f, 1.f};
constexpr Rgb kBlack{0.f, 0.f, 0.f};

auto InInk(const Rgb& colour, float opacity = 1.f) -> ImU32
{
    return ImGui::GetColorU32(ImVec4(colour.red, colour.green, colour.blue, opacity));
}

auto IsSetTo(const Picker& picker, const Rgb& colour) -> bool
{
    const Rgb now = ReadColour(picker.node, picker.colour);
    const Channels& counts = picker.unwired;
    return (!counts[0] || now.red == colour.red) && (!counts[1] || now.green == colour.green) &&
           (!counts[2] || now.blue == colour.blue);
}

/// Gives the node `colour`, if that isn't its own already. Part of the last edit until that's
/// ended.
void SetColour(Picker& picker, const Rgb& colour)
{
    if (IsSetTo(picker, colour))
        return;

    const std::string field = "colour:" + picker.colour.name;
    picker.context.Edit(
        picker.node, picker.colour.undo.c_str(), field.c_str(),
        [&](model::Node& node) { WriteColour(node, picker.colour, colour, picker.unwired); });
    picker.state.isEditing = true;
    ImGui::MarkItemEdited(ImGui::GetItemID());
}

/// Shows `picked`, and has the node follow. Another hue for grey is no edit.
void Pick(Picker& picker, const PickedColour& picked)
{
    picker.state.picked = picked;
    SetColour(picker, ToRgb(picked));
}

/// Picks red, green and blue exactly as they are, with the hue there was if they're grey.
void PickRgb(Picker& picker, const Rgb& colour)
{
    picker.state.picked = FollowColour(picker.state.picked, colour);
    SetColour(picker, colour);
}

/// The colours to pick again, now that the hand has let go of `picked`.
void NoteColoursAtHand(Picker& picker, const Rgb& picked)
{
    RememberColour(picker.state.atHand.lately, picked);
    picker.state.atHand.inScene = model::ColoursInScene(picker.context.WholeScene(), kMostInScene);
}

/// Ends the edit once the hand lets go of the last item.
void EndEditIfLetGo(Picker& picker)
{
    if (ImGui::IsItemDeactivatedAfterEdit())
        picker.state.isEditing = false;

    picker.context.EndEditIfReleased();
}

/// The same, for an item that picks the colour.
void EndPickIfLetGo(Picker& picker)
{
    if (ImGui::IsItemDeactivatedAfterEdit() && !picker.colour.isOnlyHue)
        NoteColoursAtHand(picker, ToRgb(picker.state.picked));

    EndEditIfLetGo(picker);
}

/// Where the pointer is along the last item, 0 to 1 each way, from its top left. Its last point is
/// all the way.
auto PointerAlongItem() -> ImVec2
{
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 size = ImGui::GetItemRectSize();
    const ImVec2 at = ImGui::GetIO().MousePos;
    return {std::clamp((at.x - min.x) / (size.x - 1.f), 0.f, 1.f),
            std::clamp((at.y - min.y) / (size.y - 1.f), 0.f, 1.f)};
}

// --- The square and the strip --------------------------------------------------------------------

/// An outline that shows on any colour: black round white.
void DrawMarker(ImVec2 min, ImVec2 max)
{
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRect(min, max, InInk(kWhite));
    draw->AddRect({min.x - 1.f, min.y - 1.f}, {max.x + 1.f, max.y + 1.f}, InInk(kBlack));
}

void OutlineItem()
{
    const ImU32 ink = ImGui::GetColorU32(ImGuiCol_Border);
    ImGui::GetWindowDrawList()->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), ink);
}

/// How strong to the right, how light to the top.
void DrawSquare(Picker& picker)
{
    constexpr float kMarker = 5.f; // half of it
    const PickedColour& picked = picker.state.picked;

    ImGui::InvisibleButton("##square", {kWidth, kSquareHeight});
    if (ImGui::IsItemActive())
    {
        const ImVec2 at = PointerAlongItem();
        Pick(picker, {.hue = picked.hue, .strength = at.x, .light = 1.0 - at.y});
    }
    EndPickIfLetGo(picker);
    picker.context.Explain(
        {.name = "Strength and light", .what = "Drag to pick: right is stronger, up is lighter."});

    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    const ImU32 hue = InInk(model::ToRgb({.hue = picked.hue, .strength = 1.0, .light = 1.0}));
    const ImU32 white = InInk(kWhite);
    const ImU32 black = InInk(kBlack);
    const ImU32 clear = InInk(kBlack, 0.f);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilledMultiColor(min, max, white, hue, hue, white);
    draw->AddRectFilledMultiColor(min, max, clear, clear, black, black);

    const float x = min.x + static_cast<float>(picked.strength) * (max.x - min.x);
    const float y = max.y - static_cast<float>(picked.light) * (max.y - min.y);
    ImGui::PushClipRect(min, max, true);
    DrawMarker({x - kMarker, y - kMarker}, {x + kMarker, y + kMarker});
    ImGui::PopClipRect();
    OutlineItem();
}

/// Every hue, red at both ends.
void DrawHueStrip(Picker& picker)
{
    constexpr int kParts = 6; // between two of them the colours run straight
    constexpr float kMarker = 3.f;
    const PickedColour& picked = picker.state.picked;

    ImGui::InvisibleButton("##strip", {kWidth, kStripHeight});
    if (ImGui::IsItemActive())
        Pick(picker, {PointerAlongItem().x, picked.strength, picked.light});
    EndPickIfLetGo(picker);
    picker.context.Explain({.name = "Hue", .what = "Drag to pick the hue."});

    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    const float part = (max.x - min.x) / static_cast<float>(kParts);

    for (int i = 0; i < kParts; ++i)
    {
        const auto hueAt = [](int edge) {
            return InInk(model::ToRgb({static_cast<double>(edge) / kParts, 1.0, 1.0}));
        };
        const float left = min.x + part * static_cast<float>(i);
        ImGui::GetWindowDrawList()->AddRectFilledMultiColor(
            {left, min.y}, {left + part, max.y}, hueAt(i), hueAt(i + 1), hueAt(i + 1), hueAt(i));
    }

    const float x = min.x + static_cast<float>(picked.hue) * (max.x - min.x);
    ImGui::PushClipRect(min, max, true);
    DrawMarker({x - kMarker, min.y + 1.f}, {x + kMarker, max.y - 1.f});
    ImGui::PopClipRect();
    OutlineItem();
}

// --- Numbers -------------------------------------------------------------------------------------

/// The number a wire has the setting `param` at now, in the slider's place.
void DrawWiredNumber(Picker& picker, const char* name, int param)
{
    const model::Node moved =
        ModulatedNode(picker.context.SceneGraph(), picker.node, picker.context.Signals());
    const model::ParamDef& def = ParamsFor(moved)[static_cast<size_t>(param)];

    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(kNumberWire, "%s %.2f", name, static_cast<double>(def.get(moved, def)));
    picker.context.Explain({.name = def.label, .what = "A wire moves it."});
}

/// A slider from 0 to 1, or nullopt while it isn't changed.
auto DrawNumber(Picker& picker, const char* name, double value, const char* what)
    -> std::optional<double>
{
    const std::string id = std::string("##") + name;
    const std::string format = std::string(name) + " %.2f";
    const bool isChanged = DrawValueSlider(
        {.id = id.c_str(), .min = 0.0, .max = 1.0, .format = format.c_str()}, value);
    picker.context.Explain({.name = name, .what = what});
    return isChanged ? std::optional(value) : std::nullopt;
}

void DrawPickedNumber(Picker& picker,
                      const char* name,
                      double PickedColour::* part,
                      const char* what)
{
    const auto changed = DrawNumber(picker, name, picker.state.picked.*part, what);
    if (changed)
    {
        PickedColour picked = picker.state.picked;
        picked.*part = *changed;
        Pick(picker, picked);
    }
    EndPickIfLetGo(picker);
}

void DrawChannel(Picker& picker, size_t channel)
{
    constexpr float Rgb::* kParts[] = {&Rgb::red, &Rgb::green, &Rgb::blue};
    constexpr const char* kHelp[] = {"How much red is in it.", "How much green is in it.",
                                     "How much blue is in it."};
    const char* name = kChannelNames[channel];
    if (!picker.unwired[channel])
        return DrawWiredNumber(picker, name, picker.colour.channels[channel]);

    Rgb colour = ToRgb(picker.state.picked);
    float& part = colour.*kParts[channel];
    const auto changed = DrawNumber(picker, name, part, kHelp[channel]);
    if (changed)
    {
        part = static_cast<float>(*changed);
        PickRgb(picker, colour);
    }
    EndPickIfLetGo(picker);
}

/// Hue, strength and light, with red, green and blue beside them.
void DrawNumbers(Picker& picker)
{
    constexpr double PickedColour::* kParts[] = {&PickedColour::hue, &PickedColour::strength,
                                                 &PickedColour::light};
    constexpr const char* kNames[] = {"hue", "strength", "light"};
    constexpr const char* kHelp[] = {
        "Which colour: 0 is red, 0.33 green, 0.67 blue, and 1 red again.",
        "How strong it is: 0 is grey.", "How light it is: 0 is black."};
    const float between = ImGui::GetStyle().ItemSpacing.x;
    const float half = (kWidth - between) * 0.5f;
    const float left = ImGui::GetCursorPosX();

    ImGui::PushItemWidth(half);
    for (size_t row = 0; row < std::size(kNames); ++row)
    {
        ImGui::BeginDisabled(!picker.CanPick());
        DrawPickedNumber(picker, kNames[row], kParts[row], kHelp[row]);
        ImGui::EndDisabled();
        ImGui::SameLine(left + half + between);
        DrawChannel(picker, row);
    }
    ImGui::PopItemWidth();
}

/// The hue of a colour that's nothing else.
void DrawOnlyHue(Picker& picker)
{
    if (!picker.CanPick())
        return DrawWiredNumber(picker, "hue", picker.colour.channels[0]);

    ImGui::SetNextItemWidth(kWidth);
    DrawPickedNumber(picker, "hue", &PickedColour::hue,
                     "Which colour: 0 is red, 0.33 green, 0.67 blue, and 1 red again.");
}

// --- The hex code --------------------------------------------------------------------------------

/// What the hex code being typed says. The colour there was, if it says that again: the code is
/// only near it.
auto ReadTypedHex(const ColourPickerState& state) -> std::optional<Rgb>
{
    const std::optional<Rgb> typed = model::ParseHex(state.hex);
    const bool isAsBefore = typed && ToHex(*typed) == ToHex(state.beforeTyping);
    return isAsBefore ? state.beforeTyping : typed;
}

/// Picks a whole code as it's typed, and a short one ("#F80") once it's confirmed.
void DrawHex(Picker& picker)
{
    constexpr size_t kWholeCode = 6;
    ColourPickerState& state = picker.state;
    const bool isTyping = ImGui::GetActiveID() == ImGui::GetID("##hex");
    if (!isTyping)
        std::snprintf(state.hex, sizeof(state.hex), "%s", ToHex(ToRgb(state.picked)).c_str());

    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
    const bool isChanged =
        ImGui::InputText("##hex", state.hex, sizeof(state.hex),
                         ImGuiInputTextFlags_CharsUppercase | ImGuiInputTextFlags_AutoSelectAll);
    if (ImGui::IsItemActivated())
        state.beforeTyping = ToRgb(state.picked);

    const bool isConfirmed = ImGui::IsItemDeactivatedAfterEdit();
    const std::string_view text = state.hex;
    const bool isWhole = text.size() - (text.starts_with('#') ? 1 : 0) == kWholeCode;
    const std::optional<Rgb> typed = ReadTypedHex(state);
    if (typed && (isConfirmed || (isChanged && isWhole)))
        PickRgb(picker, *typed);

    EndPickIfLetGo(picker);
    picker.context.Explain(
        {.name = "Hex code", .what = "Type or paste a colour's code, such as FF8000."});
}

/// The colour as it is now, also as wires move it, and the hex code of what's picked.
void DrawNowAndHex(Picker& picker)
{
    const float half = (kWidth - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
    const Rgb now = picker.IsAllUnwired()
                        ? ToRgb(picker.state.picked)
                        : nodes::ColourNow(picker.node, picker.colour, picker.context);

    ImGui::Dummy({half, ImGui::GetFrameHeight()});
    ImGui::GetWindowDrawList()->AddRectFilled(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
                                              InInk(now));
    OutlineItem();
    ImGui::SameLine();
    ImGui::BeginDisabled(!picker.CanPick());
    DrawHex(picker);
    ImGui::EndDisabled();
}

/// Colours used lately and those of the scene: a click is a whole edit.
void DrawPickedAgain(Picker& picker)
{
    ImGui::BeginDisabled(!picker.CanPick());
    const auto again = DrawColoursAtHand(picker.state.atHand, kWidth, picker.context);
    ImGui::EndDisabled();
    if (!again)
        return;

    PickRgb(picker, *again);
    picker.context.EndEdit();
    picker.state.isEditing = false;
    NoteColoursAtHand(picker, *again);
}

// --- What goes with the colour -------------------------------------------------------------------

/// The slider of a setting that goes with the colour: its brightness, or how see-through it is.
void DrawSettingBeside(Picker& picker, int param)
{
    if (param < 0)
        return;

    const model::ParamDef& def = ParamsFor(picker.node)[static_cast<size_t>(param)];
    const int input = ParamInput(picker.node, param);
    const bool isWired = picker.context.SceneGraph().WireInto(picker.node.id, input) != nullptr;
    if (isWired)
        return DrawWiredNumber(picker, def.label, param);

    const Control slider = ParamSlider(picker.node, param);
    double value = slider.get(picker.node);
    ImGui::PushID(param);
    ImGui::SetNextItemWidth(kWidth);
    if (DrawValueSlider(SliderSpecOf(picker.node, slider), value))
    {
        SetSlider(picker.node, slider, value, picker.context);
        picker.state.isEditing = true;
    }
    EndEditIfLetGo(picker);
    if (def.tooltip != nullptr)
        picker.context.Explain({.name = def.label, .what = def.tooltip});
    ImGui::PopID();
}

/// Which channels a wire moves, which are the wire's and not the picker's to change.
void DrawWiredNote(const Picker& picker)
{
    if (picker.IsAllUnwired())
        return;

    std::string wired;
    for (size_t channel = 0; channel < picker.unwired.size(); ++channel)
    {
        if (!picker.unwired[channel])
            wired += (wired.empty() ? "" : " and ") + std::string(kChannelNames[channel]);
    }
    const bool isAll = !picker.CanPick();
    const std::string text = isAll ? "It's wired: the wires move it."
                                   : "Wired: " + wired + ". What you pick changes the rest.";

    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + kWidth);
    ImGui::TextColored(kNumberWire, "%s", text.c_str());
    ImGui::PopTextWrapPos();
}

} // namespace

void OpenColourPicker(const model::Node& node,
                      const model::NodeColour& colour,
                      NodeContext& context)
{
    ColourPickerState& state = context.ColourPicker();
    if (std::exchange(state.isEditing, false)) // it closed under the hand
        context.EndEdit();

    state.colour = colour.name;
    state.picked = ToPicked(ReadColour(node, colour));
    state.atHand.inScene = model::ColoursInScene(context.WholeScene(), kMostInScene);
    context.OpenPopup(node, kColourPopup);
}

void DrawColourPicker(const model::Node& node, NodeContext& context)
{
    ColourPickerState& state = context.ColourPicker();
    const auto colour = FindColour(node, state.colour);
    if (!colour)
        return ImGui::CloseCurrentPopup(); // a colour taken out of the ramp, say

    Picker picker{node, *colour, UnwiredChannels(context.SceneGraph(), node, *colour), state,
                  context};
    state.picked = FollowColour(state.picked, picker.ColourNow(), picker.unwired);

    ImGui::TextUnformatted(colour->label.c_str());
    ImGui::BeginDisabled(!picker.CanPick());
    if (!colour->isOnlyHue)
        DrawSquare(picker);
    DrawHueStrip(picker);
    ImGui::EndDisabled();

    if (colour->isOnlyHue)
        DrawOnlyHue(picker);
    else
    {
        DrawNumbers(picker);
        DrawNowAndHex(picker);
    }
    DrawSettingBeside(picker, colour->brightness);
    DrawSettingBeside(picker, colour->opacity);
    if (!colour->isOnlyHue)
        DrawPickedAgain(picker);
    DrawWiredNote(picker);
}

// --- The popup -----------------------------------------------------------------------------------

auto PlaceForPicker(const ScreenRect& beside, const ScreenRect& within, ImVec2 size) -> ImVec2
{
    constexpr float kBetween = 20.f; // past the edge of the swatch's node
    constexpr float kMargin = 8.f;
    const ImVec2 min(within.left + kMargin, within.top + kMargin);
    const ImVec2 max(within.right - kMargin - size.x, within.bottom - kMargin - size.y);

    const float right = beside.right + kBetween;
    const float left = beside.left - kBetween - size.x;
    const float x = right <= max.x ? right : left;
    return {std::clamp(x, min.x, std::max(min.x, max.x)),
            std::clamp(beside.top, min.y, std::max(min.y, max.y))};
}

namespace {

auto MainWindow() -> ScreenRect
{
    const ImGuiViewport& window = *ImGui::GetMainViewport();
    return {window.WorkPos.x, window.WorkPos.y, window.WorkPos.x + window.WorkSize.x,
            window.WorkPos.y + window.WorkSize.y};
}

} // namespace

NodePopup::NodePopup(const char* id, int kind, NodeContext& context)
{
    ColourPickerState& picker = context.ColourPicker();
    const ImGuiID popup = ImGui::GetID(id);
    const bool isPicker = kind == kColourPopup && ImGui::IsPopupOpen(id);
    if (isPicker)
    {
        m_picker = &picker;
        m_look.emplace();
        const ScreenRect within = picker.within.value_or(MainWindow());
        ImGui::SetNextWindowPos(PlaceForPicker(picker.beside, within, picker.size));
    }

    m_isOpen = ImGui::BeginPopup(id);
    if (m_isOpen && isPicker)
        picker.popup = popup;

    const bool closedInUse = !m_isOpen && picker.isEditing && picker.popup == popup;
    if (closedInUse)
    {
        picker.isEditing = false;
        context.EndEdit();
    }
}

NodePopup::~NodePopup()
{
    if (!m_isOpen)
        return;

    if (m_picker != nullptr)
        m_picker->size = ImGui::GetWindowSize();
    ImGui::EndPopup();
}

} // namespace gv::app
