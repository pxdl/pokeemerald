#ifndef GUARD_PLATFORM_MACOS_MENU_H
#define GUARD_PLATFORM_MACOS_MENU_H

// Called from main() after SDL init to install the native macOS menu bar.
void Platform_InstallMenuBar(void);

// Accessors for menu actions to read/write shared state in sdl2.c
void Platform_RequestSoftReset(void);
void Platform_RequestQuit(void);
void Platform_SetScale(int scale);
void Platform_ToggleFullscreen(void);
void Platform_ToggleFilter(void);
void Platform_TogglePause(void);
void Platform_SetSpeed(double speed);
void Platform_SetVolume(float vol);
void Platform_TakeScreenshot(void);
void Platform_ToggleMute(void);

void Platform_ToggleDebugUI(void);
void Platform_ToggleWidescreen(void);
int Platform_IsWidescreen(void);

// Getters for menu state sync
int Platform_GetScale(void);
int Platform_IsFullscreen(void);
int Platform_IsFilterLinear(void);
int Platform_IsPaused(void);
double Platform_GetSpeed(void);
float Platform_GetVolume(void);
int Platform_IsMuted(void);
int Platform_IsVsyncEnabled(void);
void Platform_ToggleVsync(void);

#endif
