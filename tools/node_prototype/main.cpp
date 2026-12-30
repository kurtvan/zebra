// gv_node_prototype: the node graph as 3D shapes, to try by hand. Zebra doesn't use it, and it
// reads and writes none of Zebra's files. See README.md for the keys and the flags.

#include "Prototype.hpp"
#include "Window.hpp"

#include <SDL.h>

#include <memory>

namespace gv::prototype {

namespace {

constexpr int kNoWindow = 77; // which ctest takes for a test it has to skip

auto Run(const Options& options) -> int
{
    SDL_Window* window = OpenWindow(options.NeedsWindow());
    if (window == nullptr)
        return kNoWindow;

    int status = 0;
    {
        const auto prototype = std::make_unique<Prototype>(window, options);
        if (options.checksPictures)
            status = prototype->CheckPictures() ? 0 : 1;
        else if (options.measures)
            prototype->Measure();
        else if (!options.snapshot.empty())
            status = prototype->SaveSnapshot();
        else if (!options.film.empty() && options.filmsDisplays)
            status = prototype->SaveDisplaysFilm();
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
