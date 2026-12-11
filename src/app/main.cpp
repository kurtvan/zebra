// Zebra's entry point: the smoke run's scratch folder, logging, SDL, the editor window and its GL
// context, ImGui, then the App's frame loop until the window closes. The App itself is App.hpp.

#include "app/App.hpp"
#include "app/AppOptions.hpp"
#include "app/Shell.hpp"
#include "app/macos/Menu.hpp"
#include "app/macos/Window.hpp"
#include "app_info.hpp"
#include "common/log.hpp"
#include "common/paths.hpp"
#include "common/Profiler.hpp"

#include <SDL.h>
#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl2.h>

#include <OpenGL/gl3.h>

#include <filesystem>
#include <string>

#include <unistd.h>

namespace {

using gv::app::AppOptions;
using gv::app::kLogCategory;

/// Smoke runs never touch the real settings, library, thumbnails or logs: they get a scratch
/// folder. Returns the folder made for this run (to remove at the end), or nothing if
/// --smoke-home names one or this isn't a smoke run.
auto UseSmokeScratchFolder(const AppOptions& options) -> std::filesystem::path
{
    if (!options.smoke)
        return {};

    std::filesystem::path made;
    std::filesystem::path root = options.smokeHome;
    if (root.empty())
    {
        const std::string name = "zebra-smoke-" + std::to_string(getpid());
        made = std::filesystem::temp_directory_path() / name;
        root = made;
    }

    gv::paths::UseScratchRoot(root);
    return made;
}

void RemoveSmokeScratchFolder(const std::filesystem::path& folder)
{
    if (folder.empty())
        return;

    std::error_code error;
    std::filesystem::remove_all(folder, error);
}

/// --smoke-settings: starts the smoke run from a copy of the given settings file.
void CopySmokeSettings(const AppOptions& options)
{
    if (options.smokeSettings.empty())
        return;

    const auto copy = gv::paths::ApplicationSupportDir() / "settings.json";
    std::error_code error;
    const bool copied = std::filesystem::copy_file(
        options.smokeSettings, copy, std::filesystem::copy_options::overwrite_existing, error);
    if (!copied)
    {
        GV_LOG_ERROR(kLogCategory, "smoke: could not copy the settings %s: %s",
                     options.smokeSettings.c_str(), error.message().c_str());
    }
}

void StartLogging(const AppOptions& options)
{
    // Before anything creates Zebra's folders, so the old ones are copied across on the first
    // launch.
    const std::string migration = gv::paths::MigrateLegacyFolders();
    gv::log::Init(gv::paths::LogsDir());
    GV_LOG_INFO(kLogCategory, "%s %s starting", gv::app_info::kName, gv::app_info::kVersion);
    if (!migration.empty())
        GV_LOG_INFO(kLogCategory, "%s", migration.c_str());

    if (!options.smoke)
        return;

    const auto home = gv::paths::ApplicationSupportDir().parent_path().parent_path();
    GV_LOG_INFO(kLogCategory, "smoke: settings, library, thumbnails and logs in %s", home.c_str());
    CopySmokeSettings(options);
}

/// The editor window, asking for a GL 4.1 core context. Hidden in smoke runs.
auto CreateEditorWindow(const AppOptions& options) -> SDL_Window*
{
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

    const Uint32 hidden = options.smoke ? SDL_WINDOW_HIDDEN : 0;
    const Uint32 flags =
        SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI | hidden;
    return SDL_CreateWindow(gv::app_info::kName, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                            1600, 1000, flags);
}

void StartEditorContext(SDL_Window* window, SDL_GLContext context)
{
    SDL_GL_MakeCurrent(window, context);
    gv::app::StartPinchCapture(window);
    SDL_GL_SetSwapInterval(1);
    GV_LOG_INFO(kLogCategory, "OpenGL %s, renderer %s", glGetString(GL_VERSION),
                glGetString(GL_RENDERER));
}

void StartImGui(SDL_Window* window, SDL_GLContext context, const AppOptions& options)
{
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable | ImGuiConfigFlags_NavEnableKeyboard;

    // v2: the M4 editor layout (the M2 shell's saved layout doesn't have its panels).
    static const std::string iniPath =
        (gv::paths::ApplicationSupportDir() / "layout-v2.ini").string();
    io.IniFilename = options.smoke ? nullptr : iniPath.c_str();

    gv::app::Shell::ApplyTheme();
    gv::app::InstallMenus();
    ImGui_ImplSDL2_InitForOpenGL(window, context);
    ImGui_ImplOpenGL3_Init("#version 410 core");
}

void StopImGuiAndSdl(SDL_Window* window, SDL_GLContext context)
{
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
    SDL_GL_DeleteContext(context);
    SDL_DestroyWindow(window);
    SDL_Quit();
}

/// This frame's window events, for ImGui and then the App.
void TakeEvents(gv::app::App& app, bool& running)
{
    GV_ZONE("Editor: events");
    SDL_Event event;

    while (SDL_PollEvent(&event))
    {
        ImGui_ImplSDL2_ProcessEvent(&event);
        app.ReactToEvent(event, running);
    }
}

/// Frames until the window closes or the smoke run ends. Returns the exit status: a smoke run
/// says whether it passed.
auto RunFrames(gv::app::App& app, const AppOptions& options) -> int
{
    gv::app::Shell shell;
    gv::profiler::NameThisThread("Editor (main thread)");
    bool running = true;

    for (int frame = 0; running; ++frame)
    {
        GV_ZONE("Editor: frame");
        TakeEvents(app, running);

        if (!app.Frame(shell, frame))
            running = false;
    }

    if (!options.smoke)
        return 0;

    return app.SmokeSucceeded() ? 0 : 2;
}

auto RunApp(SDL_Window* window, SDL_GLContext context, const AppOptions& options) -> int
{
    gv::app::App app(window, context, options);
    const bool started = app.Initialize();
    const int status = started ? RunFrames(app, options) : 1;

    app.Shutdown();
    return status;
}

} // namespace

int main(int argc, char* argv[])
{
    const auto options = gv::app::ParseOptions(argc, argv);
    const auto smokeScratch = UseSmokeScratchFolder(options);
    StartLogging(options);

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_TIMER) != 0)
    {
        GV_LOG_ERROR(kLogCategory, "SDL_Init failed: %s", SDL_GetError());
        return 1;
    }

    SDL_Window* window = CreateEditorWindow(options);
    SDL_GLContext context = window != nullptr ? SDL_GL_CreateContext(window) : nullptr;
    if (context == nullptr)
    {
        GV_LOG_ERROR(kLogCategory, "could not create the editor window: %s", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    StartEditorContext(window, context);
    StartImGui(window, context, options);
    const int status = RunApp(window, context, options);
    StopImGuiAndSdl(window, context);

    GV_LOG_INFO(kLogCategory, "exited (status %d)", status);
    RemoveSmokeScratchFolder(smokeScratch);
    return status;
}
