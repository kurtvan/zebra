// The Windows side of the app's folders: settings under Roaming AppData, logs under Local AppData,
// and the resources next to the executable. There was never an older app name here, so migrating
// legacy folders does nothing.

#include "common/paths.hpp"

#include "app_info.hpp"

#include <windows.h>
#include <shlobj.h>
#include <objbase.h>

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

/// A known folder (Roaming or Local AppData), or the temp folder if it cannot be read.
auto KnownFolder(REFKNOWNFOLDERID id) -> std::filesystem::path
{
    PWSTR raw = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &raw)) && raw != nullptr)
    {
        const std::filesystem::path result(raw);
        CoTaskMemFree(raw);
        return result;
    }
    return std::filesystem::temp_directory_path();
}

} // namespace

void UseScratchRoot(const std::filesystem::path& root)
{
    g_scratchRoot = root;
}

auto ResourcesDir() -> std::filesystem::path
{
    std::wstring path(MAX_PATH, L'\0');
    DWORD length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    while (length == path.size())
    {
        path.resize(path.size() * 2);
        length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    }
    path.resize(length);
    return std::filesystem::path(path).parent_path();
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
    return EnsureDir(KnownFolder(FOLDERID_RoamingAppData) / app_info::kName);
}

auto LogsDir() -> std::filesystem::path
{
    if (!g_scratchRoot.empty())
        return EnsureDir(g_scratchRoot / "Logs" / app_info::kName);
    return EnsureDir(KnownFolder(FOLDERID_LocalAppData) / app_info::kName / "Logs");
}

auto MigrateLegacyFolders() -> std::string
{
    return {}; // There was never an older app name on Windows.
}

} // namespace gv::paths
