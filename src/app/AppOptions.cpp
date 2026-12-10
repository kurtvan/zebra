// Reads the command line into AppOptions. Unknown flags are ignored, and a bare path ending in
// .json is the show to open.

#include "app/AppOptions.hpp"

#include <cstdlib>

namespace gv::app {

auto ParseOptions(int argc, char* argv[]) -> AppOptions
{
    AppOptions options;
    for (int i = 1; i < argc; ++i)
    {
        const std::string arg = argv[i];
        const bool hasValue = i + 1 < argc;
        if (arg == "--performance" && hasValue)
            options.performance = argv[++i];
        else if (arg == "--smoke")
            options.smoke = true;
        else if (arg == "--smoke-seconds" && hasValue)
            options.smokeSeconds = std::atof(argv[++i]);
        else if (arg == "--smoke-snapshots" && hasValue)
            options.smokeSnapshots = argv[++i];
        else if (arg == "--smoke-editor-snapshot" && hasValue)
            options.smokeEditorSnapshot = argv[++i];
        else if (arg == "--smoke-editor-snapshot-at" && hasValue)
            options.smokeEditorSnapshotAt = std::atof(argv[++i]);
        else if (arg == "--smoke-crash")
            options.smokeCrash = true;
        else if (arg == "--smoke-recover")
            options.smokeRecover = true;
        else if (arg == "--smoke-random")
            options.smokeRandom = true;
        else if (arg == "--smoke-report-every" && hasValue)
            options.smokeReportSeconds = std::atof(argv[++i]);
        else if (arg == "--smoke-edits")
            options.smokeEdits = true;
        else if (arg == "--smoke-focus")
            options.smokeFocus = true;
        else if (arg == "--smoke-no-editor")
            options.smokeNoEditor = true;
        else if (arg == "--smoke-layer" && hasValue)
            options.smokeLayer = argv[++i];
        else if (arg == "--smoke-home" && hasValue)
            options.smokeHome = argv[++i];
        else if (arg == "--smoke-settings" && hasValue)
            options.smokeSettings = argv[++i];
        else if (arg == "--smoke-render" && hasValue)
            options.smokeRender = argv[++i];
        else if (arg == "--smoke-render-seconds" && hasValue)
            options.smokeRenderSeconds = std::atof(argv[++i]);
        else if (arg == "--smoke-render-fps" && hasValue)
            options.smokeRenderFps = std::atoi(argv[++i]);
        else if (arg == "--smoke-cut-every" && hasValue)
            options.smokeCutSeconds = std::atof(argv[++i]);
        else if (arg.size() > 5 && arg.substr(arg.size() - 5) == ".json")
            options.performance = arg; // also accept a bare performance path
    }
    return options;
}

} // namespace gv::app
