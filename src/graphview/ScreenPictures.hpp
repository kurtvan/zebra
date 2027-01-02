#pragma once

// What the screens on blocks show: the scene's own small pictures, which the app makes and draws
// nothing on. Here they're only named, by Node::picture. Pure.

#include <array>
#include <map>
#include <string>

namespace gv::graphview {

/// Red, green, blue and how solid it is, 0..1.
using Shade = std::array<float, 4>;

/// One node's picture, or the words in its place.
struct ScreenPicture {
    unsigned int texture{0};   //!< An OpenGL one, its bottom row first. 0: only `words`.
    float shape{16.0f / 9.0f}; //!< Width over height, as it's to be seen: not always the texture's.
    bool isSeeThrough{false};  //!< A chequer shows through it.
    bool isOld{false};         //!< Its scene doesn't play: it's dimmed.
    unsigned int fadingFrom{0}; //!< While one picture fades into another: the one going out...
    float mix{1.0f};            //!< ...and how much of `texture` lies over it.
    std::string words{};        //!< Why there's no picture.
    bool isStandIn{false};      //!< `texture` is the Library's: the node hasn't made one.
};

struct ScreenColours {
    Shade well{0.0f, 0.0f, 0.0f, 1.0f}; //!< Behind and beside a picture.
    Shade chequer{};
    Shade old{1.0f, 1.0f, 1.0f, 1.0f}; //!< Tints an old one.
    Shade words{1.0f, 1.0f, 1.0f, 1.0f};
};

struct ScreenPictures {
    std::map<std::string, ScreenPicture> byId{}; //!< By Node::picture.
    ScreenColours colours{};
};

} // namespace gv::graphview
