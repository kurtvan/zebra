// Places and dims the picture behind the 3D graph. See Graph3DBackdrop.hpp.

#include "app/Graph3DBackdrop.hpp"

#include "app/Graph3DPreviews.hpp"
#include "app/Theme.hpp"
#include "common/FitRect.hpp"

namespace gv::app {

auto MakeBackdrop(const LivePicture& live, ImVec2 pane, float dim) -> graphview::Backdrop
{
    const Theme& theme = CurrentTheme();
    const bool hasPicture = live.texture != 0 && live.width > 0 && live.height > 0;

    if (!hasPicture)
        return {.ground = ShadeOf(theme.canvasBackground)};

    const Rect fit =
        FitRect(live.width, live.height, static_cast<int>(pane.x), static_cast<int>(pane.y));
    const float left = static_cast<float>(fit.x) / pane.x;
    const float top = 1.f - static_cast<float>(fit.y) / pane.y; // it counts upwards
    graphview::Shade over = ShadeOf(theme.pictureDim);
    over[3] = dim;

    return {.picture = live.texture,
            .place = {left, top - static_cast<float>(fit.height) / pane.y,
                      left + static_cast<float>(fit.width) / pane.x, top},
            .ground = ShadeOf(theme.letterbox),
            .over = over};
}

} // namespace gv::app
