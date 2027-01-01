#pragma once

// The user's settings.json in Application Support: library folders, devices, editor choices and the
// render dialog's last choices. Never part of a show file.

#include "app/OutputControl.hpp"
#include "app/PaneLayout.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace gv::app {

/// The render dialog's last choices and where the last video went, so the next render starts there.
struct RememberedRender
{
    int fps{30};
    std::string codec{"h264"};    //!< "h264" or "hevc".
    std::string quality{"high"};  //!< "good", "high" or "best".
    std::filesystem::path folder; //!< Where the last video was saved; empty: none yet.

    auto operator==(const RememberedRender&) const -> bool = default;
};

/// How dark the picture behind the node graph is, so the nodes stay readable: 40% unless changed.
inline constexpr float kDefaultPictureDim = 0.4f;
/// The darkest the picture behind the graph can be set; past this it would vanish.
inline constexpr float kMaxPictureDim = 0.9f;

/// User settings, stored as settings.json in Application Support.
struct Settings
{
    std::vector<std::filesystem::path> libraryFolders; //!< Scanned for every media type. Older settings had one preset folder ("libraryRoot").
    std::vector<std::filesystem::path> texturePaths;
    std::string audioDevice; //!< Empty: system default input.
    std::string audioOutput; //!< Where the timeline plays. Empty: system default output.
    RememberedDisplay outputDisplay; //!< Where the output window opens.
    float gain{1.0f};
    int midiChannel{0};      //!< 0-15 (shown as 1-16).
    bool namesOnly{false};
    float pictureDim{
        kDefaultPictureDim};     //!< 0..kMaxPictureDim: how dark the picture behind the graph is.
    bool miniMap{true};          //!< The Graph panel shows a mini-map of the whole graph in its corner.
    bool nodePreviews{true};     //!< The canvas's nodes show previews of what they make.
    bool hidesSliders{false};    //!< The 3D graph's blocks show no sliders, till H or their button.
    bool graph3D{false};         //!< The Graph panel shows the 3D graph, only to look at yet.
    bool knowsHelp{
        false}; //!< Help was opened once, so the status bar needn't mention Option again.
    /// The live web preview answers every device on the local network, not just this Mac.
    bool livePreviewOnNetwork{false};
    std::filesystem::path lastPerformance;
    std::vector<std::filesystem::path> recentPerformances; //!< Most recent first.
    PaneLayout panes; //!< Which editor areas are collapsed (default: none).
    RememberedRender render; //!< The render dialog's last choices (never in the show file).

    /// Loads from `file`; missing or invalid fields fall back to defaults. Never throws.
    static auto Load(const std::filesystem::path& file) -> Settings;

    /// Writes atomically. Returns an error message, or empty on success.
    auto Save(const std::filesystem::path& file) const -> std::string;

    /// Adds a library folder at the end of the list. False if it's already there (or empty).
    auto AddLibraryFolder(const std::filesystem::path& folder) -> bool;
    /// Removes a library folder. False if it isn't in the list.
    auto RemoveLibraryFolder(const std::filesystem::path& folder) -> bool;

    /// Defaults for first launch: suggested library and texture folders that exist on this machine.
    static auto Defaults() -> Settings;
};

} // namespace gv::app
