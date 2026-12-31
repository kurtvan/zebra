#pragma once

// The editor's look in one place: every colour by its role, and the font, spacing, rounding and
// border sizes. ThemeJson.hpp reads and writes it as theme.json; the App keeps it live (AppTheme.cpp).

#include <imgui.h>

#include <map>
#include <string>

namespace gv::app {

/// A colour from 0–255 channels, the way IM_COL32 takes them.
constexpr auto Rgba255(int red, int green, int blue, int alpha) -> ImVec4
{
    return {red / 255.f, green / 255.f, blue / 255.f, alpha / 255.f};
}

/// The 3D graph's black and white, the same as in graphview/draw/Program.hpp.
inline constexpr ImVec4 kGraphInk{0.063f, 0.082f, 0.106f, 1.f};
inline constexpr ImVec4 kGraphPaper{0.973f, 0.980f, 0.984f, 1.f};
/// An amber to see on either, and on a picture.
inline constexpr ImVec4 kGraphAmber{0.80f, 0.50f, 0.05f, 1.f};

/// Every colour, font and size the editor draws with. The defaults are the dark-and-teal look.
/// Drawing code asks for a role (`CurrentTheme().warning`), never a literal colour.
struct Theme {
    // --- Surfaces and text ---
    ImVec4 background{0.105f, 0.11f, 0.12f, 1.f}; //!< Menu bar, title bars, resting tabs.
    ImVec4 panel{0.14f, 0.145f, 0.16f, 1.f};      //!< Panes and the chosen tab.
    ImVec4 raised{0.19f, 0.20f, 0.22f, 1.f};      //!< Fields and buttons.
    ImVec4 hover{0.24f, 0.25f, 0.28f, 1.f};       //!< Fields, buttons and tabs under the mouse.
    ImVec4 pressed{0.29f, 0.31f, 0.34f, 1.f};     //!< A button held down.
    ImVec4 popup{0.16f, 0.17f, 0.19f, 0.98f};     //!< Menus, popups and tooltips.
    ImVec4 border{0.22f, 0.23f, 0.25f, 1.f};      //!< Outlines.
    ImVec4 separator{0.22f, 0.23f, 0.25f, 1.f};   //!< Lines between sections and panes.
    ImVec4 tableRowAlt{1.f, 1.f, 1.f, 0.025f};    //!< Every other table row.
    ImVec4 text{0.92f, 0.93f, 0.95f, 1.f};        //!< Text.
    ImVec4 dimText{0.58f, 0.60f, 0.64f, 1.f};     //!< Hints, labels and disabled text.

    // --- Accent and selection ---
    ImVec4 accent{0.29f, 0.72f, 0.70f, 1.f};          //!< Checks, sliders, chosen things.
    ImVec4 accentActive{0.39f, 0.84f, 0.82f, 1.f};    //!< A slider being dragged.
    ImVec4 selection{0.20f, 0.36f, 0.36f, 0.85f};     //!< Selected rows and headers.
    ImVec4 selectionHover{0.22f, 0.30f, 0.31f, 1.f};  //!< Rows and headers under the mouse.
    ImVec4 selectionActive{0.24f, 0.42f, 0.42f, 1.f}; //!< A row or header being clicked.

    // --- States ---
    ImVec4 ok{0.36f, 0.82f, 0.48f, 1.f};      //!< Live, connected, worked; a wire that may go here.
    ImVec4 warning{0.96f, 0.72f, 0.30f, 1.f}; //!< Going live, slow, favourites; amber badges.
    ImVec4 error{0.96f, 0.42f, 0.42f, 1.f};   //!< Failed, missing, refused.
    ImVec4 ready{0.85f, 0.86f, 0.9f, 1.f};    //!< A scene or node that's ready.
    ImVec4 idle{0.35f, 0.36f, 0.40f, 1.f};    //!< A node doing nothing.
    ImVec4 liveRow{0.18f, 0.40f, 0.24f, 0.55f};    //!< The live scene's row.
    ImVec4 errorPopup{0.22f, 0.11f, 0.11f, 0.97f}; //!< The list of reasons for a refused edit.
    ImVec4 badgeBackground{0.f, 0.f, 0.f, 0.6f};   //!< Behind badges (type, cost).

    // --- Pictures and lists ---
    ImVec4 thumbnailWell{0.07f, 0.07f, 0.08f, 1.f}; //!< Behind a thumbnail or preview.
    ImVec4 thumbnailHover{1.f, 1.f, 1.f, 0.35f};    //!< Outline of a thumbnail under the mouse.
    ImVec4 previewOutline{1.f, 1.f, 1.f, 0.18f};    //!< Outline of a node's preview.
    ImVec4 previewChecker{1.f, 1.f, 1.f, 0.10f}; //!< Squares behind a preview's see-through parts.
    ImVec4 previewOld{1.f, 1.f, 1.f, 0.35f};        //!< Tints a preview that isn't playing now.
    ImVec4 listScrollTrack{1.f, 1.f, 1.f, 0.06f};   //!< A preset list's thin scrollbar.
    ImVec4 listScrollThumb{1.f, 1.f, 1.f, 0.30f};   //!< Its moving part.
    ImVec4 starOff{0.42f, 0.44f, 0.48f, 1.f};       //!< A favourite star that's off.
    ImVec4 starHover{0.8f, 0.8f, 0.85f, 1.f};       //!< A favourite star under the mouse.
    ImVec4 plotMarker{1.f, 1.f, 1.f, 1.f};          //!< The dot at the end of a Number graph.
    ImVec4 plotFill{1.f, 1.f, 1.f,
                    0.12f}; //!< Under a Number or Audio node's graph, and a meter's bar.
    ImVec4 plotGuide{1.f, 1.f, 1.f, 0.10f}; //!< The 0 and 1 lines behind a graph.

    // --- The node canvas ---
    ImVec4 canvasBackground{0.085f, 0.09f, 0.10f, 1.f}; //!< The canvas with no picture behind.
    ImVec4 letterbox{Rgba255(0, 0, 0, 255)};            //!< Around the picture behind the graph.
    ImVec4 pictureDim{0.f, 0.f, 0.f, 1.f}; //!< Dims that picture; its alpha is the Dim slider's.
    ImVec4 grid{1.f, 1.f, 1.f, 0.035f};
    ImVec4 nodeBackground{0.15f, 0.155f, 0.17f, 1.f};
    ImVec4 nodeBorder{1.f, 1.f, 1.f, 0.10f};
    ImVec4 wireEdge{Rgba255(0, 0, 0, 150)};  //!< Keeps wires apart from the picture behind.
    ImVec4 wireDragged{1.f, 1.f, 1.f, 0.8f}; //!< A new wire not over a pin yet.

    // --- The editor view, over any picture ---
    ImVec4 placedOutline{0.39f, 0.84f, 0.82f, 1.f}; //!< Where the picture's sliders put it.
    ImVec4 placedNow{0.39f, 0.84f, 0.82f, 0.55f};   //!< Where wires have it now.
    ImVec4 placedHover{1.f, 1.f, 1.f, 0.75f};       //!< The picture a click would select.
    ImVec4 handle{1.f, 1.f, 1.f, 1.f};              //!< The handles' insides.
    ImVec4 handleEdge{Rgba255(0, 0, 0, 170)};       //!< Round them, to read on a bright picture.
    ImVec4 snapLine{0.98f, 0.36f, 0.62f, 1.f};      //!< The line a drag has jumped to.

    // --- Wires and pins, by what they carry ---
    ImVec4 wirePicture{0.42f, 0.64f, 0.98f, 1.f};
    ImVec4 wireNumber{1.00f, 0.56f, 0.24f, 1.f};
    ImVec4 wireAudio{0.36f, 0.82f, 0.45f, 1.f};
    ImVec4 wire3D{0.70f, 0.46f, 0.98f, 1.f};
    ImVec4 wireField{0.20f, 0.80f, 0.78f, 1.f};
    ImVec4 wireBroken{0.96f, 0.42f, 0.42f, 0.55f}; //!< Into a setting its node no longer has.

    // --- Node title bars, by kind of node ---
    ImVec4 nodeTitle{0.30f, 0.32f, 0.37f, 0.60f};       //!< Any node without its own below.
    ImVec4 nodeTitleNumber{0.55f, 0.32f, 0.14f, 0.60f}; //!< LFO, Envelope, Math, Logic...
    ImVec4 nodeTitleAudio{0.16f, 0.42f, 0.22f, 0.60f};
    ImVec4 nodeTitleVideo{0.19f, 0.32f, 0.52f, 0.60f};
    ImVec4 nodeTitleOutput{0.16f, 0.42f, 0.32f, 0.60f}; //!< The Viewport.
    ImVec4 nodeTitleShader{0.18f, 0.38f, 0.42f, 0.60f};
    ImVec4 nodeTitlePreset{0.40f, 0.26f, 0.52f, 0.60f}; //!< MilkDrop presets.
    ImVec4 nodeTitleSwitcher{0.50f, 0.37f, 0.16f, 0.60f};
    ImVec4 nodeTitle3D{0.36f, 0.22f, 0.55f, 0.60f};
    ImVec4 nodeTitleField{0.12f, 0.45f, 0.45f, 0.60f};

    // --- The mini-map ---
    ImVec4 miniMapBackground{Rgba255(20, 22, 26, 200)};
    ImVec4 miniMapNode{Rgba255(150, 160, 175, 200)};
    ImVec4 miniMapView{Rgba255(255, 255, 255, 18)}; //!< The part of the canvas on screen.
    ImVec4 miniMapViewBorder{Rgba255(255, 255, 255, 190)};
    ImVec4 miniMapBorder{Rgba255(255, 255, 255, 60)};

    /// Any of ImGui's own colours by its name (e.g. "ScrollbarBg"), over what the roles above set.
    std::map<std::string, ImVec4> imguiColours;

    // --- Font ---
    std::string fontPath; //!< A .ttf or .ttc file; empty: the bundled Fira Mono (FontFiles.hpp).
    float fontSize{15.f};

    // --- Spacing, rounding and borders, in points ---
    ImVec2 windowPadding{12, 10};
    ImVec2 framePadding{9, 6};
    ImVec2 itemSpacing{9, 7};
    ImVec2 itemInnerSpacing{7, 5};
    ImVec2 cellPadding{7, 6};
    float scrollbarSize{13};
    float grabMinSize{12};
    float windowRounding{6};
    float childRounding{6};
    float frameRounding{5};
    float popupRounding{6};
    float scrollbarRounding{6};
    float grabRounding{5};
    float tabRounding{5};
    float windowBorderSize{0};
    float frameBorderSize{0};
    float tabBarBorderSize{0};
    float dockingSeparatorSize{3};
    ImVec4 nodePadding{8, 6, 8, 8}; //!< Left, top, right, bottom.
    float nodeRounding{6};
    float nodeBorderWidth{1};
    float nodeBorderWidthHovered{2};
    float nodeBorderWidthSelected{2};
    float pictureRounding{4}; //!< Presets', in the Library and the preset browser.
    float pinRounding{4};
};

/// The theme the editor draws with now.
auto CurrentTheme() -> const Theme&;

/// Makes `theme` the current one. References to its colours (kAccent...) follow it.
void UseTheme(const Theme& theme);

} // namespace gv::app
