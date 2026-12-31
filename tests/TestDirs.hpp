// The folders the tests read from. tests/CMakeLists.txt includes this in every test file.
// Their values are in the generated TestDirs.cpp alone: a full path on the compile line would
// keep the compiler cache from sharing test files between worktrees.
#pragma once

namespace gv::test {
extern const char* const kFixturesDir;       //!< tests/fixtures
extern const char* const kExamplesDir;       //!< examples/
extern const char* const kBuiltInShadersDir; //!< assets/shaders
extern const char* const kAppSourceDir;      //!< src/app, for tests that read the source
extern const char* const kWebBundleDir;      //!< the built web player and converter
} // namespace gv::test

#define GV_TEST_FIXTURES_DIR ::gv::test::kFixturesDir
#define GV_EXAMPLES_DIR ::gv::test::kExamplesDir
#define GV_BUILTIN_SHADERS_DIR ::gv::test::kBuiltInShadersDir
#define GV_APP_SOURCE_DIR ::gv::test::kAppSourceDir
#define GV_WEB_BUNDLE_DIR ::gv::test::kWebBundleDir
