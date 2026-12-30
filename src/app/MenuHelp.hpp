#pragma once

// What each item of the Mac menu bar says in its tooltip, in plain words. The menu bar is macOS's
// own, so Option can't point at it: macOS shows these on a hover (macos/Menu.mm).

#include "app/macos/Menu.hpp"

namespace gv::app::help {

/// What choosing `command` does.
constexpr auto DescribeMenuCommand(MenuCommand command) -> const char*
{
    switch (command)
    {
        case MenuCommand::New:
            return "Starts an empty show.";
        case MenuCommand::Open:
            return "Opens a show you've saved.";
        case MenuCommand::Save:
            return "Saves the show, with every change since the last save.";
        case MenuCommand::SaveAs:
            return "Saves the show under a new name or place, and carries on in that copy.";
        case MenuCommand::Reload:
            return "Throws away every change since the last save, without asking.";
        case MenuCommand::Undo:
            return "Takes back your last change to the show.";
        case MenuCommand::Redo:
            return "Makes the change you just took back again.";
        case MenuCommand::AddScene:
            return "Adds a scene after the selected one, starting with the same preset.";
        case MenuCommand::DuplicateScene:
            return "Copies the selected scene, so you can change it and keep the first.";
        case MenuCommand::DeleteScene:
            return "Takes the selected scene out of the show. Undo brings it back.";
        case MenuCommand::TriggerSelected:
            return "Puts the selected scene on the screen. Return does it too, in the Scenes list.";
        case MenuCommand::Fullscreen:
            return "Fills this screen with only the visuals. Esc brings the window back.";
        case MenuCommand::OutputWindow:
            return "Fills another screen with only the visuals. Choose which one in Setup.";
        case MenuCommand::ClearRecent:
            return "Empties this list. Your files stay where they are.";
        case MenuCommand::ToggleLeftPanes:
            return "Shows or hides the Scenes panel, to make room.";
        case MenuCommand::ToggleRightPanes:
            return "Shows or hides the Scene and Setup panels, to make room.";
        case MenuCommand::ToggleBottomPanes:
            return "Shows or hides the panels along the bottom, to make room.";
        case MenuCommand::EditorView:
            return "Shows the picture in the Graph's place, to drag placed pictures on it.";
        case MenuCommand::Graph3D:
            return "Shows the scene's nodes as 3D blocks, to look at. Choose again to edit them.";
        case MenuCommand::FocusMode:
            return "Hides every panel around the Graph. Choose again to bring them back.";
        case MenuCommand::RenderVideo:
            return "Saves the show's picture and sound as a video file.";
        case MenuCommand::RecordTrace:
            return "Notes for 10 seconds where the Mac's time goes, to help track down stutters.";
        case MenuCommand::OpenThemeFile:
            return "Opens the file that sets the window's colours, font and sizes.";
        case MenuCommand::ResetTheme:
            return "Puts the standard look back, and keeps a copy of yours.";
        case MenuCommand::ExportSceneForWeb:
            return "Saves the selected scene and its files in a folder, to play on a web page.";
        case MenuCommand::LivePreview:
            return "Shows the scene you're editing in a web browser, as you change it.";
        case MenuCommand::ExplainEverything:
            return "Explains whatever you point at, until you choose this again. Or hold Option.";
        case MenuCommand::LivePreviewOnNetwork:
            return "Lets phones and computers on your network open the web preview too.";
        case MenuCommand::OpenRecent:
            return "Opens a show you used lately.";
    }
    return "";
}

} // namespace gv::app::help
