#define IMGUI_DEFINE_MATH_OPERATORS
#include <iostream>
#include <SDL.h>
#include <SDL_opengl.h>
#include "imgui.h"
#include "imgui_impl_sdl2.h"
#include "imgui_impl_opengl3.h"
#include "../ui/menu.h"
#include "../core/config_manager.h"
#include "../ui/font_data.h"
#include "../ui/loader_legacy_ui.h"
#include "../ui/loader_ui.h"
int main(int argc, char* argv[])
{
    // Initialize SDL2 Video Subsystem
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER | SDL_INIT_GAMECONTROLLER) != 0)
    {
        std::cerr << "Error: SDL_Init failed: " << SDL_GetError() << std::endl;
        return -1;
    }

    // Decide GL+GLSL versions
#if defined(__APPLE__)
    // GL 3.2 Core + GLSL 150
    const char* glsl_version = "#version 150";
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG); // Always required on Mac
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 2);
#else
    const char* glsl_version = "#version 130";
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
#endif

    // Double buffering & depth buffer
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);

    // Create window with graphics context
    SDL_WindowFlags window_flags = (SDL_WindowFlags)(SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    SDL_Window* window = SDL_CreateWindow("obsidian_css - Standalone ImGui Preview (Mac Test)", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1280, 800, window_flags);
    if (!window)
    {
        std::cerr << "Error: SDL_CreateWindow failed: " << SDL_GetError() << std::endl;
        return -1;
    }

    SDL_GLContext gl_context = SDL_GL_CreateContext(window);
    SDL_GL_MakeCurrent(window, gl_context);
    SDL_GL_SetSwapInterval(1); // Enable vsync

    // Setup Dear ImGui context
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO(); (void)io;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    // Setup ImGui SDL2 & OpenGL3 backends
    ImGui_ImplSDL2_InitForOpenGL(window, gl_context);
    ImGui_ImplOpenGL3_Init(glsl_version);

    // 1. Base Main Font (Museo 500 / GothamPro)
    ImFontConfig font_cfg;
    font_cfg.OversampleH = 2;
    font_cfg.OversampleV = 2;
    font_cfg.PixelSnapH = true;
    Menu::font_main = io.Fonts->AddFontFromFileTTF("scripts/fonts/Museo500.ttf", 14.0f, &font_cfg);
    if (!Menu::font_main)
        Menu::font_main = io.Fonts->AddFontFromFileTTF("scripts/fonts/GothamPro.ttf", 14.0f, &font_cfg);
    if (!Menu::font_main)
        Menu::font_main = io.Fonts->AddFontDefault();

    // 2. FontAwesome Icon Merge into Default Font
    ImFontConfig fa_cfg;
    fa_cfg.MergeMode = true;
    fa_cfg.PixelSnapH = true;
    fa_cfg.OversampleH = 2;
    fa_cfg.OversampleV = 2;
    static const ImWchar fa_ranges[] = { 0xf000, 0xf976, 0 };
    io.Fonts->AddFontFromFileTTF("scripts/fonts/FontAwesome.ttf", 13.0f, &fa_cfg, fa_ranges);

    // 3. Large Brand Header Font (Museo 900)
    ImFontConfig brand_cfg;
    brand_cfg.OversampleH = 2;
    brand_cfg.OversampleV = 2;
    brand_cfg.PixelSnapH = true;
    Menu::font_brand_title = io.Fonts->AddFontFromFileTTF("scripts/fonts/Museo900.ttf", 24.0f, &brand_cfg);

    // 4. Gamesense Vector Icon Font (AstriumTabs)
    ImFontConfig skeet_cfg;
    skeet_cfg.OversampleH = 2;
    skeet_cfg.OversampleV = 2;
    skeet_cfg.PixelSnapH = true;
    static const ImWchar skeet_ranges[] = { 0x0020, 0x00FF, 0 };
    Menu::font_skeet_icons = io.Fonts->AddFontFromFileTTF("scripts/fonts/AstriumTabs.ttf", 22.0f, &skeet_cfg, skeet_ranges);
    if (!Menu::font_skeet_icons)
        Menu::font_skeet_icons = io.Fonts->AddFontFromMemoryTTF((void*)assets_fonts_AstriumTabs_ttf, sizeof(assets_fonts_AstriumTabs_ttf), 22.0f, &skeet_cfg, skeet_ranges);

    // Setup Neverlose CS2 v4 theme & layout by default
    Menu::current_layout = Menu::LAYOUT_NEVERLOSE_V4;
    Menu::current_theme = Menu::THEME_NEVERLOSE_V4;
    Menu::SetupStyle();
    Menu::show_menu = true; // Open menu by default in preview mode
    if (sets) sets->menu.opened = true;

    bool use_obsidian_loader = true;
    ObsidianLoaderUI::show_loader = false;
    FatalityLoaderUI::show_loader = false;

    // Main Loop
    bool done = false;
    while (!done)
    {
        SDL_Event event;
        while (SDL_PollEvent(&event))
        {
            ImGui_ImplSDL2_ProcessEvent(&event);
            if (event.type == SDL_QUIT)
                done = true;
            if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_CLOSE && event.window.windowID == SDL_GetWindowID(window))
                done = true;
            if (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_ESCAPE && !Menu::show_menu && !ObsidianLoaderUI::show_loader && !FatalityLoaderUI::show_loader)
            {
                done = true;
            }
            if (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_F2)
            {
                if (use_obsidian_loader)
                    ObsidianLoaderUI::show_loader = !ObsidianLoaderUI::show_loader;
                else
                    FatalityLoaderUI::show_loader = !FatalityLoaderUI::show_loader;
            }
            if (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_F3)
            {
                use_obsidian_loader = !use_obsidian_loader;
                ObsidianLoaderUI::show_loader = use_obsidian_loader;
                FatalityLoaderUI::show_loader = !use_obsidian_loader;
            }
            if (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_INSERT)
            {
                Menu::show_menu = !Menu::show_menu;
                if (sets) sets->menu.opened = Menu::show_menu;
            }
        }

        // Auto-open Client UI when simulated launch finishes
        if (ObsidianLoaderUI::on_attached_open_menu)
        {
            Menu::show_menu = true;
            if (sets) sets->menu.opened = true;
            ObsidianLoaderUI::on_attached_open_menu = false;
        }

        // Start ImGui frame
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();

        // Render Background Preview Canvas (Obsidian matte slate + subtle grid)
        ImDrawList* bg_draw = ImGui::GetBackgroundDrawList();
        ImVec2 display_size = io.DisplaySize;

        bg_draw->AddRectFilledMultiColor(
            ImVec2(0, 0), display_size,
            IM_COL32(8, 11, 17, 255), IM_COL32(12, 17, 26, 255),
            IM_COL32(6, 8, 13, 255), IM_COL32(9, 13, 20, 255)
        );

        const float grid_step = 44.0f;
        const ImU32 grid_col = IM_COL32(56, 189, 248, 12);
        for (float x = 0.0f; x < display_size.x; x += grid_step)
            bg_draw->AddLine(ImVec2(x, 0.0f), ImVec2(x, display_size.y), grid_col, 1.0f);
        for (float y = 0.0f; y < display_size.y; y += grid_step)
            bg_draw->AddLine(ImVec2(0.0f, y), ImVec2(display_size.x, y), grid_col, 1.0f);

        // Top watermark bar
        bg_draw->AddRectFilled(ImVec2(16, 14), ImVec2(display_size.x - 16, 54), IM_COL32(13, 17, 24, 215), 8.0f);
        bg_draw->AddRect(ImVec2(16, 14), ImVec2(display_size.x - 16, 54), IM_COL32(35, 43, 59, 255), 8.0f);
        bg_draw->AddCircleFilled(ImVec2(32, 34), 4.0f, IM_COL32(56, 189, 248, 255));
        bg_draw->AddText(ImVec2(44, 26), IM_COL32(241, 245, 249, 255), "OBSIDIAN CS:S  //  NEVERLOSE CS2 v4 C++ PREVIEW");

        char fps_buf[192];
        snprintf(
            fps_buf, sizeof(fps_buf),
            "%.0f FPS  |  Loader: %s  |  [INSERT] Client UI  |  [F2] Loader UI  |  [F3] Switch Loader  |  [ESC] Quit",
            io.Framerate,
            use_obsidian_loader ? "Obsidian v4.0" : "Fatality Legacy"
        );
        ImVec2 hint_sz = ImGui::CalcTextSize(fps_buf);
        bg_draw->AddText(ImVec2(display_size.x - 32 - hint_sz.x, 26), IM_COL32(139, 149, 168, 255), fps_buf);

        // Render Loaders
        ObsidianLoaderUI::RenderLoader();
        FatalityLoaderUI::RenderLoader();

        // Render Main Menu UI
        Menu::Render();

        // Rendering
        ImGui::Render();
        glViewport(0, 0, (int)io.DisplaySize.x, (int)io.DisplaySize.y);
        glClearColor(0.06f, 0.06f, 0.08f, 1.00f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        SDL_GL_SwapWindow(window);
    }

    // Cleanup
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();

    SDL_GL_DeleteContext(gl_context);
    SDL_DestroyWindow(window);
    SDL_Quit();

    return 0;
}
