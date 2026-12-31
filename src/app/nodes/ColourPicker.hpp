// The one colour picker: every colour of every node is picked here, from its swatch (ColourRow.hpp).
// A square for how strong and how light, a strip for the hue, numbers and a hex code. The picture
// follows while it's dragged. Nothing about it is saved in the show.
#pragma once

#include "app/PaperLook.hpp"
#include "app/nodes/ColoursAtHand.hpp"
#include "app/nodes/NodeUi.hpp"
#include "model/Colour.hpp"
#include "model/nodes/NodeColours.hpp"

#include <imgui.h>

#include <optional>
#include <string>

namespace gv::app {

/// The picker as it's open, or was last. There's one for the whole app, kept by the canvas.
struct ColourPickerState {
    std::string colour; //!< NodeColour::name of the one it's for, of the node whose popup it is.
    /// What it shows. It remembers the hue and strength that grey and black can't say themselves.
    model::PickedColour picked{};
    bool isEditing{false};      //!< An edit is under way: the hand hasn't let go.
    ImGuiID popup{0}; //!< The popup it's in: the graph and the settings pane have one each.
    char hex[16]{};             //!< The hex code, as it's typed.
    model::Rgb beforeTyping{};  //!< The colour when typing the hex code began.
    ImVec2 besideMin{0.f, 0.f}; //!< What it opens beside, on screen: its swatch.
    ImVec2 besideMax{0.f, 0.f};
    ImVec2 size{0.f, 0.f}; //!< Its popup's, in the last frame.
    ColoursAtHand atHand;
};

/// For NodeContext::OpenPopup and DrawNodePopup, in place of a control's index: the picker.
inline constexpr int kColourPopup = -2;

/// Opens the picker for `colour` of `node`. The last item is its swatch.
void OpenColourPicker(const model::Node& node,
                      const model::NodeColour& colour,
                      NodeContext& context);
/// The picker for the colour it was opened for, in the popup that's open.
void DrawColourPicker(const model::Node& node, NodeContext& context);

/// A node's popup, open as long as this is around: a list where the pointer was, or the picker
/// beside its swatch, with the 3D graph's look.
class NodePopup
{
public:
    NodePopup(const char* id, int kind, NodeContext& context);
    ~NodePopup();
    NodePopup(const NodePopup&) = delete;
    auto operator=(const NodePopup&) -> NodePopup& = delete;

    [[nodiscard]] auto IsOpen() const -> bool
    {
        return m_isOpen;
    }

private:
    std::optional<PaperLook> m_look;
    ColourPickerState* m_picker{nullptr}; //!< Null: it's a list, or closed.
    bool m_isOpen{false};
};

} // namespace gv::app
