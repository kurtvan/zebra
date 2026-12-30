#pragma once

// What the prototype was started with: the flags in README.md.

#include <string>
#include <vector>

namespace gv::prototype {

/// The size of a big pixel, in points. Everything but pictures and text is drawn in them.
inline constexpr float kSmallestPixel = 1.0f;
inline constexpr float kUsualPixel = 2.0f;
inline constexpr float kLargestPixel = 5.0f;

/// A slider to set for a picture, on a node of the level it starts on.
struct Slid {
    int node{0}, row{0};
    float share{0.0f}; //!< 0..1 of the way along.
};

struct Options {
    std::string snapshot{}; //!< Saves one picture here and quits.
    std::string film{};     //!< Saves a flight into both groups and back, picture by picture, here.
    bool filmsDisplays{false};  //!< That film is of sliders moving their displays instead.
    bool checksPictures{false}; //!< Checks big pixels never touch pictures, and quits.
    bool measures{false};       //!< Prints how long frames take and quits.
    int extraNodes{0};
    std::string show{};  //!< Looks at a scene of this show file instead of the made-up graph.
    int scene{0};        //!< Which one, from 0.
    int level{0};        //!< Where to start.
    float towards{1.0f}; //!< How far into that level's group, for a picture on the way.
    int turnedNode{-1};
    float turn{0.0f}, tip{0.0f};
    int picked{-1};
    float lean{0.0f};
    float quarters{0.0f};           //!< How far every node has been turned.
    int wiredNode{-1};              //!< Drags a wire from this node's pin...
    int wiredRow{-1};               //!< ...on this row (-1: its own output)...
    float wireX{0.0f}, wireY{0.0f}; //!< ...to here, in points from the window's bottom left.
    float zoom{1.0f};               //!< Zooms by this much first...
    float zoomX{0.0f}, zoomY{0.0f}; //!< ...on this place in the window, in the same points.
    std::vector<Slid> slid{};       //!< Sliders to set first.
    bool hasDarkDisplays{true};     //!< Displays are white on black.
    float pixel{kUsualPixel};       //!< A big pixel, in points.

    auto NeedsWindow() const -> bool
    {
        return !measures && !checksPictures && snapshot.empty() && film.empty();
    }
};

/// Stops the prototype with a message if there's a flag it doesn't know.
auto ReadOptions(int count, char** words) -> Options;

/// How many of the screen's pixels wide a big one is. `sharpness` is how many of the screen's go in
/// a point.
auto DrawnPixelSize(const Options& options, float sharpness) -> int;

} // namespace gv::prototype
