// Smoke runs keep their settings and logs in a scratch folder (paths::UseScratchRoot), never in ~/Library.

#include "app_info.hpp"
#include "common/paths.hpp"

#include <catch2/catch_test_macros.hpp>

#include <unistd.h>

#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;

TEST_CASE("a scratch root holds the settings and logs folders, made on demand")
{
    const fs::path root = fs::temp_directory_path() / ("zebra-test-paths-" + std::to_string(getpid()));
    fs::remove_all(root);
    // A legacy folder in the real ~/Library must not be looked at: only the scratch root's.
    fs::create_directories(root / "Application Support" / gv::app_info::kLegacyName);
    std::ofstream(root / "Application Support" / gv::app_info::kLegacyName / "settings.json") << "{}";

    gv::paths::UseScratchRoot(root);
    CHECK(gv::paths::MigrateLegacyFolders().find(root.string()) != std::string::npos); // copied within the scratch root
    const fs::path support = gv::paths::ApplicationSupportDir();
    const fs::path logs = gv::paths::LogsDir();
    gv::paths::UseScratchRoot({});

    CHECK(support == root / "Application Support" / gv::app_info::kName);
    CHECK(logs == root / "Logs" / gv::app_info::kName);
    CHECK(fs::is_directory(support));
    CHECK(fs::is_directory(logs));
    CHECK(fs::exists(support / "settings.json"));
    fs::remove_all(root);
}
