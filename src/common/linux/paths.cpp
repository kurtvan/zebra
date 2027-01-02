// The Linux side of the app's folders: settings under the XDG config dir, logs under the XDG state
// dir, and the resources next to the executable. There was never an older app name here, so
// migrating legacy folders does nothing.

#include "common/paths.hpp"

#include "app_info.hpp"

#include <unistd.h>
#include <limits.h>

#include <cstdlib>
#include <filesystem>
#include <string>

namespace gv::paths {
namespace {

std::filesystem::path g_scratchRoot; //!< UseScratchRoot: in place of the real folders when set.

auto EnsureDir(const std::filesystem::path& dir) -> std::filesystem::path
{
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return dir;
}

/// The home folder, or the temp folder when it cannot be read.
auto HomeDir() -> std::filesystem::path
{
    const char* home = std::getenv("HOME");
    if (home != nullptr && *home != '\0')
        return std::filesystem::path(home);
    return std::filesystem::temp_directory_path();
}

/// An XDG base directory from its environment variable, or <home>/<fallback>.
auto XdgDir(const char* variable, const std::filesystem::path& fallback) -> std::filesystem::path
{
    const char* value = std::getenv(variable);
    if (value != nullptr && *value != '\0')
        return std::filesystem::path(value);
    return HomeDir() / fallback;
}

} // namespace

void UseScratchRoot(const std::filesystem::path& root)
{
    g_scratchRoot = root;
}

auto ResourcesDir() -> std::filesystem::path
{
    char path[PATH_MAX] = {};
    const ssize_t length = readlink("/proc/self/exe", path, sizeof(path) - 1);
    if (length <= 0)
        return std::filesystem::temp_directory_path();
    return std::filesystem::path(std::string(path, static_cast<size_t>(length))).parent_path();
}

auto BundledFont() -> std::filesystem::path
{
    return ResourcesDir() / "fonts" / "FiraMono-Regular.ttf";
}

auto BuiltInShadersDir() -> std::filesystem::path
{
    return ResourcesDir() / "shaders";
}

auto ApplicationSupportDir() -> std::filesystem::path
{
    if (!g_scratchRoot.empty())
        return EnsureDir(g_scratchRoot / "Application Support" / app_info::kName);
    // XDG folder names are lowercase by convention, so the app name goes lowercase here.
    return EnsureDir(XdgDir("XDG_CONFIG_HOME", ".config") / "zebra");
}

auto LogsDir() -> std::filesystem::path
{
    if (!g_scratchRoot.empty())
        return EnsureDir(g_scratchRoot / "Logs" / app_info::kName);
    return EnsureDir(XdgDir("XDG_STATE_HOME", ".local/state") / "zebra");
}

auto MigrateLegacyFolders() -> std::string
{
    return {}; // There was never an older app name on Linux.
}

} // namespace gv::paths
