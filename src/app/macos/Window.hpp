#pragma once

#include <functional>

struct SDL_Window;

namespace gv::app {

/// Starts collecting trackpad pinches (AppKit's magnify gesture) over `window`. Call once, after creating it.
void StartPinchCapture(SDL_Window* window);

/// The pinch collected since the last call, as a zoom factor: above 1 spreads the fingers, 1 is no pinch.
auto TakePinch() -> float;

/// The modifier keys down right now, as [NSEvent modifierFlags] has them.
auto ReadMacOsModifierFlags() -> unsigned long;

/// Enters or leaves macOS full screen (its own Space, like the green button). Used instead of SDL's fullscreen:
/// SDL's crashes AppKit if the window is already in macOS full screen.
void ToggleNativeFullscreen(SDL_Window* window);

/// True while the window is in (or entering) macOS full screen, however it got there.
auto IsNativeFullscreen(SDL_Window* window) -> bool;

/// In macOS full screen: true keeps the menu bar and Dock hidden even when the mouse reaches the screen
/// edge; false goes back to macOS's usual full screen behaviour (they slide in at the edge).
void SetMenuBarHidden(bool hidden);

/// While a menu or a dialog is open, or the window is being resized, macOS holds the main thread
/// and the app's frames stop. This runs `step` about 60 times a second during those times, on the
/// main thread; an empty one stops it.
void RunWhileMacOsHoldsTheMainThread(std::function<void()> step);

/// Smoke runs: holds the main thread for `seconds` as an open menu does.
void HoldMainThreadAsAMenuDoes(double seconds);

/// Says that long work has finished: plays the system's Glass sound and, if Zebra isn't the
/// active app, bounces its Dock icon once.
void ChimeAndBounceDockIcon();

} // namespace gv::app
