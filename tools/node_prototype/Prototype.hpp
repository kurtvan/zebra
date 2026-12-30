#pragma once

// The prototype itself: its graph, what's looking at it, and what draws it. Prototype.cpp runs its
// window, and Filming.cpp makes pictures and measures without one.

#include "CardTimer.hpp"
#include "DemoGraph.hpp"
#include "Landscape.hpp"
#include "Options.hpp"
#include "Window.hpp"
#include "graphview/Hands.hpp"
#include "graphview/draw/BigPixels.hpp"
#include "graphview/draw/GraphPicture.hpp"
#include "graphview/draw/Lettering.hpp"
#include "graphview/draw/Paper.hpp"

#include <SDL.h>

#include <array>
#include <vector>

namespace gv::prototype {

using namespace graphview;

class Prototype
{
public:
    Prototype(SDL_Window* window, const Options& options);

    void RunWindow();
    auto SaveSnapshot() -> int;
    auto SaveFilm() -> int;
    auto SaveDisplaysFilm() -> int;
    /// Whether the picture behind and the previews are just as they are without big pixels.
    auto CheckPictures() -> bool;
    void Measure();

private:
    /// A slider pushed about for a film.
    struct Push {
        int level{0}, node{0}, row{0};
        std::array<float, 4> goes{}; //!< Shares of the way along, a stretch between each two.
    };

    void DrawFrame(float seconds, bool showsTime);
    void MoveOn(float seconds);
    void PoseNode();
    void SetSliders();
    void Slide(const Slid& slid);
    auto PreviewsInWindow() const -> std::vector<Rect>;
    auto SaveFilmFrame() -> bool;
    auto FilmPush(const Push& push) -> bool;
    void DrawBars(int level, int bigPixel, bool showsTime);
    auto Snapped(int bigPixel) -> View;
    void DrawInBigPixels(const Drawing& drawing, int bigPixel);
    void SetPixel(float points);
    void TakeEvents();
    void TakeKey(SDL_Keycode key);
    void TakeUndoKey();
    void PressButton(const SDL_MouseButtonEvent& button);
    void ReleaseButton(const SDL_MouseButtonEvent& button);
    auto At(int x, int y) const -> Pointer;

    SDL_Window* m_window;
    Options m_options;
    int m_width{kWindowWidth}, m_height{kWindowHeight}; //!< In points.
    float m_sharpness{2.0f};                            //!< Pixels in a point.
    double m_seconds{0.0};
    bool m_quits{false};
    int m_filmed{0};       //!< Pictures of a film saved so far.
    Uint8 m_heldButton{0}; //!< 0: none.

    Graph m_graph{MakeLandscapeGraph()};
    View m_view{};
    Hands m_hands{m_graph, m_view};
    Picked m_shownPicked{};
    Lettering m_lettering{};
    GraphPicture m_picture{};
    BigPixels m_bigPixels{};
    Landscape m_landscape{};
    Look m_steady{}; //!< Where the view was when it last zoomed, for Snapped.
    Paper m_paper{Paper::Kind::Plain};
    Paper m_smallPaper{Paper::Kind::Small}; //!< A pixel of it is a big pixel of the other.
    CardTimer m_landscapeTimer{}, m_graphTimer{};
};

} // namespace gv::prototype
