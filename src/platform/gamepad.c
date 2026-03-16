#ifdef PLATFORM_SDL2
#include <string.h>
#include "platform/gamepad.h"
#include "global.h"
#include "gba/defines.h"

static SDL_GameController *sController = NULL;
static SDL_JoystickID sJoystickID = -1;
static float sDeadzone = 0.25f;

// Axis/button state for visualization
static float sAxisLX, sAxisLY, sAxisRX, sAxisRY;
static float sTriggerL, sTriggerR;
static uint32_t sButtonMask;

void Gamepad_Init(void)
{
    // Open first available controller
    for (int i = 0; i < SDL_NumJoysticks(); i++)
    {
        if (SDL_IsGameController(i))
        {
            sController = SDL_GameControllerOpen(i);
            if (sController)
            {
                sJoystickID = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(sController));
                printf("Gamepad connected: %s\n", SDL_GameControllerName(sController));
                break;
            }
        }
    }
}

void Gamepad_Shutdown(void)
{
    if (sController)
    {
        SDL_GameControllerClose(sController);
        sController = NULL;
        sJoystickID = -1;
    }
}

void Gamepad_HandleEvent(const SDL_Event *event)
{
    switch (event->type)
    {
    case SDL_CONTROLLERDEVICEADDED:
        if (!sController)
        {
            sController = SDL_GameControllerOpen(event->cdevice.which);
            if (sController)
            {
                sJoystickID = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(sController));
                printf("Gamepad connected: %s\n", SDL_GameControllerName(sController));
            }
        }
        break;
    case SDL_CONTROLLERDEVICEREMOVED:
        if (sController && event->cdevice.which == sJoystickID)
        {
            printf("Gamepad disconnected: %s\n", SDL_GameControllerName(sController));
            SDL_GameControllerClose(sController);
            sController = NULL;
            sJoystickID = -1;
        }
        break;
    }
}

static float ApplyDeadzone(float val)
{
    if (val > -sDeadzone && val < sDeadzone)
        return 0.0f;
    // Remap remaining range to 0..1
    if (val > 0)
        return (val - sDeadzone) / (1.0f - sDeadzone);
    else
        return (val + sDeadzone) / (1.0f - sDeadzone);
}

uint16_t Gamepad_GetKeys(void)
{
    if (!sController)
        return 0;

    uint16_t keys = 0;

    // Buttons
    if (SDL_GameControllerGetButton(sController, SDL_CONTROLLER_BUTTON_A))
        keys |= A_BUTTON;
    if (SDL_GameControllerGetButton(sController, SDL_CONTROLLER_BUTTON_X))
        keys |= B_BUTTON;
    if (SDL_GameControllerGetButton(sController, SDL_CONTROLLER_BUTTON_START))
        keys |= START_BUTTON;
    if (SDL_GameControllerGetButton(sController, SDL_CONTROLLER_BUTTON_BACK))
        keys |= SELECT_BUTTON;
    if (SDL_GameControllerGetButton(sController, SDL_CONTROLLER_BUTTON_LEFTSHOULDER))
        keys |= L_BUTTON;
    if (SDL_GameControllerGetButton(sController, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER))
        keys |= R_BUTTON;
    if (SDL_GameControllerGetButton(sController, SDL_CONTROLLER_BUTTON_DPAD_UP))
        keys |= DPAD_UP;
    if (SDL_GameControllerGetButton(sController, SDL_CONTROLLER_BUTTON_DPAD_DOWN))
        keys |= DPAD_DOWN;
    if (SDL_GameControllerGetButton(sController, SDL_CONTROLLER_BUTTON_DPAD_LEFT))
        keys |= DPAD_LEFT;
    if (SDL_GameControllerGetButton(sController, SDL_CONTROLLER_BUTTON_DPAD_RIGHT))
        keys |= DPAD_RIGHT;

    // Left stick → D-pad
    float lx = (float)SDL_GameControllerGetAxis(sController, SDL_CONTROLLER_AXIS_LEFTX) / 32767.0f;
    float ly = (float)SDL_GameControllerGetAxis(sController, SDL_CONTROLLER_AXIS_LEFTY) / 32767.0f;

    sAxisLX = lx;
    sAxisLY = ly;

    lx = ApplyDeadzone(lx);
    ly = ApplyDeadzone(ly);

    if (lx < -0.5f) keys |= DPAD_LEFT;
    if (lx >  0.5f) keys |= DPAD_RIGHT;
    if (ly < -0.5f) keys |= DPAD_UP;
    if (ly >  0.5f) keys |= DPAD_DOWN;

    return keys;
}

void Gamepad_UpdateVisualization(void)
{
    if (!sController)
        return;

    sAxisRX = (float)SDL_GameControllerGetAxis(sController, SDL_CONTROLLER_AXIS_RIGHTX) / 32767.0f;
    sAxisRY = (float)SDL_GameControllerGetAxis(sController, SDL_CONTROLLER_AXIS_RIGHTY) / 32767.0f;
    sTriggerL = (float)SDL_GameControllerGetAxis(sController, SDL_CONTROLLER_AXIS_TRIGGERLEFT) / 32767.0f;
    sTriggerR = (float)SDL_GameControllerGetAxis(sController, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) / 32767.0f;

    sButtonMask = 0;
    for (int i = 0; i < SDL_CONTROLLER_BUTTON_MAX; i++)
    {
        if (SDL_GameControllerGetButton(sController, (SDL_GameControllerButton)i))
            sButtonMask |= (1u << i);
    }
}

bool Gamepad_IsConnected(void) { return sController != NULL; }
const char *Gamepad_GetName(void) { return sController ? SDL_GameControllerName(sController) : "None"; }
float Gamepad_GetAxisLX(void) { return sAxisLX; }
float Gamepad_GetAxisLY(void) { return sAxisLY; }
float Gamepad_GetAxisRX(void) { return sAxisRX; }
float Gamepad_GetAxisRY(void) { return sAxisRY; }
float Gamepad_GetTriggerL(void) { return sTriggerL; }
float Gamepad_GetTriggerR(void) { return sTriggerR; }
uint32_t Gamepad_GetButtonMask(void) { return sButtonMask; }
float Gamepad_GetDeadzone(void) { return sDeadzone; }
void Gamepad_SetDeadzone(float dz) { sDeadzone = dz; }

#endif // PLATFORM_SDL2
