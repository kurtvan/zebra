#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace gv::app {

/// Native open panel for one file. `extensions` like {"json"}; empty allows any file.
auto ChooseFile(const std::string& title, const std::vector<std::string>& extensions) -> std::optional<std::filesystem::path>;

/// Native open panel for one or more files (empty if cancelled). `extensions` as for ChooseFile.
auto ChooseFiles(const std::string& title, const std::vector<std::string>& extensions) -> std::vector<std::filesystem::path>;

/// Native open panel for one folder.
auto ChooseFolder(const std::string& title) -> std::optional<std::filesystem::path>;

/// Native save panel. `defaultName` like "My Show.json"; the extension is enforced. It starts in
/// `folder` if that exists, else where macOS last saved.
auto ChooseSaveFile(const std::string& title,
                    const std::string& defaultName,
                    const std::string& extension,
                    const std::filesystem::path& folder = {})
    -> std::optional<std::filesystem::path>;

enum class SaveChoice
{
    Save,
    DontSave,
    Cancel
};

/// "Do you want to save the changes you made to <documentName>?" with Save / Don't Save / Cancel.
auto AskToSaveChanges(const std::string& documentName) -> SaveChoice;

/// An alert with one OK button, for something the artist mustn't miss.
void ShowAlert(const std::string& title, const std::string& message);

/// Shows the file in Finder.
void RevealInFinder(const std::filesystem::path& file);

/// Opens the file in the app the Mac opens its kind of file with.
void OpenWithDefaultApp(const std::filesystem::path& file);

/// Opens the web address in the user's default browser.
void OpenInBrowser(const std::string& address);

} // namespace gv::app
