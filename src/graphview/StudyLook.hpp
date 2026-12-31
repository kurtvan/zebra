#pragma once

// A study for choosing a new look (#720), not for keeping: nodes that are their picture, with
// sliders on top of it. Off unless the environment variable ZEBRA_LOOK is A, B or C. Pure.

#include "graphview/Face.hpp"

#include <string>
#include <vector>

namespace gv::graphview {

enum class NodeLook
{
    Today,
    Lines,  //!< A: thin sliders over the whole picture.
    Bottom, //!< B: small ones in two columns, at the picture's foot.
    Bars    //!< C: rows that fill up with their value.
};

/// From the environment: ZEBRA_LOOK, and for pictures of it these, each with node ids or "all".
struct Study {
    NodeLook look{NodeLook::Today};
    std::vector<std::string> hides{};    //!< ZEBRA_LOOK_HIDE: whose sliders are hidden.
    std::vector<std::string> opened{};   //!< ZEBRA_LOOK_OPEN: B, who shows all its sliders.
    std::vector<std::string> selected{}; //!< ZEBRA_LOOK_PICK: who looks selected.
    std::vector<std::string> shows{};    //!< ZEBRA_LOOK_VIEW: who to look at.
    int turns{0};                        //!< ZEBRA_LOOK_TURN: quarter turns, as with R.
    float room{1.0f};                    //!< ZEBRA_LOOK_ROOM: how much more is seen.

    auto isOn() const -> bool
    {
        return look != NodeLook::Today;
    }
};

auto StudyNow() -> const Study&;
auto Names(const std::vector<std::string>& ids, const std::string& id) -> bool;

inline constexpr float kStudyTitle = 24.0f; //!< How tall the title's line is.
inline constexpr float kStudyMargin = 9.0f;

void LayOutOnPicture(Node& node);
/// The picture, or the black block in its place.
auto PictureOnFace(const Node& node) -> Rect;
auto OutputPinOnPicture(const Node& node, int row) -> Vec3;
/// Whether anything hangs under the picture.
auto HasTail(const Node& node) -> bool;
/// Prints a node's size today and in this look, once.
void NoteSizes(const Node& node);

} // namespace gv::graphview
