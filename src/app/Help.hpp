#pragma once

// Help for whatever is under the pointer: hold Option, or press ? to keep it on, and a box beside the
// thing says in plain words what it does. Every widget that explains itself does it through here, so the
// tip on a plain hover and the Option help are one text.
//
// Each frame: StartHelp, then the editor draws and its widgets call ShowTip, ExplainItem or ExplainArea,
// then DrawHelp. The last one under the pointer wins, so a pane explains itself first and its contents after.
// When it shows is HelpKey.hpp, where it goes is HelpPlacement.hpp.

#include <imgui.h>

#include <string>
#include <string_view>

namespace gv::app {

/// What a thing in the window is, in plain words. Only `what` has to be there.
struct HelpText {
    std::string_view name{}; //!< "Clean view".
    std::string_view
        what{}; //!< What it does to the picture or the sound: one or two short sentences.
    std::string_view next{};     //!< What to wire it into, or try.
    std::string_view shortcut{}; //!< "Cmd+F".
    std::string_view now{};      //!< Its state: what it's doing now, or why it can't be used.
};

/// Reads this frame's keys and forgets what the last frame explained. Call right after ImGui::NewFrame.
void StartHelp();
/// The box for what's under the pointer, over everything else. Call after the last widget.
void DrawHelp();

/// Help shows this frame, so plain tooltips stay away.
auto HelpIsShowing() -> bool;
/// ? turned help on, until it's pressed again.
auto HelpStaysOn() -> bool;
/// What ? does (the Help menu).
void ToggleHelp();

/// Shows printf-style `format` about the last item, now: as a tooltip, or in the help box while that shows.
/// Call it when the item is hovered, in place of ImGui::SetTooltip.
void ShowTip(const char* format, ...) IM_FMTARGS(1);

/// The last item is a slider a number can be typed into: what explains it says so.
void NoteTypableSlider();
/// `text`, with how to type a number added when the last item is such a slider.
auto AddSliderHint(std::string_view text) -> std::string;

/// What `help` says on a plain hover: all but the name, a line for each part.
auto PlainTip(const HelpText& help) -> std::string;
/// A plain hover shows the last item's tip now. A greyed-out item has one only if `help` says why
/// (`now`).
auto IsHoveredForTip(const HelpText& help) -> bool;
/// Explains the last item: at once in the help box, and as a tooltip on a plain hover.
void ExplainItem(const HelpText& help);
/// Explains the last item in the help box only: a plain hover stays quiet.
void ExplainItemWithOption(const HelpText& help);
/// Explains the area from `min` to `max` on screen in the help box. The caller checks it's hovered.
void ExplainArea(const HelpText& help, ImVec2 min, ImVec2 max);

/// Explains the pane just begun, over its tab and over all of it, in the help box. Call it right after
/// ImGui::Begin: what the pane draws next explains itself in the pane's place.
void ExplainPane(const HelpText& help);

/// What the help box says this frame (all of it, a line per part), or "" when nothing is explained.
auto ExplainedNow() -> std::string;

} // namespace gv::app
