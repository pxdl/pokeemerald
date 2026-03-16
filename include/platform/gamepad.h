#ifndef GUARD_PLATFORM_GAMEPAD_H
#define GUARD_PLATFORM_GAMEPAD_H

#include <SDL2/SDL.h>
#include <stdint.h>
#include <stdbool.h>

void Gamepad_Init(void);
void Gamepad_Shutdown(void);
void Gamepad_HandleEvent(const SDL_Event *event);
uint16_t Gamepad_GetKeys(void);
void Gamepad_UpdateVisualization(void);

bool Gamepad_IsConnected(void);
const char *Gamepad_GetName(void);
float Gamepad_GetAxisLX(void);
float Gamepad_GetAxisLY(void);
float Gamepad_GetAxisRX(void);
float Gamepad_GetAxisRY(void);
float Gamepad_GetTriggerL(void);
float Gamepad_GetTriggerR(void);
uint32_t Gamepad_GetButtonMask(void);
float Gamepad_GetDeadzone(void);
void Gamepad_SetDeadzone(float dz);

#endif
