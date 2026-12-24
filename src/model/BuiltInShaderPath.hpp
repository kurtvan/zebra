// How a show file refers to a shader shipped with the app. The app's folder moves (a build
// folder, /Applications), so these are saved as "builtin:<file name>", not as a full path. Used by
// the ISF shader node's JSON (nodes/IsfShaderNode.cpp).

#pragma once

#include <filesystem>
#include <string>

namespace gv::model {

/// What to save for the shader `file`: "builtin:<file name>" if it is in `builtInFolder`
/// (paths::BuiltInShadersDir()), else its path.
auto ShaderPathToSave(const std::filesystem::path& file, const std::filesystem::path& builtInFolder)
    -> std::string;

/// The shader file a show means by `saved`. Shows from before "builtin:" hold a full path into the
/// app they were made with: when that file is gone, this app's shader of the same name is used.
auto FindSavedShader(const std::string& saved, const std::filesystem::path& builtInFolder)
    -> std::filesystem::path;

} // namespace gv::model
