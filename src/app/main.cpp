// Zebra's entry point: the smoke run's scratch folder, logging, SDL, the editor window and its GL
// context, ImGui, then the App's frame loop until the window closes.

#include "app/App.hpp"
#include "app/AppOptions.hpp"
#include "app/Shell.hpp"
#include "app/macos/Menu.hpp"
#include "app_info.hpp"
#include "common/log.hpp"
#include "common/paths.hpp"

#include <SDL.h>
#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl2.h>

#include <OpenGL/gl3.h>

#include <filesystem>
#include <string>

#include <unistd.h>

namespace {

constexpr const char* kLogCategory = "app";

} // namespace

int main(int argc, char* argv[])
{
    const auto options = gv::app::ParseOptions(argc, argv);

    // Smoke runs never touch the real settings, library, thumbnails or logs: they get a scratch folder.
    std::filesystem::path smokeScratch; //!< One made for this run, removed at the end.
    if (options.smoke)
    {
        std::filesystem::path root = options.smokeHome;
        if (root.empty())
            root = smokeScratch = std::filesystem::temp_directory_path() / ("zebra-smoke-" + std::to_string(getpid()));
        gv::paths::UseScratchRoot(root);
    }

    // Before anything creates Zebra's folders, so the old ones are copied across on the first launch.
    const std::string migration = gv::paths::MigrateLegacyFolders();
    gv::log::Init(gv::paths::LogsDir());
    GV_LOG_INFO(kLogCategory, "%s %s starting", gv::app_info::kName, gv::app_info::kVersion);
    if (!migration.empty())
        GV_LOG_INFO(kLogCategory, "%s", migration.c_str());
    if (options.smoke)
    {
        GV_LOG_INFO(kLogCategory, "smoke: settings, library, thumbnails and logs in %s", gv::paths::ApplicationSupportDir().parent_path().parent_path().c_str());
        std::error_code error;
        if (!options.smokeSettings.empty() &&
            !std::filesystem::copy_file(options.smokeSettings, gv::paths::ApplicationSupportDir() / "settings.json",
                                        std::filesystem::copy_options::overwrite_existing, error))
            GV_LOG_ERROR(kLogCategory, "smoke: could not copy the settings %s: %s", options.smokeSettings.c_str(), error.message().c_str());
    }

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_TIMER) != 0)
    {
        GV_LOG_ERROR(kLogCategory, "SDL_Init failed: %s", SDL_GetError());
        return 1;
    }

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

    const Uint32 windowFlags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI | (options.smoke ? SDL_WINDOW_HIDDEN : 0);
    SDL_Window* window = SDL_CreateWindow(gv::app_info::kName, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1600, 1000, windowFlags);
    SDL_GLContext context = window != nullptr ? SDL_GL_CreateContext(window) : nullptr;
    if (context == nullptr)
    {
        GV_LOG_ERROR(kLogCategory, "could not create the editor window: %s", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    SDL_GL_MakeCurrent(window, context);
    gv::app::StartPinchCapture(window);
    SDL_GL_SetSwapInterval(1);
    GV_LOG_INFO(kLogCategory, "OpenGL %s, renderer %s", glGetString(GL_VERSION), glGetString(GL_RENDERER));

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable | ImGuiConfigFlags_NavEnableKeyboard;
    // v2: the M4 editor layout (the M2 shell's saved layout doesn't have its panels).
    static const std::string iniPath = (gv::paths::ApplicationSupportDir() / "layout-v2.ini").string();
    io.IniFilename = options.smoke ? nullptr : iniPath.c_str();
    gv::app::Shell::ApplyTheme();
    gv::app::InstallMenus();
    ImGui_ImplSDL2_InitForOpenGL(window, context);
    ImGui_ImplOpenGL3_Init("#version 410 core");

    int status = 0;
    {
        gv::app::App app(window, context, options);
        if (!app.Initialize())
        {
            status = 1;
        }
        else
        {
            gv::app::Shell shell;
            bool running = true;
            for (int frame = 0; running; ++frame)
            {
                SDL_Event event;
                while (SDL_PollEvent(&event))
                {
                    ImGui_ImplSDL2_ProcessEvent(&event);
                    app.HandleEvent(event, running);
                }
                if (!app.Frame(shell, frame))
                {
                    running = false;
                }
            }
            if (options.smoke)
            {
                status = app.SmokeSucceeded() ? 0 : 2;
            }
        }
        app.Shutdown();
    }

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
    SDL_GL_DeleteContext(context);
    SDL_DestroyWindow(window);
    SDL_Quit();
    GV_LOG_INFO(kLogCategory, "exited (status %d)", status);
    if (!smokeScratch.empty())
    {
        std::error_code error;
        std::filesystem::remove_all(smokeScratch, error);
    }
    return status;
}
