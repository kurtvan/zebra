#pragma once

// The 3D graph's look for the app's own widgets while they're drawn on a block, or beside one:
// ink on paper, right angles and thin lines. Everything drawn while one of these is around has it,
// also what reads its colours from the Theme.

#include "app/Theme.hpp"
#include "graphview/FaceWords.hpp"
#include "graphview/Words.hpp"

#include <imgui.h>

namespace gv::app {

/// The pixel font's own size, in points: each dot of a letter is one.
inline constexpr float kPixelLetters = 13.f;
/// The size its letters have on a block, as wide as those the graph writes there.
inline constexpr float kBlockLetters =
    kPixelLetters * graphview::kRowSize * graphview::kLetterWidth / 7.f; // 7 dots across

/// Gives Dear ImGui the 3D graph's font.
void AddPixelFont();
/// Null: it hasn't got it, and controls keep the font that's in use.
auto FindPixelFont() -> ImFont*;

class PaperLook
{
public:
    /// `isInverted`: paper on ink, as the selected block is.
    explicit PaperLook(bool isInverted = false);
    ~PaperLook();
    PaperLook(const PaperLook&) = delete;
    auto operator=(const PaperLook&) -> PaperLook& = delete;

private:
    ImGuiStyle m_style;
    Theme m_theme;
};

} // namespace gv::app
