#pragma once

// What the panes around the graph say about themselves: each pane's tab, buttons, fields, column headers and
// the status bar, in plain words. Kept together so they read as one. The drawing code hands them to Help.hpp.

#include "app/Help.hpp"

namespace gv::app::help {

/// `help`, saying what it's doing now or why it can't be used.
inline auto WithNow(HelpText help, std::string_view now) -> HelpText
{
    help.now = now;
    return help;
}

// The panes' tabs.
inline constexpr HelpText kScenesPane{
    .name = "Scenes",
    .what = "The looks of your show, one in each row. One of them is live at a time.",
    .next = "Double-click a row to go live. Left and Right arrows step through them.",
    .shortcut = "Cmd+1"};
inline constexpr HelpText kScenePane{.name = "Scene",
                                     .what = "The selected scene's name and how it's brought up.",
                                     .next = "Its picture is built in the Graph.",
                                     .shortcut = "Cmd+2"};
inline constexpr HelpText kSetupPane{
    .name = "Setup",
    .what = "Where the picture goes, what it listens to and where your files are.",
    .next = "Set these up before a show.",
    .shortcut = "Cmd+2"};
inline constexpr HelpText kNodeSettingsPane{
    .name = "Node settings",
    .what =
        "The settings of the node you've selected in the Graph, with more room than on the node.",
    .shortcut = "Cmd+2"};
inline constexpr HelpText kGraphPane{
    .name = "Graph",
    .what = "Where a scene's picture is built from nodes joined by wires.",
    .next = "Right-click the canvas to add a node."};
inline constexpr HelpText kLibraryPane{.name = "Library",
                                       .what = "The presets, videos and shaders in your folders.",
                                       .next = "Drag one onto the Graph or a scene to use it.",
                                       .shortcut = "Cmd+3"};
inline constexpr HelpText kNodesPane{.name = "Nodes",
                                     .what = "A list of every node in the selected scene.",
                                     .next = "Click one to find it in a busy Graph.",
                                     .shortcut = "Cmd+3"};
inline constexpr HelpText kStatusPane{.name = "Status",
                                      .what = "How well the Mac is keeping up.",
                                      .next = "Look here if the picture stutters.",
                                      .shortcut = "Cmd+3"};
inline constexpr HelpText kMessagesPane{
    .name = "Messages",
    .what = "Problems with the show and things that need your attention, the newest last.",
    .shortcut = "Cmd+3"};
inline constexpr HelpText kTimelinePane{
    .name = "Timeline",
    .what = "Music on tracks, with cues that change the scene as it plays.",
    .next = "Drop audio files here, then press Play.",
    .shortcut = "Cmd+3"};

// The Scenes pane.
inline constexpr HelpText kAddScene{
    .name = "Add",
    .what = "Adds a scene after the selected one, starting with the same preset.",
    .shortcut = "Shift+Cmd+N"};
inline constexpr HelpText kDuplicateScene{
    .name = "Duplicate",
    .what = "Copies the selected scene, so you can change it and keep the first.",
    .next = "Cmd+D does it too, in this list.",
    .shortcut = "Shift+Cmd+D"};
inline constexpr HelpText kDeleteScene{
    .name = "Delete",
    .what = "Takes the selected scene out of the show. Cmd+Z brings it back.",
    .next = "The Delete key does it too, while the list is in use."};
inline constexpr HelpText kRenumberCcs{
    .name = "Renumber CCs",
    .what = "Numbers the scenes from 0 in list order, for your MIDI controller. "
            "You see the changes first."};
inline constexpr HelpText kRenumberConfirm{
    .name = "Renumber",
    .what = "Gives each scene its new number. Change what your controller sends to match."};
inline constexpr HelpText kRenumberCancel{.name = "Cancel",
                                          .what = "Leaves the numbers as they are.",
                                          .shortcut = "Esc"};
inline constexpr HelpText kSceneCount{
    .name = "Scenes",
    .what = "How many scenes the show has, out of the most it can hold."};
inline constexpr HelpText kCcColumn{
    .name = "CC",
    .what = "The MIDI number that brings each scene up, sent on CC 20."};
inline constexpr HelpText kSceneColumn{.name = "Scene", .what = "Each scene's name."};
inline constexpr HelpText kPresetColumn{
    .name = "Preset",
    .what = "The preset that draws each scene, or what else makes its picture."};
inline constexpr HelpText kStateColumn{
    .name = "State",
    .what = "Whether each scene is live, ready or has a problem.",
    .next = "! means heavy to draw. V is a video, S a picture from another app."};
inline constexpr HelpText kCcCell{.name = "CC",
                                  .what =
                                      "Send this number on MIDI CC 20 to go live on this scene."};
inline constexpr HelpText kSceneRow{
    .what = "One look of your show. Click to work on it, double-click to go live.",
    .next = "Drag to move it, or drop a preset or video on it."};
inline constexpr HelpText kPresetCell{.name = "Preset",
                                      .what = "The Milkdrop preset that draws this scene."};
inline constexpr HelpText kSwitcherCell{.name = "Preset switcher",
                                        .what = "This scene takes turns between several presets."};
inline constexpr HelpText kOutputCell{.name = "Picture",
                                      .what = "What draws this scene, in place of a preset."};
inline constexpr HelpText kStateCell{
    .name = "State",
    .what = "LIVE is on screen now. Ready can go live at once. Preparing is still loading."};

// The Scene pane.
inline constexpr HelpText kGoLive{.name = "Go Live",
                                  .what = "Puts this scene on the screen now.",
                                  .next = "Return does it too, in the Scenes list."};
inline constexpr HelpText kScenePosition{.name = "Position",
                                         .what = "Where this scene is in the list."};
inline constexpr HelpText kSceneName{
    .name = "Name",
    .what = "What the scene is called in the list. Type to change it."};
inline constexpr HelpText kSceneCc{
    .name = "MIDI CC 20 value",
    .what = "A controller or Ableton sends this number on CC 20 to bring the scene up. "
            "Give each scene its own."};
inline constexpr HelpText kBeatHits{
    .name = "Add a hit on the clock's beats",
    .what = "Mixes a short sound into what this scene's picture hears, so it reacts harder. "
            "You never hear it. It needs a running MIDI clock."};
inline constexpr HelpText kBeatHitWhen{
    .name = "When",
    .what = "How often a hit comes: every beat, every second beat or every bar."};
inline constexpr HelpText kBeatHitSound{
    .name = "Sound",
    .what = "What the hit sounds like to the picture: a kick's bass, a snare's higher sounds, "
            "or everything."};
inline constexpr HelpText kBeatHitStrength{
    .name = "Strength",
    .what = "How hard each hit is. Higher makes the picture jump more."};

// The Setup pane.
inline constexpr HelpText kShowName{.name = "Performance name",
                                    .what = "What the show is called. Type to change it."};
inline constexpr HelpText kShowFile{.name = "Show file", .what = "Where the show is saved."};
inline constexpr HelpText kOutputWindow{
    .name = "Output window",
    .what = "Fills the display chosen below with only the visuals, while you edit on another.",
    .shortcut = "Cmd+Shift+F"};
inline constexpr HelpText kOutputDisplay{.name = "Display",
                                         .what =
                                             "Which screen or projector the output window fills."};
inline constexpr HelpText kMatchScreen{
    .name = "Match screen",
    .what = "On: the picture is the size of its screen, up to 1,920 wide. "
            "Off: you set a size, saved with the show."};
inline constexpr HelpText kCanvasPreset{
    .name = "Size",
    .what = "Common picture sizes. HD suits most screens and projectors."};
inline constexpr HelpText kCanvasWidth{
    .name = "Width",
    .what = "The picture's width in pixels. More is sharper, and harder work for the Mac."};
inline constexpr HelpText kCanvasHeight{
    .name = "Height",
    .what = "The picture's height in pixels. More is sharper, and harder work for the Mac."};
inline constexpr HelpText kGpuTime{.name = "Live scene",
                                   .what = "How long the graphics chip takes to draw one picture. "
                                           "Under 16.7 ms, it can move smoothly."};
inline constexpr HelpText kAudioDevice{.name = "Audio input",
                                       .what =
                                           "The microphone or sound input the picture listens to."};
inline constexpr HelpText kAudioRefresh{.name = "Refresh",
                                        .what =
                                            "Looks for inputs again, after you've plugged one in."};
inline constexpr HelpText kAudioGain{
    .name = "Gain",
    .what = "Turns the incoming sound up for the picture. Raise it if things barely move."};
inline constexpr HelpText kAudioLevel{
    .name = "Level",
    .what = "How loud the incoming sound is now. If it stays flat, nothing is being heard.",
    .next = "Check the audio input in Setup."};
inline constexpr HelpText kTimelineOutput{
    .name = "Output",
    .what = "The speakers or sound output the timeline's music plays from."};
inline constexpr HelpText kMidiChannel{
    .name = "Channel",
    .what = "The MIDI channel that changes scenes. Match what your controller or Ableton sends."};
inline constexpr HelpText kMidiSources{.name = "MIDI sources",
                                       .what =
                                           "The controllers and apps Zebra can hear MIDI from."};
inline constexpr HelpText kMidiClock{
    .name = "MIDI clock",
    .what = "The beat another app sends over MIDI. LFOs, switchers and beat hits can follow it."};
inline constexpr HelpText kTextureFolder{
    .name = "Textures",
    .what = "Chooses the folder of pictures that some presets use. "
            "Without it, those parts are black."};

// The library's folders, in Setup and in the Library.
inline constexpr HelpText kBuiltInFolder{
    .name = "Built-in shaders",
    .what = "Shaders that come with Zebra. They're always listed."};
inline constexpr HelpText kRemoveFolder{
    .name = "Remove",
    .what = "Stops the library looking in this folder. The files stay put."};
inline constexpr HelpText kAddFolder{
    .name = "Add Folder",
    .what = "Picks a folder of presets, videos or shaders for the library."};

// The Library pane.
inline constexpr HelpText kSearch{.name = "Search",
                                  .what =
                                      "Type part of a name, maker or category to narrow the list."};
inline constexpr HelpText kTypeChip{
    .what = "Shows only this kind of file. Click others to see them too, or again to stop."};
inline constexpr HelpText kLibraryFilter{
    .name = "Show",
    .what = "Everything, only your favourites, what you used lately, or what this show uses."};
inline constexpr HelpText kHideBroken{.name = "Hide broken",
                                      .what = "Leaves out presets that failed to load."};
inline constexpr HelpText kGrid{
    .name = "Grid",
    .what = "On: tiles with moving previews, to browse by eye. Off: a list with more details."};
inline constexpr HelpText kResultCount{.name = "Results",
                                       .what = "How many files are listed, out of all found."};
inline constexpr HelpText kRescan{
    .name = "Rescan",
    .what = "Looks through your folders again, after files have changed."};
inline constexpr HelpText kIndexing{
    .name = "Indexing",
    .what = "Reading your folders. The number is how many files so far."};
inline constexpr HelpText kFolders{.name = "Folders",
                                   .what = "Chooses which folders the library looks in."};
inline constexpr HelpText kCategory{.what = "Shows only the files in here."};
inline constexpr HelpText kStar{.name = "Favourite",
                                .what = "Stars it, so you can find it again under Favourites."};
inline constexpr HelpText kStarColumn{.name = "Favourite",
                                      .what = "A filled star marks your favourites."};
inline constexpr HelpText kNameColumn{.name = "Name", .what = "What each file is called."};
inline constexpr HelpText kTypeColumn{.name = "Type", .what = "The kind of file."};
inline constexpr HelpText kDetailsColumn{.name = "Details", .what = "Facts about each file."};
inline constexpr HelpText kCategoryColumn{
    .name = "Category",
    .what = "The folders each file sits in, inside your library folder."};
inline constexpr HelpText kNotesColumn{
    .name = "Notes",
    .what = "Warnings: missing, broken, heavy to draw or missing textures."};

// The Nodes pane.
inline constexpr HelpText kNodeFilter{.name = "Filter",
                                      .what =
                                          "Type part of a name or type to see only those nodes."};
inline constexpr HelpText kNodeCount{.name = "Nodes",
                                     .what = "How many are listed, out of all in this scene."};
inline constexpr HelpText kNodeNameColumn{.name = "Name", .what = "What each node is called."};
inline constexpr HelpText kNodeTypeColumn{.name = "Type", .what = "What kind of node each is."};
inline constexpr HelpText kViewportColumn{
    .name = "Viewport",
    .what = "Whether what the node makes ends up in the picture."};

// The Status pane.
inline constexpr HelpText kFrameGraph{
    .name = "Frame interval",
    .what = "The time between one picture and the next. A low flat line is smooth; "
            "spikes are stutters."};
inline constexpr HelpText kSlowFrames{
    .name = "Frames over 25 ms",
    .what = "How many times since Zebra opened a picture came late enough to see."};
inline constexpr HelpText kHeldFrames{
    .name = "Held",
    .what = "How often the live picture stayed still because no new one was ready. "
            "Waiting means a scene was still loading."};
inline constexpr HelpText kPreWarm{
    .name = "Preparing presets",
    .what = "Loading the show's presets ahead of time, so scenes come up quickly."};
inline constexpr HelpText kLane{
    .name = "Lane",
    .what = "One of the workers that draws scenes: its jobs waiting, and the time the live scene "
            "takes on it."};
inline constexpr HelpText kPreviewInstances{
    .name = "Preview instances",
    .what = "Presets running only to show small moving previews. More means more work."};

// The status bar.
inline constexpr HelpText kLiveReadout{.name = "Live", .what = "The scene on the screen now."};
inline constexpr HelpText kMidiReadout{
    .name = "MIDI",
    .what =
        "The last control your MIDI gear sent. If it never changes, nothing is reaching Zebra."};
inline constexpr HelpText kRenderSize{.name = "Picture size",
                                      .what = "The picture's width and height in pixels.",
                                      .next = "Change it in Setup."};
inline constexpr HelpText kOutputReadout{.name = "Output",
                                         .what = "Whether the visuals are on the other screen."};
inline constexpr HelpText kWebPreview{.name = "Web preview",
                                      .what = "The live scene also shows in a web browser.",
                                      .next = "Turn it off in the View menu."};
inline constexpr HelpText kUnsaved{.name = "Unsaved changes",
                                   .what = "The show has changed since it was last saved.",
                                   .shortcut = "Cmd+S"};
inline constexpr HelpText kHelpReminder{.name = "Help",
                                        .what = "Hold Option for help, or press ? to keep it on."};
inline constexpr HelpText kNewestMessage{.name = "Newest message",
                                         .what = "Click to see all messages."};
inline constexpr HelpText kFocus{.name = "Focus",
                                 .what = "Hides every panel around the Graph.",
                                 .shortcut = "Cmd+0"};
inline constexpr HelpText kShowPanels{.name = "Show Panels",
                                      .what = "Brings back the panels that were open.",
                                      .shortcut = "Cmd+0"};

// The Timeline pane.
inline constexpr HelpText kPlay{.name = "Play",
                                .what = "Plays the timeline from where it is.",
                                .shortcut = "Space"};
inline constexpr HelpText kPause{.name = "Pause",
                                 .what = "Stops the timeline where it is.",
                                 .shortcut = "Space"};
inline constexpr HelpText kToStart{.name = "To start", .what = "Goes back to the beginning."};
inline constexpr HelpText kTime{.name = "Time", .what = "Where the timeline is now."};
inline constexpr HelpText kLoop{
    .name = "Loop",
    .what = "Plays one stretch over and over, at first the 8 seconds from where you are."};
inline constexpr HelpText kLoopRange{
    .name = "Loop range",
    .what = "Where the loop starts and ends, in seconds. Drag a number, or double-click to type."};
inline constexpr HelpText kAddAudio{
    .name = "Add Audio",
    .what = "Puts audio files at the playhead, on the selected clip's track or on new tracks."};
inline constexpr HelpText kAddTrack{.name = "Add Track",
                                    .what = "Adds an empty track for more sound."};
inline constexpr HelpText kAddCue{
    .name = "Add Cue",
    .what = "Marks the playhead so the timeline changes to the selected scene there.",
    .next = "Or drag a scene from the Scenes list onto the cue row."};
inline constexpr HelpText kRuler{
    .name = "Ruler",
    .what = "Click or drag to move the playhead, the line that shows where you are.",
    .next = "Pinch, or scroll with Cmd held, to zoom."};
inline constexpr HelpText kTrackName{.name = "Track name",
                                     .what = "Type to rename the track.",
                                     .next = "Right-click beside it to delete the track."};
inline constexpr HelpText kMute{.name = "Mute",
                                .what =
                                    "Silences this track, both for your ears and for the picture."};
inline constexpr HelpText kSolo{.name = "Solo", .what = "Plays only the tracks that have Solo on."};
inline constexpr HelpText kInMix{
    .name = "Mix",
    .what = "You hear this track, and it's in the render.",
    .next = "Click to make it drive the picture only, without being heard."};
inline constexpr HelpText kVisualsOnly{
    .name = "Mix",
    .what = "Not heard or rendered. An Audio In following just this track still hears it.",
    .next = "Click to put it back in the mix."};
inline constexpr HelpText kTrackVolume{.name = "Volume",
                                       .what = "How loud this track plays. At 1 it's as recorded."};
inline constexpr HelpText kLanes{
    .name = "Tracks",
    .what = "Where the sound sits in time. Drop audio files on a track, or below for a new one.",
    .next = "Right-click to choose a file."};
inline constexpr HelpText kCues{.name = "Scene cues",
                                .what =
                                    "Each cue changes to its scene when the timeline reaches it.",
                                .next = "Drop a scene here, or right-click to add one."};
inline constexpr HelpText kCue{
    .name = "Scene cue",
    .what = "Changes to this scene when the timeline gets here.",
    .next = "Drag to move it (hold Cmd not to snap). Right-click to change or delete it."};


// The panes' right-click menus.
inline constexpr HelpText kRevealPreset{.name = "Reveal Preset in Finder",
                                        .what = "Shows the preset's file in a Finder window."};
inline constexpr HelpText kUseInScene{.name = "Use in Selected Scene",
                                      .what = "Makes the selected scene draw this preset."};
inline constexpr HelpText kAddAsScene{.name = "Add as New Scene",
                                      .what = "Adds a scene that draws this preset."};
inline constexpr HelpText kAddToGraph{.name = "Add to the Open Scene",
                                      .what = "Adds it to the selected scene's Graph."};
inline constexpr HelpText kRevealFile{.name = "Reveal in Finder",
                                      .what = "Shows the file in a Finder window."};
inline constexpr HelpText kChangeCueScene{.what = "Makes this cue change to this scene."};
inline constexpr HelpText kNewCueScene{.what = "Adds a cue here that changes to this scene."};
inline constexpr HelpText kDeleteCue{.name = "Delete Cue",
                                     .what = "Takes the cue out. Cmd+Z brings it back."};
inline constexpr HelpText kDeleteTrack{
    .name = "Delete Track",
    .what = "Takes the track and its clips out. Cmd+Z brings them back."};
inline constexpr HelpText kAddFileHere{.name = "Add Audio File",
                                       .what = "Puts audio files here, where you clicked."};
inline constexpr HelpText kClipGain{.name = "Gain",
                                    .what = "How loud this clip plays. At 1 it's as recorded."};
inline constexpr HelpText kDeleteClip{
    .name = "Delete Clip",
    .what = "Takes the clip off the track, and leaves the file on your Mac.",
    .shortcut = "Delete"};

// The options in the panes' open lists.
inline constexpr HelpText kEveryBeat{.name = "Every beat", .what = "A hit on every beat."};
inline constexpr HelpText kEveryTwoBeats{.name = "Every 2 beats",
                                         .what = "A hit on every second beat."};
inline constexpr HelpText kEveryBar{.name = "Every bar",
                                    .what = "One hit at the start of each bar."};
inline constexpr HelpText kKickHit{.name = "Kick",
                                   .what = "Like a kick drum: whatever follows the bass jumps."};
inline constexpr HelpText kSnareHit{
    .name = "Snare",
    .what = "Like a snare drum: whatever follows the middle and high sounds jumps."};
inline constexpr HelpText kBurstHit{.name = "Burst",
                                    .what = "Everything that follows the sound jumps at once."};
inline constexpr HelpText kShowEverything{.name = "Everything",
                                          .what = "Lists every file in your folders."};
inline constexpr HelpText kShowFavourites{.name = "Favourites",
                                          .what = "Lists only the files you've starred."};
inline constexpr HelpText kShowRecent{.name = "Recently used",
                                      .what = "Lists what you've used lately."};
inline constexpr HelpText kShowInShow{.name = "In this show",
                                      .what = "Lists only what this show uses."};
inline constexpr HelpText kDefaultInput{.name = "System default",
                                        .what = "Listens to whatever input the Mac is set to."};
inline constexpr HelpText kDefaultOutput{.name = "System default",
                                         .what =
                                             "Plays through whatever output the Mac is set to."};
inline constexpr HelpText kInputDevice{.what = "The picture listens to this input."};
inline constexpr HelpText kOutputDevice{.what = "The timeline's music plays through this."};
inline constexpr HelpText kDisplayOption{.what = "The output window fills this screen."};

} // namespace gv::app::help
