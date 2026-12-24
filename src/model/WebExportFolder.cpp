// Finishing a web export folder: converting its presets, copying the player in and writing
// embed.html, so the folder uploads as it is. See WebExportFolder.hpp.

#include "model/WebExportFolder.hpp"

#include "model/WebExport.hpp"

#include <cctype>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace gv::model {

namespace {

// embed.html. It uses the browser's own light or dark colours, so it needs none of its own. The
// preview plays from this folder ("./"); like the site, it needs the folder served over http.
constexpr const char* kEmbedPage = R"(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>{title}</title>
<style>
:root { color-scheme: light dark; font-family: system-ui, sans-serif; }
body { max-width: 60rem; margin: 2rem auto; padding: 0 1rem; line-height: 1.5; }
[data-zebra-scene] { aspect-ratio: 16 / 9; }
</style>
</head>
<body>
<h1>{title}</h1>
<p>To show this scene on a site, upload this whole folder next to the page and paste these two
lines where the scene should go:</p>
<pre><code>{snippet}</code></pre>
<p>The preview below plays when this folder is served over http (opening the file straight from
disk won't load it).</p>
<div data-zebra-scene="./"></div>
<script src="{player}" defer></script>
</body>
</html>
)";

void ReplaceAll(std::string& text, const std::string& from, const std::string& to)
{
    for (auto at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size()))
        text.replace(at, from.size(), to);
}

auto HasMilkExtension(const std::string& path) -> bool
{
    const auto extension = std::filesystem::path(path).extension().string();
    std::string lower;
    for (const char c : extension)
        lower += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return lower == ".milk";
}

/// `name` as one segment of a URL path: anything but letters, digits and -._~ is %-escaped, so a
/// folder named after a scene ("Late Night") still works in src="…".
auto EncodeUrlSegment(const std::string& name) -> std::string
{
    std::string encoded;
    for (const char c : name)
    {
        const auto byte = static_cast<unsigned char>(c);
        const bool isPlain = std::isalnum(byte) || c == '-' || c == '.' || c == '_' || c == '~';
        if (isPlain)
        {
            encoded += c;
            continue;
        }

        char escape[4];
        std::snprintf(escape, sizeof escape, "%%%02X", byte);
        encoded += escape;
    }
    return encoded;
}

/// `text` safe to put between HTML tags or in an attribute.
auto EscapeHtml(const std::string& text) -> std::string
{
    std::string escaped;
    for (const char c : text)
    {
        switch (c)
        {
            case '&':
                escaped += "&amp;";
                break;
            case '<':
                escaped += "&lt;";
                break;
            case '>':
                escaped += "&gt;";
                break;
            case '"':
                escaped += "&quot;";
                break;
            default:
                escaped += c;
        }
    }
    return escaped;
}

auto ReadWholeFile(const std::filesystem::path& file, std::string& text) -> bool
{
    std::ifstream stream(file, std::ios::binary);
    std::ostringstream contents;
    contents << stream.rdbuf();
    text = contents.str();
    return static_cast<bool>(stream);
}

auto WriteWholeFile(const std::filesystem::path& file, const std::string& text) -> bool
{
    std::ofstream stream(file, std::ios::binary | std::ios::trunc);
    stream << text;
    stream.flush();
    return static_cast<bool>(stream);
}

/// Converts one copied preset in `folder`. Returns why it failed, or an empty string.
auto ConvertPresetFile(const std::filesystem::path& folder,
                       const std::string& milkPath,
                       const ConvertPreset& convert) -> std::string
{
    const auto name = std::filesystem::path(milkPath).filename().string();
    std::string milkText;
    if (!ReadWholeFile(folder / milkPath, milkText))
        return "Could not read " + name + " to convert it for browsers.";

    // A JSON left by an earlier export would play the old preset after this one failed.
    std::error_code ignored;
    std::filesystem::remove(folder / PresetJsonPath(milkPath), ignored);

    const auto conversion = convert(milkText);
    if (!conversion.failure.empty())
        return "Browsers can't play the preset " + name + ": " + conversion.failure;

    if (!WriteWholeFile(folder / PresetJsonPath(milkPath), conversion.json))
        return "Could not write the browser copy of " + name + ".";
    return "";
}

void ConvertPresets(const WebExportPlan& plan,
                    const std::filesystem::path& folder,
                    const ConvertPreset& convert,
                    std::vector<std::string>& problems)
{
    const auto presets = ListPresetsToConvert(plan);
    if (presets.empty())
        return;

    if (!convert)
        return problems.push_back("This build of Zebra can't convert presets for browsers.");

    for (const auto& milkPath : presets)
    {
        const auto problem = ConvertPresetFile(folder, milkPath, convert);
        if (!problem.empty())
            problems.push_back(problem);
    }
}

/// Why the player couldn't be copied into `folder`, or an empty string.
auto CopyPlayerScript(const std::filesystem::path& script, const std::filesystem::path& folder)
    -> std::string
{
    // A build made without Node.js has no player to copy.
    if (script.empty() || !std::filesystem::is_regular_file(script))
        return "This build of Zebra has no web player to copy in (build it with Node.js "
               "installed).";

    std::error_code error;
    std::filesystem::copy_file(script, folder / kWebPlayerScriptName,
                               std::filesystem::copy_options::overwrite_existing, error);
    if (error)
        return "Could not copy the web player: " + error.message() + ".";
    return "";
}

} // namespace

auto ListPresetsToConvert(const WebExportPlan& plan) -> std::vector<std::string>
{
    std::vector<std::string> presets;
    for (const auto& copy : plan.copies)
        if (HasMilkExtension(copy.to))
            presets.push_back(copy.to);
    return presets;
}

auto PresetJsonPath(const std::string& milkPath) -> std::string
{
    return std::filesystem::path(milkPath).replace_extension(".json").string();
}

auto MakeEmbedSnippet(const std::string& folderName) -> std::string
{
    const auto folder = EncodeUrlSegment(folderName);
    return "<div data-zebra-scene=\"" + folder + "/\"></div>\n<script src=\"" + folder + "/" +
           kWebPlayerScriptName + "\" defer></script>";
}

auto MakeEmbedPage(const std::string& sceneName, const std::string& folderName) -> std::string
{
    std::string page = kEmbedPage;
    ReplaceAll(page, "{title}", EscapeHtml(sceneName));
    ReplaceAll(page, "{snippet}", EscapeHtml(MakeEmbedSnippet(folderName)));
    ReplaceAll(page, "{player}", kWebPlayerScriptName);
    return page;
}

auto FinishWebFolder(const WebExportPlan& plan,
                     const std::filesystem::path& folder,
                     const WebPlayerFiles& player) -> std::vector<std::string>
{
    std::vector<std::string> problems;
    ConvertPresets(plan, folder, player.convertPreset, problems);

    const auto playerProblem = CopyPlayerScript(player.playerScript, folder);
    if (!playerProblem.empty())
        problems.push_back(playerProblem);

    const std::string sceneName = plan.scene.value("name", std::string());
    const auto page = MakeEmbedPage(sceneName, folder.filename().string());
    if (!WriteWholeFile(folder / "embed.html", page))
        problems.push_back("Could not write embed.html.");

    return problems;
}

} // namespace gv::model
