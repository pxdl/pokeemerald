#ifdef PLATFORM_SDL2
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include "platform/keybinds.h"

struct KeyBind gKeyBinds[BIND_COUNT];

static const char *sActionNames[BIND_COUNT] = {
    [BIND_A_BUTTON]      = "A_BUTTON",
    [BIND_B_BUTTON]      = "B_BUTTON",
    [BIND_START]         = "START",
    [BIND_SELECT]        = "SELECT",
    [BIND_L_BUTTON]      = "L_BUTTON",
    [BIND_R_BUTTON]      = "R_BUTTON",
    [BIND_DPAD_UP]       = "DPAD_UP",
    [BIND_DPAD_DOWN]     = "DPAD_DOWN",
    [BIND_DPAD_LEFT]     = "DPAD_LEFT",
    [BIND_DPAD_RIGHT]    = "DPAD_RIGHT",
    [BIND_SPEED_TOGGLE]  = "SPEED_TOGGLE",
    [BIND_SAVE_STATE]    = "SAVE_STATE",
    [BIND_LOAD_STATE]    = "LOAD_STATE",
    [BIND_SLOT_PREV]     = "SLOT_PREV",
    [BIND_SLOT_NEXT]     = "SLOT_NEXT",
    [BIND_SCREENSHOT]    = "SCREENSHOT",
    [BIND_SOFT_RESET]    = "SOFT_RESET",
    [BIND_PAUSE]         = "PAUSE",
    [BIND_FULLSCREEN]    = "FULLSCREEN",
    [BIND_FILTER_TOGGLE] = "FILTER_TOGGLE",
    [BIND_VOLUME_UP]     = "VOLUME_UP",
    [BIND_VOLUME_DOWN]   = "VOLUME_DOWN",
    [BIND_VSYNC_TOGGLE]  = "VSYNC_TOGGLE",
};

const char *Keybinds_GetActionName(enum BindAction action)
{
    if (action >= 0 && action < BIND_COUNT)
        return sActionNames[action];
    return "UNKNOWN";
}

void Keybinds_SetDefaults(void)
{
    gKeyBinds[BIND_A_BUTTON]      = (struct KeyBind){ SDLK_z,         0 };
    gKeyBinds[BIND_B_BUTTON]      = (struct KeyBind){ SDLK_x,         0 };
    gKeyBinds[BIND_START]         = (struct KeyBind){ SDLK_RETURN,     0 };
    gKeyBinds[BIND_SELECT]        = (struct KeyBind){ SDLK_BACKSLASH,  0 };
    gKeyBinds[BIND_L_BUTTON]      = (struct KeyBind){ SDLK_a,         0 };
    gKeyBinds[BIND_R_BUTTON]      = (struct KeyBind){ SDLK_s,         0 };
    gKeyBinds[BIND_DPAD_UP]       = (struct KeyBind){ SDLK_UP,        0 };
    gKeyBinds[BIND_DPAD_DOWN]     = (struct KeyBind){ SDLK_DOWN,      0 };
    gKeyBinds[BIND_DPAD_LEFT]     = (struct KeyBind){ SDLK_LEFT,      0 };
    gKeyBinds[BIND_DPAD_RIGHT]    = (struct KeyBind){ SDLK_RIGHT,     0 };
    gKeyBinds[BIND_SPEED_TOGGLE]  = (struct KeyBind){ SDLK_SPACE,     0 };
    gKeyBinds[BIND_SAVE_STATE]    = (struct KeyBind){ SDLK_F5,        0 };
    gKeyBinds[BIND_LOAD_STATE]    = (struct KeyBind){ SDLK_F8,        0 };
    gKeyBinds[BIND_SLOT_PREV]     = (struct KeyBind){ SDLK_F6,        0 };
    gKeyBinds[BIND_SLOT_NEXT]     = (struct KeyBind){ SDLK_F7,        0 };
    gKeyBinds[BIND_SCREENSHOT]    = (struct KeyBind){ SDLK_F12,       0 };
    gKeyBinds[BIND_SOFT_RESET]    = (struct KeyBind){ SDLK_r,         KMOD_CTRL };
    gKeyBinds[BIND_PAUSE]         = (struct KeyBind){ SDLK_p,         KMOD_CTRL };
    gKeyBinds[BIND_FULLSCREEN]    = (struct KeyBind){ SDLK_RETURN,    KMOD_ALT };
    gKeyBinds[BIND_FILTER_TOGGLE] = (struct KeyBind){ SDLK_F9,        0 };
    gKeyBinds[BIND_VOLUME_UP]     = (struct KeyBind){ SDLK_EQUALS,    0 };
    gKeyBinds[BIND_VOLUME_DOWN]   = (struct KeyBind){ SDLK_MINUS,     0 };
    gKeyBinds[BIND_VSYNC_TOGGLE]  = (struct KeyBind){ SDLK_F10,       0 };
}

// Parse modifier prefixes from a key string like "Ctrl+Shift+r"
// Returns pointer to the base key name (after last '+')
static const char *ParseModifiers(const char *str, uint16_t *outMod)
{
    *outMod = 0;
    const char *keyStart = str;
    const char *p = str;

    while (*p)
    {
        const char *plus = strchr(p, '+');
        if (!plus)
            break;

        // Extract modifier name
        size_t len = plus - p;
        if (len == 4 && strncasecmp(p, "Ctrl", 4) == 0)
            *outMod |= KMOD_CTRL;
        else if (len == 3 && strncasecmp(p, "Alt", 3) == 0)
            *outMod |= KMOD_ALT;
        else if (len == 5 && strncasecmp(p, "Shift", 5) == 0)
            *outMod |= KMOD_SHIFT;

        keyStart = plus + 1;
        p = plus + 1;
    }

    return keyStart;
}

void Keybinds_LoadConfig(const char *path)
{
    Keybinds_SetDefaults();

    FILE *f = fopen(path, "r");
    if (!f)
        return;

    char line[256];
    while (fgets(line, sizeof(line), f))
    {
        // Strip newline
        char *nl = strchr(line, '\n');
        if (nl) *nl = '\0';
        char *cr = strchr(line, '\r');
        if (cr) *cr = '\0';

        // Skip comments and blank lines
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '#' || *p == '\0')
            continue;

        // Parse "ACTION = KEY"
        char *eq = strchr(p, '=');
        if (!eq)
            continue;

        // Trim action name
        char *actionEnd = eq - 1;
        while (actionEnd > p && (*actionEnd == ' ' || *actionEnd == '\t'))
            actionEnd--;
        *(actionEnd + 1) = '\0';

        // Trim key value
        char *val = eq + 1;
        while (*val == ' ' || *val == '\t') val++;
        char *valEnd = val + strlen(val) - 1;
        while (valEnd > val && (*valEnd == ' ' || *valEnd == '\t'))
            valEnd--;
        *(valEnd + 1) = '\0';

        // Find matching action
        for (int i = 0; i < BIND_COUNT; i++)
        {
            if (strcasecmp(p, sActionNames[i]) == 0)
            {
                uint16_t mod;
                const char *keyName = ParseModifiers(val, &mod);
                SDL_Keycode kc = SDL_GetKeyFromName(keyName);
                if (kc != SDLK_UNKNOWN)
                {
                    gKeyBinds[i].key = kc;
                    gKeyBinds[i].mod = mod;
                }
                break;
            }
        }
    }

    fclose(f);
}

// Format a keybind as "Ctrl+Alt+KeyName"
static void FormatBind(const struct KeyBind *bind, char *buf, size_t bufSize)
{
    buf[0] = '\0';
    if (bind->mod & KMOD_CTRL)
        strncat(buf, "Ctrl+", bufSize - strlen(buf) - 1);
    if (bind->mod & KMOD_ALT)
        strncat(buf, "Alt+", bufSize - strlen(buf) - 1);
    if (bind->mod & KMOD_SHIFT)
        strncat(buf, "Shift+", bufSize - strlen(buf) - 1);

    const char *name = SDL_GetKeyName(bind->key);
    strncat(buf, name, bufSize - strlen(buf) - 1);
}

void Keybinds_SaveConfig(const char *path)
{
    FILE *f = fopen(path, "w");
    if (!f)
        return;

    fprintf(f, "# pokeemerald PC Port - Key Bindings\n");
    fprintf(f, "# Format: ACTION = SDL_KEYNAME\n");
    fprintf(f, "#\n");
    fprintf(f, "# Game Controls\n");

    for (int i = 0; i < BIND_COUNT; i++)
    {
        if (i == BIND_SPEED_TOGGLE)
            fprintf(f, "#\n# System\n");

        char keyStr[128];
        FormatBind(&gKeyBinds[i], keyStr, sizeof(keyStr));
        fprintf(f, "%s = %s\n", sActionNames[i], keyStr);
    }

    fclose(f);
}

// Check if a key event matches a bind (keydown with correct modifiers)
bool Keybinds_MatchEvent(const SDL_KeyboardEvent *ev, enum BindAction action)
{
    if (action < 0 || action >= BIND_COUNT)
        return false;

    const struct KeyBind *bind = &gKeyBinds[action];
    if (ev->keysym.sym != bind->key)
        return false;

    // Check required modifiers
    uint16_t requiredMod = bind->mod;
    uint16_t eventMod = ev->keysym.mod;

    if (requiredMod & KMOD_CTRL)
    {
        if (!(eventMod & (KMOD_LCTRL | KMOD_RCTRL)))
            return false;
    }
    else
    {
        if (eventMod & (KMOD_LCTRL | KMOD_RCTRL))
            return false;
    }

    if (requiredMod & KMOD_ALT)
    {
        if (!(eventMod & (KMOD_LALT | KMOD_RALT)))
            return false;
    }
    else
    {
        if (eventMod & (KMOD_LALT | KMOD_RALT))
            return false;
    }

    if (requiredMod & KMOD_SHIFT)
    {
        if (!(eventMod & (KMOD_LSHIFT | KMOD_RSHIFT)))
            return false;
    }
    else
    {
        if (eventMod & (KMOD_LSHIFT | KMOD_RSHIFT))
            return false;
    }

    return true;
}

// Simpler check for keyup — only match key, ignore modifiers
bool Keybinds_MatchKeyUp(const SDL_KeyboardEvent *ev, enum BindAction action)
{
    if (action < 0 || action >= BIND_COUNT)
        return false;
    return ev->keysym.sym == gKeyBinds[action].key;
}

#endif // PLATFORM_SDL2
