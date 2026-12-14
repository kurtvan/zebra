// The current theme: one Theme every drawing reads, replaced in place when theme.json changes, so
// references to its colours (kAccent in Widgets.hpp, the wire colours in WireLook.hpp) stay valid.

#include "app/Theme.hpp"

namespace gv::app {

namespace {

auto MutableTheme() -> Theme&
{
    static Theme theme;
    return theme;
}

} // namespace

auto CurrentTheme() -> const Theme&
{
    return MutableTheme();
}

void UseTheme(const Theme& theme)
{
    MutableTheme() = theme;
}

} // namespace gv::app
