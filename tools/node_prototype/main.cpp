// gv_node_prototype: the node graph as 3D shapes, to try by hand. Zebra doesn't use it, and it
// reads and writes none of Zebra's files. See README.md for the keys and the flags.

#include "BigPixels.hpp"
#include "CardTimer.hpp"
#include "GraphPicture.hpp"
#include "Hands.hpp"
#include "Hud.hpp"
#include "Landscape.hpp"
#include "NodeText.hpp"
#include "Options.hpp"
#include "Paper.hpp"
#include "Pinch.hpp"

#include <SDL.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

namespace gv::prototype {

namespace {

constexpr int kWindowWidth = 1440;
constexpr int kWindowHeight = 900;
constexpr float kWireWidth = 2.0f; // points: of a square wire, however close it is

class Prototype
{
public:
    Prototype(SDL_Window* window, const Options& options);

    void RunWindow();
    auto SaveSnapshot() -> int;
    auto SaveFilm() -> int;
    void Measure();

private:
    void DrawFrame(float seconds, bool showsTime);
    void MoveOn(float seconds);
    void PoseNode();
    void DrawBars(int level, int bigPixel, bool showsTime);
    auto Snapped(int bigPixel) -> View;
    void DrawInBigPixels(const Drawing& drawing, int bigPixel);
    void DrawSmooth(const Drawing& drawing);
    void ChooseStyle(int style);
    void SetPixel(float points);
    void TakeEvents();
    void TakeKey(SDL_Keycode key);
    void PressButton(const SDL_MouseButtonEvent& button);
    void ReleaseButton(const SDL_MouseButtonEvent& button);
    auto At(int x, int y) const -> Pointer;

    SDL_Window* m_window;
    Options m_options;
    int m_width{kWindowWidth}, m_height{kWindowHeight}; //!< In points.
    float m_sharpness{2.0f};                            //!< Pixels in a point.
    double m_seconds{0.0};
    bool m_quits{false};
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

Prototype::Prototype(SDL_Window* window, const Options& options)
    : m_window(window)
    , m_options(options)
{
    AddExtraNodes(m_graph, options.extraNodes);
    ChooseStyle(options.style);
    m_hands.SetWindow(static_cast<float>(m_width), static_cast<float>(m_height));

    // Part of the way into a group: from its parent's view towards its own, by ratio as a flight
    // goes.
    const Look inside = LookAtLevel(m_graph, m_view, options.level);
    const int parent = std::max(m_graph.levels[static_cast<std::size_t>(options.level)].parent, 0);
    const Look outside = LookAtLevel(m_graph, m_view, parent);
    m_view.Jump(outside);
    if (options.level > 0)
    {
        const float distance =
            outside.distance * std::pow(inside.distance / outside.distance, options.towards);
        const float share = (outside.distance - distance) / (outside.distance - inside.distance);
        m_view.Jump({outside.at + (inside.at - outside.at) * share, distance});
    }

    for (int turned = 0; turned < options.quarters; ++turned)
        m_hands.TurnAll(1);
    if (options.picked >= 0)
        m_shownPicked = {m_hands.LevelHere(), options.picked};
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
        case SDLK_1:
        case SDLK_2:
        case SDLK_3:
            ChooseStyle(key - SDLK_1);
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
    m_hands.Release();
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

    const Style& style = kStyles[static_cast<std::size_t>(m_options.style)];
    const int width = static_cast<int>(static_cast<float>(m_width) * m_sharpness);
    const int height = static_cast<int>(static_cast<float>(m_height) * m_sharpness);
    const int bigPixel =
        style.isPixelled ? std::max(static_cast<int>(std::lround(m_options.pixel * m_sharpness)), 1)
                         : 1;
    const View view = Snapped(bigPixel);
    const std::vector<PlacedLevel> placed = PlaceNodes(m_graph, view);
    const Picked picked = m_hands.PickedNode();

    m_landscapeTimer.Begin();
    m_landscape.Draw(m_graph, seconds, width, height);
    m_landscapeTimer.End();

    const Drawing drawing{.graph = m_graph,
                          .view = view,
                          .placed = placed,
                          .style = style,
                          .picked = picked.node >= 0 ? picked : m_shownPicked,
                          .seconds = m_seconds,
                          .width = static_cast<float>(width),
                          .height = static_cast<float>(height),
                          .line = 1.4f * m_sharpness,
                          .wire = kWireWidth * m_sharpness,
                          .picture = m_landscape.Picture(),
                          .paled = m_landscape.Paled()};
    m_graphTimer.Begin();
    if (style.isPixelled)
        DrawInBigPixels(drawing, bigPixel);
    else
        DrawSmooth(drawing);
    DrawNodeText(m_lettering, drawing);

    glViewport(0, 0, width, height);
    DrawBars(LevelInHand(placed).level, bigPixel, showsTime);
    m_paper->Finish();
    m_graphTimer.End();
}

/// Everything that changes by itself, or that a hand is moving.
void Prototype::MoveOn(float seconds)
{
    m_seconds += seconds;
    MoveSettings(m_graph, m_seconds);
    m_hands.SetWindow(static_cast<float>(m_width), static_cast<float>(m_height));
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
                          .side = m_hands.SideShown(),
                          .style = m_options.style});
}

/// The view to draw. With big pixels, panning moves it by whole ones, but not zooming: then it
/// would jump.
auto Prototype::Snapped(int bigPixel) -> View
{
    const bool isZooming = m_view.Now().distance != m_steady.distance;
    if (isZooming)
        m_steady = m_view.Now();
    if (bigPixel == 1 || isZooming)
        return m_view;

    const float pixelsHigh = static_cast<float>(m_height) * m_sharpness;
    return m_view.SnappedTo(pixelsHigh / static_cast<float>(bigPixel), m_steady.at);
}

/// The shapes are drawn small and enlarged over the picture behind. That picture and the little
/// screens' are the scene's, not the style's, so they stay at full size. So does the text: letters
/// made of pixels that big couldn't be read.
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

    m_paper = &m_plainPaper;
    m_paper->Begin(width, height);
    m_landscape.FillWindow();
    glViewport(0, 0, smallWidth * bigPixel, smallHeight * bigPixel);
    m_bigPixels.Enlarge(m_smallPaper, bigPixel);
    m_picture.FillScreens(drawing, m_smallPaper, bigPixel);
}

void Prototype::DrawSmooth(const Drawing& drawing)
{
    m_paper = &m_smoothPaper;
    m_paper->Begin(static_cast<int>(drawing.width), static_cast<int>(drawing.height));
    m_landscape.FillWindow();
    m_picture.DrawShapes(drawing, *m_paper);
}

void Prototype::ChooseStyle(int style)
{
    m_options.style = style;
    const Style& chosen = kStyles[static_cast<std::size_t>(style)];
    m_lettering.UsePixelFont(chosen.isPixelled);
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
        m_paper->CopyToWindow();
        SDL_GL_SwapWindow(m_window);
    }
}

/// Holds the node a picture was asked for with --turn.
void Prototype::PoseNode()
{
    if (m_options.turnedNode < 0)
        return;

    Level& level = m_graph.levels[static_cast<std::size_t>(m_hands.LevelHere())];
    Node& node = level.nodes.at(static_cast<std::size_t>(m_options.turnedNode));
    node.turn = m_options.turn;
    node.tip = m_options.tip;
}

auto Prototype::SaveSnapshot() -> int
{
    // Long enough for the beat to be in a good place.
    for (int frame = 0; frame < 78; ++frame)
        DrawFrame(frame == 77 ? 0.0001f : 1.0f / 60.0f, false);
    return m_paper->SavePng(m_options.snapshot) ? 0 : 1;
}

/// Into both groups and back, with every node turned right round on the way.
auto Prototype::SaveFilm() -> int
{
    constexpr float kFrame = 1.0f / 30.0f;
    constexpr int kFlies = -1; // where a stop below isn't a turn
    struct Stop {
        int level{0};
        int turns{kFlies};
        int frames{24};
    };
    constexpr std::array<Stop, 9> kStops{{{0}, {1}, {1, 1}, {1, 1}, {1, 1}, {1, 1}, {2}, {1}, {0}}};

    m_sharpness = 1.0f;
    int saved = 0;
    for (const Stop& stop : kStops)
    {
        if (stop.turns == kFlies)
            m_hands.Open(stop.level);
        else
            m_hands.TurnAll(stop.turns);
        for (int frame = 0; frame < stop.frames; ++frame)
        {
            DrawFrame(kFrame, false);
            std::array<char, 24> name{};
            std::snprintf(name.data(), name.size(), "/%04d.png", saved++);
            if (!m_paper->SavePng(m_options.film + name.data()))
                return 1;
        }
    }
    return 0;
}

void Prototype::Measure()
{
    constexpr int kWarmUp = 40;
    constexpr int kFrames = 240;
    std::vector<float> card;
    std::vector<float> landscape;
    std::vector<float> processor;
    for (int frame = 0; frame < kWarmUp + kFrames; ++frame)
    {
        const auto began = std::chrono::steady_clock::now();
        DrawFrame(1.0f / 60.0f, false);
        const std::chrono::duration<float, std::milli> took =
            std::chrono::steady_clock::now() - began;
        glFinish();
        if (frame < kWarmUp)
            continue;

        card.push_back(m_graphTimer.Last());
        landscape.push_back(m_landscapeTimer.Last());
        processor.push_back(took.count());
    }

    std::ranges::sort(card);
    std::ranges::sort(landscape);
    std::ranges::sort(processor);
    const std::size_t nodes = m_graph.levels.front().nodes.size();
    std::printf(
        "%zu nodes: graph %.2f ms (p95 %.2f), landscape %.2f ms, processor %.2f ms (p95 %.2f)\n",
        nodes, static_cast<double>(card[kFrames / 2]),
        static_cast<double>(card[kFrames * 95 / 100]), static_cast<double>(landscape[kFrames / 2]),
        static_cast<double>(processor[kFrames / 2]),
        static_cast<double>(processor[kFrames * 95 / 100]));
}

/// A window with OpenGL ready to draw in it, or null with the reason printed.
auto OpenWindow(bool isShown) -> SDL_Window*
{
    const Uint32 flags = SDL_WINDOW_OPENGL | SDL_WINDOW_ALLOW_HIGHDPI | SDL_WINDOW_RESIZABLE |
                         (isShown ? SDL_WINDOW_SHOWN : SDL_WINDOW_HIDDEN);

    SDL_Window* window = nullptr;
    if (SDL_Init(SDL_INIT_VIDEO) == 0)
    {
        // After SDL_Init, which puts these back to their defaults.
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
        window = SDL_CreateWindow("Node prototype", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                  kWindowWidth, kWindowHeight, flags);
    }
    if (window == nullptr || SDL_GL_CreateContext(window) == nullptr)
    {
        std::fprintf(stderr, "gv_node_prototype: %s\n", SDL_GetError());
        return nullptr;
    }

    SDL_GL_SetSwapInterval(isShown ? 1 : 0);
    return window;
}

auto Run(const Options& options) -> int
{
    SDL_Window* window = OpenWindow(options.NeedsWindow());
    if (window == nullptr)
        return 1;

    int status = 0;
    {
        const auto prototype = std::make_unique<Prototype>(window, options);
        if (options.measures)
            prototype->Measure();
        else if (!options.snapshot.empty())
            status = prototype->SaveSnapshot();
        else if (!options.film.empty())
            status = prototype->SaveFilm();
        else
            prototype->RunWindow();
    }
    SDL_GL_DeleteContext(SDL_GL_GetCurrentContext());
    SDL_DestroyWindow(window);
    SDL_Quit();
    return status;
}

} // namespace

} // namespace gv::prototype

auto main(int count, char** words) -> int
{
    return gv::prototype::Run(gv::prototype::ReadOptions(count, words));
}
