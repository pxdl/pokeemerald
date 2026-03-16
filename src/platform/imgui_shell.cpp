#include "imgui.h"
#include "backends/imgui_impl_sdl2.h"
#include "backends/imgui_impl_sdlrenderer2.h"

#include <SDL2/SDL.h>

extern "C" {
#include "platform/imgui_shell.h"
#include "platform/debug_ui.h"
}

// Forward declare debug UI draw functions (defined in debug_ui.cpp)
void DebugUI_DrawAll(void);
void DebugUI_Init(void);
void DebugUI_SetRenderer(SDL_Renderer *renderer);

static bool sVisible = false;
static SDL_Window *sWindow = nullptr;
static SDL_Renderer *sRenderer = nullptr;

// Frame timing circular buffer
static constexpr int kFrameHistorySize = 300; // 5 seconds at 60fps
static float sFrameTimes[kFrameHistorySize] = {};
static int sFrameTimeIndex = 0;
static bool sFrameTimeFull = false;

extern "C" bool ImGuiShell_Init(SDL_Window *window, SDL_Renderer *renderer)
{
    sWindow = window;
    sRenderer = renderer;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    // Disable imgui.ini persistence (we don't need layout saves)
    io.IniFilename = nullptr;

    ImGui::StyleColorsDark();
    ImGuiStyle &style = ImGui::GetStyle();
    style.Alpha = 0.92f;
    style.WindowRounding = 4.0f;
    style.FrameRounding = 2.0f;

    ImGui_ImplSDL2_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer2_Init(renderer);

    // Handle Retina/HiDPI
    int drawW, drawH, winW, winH;
    SDL_GetRendererOutputSize(renderer, &drawW, &drawH);
    SDL_GetWindowSize(window, &winW, &winH);
    float scale = (winW > 0) ? (float)drawW / (float)winW : 1.0f;
    io.DisplayFramebufferScale = ImVec2(scale, scale);

    // Load font at scaled size for Retina
    float fontSize = 13.0f * scale;
    io.Fonts->AddFontDefault();
    if (scale > 1.0f)
    {
        ImFontConfig cfg;
        cfg.SizePixels = fontSize;
        cfg.OversampleH = 1;
        cfg.OversampleV = 1;
        io.Fonts->AddFontDefault(&cfg);
    }

    DebugUI_Init();
    DebugUI_SetRenderer(renderer);

    return true;
}

extern "C" void ImGuiShell_Shutdown(void)
{
    ImGui_ImplSDLRenderer2_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
}

extern "C" void ImGuiShell_OnRendererDestroying(void)
{
    // Must be called while the old renderer is still valid,
    // so the font texture (owned by the renderer) gets freed properly.
    ImGui_ImplSDLRenderer2_Shutdown();
}

extern "C" void ImGuiShell_OnRendererCreated(SDL_Renderer *newRenderer)
{
    sRenderer = newRenderer;
    ImGui_ImplSDLRenderer2_Init(newRenderer);
    DebugUI_SetRenderer(newRenderer);
}

extern "C" void ImGuiShell_ProcessEvent(const SDL_Event *event)
{
    if (!sVisible)
        return;

    // SDL_RenderSetLogicalSize maps mouse coords to logical space (240x160).
    // ImGui expects real window coordinates. Undo the transform for mouse events.
    int logW = 0, logH = 0;
    if (sRenderer)
        SDL_RenderGetLogicalSize(sRenderer, &logW, &logH);

    if (logW > 0 && logH > 0 && sWindow)
    {
        int winW, winH;
        SDL_GetWindowSize(sWindow, &winW, &winH);

        float scaleX = (float)winW / (float)logW;
        float scaleY = (float)winH / (float)logH;
        float scale = (scaleX < scaleY) ? scaleX : scaleY;
        float offsetX = ((float)winW - (float)logW * scale) * 0.5f;
        float offsetY = ((float)winH - (float)logH * scale) * 0.5f;

        SDL_Event ev = *event;
        switch (ev.type)
        {
        case SDL_MOUSEMOTION:
            ev.motion.x = (Sint32)((float)ev.motion.x * scale + offsetX);
            ev.motion.y = (Sint32)((float)ev.motion.y * scale + offsetY);
            ImGui_ImplSDL2_ProcessEvent(&ev);
            return;
        case SDL_MOUSEBUTTONDOWN:
        case SDL_MOUSEBUTTONUP:
            ev.button.x = (Sint32)((float)ev.button.x * scale + offsetX);
            ev.button.y = (Sint32)((float)ev.button.y * scale + offsetY);
            ImGui_ImplSDL2_ProcessEvent(&ev);
            return;
        }
    }

    ImGui_ImplSDL2_ProcessEvent(event);
}

extern "C" bool ImGuiShell_WantsKeyboard(void)
{
    if (!sVisible)
        return false;
    return ImGui::GetIO().WantCaptureKeyboard;
}

extern "C" bool ImGuiShell_WantsMouse(void)
{
    if (!sVisible)
        return false;
    return ImGui::GetIO().WantCaptureMouse;
}

extern "C" void ImGuiShell_BeginFrame(void)
{
    ImGui_ImplSDLRenderer2_NewFrame();
    ImGui_ImplSDL2_NewFrame();
    ImGui::NewFrame();

    DebugUI_DrawAll();
}

extern "C" void ImGuiShell_EndFrame(void)
{
    ImGui::Render();
    ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(), sRenderer);
}

extern "C" void ImGuiShell_Toggle(void)
{
    sVisible = !sVisible;
}

extern "C" bool ImGuiShell_IsVisible(void)
{
    return sVisible;
}

extern "C" void ImGuiShell_RecordFrameTime(double dt)
{
    sFrameTimes[sFrameTimeIndex] = (float)(dt * 1000.0); // convert to ms
    sFrameTimeIndex = (sFrameTimeIndex + 1) % kFrameHistorySize;
    if (sFrameTimeIndex == 0)
        sFrameTimeFull = true;
}

// Accessed by debug_ui.cpp
const float *ImGuiShell_GetFrameTimes(void) { return sFrameTimes; }
int ImGuiShell_GetFrameTimeIndex(void) { return sFrameTimeIndex; }
int ImGuiShell_GetFrameTimeCount(void) { return sFrameTimeFull ? kFrameHistorySize : sFrameTimeIndex; }
int ImGuiShell_GetFrameHistorySize(void) { return kFrameHistorySize; }
