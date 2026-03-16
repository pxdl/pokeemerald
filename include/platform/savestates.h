#ifndef GUARD_PLATFORM_SAVESTATES_H
#define GUARD_PLATFORM_SAVESTATES_H

#define SAVESTATE_SLOT_COUNT 10

void Platform_SaveState(int slot);
void Platform_LoadState(int slot);
int Platform_GetSaveStateSlot(void);
void Platform_SetSaveStateSlot(int slot);

// Opaque buffer for preserving SDL state across section loads.
// Must be stack-allocated by the caller (NOT in a data section).
#define PLATFORM_STATE_BUF_SIZE 512
void Platform_SavePlatformState(void *buf);
void Platform_RestorePlatformState(const void *buf);

#endif
