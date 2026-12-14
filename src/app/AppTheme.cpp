// The App's theme.json, next to settings.json: written from the default theme when missing, read
// at startup, read again within a second of being saved, and opened or reset from the View menu.

#include "app/App.hpp"

#include "app/ThemeJson.hpp"
#include "app/macos/FileDialog.hpp"
#include "common/log.hpp"
#include "common/paths.hpp"

#include <fstream>
#include <sstream>

namespace gv::app {

namespace {

constexpr const char* kThemeLog = "theme";
constexpr int kThemeCheckFrames = 15; //!< About four looks a second at 60 fps.

auto ReadText(const std::filesystem::path& file) -> std::string
{
    std::ifstream in(file);
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
}

auto WriteText(const std::filesystem::path& file, const std::string& text) -> bool
{
    std::ofstream out(file, std::ios::trunc);
    out << text;
    return static_cast<bool>(out);
}

/// One line for the Messages pane about `problems`: the first, and how many more the log has.
auto ProblemsMessage(const std::vector<std::string>& problems) -> std::string
{
    std::string message = "theme.json: " + problems.front();
    if (problems.size() > 1)
        message += " (and " + std::to_string(problems.size() - 1) + " more in the log)";

    return message + ".";
}

} // namespace

void App::LoadTheme()
{
    m_themeFile = paths::ApplicationSupportDir() / "theme.json";

    const bool missing = !std::filesystem::exists(m_themeFile);
    if (missing && !WriteText(m_themeFile, WriteTheme(Theme{})))
        GV_LOG_WARN(kThemeLog, "could not write %s", m_themeFile.c_str());

    UseThemeFile();
    m_themeWatcher.Poll({m_themeFile}); // from now on, a save is a change
}

void App::ReloadThemeWhenChanged(int frame)
{
    if (frame % kThemeCheckFrames != 0)
        return;

    const bool saved = !m_themeWatcher.Poll({m_themeFile}).empty();
    if (!saved)
        return;

    GV_LOG_INFO(kThemeLog, "reloading %s", m_themeFile.c_str());
    UseThemeFile();
}

void App::UseThemeFile()
{
    std::vector<std::string> problems;
    UseTheme(ReadTheme(ReadText(m_themeFile), problems));
    Shell::ApplyTheme();

    for (const std::string& problem : problems)
        GV_LOG_WARN(kThemeLog, "theme.json: %s", problem.c_str());

    if (!problems.empty())
        AddMessage(ProblemsMessage(problems));
}

void App::OpenThemeFile()
{
    if (!std::filesystem::exists(m_themeFile))
        WriteText(m_themeFile, WriteTheme(Theme{}));

    OpenWithDefaultApp(m_themeFile);
}

void App::ResetTheme()
{
    const auto backup =
        std::filesystem::path(m_themeFile).replace_filename("theme-before-reset.json");
    std::error_code error;
    std::filesystem::copy_file(m_themeFile, backup,
                               std::filesystem::copy_options::overwrite_existing, error);

    if (!WriteText(m_themeFile, WriteTheme(Theme{})))
    {
        AddMessage("Couldn't reset the theme: " + m_themeFile.string() + " can't be written.");
        return;
    }

    UseTheme(Theme{});
    Shell::ApplyTheme();
    AddMessage("Reset the theme. The old one is in " + backup.string() + ".");
}

} // namespace gv::app
