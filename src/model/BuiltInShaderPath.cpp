// See BuiltInShaderPath.hpp.

#include "model/BuiltInShaderPath.hpp"

#include <string_view>
#include <system_error>

namespace gv::model {

namespace {

constexpr std::string_view kBuiltInPrefix = "builtin:";

/// Whether `file` is where a Zebra keeps its own shaders: src/shaders in a build folder,
/// Contents/Resources/shaders in a Zebra.app. A user's own missing shader must not match.
auto IsInsideSomeZebra(const std::filesystem::path& file) -> bool
{
    const auto folder = file.parent_path();
    const auto holder = folder.parent_path().filename();

    return folder.filename() == "shaders" && (holder == "src" || holder == "Resources");
}

} // namespace

auto ShaderPathToSave(const std::filesystem::path& file, const std::filesystem::path& builtInFolder)
    -> std::string
{
    const bool isBuiltIn =
        file.lexically_normal().parent_path() == builtInFolder.lexically_normal();
    if (!isBuiltIn)
        return file.string();

    return std::string(kBuiltInPrefix) + file.filename().string();
}

auto FindSavedShader(const std::string& saved, const std::filesystem::path& builtInFolder)
    -> std::filesystem::path
{
    if (saved.starts_with(kBuiltInPrefix))
    {
        const std::filesystem::path name = saved.substr(kBuiltInPrefix.size());
        return builtInFolder / name.filename();
    }

    const std::filesystem::path file = saved;
    std::error_code error;
    if (!IsInsideSomeZebra(file) || std::filesystem::exists(file, error))
        return file;

    const auto shipped = builtInFolder / file.filename();
    return std::filesystem::exists(shipped, error) ? shipped : file;
}

} // namespace gv::model
