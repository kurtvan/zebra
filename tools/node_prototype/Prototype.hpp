#pragma once

// The prototype itself: its graph, what's looking at it, and what draws it. Prototype.cpp runs its
// window, and Filming.cpp makes pictures and measures without one.

#include "BigPixels.hpp"
#include "CardTimer.hpp"
#include "GraphPicture.hpp"
#include "Hands.hpp"
#include "Landscape.hpp"
#include "Lettering.hpp"
#include "Options.hpp"
#include "Paper.hpp"
#include "Window.hpp"

#include <SDL.h>

#include <vector>

namespace gv::prototype {

class Prototype
{
public:
    Prototype(SDL_Window* window, const Options& options);

    void RunWindow();
    auto SaveSnapshot() -> int;
    auto SaveFilm() -> int;
    auto SaveDisplaysFilm() -> int;
    void Measure();

private:
    void DrawFrame(float seconds, bool showsTime);
    void MoveOn(float seconds);
    void PoseNode();
    void SetSliders();
    void Slide(const Slid& slid);
    auto SaveFilmFrame() -> bool;
    void DrawBars(int level, int bigPixel, bool showsTime);
    auto Snapped(int bigPixel) -> View;
    void DrawInBigPixels(const Drawing& drawing, int bigPixel);
    void DrawSmooth(const Drawing& drawing);
    void ChooseStyle(int style);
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
    Lettering m_lettering{PROTOTYPE_FONT};
    GraphPicture m_picture{};
    BigPixels m_bigPixels{};
    Landscape m_landscape{};
    Look m_steady{}; //!< Where the view was when it last zoomed, for Snapped.
    Paper m_smoothPaper{Paper::Kind::Smooth}, m_plainPaper{Paper::Kind::Plain};
    Paper m_smallPaper{Paper::Kind::Small}; //!< A pixel of it is a big pixel of the plain one.
    Paper* m_paper{&m_smoothPaper};         //!< The one this frame is on.
    CardTimer m_landscapeTimer{}, m_graphTimer{};
};

} // namespace gv::prototype
