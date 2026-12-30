#pragma once

// What the prototype was started with: the flags in README.md.

#include "Style.hpp"

#include <string>

namespace gv::prototype {

struct Options {
    std::string snapshot{}; //!< Saves one picture here and quits.
    std::string film{};     //!< Saves a flight into both groups and back, picture by picture, here.
    bool measures{false};   //!< Prints how long frames take and quits.
    int extraNodes{0};
    int level{0};        //!< Where to start.
    float towards{1.0f}; //!< How far into that level's group, for a picture on the way.
    int turnedNode{-1};
    float turn{0.0f}, tip{0.0f};
    int picked{-1};
    float lean{0.0f};
    int quarters{0}; //!< How many times every node has been turned.
    int style{kUsualStyle};
    float pixel{kUsualPixel}; //!< A big pixel, in points.

    auto NeedsWindow() const -> bool
    {
        return !measures && snapshot.empty() && film.empty();
    }
};

/// Stops the prototype with a message if there's a flag it doesn't know.
auto ReadOptions(int count, char** words) -> Options;

} // namespace gv::prototype
