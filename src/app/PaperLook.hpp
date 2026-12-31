#pragma once

// The 3D graph's look for the app's own widgets while they're drawn on a block, or beside one:
// ink on paper, right angles and thin lines. Everything drawn while one of these is around has it,
// also what reads its colours from the Theme.

#include "app/Theme.hpp"

#include <imgui.h>

namespace gv::app {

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
