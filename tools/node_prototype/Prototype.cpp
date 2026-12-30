// The prototype's window: keys, the mouse, and drawing a frame. See Prototype.hpp.

#include "Prototype.hpp"

#include "Hud.hpp"
#include "Pinch.hpp"
#include "Window.hpp"
#include "graphview/Signals.hpp"
#include "graphview/draw/NodeText.hpp"

#include <SDL.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace gv::prototype {

using namespace graphview;

namespace {

constexpr float kWireWidth = 2.0f; // points: of a wire, however close it is

void StopIfThereIs(const std::string& problem)
{
    if (problem.empty())
        return;

    std::fprintf(stderr, "gv_node_prototype: %s\n", problem.c_str());
    std::exit(1);
}

/// What the previews of noise are of: as the landscape's ground is.
auto NoiseIn(const Graph& graph) -> NoiseShown
{
    return {.scale = graph.settings[kNoiseScale].now,
            .octaves = graph.settings[kOctaves].now,
            .height = graph.settings[kHeight].now};
}

} // namespace

Prototype::Prototype(SDL_Window* window, const Options& options)
    : m_window(window)
    , m_options(options)
{
    StopIfThereIs(FirstProblem({m_picture.Problem(), m_bigPixels.Problem(), m_lettering.Problem(),
                                m_landscape.Problem()}));
    if (options.show.empty())
        AddExtraNodes(m_graph, options.extraNodes);
    else
        OpenShow();

    m_hands.SetWindow(static_cast<float>(m_width), static_cast<float>(m_height));
    LookInto(std::min(options.level, static_cast<int>(m_graph.levels.size()) - 1));
    m_hands.Move({options.zoomX, options.zoomY});
    m_hands.Zoom(options.zoom);
    SetSliders();
    m_hands.PoseTurn(options.quarters);
    if (options.wiredNode >= 0)
        m_hands.PoseWire(options.wiredNode, options.wiredRow, {options.wireX, options.wireY});
    if (options.picked >= 0)
        m_shownPicked = {m_hands.LevelHere(), options.picked};
}

/// Only to look at: nothing in the show can be changed.
void Prototype::OpenShow()
{
    m_show = ShowScene::Open(m_options.show, m_options.scene);
    if (!m_show)
        std::exit(1);

    m_graph = m_show->At(0.0);
    m_hands.SetOnlyLooks(true);
}

/// All of the way into a group or part of it: from its parent's view towards its own, by ratio as
/// a flight goes.
void Prototype::LookInto(int level)
{
    const Look inside = LookAtLevel(m_graph, m_view, level);
    const int parent = std::max(m_graph.levels[static_cast<std::size_t>(level)].parent, 0);
    const Look outside = LookAtLevel(m_graph, m_view, parent);
    m_view.Jump(outside);
    if (level == 0)
        return;

    const float distance =
        outside.distance * std::pow(inside.distance / outside.distance, m_options.towards);
    const float share = (outside.distance - distance) / (outside.distance - inside.distance);
    m_view.Jump({outside.at + (inside.at - outside.at) * share, distance});
}

auto Prototype::At(int x, int y) const -> Pointer
{
    return {static_cast<float>(x), static_cast<float>(m_height - y)};
}

void Prototype::TakeKey(SDL_Keycode key)
{
    switch (key)
    {
        case SDLK_ESCAPE:
        case SDLK_u:
            m_hands.GoUp();
            break;
        case SDLK_f:
            m_hands.ShowAll();
            break;
        case SDLK_MINUS:
            SetPixel(m_options.pixel - 0.5f);
            break;
        case SDLK_EQUALS:
            SetPixel(m_options.pixel + 0.5f);
            break;
        case SDLK_r:
            m_hands.TurnAll((SDL_GetModState() & KMOD_SHIFT) != 0 ? -1 : 1);
            break;
        case SDLK_z:
            TakeUndoKey();
            break;
        case SDLK_d:
            m_options.hasDarkDisplays = !m_options.hasDarkDisplays;
            break;
        case SDLK_t:
            m_view.SetLeans(!m_view.Leans());
            break;
        case SDLK_q:
            m_quits = (SDL_GetModState() & KMOD_GUI) != 0;
            break;
        default:
            break;
    }
}

/// Z: undo with Cmd held, and redo with Shift too.
void Prototype::TakeUndoKey()
{
    const SDL_Keymod held = SDL_GetModState();
    if ((held & KMOD_GUI) == 0)
        return;

    if ((held & KMOD_SHIFT) != 0)
        m_hands.RedoWiring();
    else
        m_hands.UndoWiring();
}

/// One button holds at a time: another pressed meanwhile does nothing.
void Prototype::PressButton(const SDL_MouseButtonEvent& button)
{
    const bool isKnown = button.button == SDL_BUTTON_LEFT || button.button == SDL_BUTTON_RIGHT;
    if (m_heldButton != 0 || !isKnown)
        return;

    m_heldButton = button.button;
    if (button.button == SDL_BUTTON_LEFT)
        m_hands.PressLeft(At(button.x, button.y), button.clicks);
    else
        m_hands.PressRight(At(button.x, button.y));
}

void Prototype::ReleaseButton(const SDL_MouseButtonEvent& button)
{
    if (button.button != m_heldButton)
        return;

    m_heldButton = 0;
    m_hands.LetGo();
}

void Prototype::TakeEvents()
{
    constexpr float kPointsPerStep = 10.0f; // SDL's scroll steps are tenths of a trackpad's points
    SDL_Event event;
    while (SDL_PollEvent(&event) != 0)
    {
        if (event.type == SDL_QUIT)
            m_quits = true;
        else if (event.type == SDL_KEYDOWN && event.key.repeat == 0)
            TakeKey(event.key.keysym.sym);
        else if (event.type == SDL_MOUSEMOTION)
            m_hands.Move(At(event.motion.x, event.motion.y));
        else if (event.type == SDL_MOUSEBUTTONDOWN)
            PressButton(event.button);
        else if (event.type == SDL_MOUSEBUTTONUP)
            ReleaseButton(event.button);
        else if (event.type == SDL_MOUSEWHEEL && (SDL_GetModState() & KMOD_GUI) != 0)
            m_hands.Zoom(std::exp(event.wheel.preciseY * 0.12f));
        else if (event.type == SDL_MOUSEWHEEL)
            m_hands.Scroll(-event.wheel.preciseX * kPointsPerStep,
                           -event.wheel.preciseY * kPointsPerStep);
    }

    const float pinch = TakePinch();
    if (pinch != 1.0f)
        m_hands.Zoom(pinch);
}

void Prototype::DrawFrame(float seconds, bool showsTime)
{
    MoveOn(seconds);

    const int width = static_cast<int>(static_cast<float>(m_width) * m_sharpness);
    const int height = static_cast<int>(static_cast<float>(m_height) * m_sharpness);
    const int bigPixel = DrawnPixelSize(m_options, m_sharpness);
    const View view = Snapped(bigPixel);
    const std::vector<PlacedLevel> placed = PlaceNodes(m_graph, view);
    const Picked picked = m_hands.PickedNode();

    m_landscapeTimer.Begin();
    if (!m_show)
        m_landscape.Draw(m_graph, seconds, width, height);
    m_landscapeTimer.End();

    const Drawing drawing{.graph = m_graph,
                          .view = view,
                          .placed = placed,
                          .picked = picked.node >= 0 ? picked : m_shownPicked,
                          .hasDarkDisplays = m_options.hasDarkDisplays,
                          .wireHeld = m_hands.WireHeld(),
                          .seconds = m_seconds,
                          .width = static_cast<float>(width),
                          .height = static_cast<float>(height),
                          .line = 1.4f * m_sharpness,
                          .wire = kWireWidth * m_sharpness,
                          .picture = m_landscape.Picture(),
                          .noise = m_show ? NoiseShown{} : NoiseIn(m_graph)};
    m_graphTimer.Begin();
    DrawInBigPixels(drawing, bigPixel);
    DrawNodeText(m_lettering, drawing);

    glViewport(0, 0, width, height);
    DrawBars(LevelInHand(placed).level, bigPixel, showsTime);
    m_graphTimer.End();
}

/// Everything that changes by itself, or that a hand is moving.
void Prototype::MoveOn(float seconds)
{
    m_seconds += seconds;
    if (m_show)
        m_hands.Renew(m_show->At(m_seconds));
    else
        MoveSettings(m_graph, m_seconds);
    m_hands.SetWindow(static_cast<float>(m_width), static_cast<float>(m_height),
                      static_cast<float>(DrawnPixelSize(m_options, m_sharpness)) / m_sharpness);
    if (m_options.lean != 0.0f)
        m_view.Hold(m_options.lean, -0.25f * std::abs(m_options.lean));

    m_hands.Step(seconds);
    PoseNode();
}

/// What lies flat over the graph.
void Prototype::DrawBars(int level, int bigPixel, bool showsTime)
{
    DrawHud(m_lettering, {.graph = m_graph,
                          .level = level,
                          .width = static_cast<float>(m_width),
                          .height = static_cast<float>(m_height),
                          .line = static_cast<float>(bigPixel) / m_sharpness,
                          .milliseconds = showsTime ? m_graphTimer.Steady() : -1.0f,
                          .landscapeMilliseconds = m_landscapeTimer.Steady(),
                          .leans = m_view.Leans(),
                          .side = m_hands.SideShown()});
}

/// The view to draw. Panning moves it by whole big pixels, but not zooming: then it would jump.
auto Prototype::Snapped(int bigPixel) -> View
{
    const bool isZooming = m_view.Now().distance != m_steady.distance;
    if (isZooming)
        m_steady = m_view.Now();
    if (isZooming)
        return m_view;

    const float pixelsHigh = static_cast<float>(m_height) * m_sharpness;
    return m_view.SnappedTo(pixelsHigh / static_cast<float>(bigPixel), m_steady.at);
}

/// The shapes are drawn small and enlarged over the picture behind. That picture and the previews
/// are the scene's, so they stay at full size. So does the text: letters made of pixels that big
/// couldn't be read.
void Prototype::DrawInBigPixels(const Drawing& drawing, int bigPixel)
{
    const int width = static_cast<int>(drawing.width);
    const int height = static_cast<int>(drawing.height);
    const int smallWidth = (width + bigPixel - 1) / bigPixel;
    const int smallHeight = (height + bigPixel - 1) / bigPixel;

    Drawing small = drawing;
    small.width = static_cast<float>(smallWidth);
    small.height = static_cast<float>(smallHeight);
    small.line = 1.0f;
    small.wire = std::max(std::round(drawing.wire / static_cast<float>(bigPixel)), 1.0f);

    m_smallPaper.Begin(smallWidth, smallHeight);
    m_picture.DrawShapes(small, m_smallPaper);
    m_bigPixels.DrawOutlines(m_smallPaper);

    m_paper.Begin(width, height);
    if (!m_show) // a real scene lies on paper: its picture isn't there
        m_landscape.FillWindow();
    glViewport(0, 0, smallWidth * bigPixel, smallHeight * bigPixel);
    m_bigPixels.Enlarge(m_smallPaper, bigPixel);
    m_picture.FillScreens(drawing, m_smallPaper, bigPixel);
}

void Prototype::SetPixel(float points)
{
    m_options.pixel = std::clamp(points, kSmallestPixel, kLargestPixel);
}

void Prototype::RunWindow()
{
    ListenToTrackpad();
    auto before = std::chrono::steady_clock::now();
    while (!m_quits)
    {
        TakeEvents();
        SDL_GetWindowSize(m_window, &m_width, &m_height);
        int pixelsWide = 0;
        SDL_GL_GetDrawableSize(m_window, &pixelsWide, nullptr);
        m_sharpness = static_cast<float>(pixelsWide) / static_cast<float>(m_width);

        const auto now = std::chrono::steady_clock::now();
        const float seconds = std::chrono::duration<float>(now - before).count();
        before = now;
        DrawFrame(std::min(seconds, 0.05f), true);
        m_paper.CopyToWindow();
        SDL_GL_SwapWindow(m_window);
    }
}

} // namespace gv::prototype
