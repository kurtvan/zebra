#pragma once

// The prototype itself: its graph, what's looking at it, and what draws it. Prototype.cpp runs its
// window, and Filming.cpp makes pictures and measures without one.

#include "CardTimer.hpp"
#include "DemoGraph.hpp"
#include "FramePicture.hpp"
#include "Landscape.hpp"
#include "Options.hpp"
#include "ShowScene.hpp"
#include "Window.hpp"
#include "graphview/Hands.hpp"
#include "graphview/draw/GraphPainter.hpp"
#include "graphview/draw/Lettering.hpp"

#include <SDL.h>

#include <array>
#include <optional>
#include <vector>

namespace gv::prototype {

class Prototype
{
public:
    /// Stops the whole program with a message if something can't be drawn.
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
    void OpenShow();
    void LookInto(int level);
    void MoveOn(float seconds);
    void PoseNode();
    void SetSliders();
    void Slide(const Slid& slid);
    auto PreviewsInWindow() const -> std::vector<graphview::Rect>;
    auto SaveFilmFrame() -> bool;
    auto FilmPush(const Push& push) -> bool;
    void DrawBars(int bigPixel, bool showsTime);
    void SetPixel(float points);
    void TakeEvents();
    void TakeKey(SDL_Keycode key);
    void TakeUndoKey();
    void PressButton(const SDL_MouseButtonEvent& button);
    void ReleaseButton(const SDL_MouseButtonEvent& button);
    auto At(int x, int y) const -> graphview::Pointer;

    SDL_Window* m_window;
    Options m_options;
    int m_width{kWindowWidth}, m_height{kWindowHeight}; //!< In points.
    float m_sharpness{2.0f};                            //!< Pixels in a point.
    double m_seconds{0.0};
    bool m_quits{false};
    int m_filmed{0};       //!< Pictures of a film saved so far.
    Uint8 m_heldButton{0}; //!< 0: none.

    std::optional<ShowScene> m_show{}; //!< --show. Nullopt: the made-up graph.
    graphview::Graph m_graph{MakeLandscapeGraph()};
    graphview::View m_view{};
    graphview::Hands m_hands{m_graph, m_view};
    graphview::Picked m_shownPicked{};
    graphview::Lettering m_lettering{};
    graphview::GraphPainter m_painter{};
    Landscape m_landscape{};
    FramePicture m_frame{};
    CardTimer m_landscapeTimer{}, m_graphTimer{};
};

} // namespace gv::prototype
