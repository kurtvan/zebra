// The command line: which show to open, and the --smoke test driver's flags, each documented
// here. Pure: no SDL or GL, so tests can parse a command line (tests/app/test_app_options.cpp).

#pragma once

#include <filesystem>
#include <optional>
#include <string>

namespace gv::app {

constexpr int kRenderFps = 30; //!< --smoke-render's default frame rate.

/// What the command line asks for. Every flag is optional; with none, the app starts normally
/// on a blank show.
struct AppOptions {
    /// --performance FILE, or a bare path ending in .json: opened instead of a blank show.
    std::optional<std::filesystem::path> performance;

    // --smoke: a headless check. Plays `performance` in a hidden window, cutting every
    // `smokeCutSeconds`, logs a report and quits (exit status 0 if it passed, 2 if not).
    bool smoke{false};
    double smokeSeconds{20.0};   //!< --smoke-seconds S: how long the run plays.
    double smokeCutSeconds{2.0}; //!< --smoke-cut-every S: 0 makes no cuts (MIDI drives them).
    bool smokeNoEditor{false};   //!< --smoke-no-editor: skip drawing the editor (its cost).
    bool smokeFocus{false};      //!< --smoke-focus: start in focus mode (side panels collapsed).
    bool smokeRandom{false};     //!< --smoke-random: cut to scenes in random order.
    /// --smoke-editor-view NODE: the editor view is open, with node NODE of the selected scene
    /// selected.
    std::string smokeEditorView;
    /// --smoke-library: the Library's tiles take turns being hovered (one a second), so a smoke
    /// run can check how the Library's previews behave while browsing. Needs the editor and a
    /// settings file with library folders (--smoke-settings).
    bool smokeLibrary{false};
    /// --smoke-vsync: pace the editor on the display's refreshes, as a normal launch does, not
    /// on a 60 fps timer. Measures real display timing, so keep the window on screen.
    bool smokeVsync{false};
    /// --smoke-output: the output window is open too, hidden and as big as the main display.
    bool smokeOutput{false};
    /// --smoke-output-unplug: its display is gone for the middle third of the run.
    bool smokeOutputUnplug{false};
    /// --smoke-menu-open S: 2 s in, the editor's frames stop for S seconds, as while a menu is
    /// open. The run passes only if the output window's frames went on.
    double smokeMenuSeconds{0.0};
    /// --smoke-editor-busy MS: every editor frame takes this much longer to build, to check that
    /// a slow editor doesn't slow the output.
    double smokeEditorBusyMs{0.0};
    /// --smoke-audio: a made-up beat comes in as the audio input (io/TestBeat.hpp), in place of
    /// a device and at its pace, so the run measures audio-to-screen latency.
    bool smokeAudio{false};
    /// --smoke-edits: script edits during playback (reorder, change the live preset, delete
    /// live, undo, the canvas).
    bool smokeEdits{false};
    /// --smoke-crash: edit, write the recovery copy, then exit abruptly (crash-recovery drill).
    bool smokeCrash{false};
    /// --smoke-recover: restore a recovery copy at launch, as a normal launch would.
    bool smokeRecover{false};
    /// --smoke-report-every S: log memory and playback stats this often (soak tests). 0: never.
    double smokeReportSeconds{0};
    /// --smoke-snapshots DIR: saves the output just before each cut as a BMP here.
    std::filesystem::path smokeSnapshots;
    /// --smoke-editor-snapshot FILE: saves the editor window once as a BMP...
    std::filesystem::path smokeEditorSnapshot;
    double smokeEditorSnapshotAt{3.0}; //!< ...--smoke-editor-snapshot-at S seconds in.
    /// --smoke-layer LAYER: moves every scene's feedback video into another preset input when
    /// the show opens: "before-composite", "on-top", "texture" (each preset's first texture) or
    /// "texture:<name>". With --smoke-edits in texture modes, the live scene's texture input is
    /// also detached and re-attached during each cut (live attach and detach).
    std::string smokeLayer;
    /// --smoke-hold-input N: clicks input N (from 1) of the live scene's first switcher 1 s in, which
    /// holds it. 0: no click.
    int smokeHoldInput{0};
    /// --smoke-help X,Y: help is on (as after pressing ?) and the pointer rests at X,Y in the window,
    /// for a picture of the help box with --smoke-editor-snapshot. The log says what it explains.
    std::string smokeHelp;
    /// --smoke-clicks X,Y[;X,Y...]: from 2 s in, clicks these places in the window one after
    /// another, half a second apart, and leaves the pointer at the last. X,Y,right: with the right
    /// button. X,Y,shift: with Shift held. X,Y,hold: presses there and lets go at the next place,
    /// for a drag.
    std::string smokeClicks;
    /// --smoke-home DIR: smoke runs keep their settings, library, thumbnails, recovery copy and
    /// logs in this folder, never in ~/Library (paths::UseScratchRoot). Empty: a new folder in
    /// the temp directory, removed when the run ends. Give the same folder to --smoke-crash and
    /// then --smoke-recover.
    std::filesystem::path smokeHome;
    /// --smoke-settings FILE: smoke runs start from a copy of this settings file (it's only
    /// read); else from the defaults.
    std::filesystem::path smokeSettings;
    /// --smoke-render FILE: the smoke run renders the show to this MP4 file instead of playing
    /// it, then quits.
    std::filesystem::path smokeRender;
    /// --smoke-render-seconds S: the video's length; 0: the timeline's, or 30 s without one.
    double smokeRenderSeconds{0.0};
    int smokeRenderFps{kRenderFps}; //!< --smoke-render-fps N.
    /// --smoke-export-web DIR: the smoke run exports the show's first scene for the web into DIR
    /// (as File > Export Scene for Web… does), then quits; it passes if the scene was exported.
    std::filesystem::path smokeExportWeb;
    /// --smoke-live-preview: the live web preview is on for the whole run, on a free port and
    /// without opening a browser; the run passes only if it serves the scene at the end.
    bool smokeLivePreview{false};

    // Any run, smoke or not:
    /// --perf-trace FILE: records a trace of where the time goes (every thread's stages and the
    /// GPU's) and saves it to FILE, which ui.perfetto.dev opens.
    std::filesystem::path perfTrace;
    /// --perf-trace-seconds S: stop and save the trace after S seconds; 0: when the app quits.
    double perfTraceSeconds{0.0};
    /// --perf-metrics FILE: writes every metric (common/metrics/MetricsSampler.hpp) to FILE as
    /// one JSON line a second; tools/perf_report summarises it.
    std::filesystem::path perfMetrics;
    /// --perf-log-every S: the log's perf line comes this often. 0: never.
    double perfLogSeconds{5.0};
};

/// Reads the command line. Unknown flags are ignored, as is a flag missing its value at the end.
auto ParseOptions(int argc, char* argv[]) -> AppOptions;

} // namespace gv::app
