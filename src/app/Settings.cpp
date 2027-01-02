// settings.json: reading it (tolerating missing, older or broken fields) and writing it atomically.
// See Settings.hpp.

#include "app/Settings.hpp"

#include "common/log.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdlib>
#include <fstream>

namespace gv::app {

using nlohmann::json;

namespace {

constexpr const char* kLogCategory = "settings";

/// Suggested locations, relative to the home folder, checked on first launch.
/// The first ones are where the author keeps the Cream of the Crop pack and projectM's texture pack.
constexpr const char* kLibraryCandidates[] = {
    "projects/visualizers/libprojectM-4.1.4/presets/milk",
    "Music/MilkDrop/presets",
};
constexpr const char* kTextureCandidates[] = {
    "projects/visualizers/milkdrop-textures/textures",
    "Music/MilkDrop/textures",
};

auto Home() -> std::filesystem::path
{
    const char* home = std::getenv("HOME");
    return home != nullptr ? std::filesystem::path(home) : std::filesystem::path();
}

template<typename T>
void Read(const json& root, const char* key, T& out)
{
    auto it = root.find(key);
    if (it == root.end())
    {
        return;
    }
    try
    {
        out = it->get<T>();
    }
    catch (const json::exception&)
    {
        GV_LOG_WARN(kLogCategory, "ignoring setting \"%s\": wrong type", key);
    }
}

} // namespace

auto Settings::Defaults() -> Settings
{
    Settings settings;
    const auto home = Home();
    std::error_code ec;
    for (const char* candidate : kLibraryCandidates)
    {
        if (std::filesystem::is_directory(home / candidate, ec))
        {
            settings.libraryFolders = {home / candidate};
            break;
        }
    }
    for (const char* candidate : kTextureCandidates)
    {
        if (std::filesystem::is_directory(home / candidate, ec))
        {
            settings.texturePaths.push_back(home / candidate);
            break;
        }
    }
    return settings;
}

namespace {

/// A list of paths saved as strings; missing or of the wrong type: empty.
auto ReadPaths(const json& root, const char* key) -> std::vector<std::filesystem::path>
{
    std::vector<std::string> strings;
    Read(root, key, strings);

    return {strings.begin(), strings.end()};
}

/// `paths` as a JSON array of strings.
auto PathsJson(const std::vector<std::filesystem::path>& paths) -> json
{
    json list = json::array();
    for (const auto& path : paths)
        list.push_back(path.string());

    return list;
}

/// The library folders; older settings had one preset folder, "libraryRoot".
auto ReadLibraryFolders(const json& root) -> std::vector<std::filesystem::path>
{
    if (root.contains("libraryFolders"))
        return ReadPaths(root, "libraryFolders");

    std::string libraryRoot;
    Read(root, "libraryRoot", libraryRoot);

    if (libraryRoot.empty())
        return {};

    return {libraryRoot};
}

/// The render dialog's last choices; missing (older settings): the defaults.
auto ReadRememberedRender(const json& root) -> RememberedRender
{
    RememberedRender render;
    const auto object = root.find("render");

    if (object == root.end() || !object->is_object())
        return render;

    std::string folder;
    Read(*object, "fps", render.fps);
    Read(*object, "codec", render.codec);
    Read(*object, "quality", render.quality);
    Read(*object, "folder", folder);
    render.folder = folder;

    return render;
}

auto RememberedRenderJson(const RememberedRender& render) -> json
{
    return {
        {"fps", render.fps},
        {"codec", render.codec},
        {"quality", render.quality},
        {"folder", render.folder.string()},
    };
}

auto ReadOutputDisplay(const json& root) -> RememberedDisplay
{
    const json saved = root.value("outputDisplay", json::object());

    RememberedDisplay display;
    Read(saved, "uuid", display.uuid);
    Read(saved, "name", display.name);
    Read(saved, "nameWasShared", display.nameWasShared);
    return display;
}

/// The settings in `root`; missing or invalid fields keep their defaults, and numbers are clamped.
auto SettingsFromJson(const json& root) -> Settings
{
    Settings settings;
    std::string lastPerformance;

    settings.libraryFolders = ReadLibraryFolders(root);
    settings.texturePaths = ReadPaths(root, "texturePaths");
    Read(root, "audioDevice", settings.audioDevice);
    Read(root, "audioOutput", settings.audioOutput);
    settings.outputDisplay = ReadOutputDisplay(root);
    Read(root, "gain", settings.gain);
    Read(root, "midiChannel", settings.midiChannel);
    Read(root, "namesOnly", settings.namesOnly);
    Read(root, "pictureDim", settings.pictureDim);
    Read(root, "miniMap", settings.miniMap);
    Read(root, "nodePreviews", settings.nodePreviews);
    // Not "graph3D": older files all hold that as false, the default then, not a choice.
    Read(root, "showsGraph3D", settings.graph3D);
    Read(root, "hidesSliders", settings.hidesSliders);
    Read(root, "knowsHelp", settings.knowsHelp);
    Read(root, "livePreviewOnNetwork", settings.livePreviewOnNetwork);
    Read(root, "lastPerformance", lastPerformance);
    settings.lastPerformance = lastPerformance;
    settings.recentPerformances = ReadPaths(root, "recentPerformances");
    settings.panes = PaneLayout::FromJson(root.value("panes", json()));
    settings.render = ReadRememberedRender(root);

    settings.gain = std::clamp(settings.gain, 0.0f, 16.0f);
    settings.midiChannel = std::clamp(settings.midiChannel, 0, 15);
    settings.pictureDim = std::clamp(settings.pictureDim, 0.0f, kMaxPictureDim);
    return settings;
}

/// Writes `root` to `file` through a temporary file, so a crash never leaves half a file. Returns
/// an error message, or empty on success.
auto WriteJsonAtomically(const json& root, const std::filesystem::path& file) -> std::string
{
    const auto temp = std::filesystem::path(file.string() + ".tmp");
    {
        std::ofstream out(temp, std::ios::trunc);
        if (!out)
            return "could not write " + temp.string();

        out << root.dump(2) << '\n';
    }

    std::error_code error;
    std::filesystem::rename(temp, file, error);

    if (error)
        return "could not replace " + file.string() + ": " + error.message();

    return {};
}

} // namespace

auto Settings::Load(const std::filesystem::path& file) -> Settings
{
    std::ifstream in(file);
    if (!in)
    {
        GV_LOG_INFO(kLogCategory, "no settings at %s yet; using defaults", file.c_str());
        return Defaults();
    }

    try
    {
        return SettingsFromJson(json::parse(in));
    }
    catch (const json::exception& error)
    {
        GV_LOG_WARN(kLogCategory, "settings file is invalid (%s); using defaults", error.what());
        return Defaults();
    }
}

auto Settings::Save(const std::filesystem::path& file) const -> std::string
{
    // "libraryRoot" is for older versions, which had one preset folder.
    const std::string libraryRoot =
        libraryFolders.empty() ? std::string() : libraryFolders.front().string();

    json root;
    root["libraryFolders"] = PathsJson(libraryFolders);
    root["libraryRoot"] = libraryRoot;
    root["texturePaths"] = PathsJson(texturePaths);
    root["audioDevice"] = audioDevice;
    root["audioOutput"] = audioOutput;
    root["outputDisplay"] = {{"uuid", outputDisplay.uuid},
                             {"name", outputDisplay.name},
                             {"nameWasShared", outputDisplay.nameWasShared}};
    root["gain"] = gain;
    root["midiChannel"] = midiChannel;
    root["namesOnly"] = namesOnly;
    root["pictureDim"] = pictureDim;
    root["miniMap"] = miniMap;
    root["nodePreviews"] = nodePreviews;
    root["showsGraph3D"] = graph3D;
    root["hidesSliders"] = hidesSliders;
    root["knowsHelp"] = knowsHelp;
    root["livePreviewOnNetwork"] = livePreviewOnNetwork;
    root["lastPerformance"] = lastPerformance.string();
    root["recentPerformances"] = PathsJson(recentPerformances);
    root["panes"] = panes.ToJson();
    root["render"] = RememberedRenderJson(render);

    return WriteJsonAtomically(root, file);
}

auto Settings::AddLibraryFolder(const std::filesystem::path& folder) -> bool
{
    const auto normal = folder.lexically_normal();
    if (normal.empty() || std::find(libraryFolders.begin(), libraryFolders.end(), normal) != libraryFolders.end())
        return false;
    libraryFolders.push_back(normal);
    return true;
}

auto Settings::RemoveLibraryFolder(const std::filesystem::path& folder) -> bool
{
    return std::erase(libraryFolders, folder) > 0;
}

} // namespace gv::app
