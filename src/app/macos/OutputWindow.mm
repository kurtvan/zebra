// The output window in AppKit rather than SDL: a plain borderless NSWindow never takes the
// keyboard from the editor, and SDL 2 doesn't notice displays plugged in after launch.

#include "app/macos/OutputWindow.hpp"

#include <OpenGL/gl3.h>

#import <AppKit/AppKit.h>

#include <utility>

// NSOpenGLContext is deprecated, but it's what SDL 2 gives the editor window too.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"

namespace {

auto ScreenOfDisplay(std::uint32_t display) -> NSScreen*
{
    for (NSScreen* screen in NSScreen.screens)
    {
        NSNumber* number = screen.deviceDescription[@"NSScreenNumber"];

        if (number.unsignedIntValue == display)
            return screen;
    }

    return nil;
}

} // namespace

/// The window's content: hides the pointer while it's over the picture.
@interface GVOutputView : NSView
@end

@implementation GVOutputView {
    BOOL _pointerHidden;
}

- (void)updateTrackingAreas
{
    [super updateTrackingAreas];

    for (NSTrackingArea* area in self.trackingAreas)
        [self removeTrackingArea:area];

    const NSTrackingAreaOptions options =
        NSTrackingMouseEnteredAndExited | NSTrackingActiveAlways | NSTrackingInVisibleRect;
    [self addTrackingArea:[[NSTrackingArea alloc] initWithRect:NSZeroRect
                                                       options:options
                                                         owner:self
                                                      userInfo:nil]];
}

- (void)mouseEntered:(NSEvent*)event
{
    [self hidePointer:YES];
}

- (void)mouseExited:(NSEvent*)event
{
    [self hidePointer:NO];
}

/// AppKit counts hides and unhides, so each hide gets exactly one unhide.
- (void)hidePointer:(BOOL)hide
{
    if (hide == _pointerHidden)
        return;

    _pointerHidden = hide;

    if (hide)
        [NSCursor hide];
    else
        [NSCursor unhide];
}

@end

namespace gv::app {

struct OutputWindow::Native {
    NSWindow* window{nil};
    GVOutputView* view{nil};
    NSOpenGLContext* context{nil};
    id screensChanged{nil}; //!< Observes displays coming and going.
    int width{0};
    int height{0};
    bool lostDisplay{false};
};

namespace {

auto MakeWindowOver(NSScreen* screen) -> NSWindow*
{
    NSWindow* window = [[NSWindow alloc] initWithContentRect:screen.frame
                                                   styleMask:NSWindowStyleMaskBorderless
                                                     backing:NSBackingStoreBuffered
                                                       defer:NO];
    window.releasedWhenClosed = NO;
    window.backgroundColor = NSColor.blackColor;
    window.hidesOnDeactivate = NO;
    window.canHide = NO; // hiding Zebra (Cmd+H) hides only the editor
    window.animationBehavior = NSWindowAnimationBehaviorNone;

    // Over the menu bar, the Dock and notifications, on every Space of its display.
    window.level = NSScreenSaverWindowLevel;
    window.collectionBehavior =
        NSWindowCollectionBehaviorCanJoinAllSpaces | NSWindowCollectionBehaviorStationary |
        NSWindowCollectionBehaviorIgnoresCycle | NSWindowCollectionBehaviorFullScreenAuxiliary;

    [window setFrame:screen.frame display:NO];
    return window;
}

/// A context drawing into `view` that shares the current context's textures.
auto MakeSharedContext(NSView* view) -> NSOpenGLContext*
{
    NSOpenGLContext* editor = NSOpenGLContext.currentContext;
    NSOpenGLContext* context = [[NSOpenGLContext alloc] initWithFormat:editor.pixelFormat
                                                          shareContext:editor];

    // The presenter waits for the display itself, with a timeout: see WindowSwap.
    const GLint swapWithoutWaiting = 0;
    [context setValues:&swapWithoutWaiting forParameter:NSOpenGLContextParameterSwapInterval];
    context.view = view;
    [context update];
    return context;
}

} // namespace

/// Takes the window off the screen as soon as its display is unplugged: macOS would move it onto
/// a display that's left, over the editor. The observer is removed before `native` goes.
void OutputWindow::HideWhenUnplugged(Native& native, std::uint32_t display)
{
    Native* window = &native;

    native.screensChanged = [NSNotificationCenter.defaultCenter
        addObserverForName:NSApplicationDidChangeScreenParametersNotification
                    object:nil
                     queue:nil
                usingBlock:^(NSNotification*) {
                  if (ScreenOfDisplay(display) != nil)
                      return;

                  window->lostDisplay = true;
                  [window->view hidePointer:NO];
                  [window->window orderOut:nil];
                }];
}

auto OutputWindow::Open(std::uint32_t display, bool hidden) -> std::unique_ptr<OutputWindow>
{
    NSScreen* screen = ScreenOfDisplay(display);
    if (screen == nil)
        return nullptr;

    auto native = std::make_unique<Native>();
    native->window = MakeWindowOver(screen);
    native->view = [[GVOutputView alloc] initWithFrame:native->window.frame];
    native->view.wantsBestResolutionOpenGLSurface = YES;
    native->window.contentView = native->view;

    // On screen first: only then does the window take its display's pixel density.
    if (!hidden)
        [native->window orderFrontRegardless];

    native->context = MakeSharedContext(native->view);

    if (native->context == nil)
    {
        [native->window close];
        return nullptr;
    }

    const NSSize pixels = [native->view convertRectToBacking:native->view.bounds].size;
    native->width = static_cast<int>(pixels.width);
    native->height = static_cast<int>(pixels.height);
    HideWhenUnplugged(*native, display);
    return std::unique_ptr<OutputWindow>(new OutputWindow(std::move(native)));
}

OutputWindow::OutputWindow(std::unique_ptr<Native> native)
    : m_native(std::move(native))
{
}

OutputWindow::~OutputWindow()
{
    Hide();
    [NSNotificationCenter.defaultCenter removeObserver:m_native->screensChanged];
    [m_native->context clearDrawable];
    [m_native->window close];
}

void OutputWindow::Hide()
{
    [m_native->view hidePointer:NO];
    [m_native->window orderOut:nil];
}

auto OutputWindow::LostDisplay() const -> bool
{
    return m_native->lostDisplay;
}

auto OutputWindow::WidthInPixels() const -> int
{
    return m_native->width;
}

auto OutputWindow::HeightInPixels() const -> int
{
    return m_native->height;
}

void OutputWindow::MakeContextCurrent()
{
    [m_native->context makeCurrentContext];
}

void OutputWindow::ReleaseContext()
{
    [NSOpenGLContext clearCurrentContext];
}

void OutputWindow::Swap()
{
    // The output's thread has no autorelease pool of its own, and runs for the whole show.
    @autoreleasepool
    {
        [m_native->context flushBuffer];
    }
}

auto MainDisplay() -> std::uint32_t
{
    return CGMainDisplayID();
}

} // namespace gv::app
