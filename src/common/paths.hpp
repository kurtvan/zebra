#pragma once

#include <filesystem>
#include <string>

namespace gv::paths {

/// Puts the settings and logs folders under `root` instead of ~/Library, for smoke runs: ApplicationSupportDir()
/// becomes <root>/Application Support/<app name>/ and LogsDir() <root>/Logs/<app name>/. Empty: ~/Library again.
/// Call it before anything asks for those folders.
void UseScratchRoot(const std::filesystem::path& root);

/// The folder holding the files shipped with the app (fonts/): the executable's folder, or
/// Contents/Resources once the app is a .app bundle.
auto ResourcesDir() -> std::filesystem::path;

/// The font shipped with the app, Fira Mono: a Text node's while it has none of its own.
auto BundledFont() -> std::filesystem::path;

/// The ISF shaders shipped with the app: shaders/ in ResourcesDir(). The library lists them as a
/// read-only folder; a build without them simply lists nothing there.
auto BuiltInShadersDir() -> std::filesystem::path;

/// ~/Library/Application Support/<app name>/ (created if missing).
auto ApplicationSupportDir() -> std::filesystem::path;

/// ~/Library/Logs/<app name>/ (created if missing).
auto LogsDir() -> std::filesystem::path;

/// Copies the settings and logs folders from the app's old name (Govtech Visualizer) to Zebra's, once: only
/// a folder whose old copy exists and whose new one doesn't. The old folders are never deleted. Call it before
/// ApplicationSupportDir() or LogsDir(), which create the new folders. Returns one line for the log saying what
/// was copied or what failed, or an empty string when there was nothing to do.
auto MigrateLegacyFolders() -> std::string;

} // namespace gv::paths
