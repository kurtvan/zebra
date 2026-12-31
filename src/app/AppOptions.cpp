// Reads the command line into AppOptions: two tables, the flags that stand alone and the flags
// that take a value. The flags themselves are documented in AppOptions.hpp.

#include "app/AppOptions.hpp"

#include <cstdlib>
#include <map>

namespace gv::app {

namespace {

using SetOption = void (*)(AppOptions&, const char* value);

const std::map<std::string, bool AppOptions::*> kSwitches = {
    {"--smoke", &AppOptions::smoke},
    {"--smoke-crash", &AppOptions::smokeCrash},
    {"--smoke-recover", &AppOptions::smokeRecover},
    {"--smoke-random", &AppOptions::smokeRandom},
    {"--smoke-edits", &AppOptions::smokeEdits},
    {"--smoke-focus", &AppOptions::smokeFocus},
    {"--smoke-no-editor", &AppOptions::smokeNoEditor},
    {"--smoke-library", &AppOptions::smokeLibrary},
    {"--smoke-vsync", &AppOptions::smokeVsync},
    {"--smoke-output", &AppOptions::smokeOutput},
    {"--smoke-output-unplug", &AppOptions::smokeOutputUnplug},
    {"--smoke-audio", &AppOptions::smokeAudio},
    {"--smoke-live-preview", &AppOptions::smokeLivePreview},
};

const std::map<std::string, SetOption> kValueFlags = {
    {"--performance", [](AppOptions& o, const char* v) { o.performance = v; }},
    {"--smoke-seconds", [](AppOptions& o, const char* v) { o.smokeSeconds = std::atof(v); }},
    {"--smoke-cut-every", [](AppOptions& o, const char* v) { o.smokeCutSeconds = std::atof(v); }},
    {"--smoke-snapshots", [](AppOptions& o, const char* v) { o.smokeSnapshots = v; }},
    {"--smoke-editor-snapshot", [](AppOptions& o, const char* v) { o.smokeEditorSnapshot = v; }},
    {"--smoke-editor-snapshot-at",
     [](AppOptions& o, const char* v) { o.smokeEditorSnapshotAt = std::atof(v); }},
    {"--smoke-editor-busy",
     [](AppOptions& o, const char* v) { o.smokeEditorBusyMs = std::atof(v); }},
    {"--smoke-menu-open", [](AppOptions& o, const char* v) { o.smokeMenuSeconds = std::atof(v); }},
    {"--smoke-report-every",
     [](AppOptions& o, const char* v) { o.smokeReportSeconds = std::atof(v); }},
    {"--smoke-layer", [](AppOptions& o, const char* v) { o.smokeLayer = v; }},
    {"--smoke-hold-input", [](AppOptions& o, const char* v) { o.smokeHoldInput = std::atoi(v); }},
    {"--smoke-editor-view", [](AppOptions& o, const char* v) { o.smokeEditorView = v; }},
    {"--smoke-clicks", [](AppOptions& o, const char* v) { o.smokeClicks = v; }},
    {"--smoke-help", [](AppOptions& o, const char* v) { o.smokeHelp = v; }},
    {"--smoke-home", [](AppOptions& o, const char* v) { o.smokeHome = v; }},
    {"--smoke-settings", [](AppOptions& o, const char* v) { o.smokeSettings = v; }},
    {"--smoke-render", [](AppOptions& o, const char* v) { o.smokeRender = v; }},
    {"--smoke-render-seconds",
     [](AppOptions& o, const char* v) { o.smokeRenderSeconds = std::atof(v); }},
    {"--smoke-render-fps", [](AppOptions& o, const char* v) { o.smokeRenderFps = std::atoi(v); }},
    {"--smoke-export-web", [](AppOptions& o, const char* v) { o.smokeExportWeb = v; }},
    {"--perf-trace", [](AppOptions& o, const char* v) { o.perfTrace = v; }},
    {"--perf-trace-seconds",
     [](AppOptions& o, const char* v) { o.perfTraceSeconds = std::atof(v); }},
    {"--perf-metrics", [](AppOptions& o, const char* v) { o.perfMetrics = v; }},
    {"--perf-log-every", [](AppOptions& o, const char* v) { o.perfLogSeconds = std::atof(v); }},
};

auto IsShowFile(const std::string& arg) -> bool
{
    return arg.size() > 5 && arg.substr(arg.size() - 5) == ".json";
}

} // namespace

auto ParseOptions(int argc, char* argv[]) -> AppOptions
{
    AppOptions options;
    for (int i = 1; i < argc; ++i)
    {
        const std::string arg = argv[i];
        const bool hasValue = i + 1 < argc;

        const auto valueFlag = kValueFlags.find(arg);
        if (valueFlag != kValueFlags.end() && hasValue)
        {
            valueFlag->second(options, argv[++i]);
            continue;
        }

        const auto switchFlag = kSwitches.find(arg);
        if (switchFlag != kSwitches.end())
        {
            options.*(switchFlag->second) = true;
            continue;
        }

        if (IsShowFile(arg))
            options.performance = arg; // also accept a bare performance path
    }
    return options;
}

} // namespace gv::app
