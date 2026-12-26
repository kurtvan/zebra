#pragma once

// What the Render Video window says about its buttons and choices, in plain words. Kept together so
// they read as one. RenderDialog.cpp hands them to Help.hpp.

#include "app/Help.hpp"

namespace gv::app::help {

inline constexpr HelpText kFps30{.name = "30 fps",
                                 .what = "30 pictures a second. A smaller file, quicker to make."};
inline constexpr HelpText kFps60{
    .name = "60 fps",
    .what = "60 pictures a second. Smoother movement, but a bigger file that takes longer."};
inline constexpr HelpText kH264{.name = "H.264", .what = "Plays everywhere."};
inline constexpr HelpText kHevc{
    .name = "HEVC",
    .what = "Makes smaller files at the same quality, but some older players can't open them."};
inline constexpr HelpText kQualityGood{.name = "Good", .what = "The smallest file."};
inline constexpr HelpText kQualityHigh{.name = "High",
                                       .what = "A good balance of detail and file size."};
inline constexpr HelpText kQualityBest{.name = "Best",
                                       .what = "Keeps the most detail, in the biggest file."};
inline constexpr HelpText kVideoSize{
    .name = "Size",
    .what = "The video's width and height in pixels. Pick a preset, or change it in Setup."};
inline constexpr HelpText kWholeTimeline{
    .name = "Whole timeline",
    .what = "Renders from the timeline's start, for the length below."};
inline constexpr HelpText kLoopRegion{.name = "Loop region",
                                      .what = "Renders only the part the Timeline loops."};
inline constexpr HelpText kLength{
    .name = "Length",
    .what = "How many seconds of video, from the timeline's start. Past the end of the audio, "
            "it's silent."};
inline constexpr HelpText kLoopLength{
    .name = "Length",
    .what = "How long the loop region is. Change it in the Timeline."};
inline constexpr HelpText kStartRender{
    .name = "Render",
    .what = "Asks where to save, then makes the video. You can't edit until it's done."};
inline constexpr HelpText kCloseRender{.name = "Close",
                                       .what = "Closes this window.",
                                       .shortcut = "Esc"};
inline constexpr HelpText kRevealVideo{.name = "Reveal in Finder",
                                       .what = "Shows the saved video in a Finder window."};
inline constexpr HelpText kCancelRender{.name = "Cancel",
                                        .what = "Stops rendering and deletes the unfinished video.",
                                        .shortcut = "Esc"};

} // namespace gv::app::help
