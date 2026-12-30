// Opens the window. See Window.hpp.

#include "Window.hpp"

#include <cstdio>

namespace gv::prototype {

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

} // namespace gv::prototype
