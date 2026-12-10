// The command line: which show to open, and the --smoke test driver's flags, each documented
// here. Pure: no SDL or GL, so tests can parse a command line.

#pragma once

#include <filesystem>
#include <optional>
#include <string>

namespace gv::app {

constexpr int kRenderFps = 30;           //!< --smoke-render's default frame rate.

struct AppOptions
{
    std::optional<std::filesystem::path> performance; //!< Opened instead of the last one.
    // Headless check: play `performance` cutting every `smokeCutSeconds`, report, and quit.
    bool smoke{false};
    double smokeSeconds{20.0};
    double smokeCutSeconds{2.0};
    bool smokeNoEditor{false}; //!< Skip drawing the editor (to measure its cost).
    bool smokeFocus{false};    //!< Start in focus mode: every panel around the Preview and Graph collapsed.
    bool smokeEdits{false};    //!< Script edits during playback (reorder, change the live preset, delete live, undo).
    bool smokeRandom{false};   //!< Trigger scenes in random order instead of sequentially.
    bool smokeCrash{false};    //!< Edit, write the recovery copy, then exit abruptly (crash-recovery drill).
    bool smokeRecover{false};  //!< Restore a recovery copy at launch, as a normal launch would.
    double smokeReportSeconds{0}; //!< If > 0, log memory and playback stats this often (soak tests).
    std::filesystem::path smokeSnapshots; //!< If set, saves the output just before each cut as a BMP here.
    std::filesystem::path smokeEditorSnapshot; //!< If set, saves the editor window once as a BMP...
    double smokeEditorSnapshotAt{3.0};         //!< ...this many seconds in.
    /// Moves every scene's feedback video into another preset input when the show opens: "before-composite",
    /// "on-top", "texture" (each preset's first texture) or "texture:<name>". With --smoke-edits in texture modes, the
    /// live scene's texture input is also detached and re-attached during each cut (live attach and detach).
    std::string smokeLayer;
    /// Smoke runs keep their settings, library, thumbnails, recovery copy and logs in this folder, never in
    /// ~/Library (paths::UseScratchRoot). Empty: a new folder in the temp directory, removed when the run ends.
    /// Give the same folder to --smoke-crash and then --smoke-recover.
    std::filesystem::path smokeHome;
    /// If set, smoke runs start from a copy of this settings file (it's only read); else from the defaults.
    std::filesystem::path smokeSettings;
    /// If set, the smoke run renders the show to this MP4 file instead of playing it, then quits.
    std::filesystem::path smokeRender;
    double smokeRenderSeconds{0.0}; //!< The video's length; 0: the timeline's, or 30 s without one.
    int smokeRenderFps{kRenderFps};
};

auto ParseOptions(int argc, char* argv[]) -> AppOptions;

} // namespace gv::app
