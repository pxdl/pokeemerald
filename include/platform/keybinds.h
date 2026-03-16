#ifndef GUARD_PLATFORM_KEYBINDS_H
#define GUARD_PLATFORM_KEYBINDS_H

#include <SDL2/SDL.h>
#include <stdbool.h>
#include <stdint.h>

enum BindAction {
    BIND_A_BUTTON,
    BIND_B_BUTTON,
    BIND_START,
    BIND_SELECT,
    BIND_L_BUTTON,
    BIND_R_BUTTON,
    BIND_DPAD_UP,
    BIND_DPAD_DOWN,
    BIND_DPAD_LEFT,
    BIND_DPAD_RIGHT,
    BIND_SPEED_TOGGLE,
    BIND_SAVE_STATE,
    BIND_LOAD_STATE,
    BIND_SLOT_PREV,
    BIND_SLOT_NEXT,
    BIND_SCREENSHOT,
    BIND_SOFT_RESET,
    BIND_PAUSE,
    BIND_FULLSCREEN,
    BIND_FILTER_TOGGLE,
    BIND_VOLUME_UP,
    BIND_VOLUME_DOWN,
    BIND_VSYNC_TOGGLE,
    BIND_COUNT
};

struct KeyBind {
    SDL_Keycode key;
    uint16_t mod; // KMOD_CTRL, KMOD_ALT, KMOD_SHIFT (simplified)
};

extern struct KeyBind gKeyBinds[BIND_COUNT];

const char *Keybinds_GetActionName(enum BindAction action);
void Keybinds_SetDefaults(void);
void Keybinds_LoadConfig(const char *path);
void Keybinds_SaveConfig(const char *path);
bool Keybinds_MatchEvent(const SDL_KeyboardEvent *ev, enum BindAction action);
bool Keybinds_MatchKeyUp(const SDL_KeyboardEvent *ev, enum BindAction action);

#endif
