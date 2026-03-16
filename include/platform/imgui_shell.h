#ifndef GUARD_PLATFORM_IMGUI_SHELL_H
#define GUARD_PLATFORM_IMGUI_SHELL_H

#include <stdbool.h>
#include <SDL2/SDL.h>

#ifdef __cplusplus
extern "C" {
#endif

bool ImGuiShell_Init(SDL_Window *window, SDL_Renderer *renderer);
void ImGuiShell_Shutdown(void);
void ImGuiShell_OnRendererDestroying(void);
void ImGuiShell_OnRendererCreated(SDL_Renderer *newRenderer);
void ImGuiShell_ProcessEvent(const SDL_Event *event);
bool ImGuiShell_WantsKeyboard(void);
bool ImGuiShell_WantsMouse(void);
void ImGuiShell_BeginFrame(void);
void ImGuiShell_EndFrame(void);
void ImGuiShell_Toggle(void);
bool ImGuiShell_IsVisible(void);
void ImGuiShell_RecordFrameTime(double dt);

#ifdef __cplusplus
}
#endif

#endif
