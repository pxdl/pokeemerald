#ifndef GUARD_PLATFORM_DEBUG_SPRITES_H
#define GUARD_PLATFORM_DEBUG_SPRITES_H

#include <stdint.h>
#include <stdbool.h>

#define DEBUG_MAX_SPRITES 65

// Simplified sprite info for debug UI (C++-safe, no 'template' keyword)
struct DebugSpriteInfo {
    bool inUse;
    bool invisible;
    bool hFlip;
    bool vFlip;
    bool mosaic;
    int16_t x;
    int16_t y;
    uint16_t tileNum;
    uint8_t paletteNum;
    uint8_t priority;
    uint8_t shape;    // 0=square, 1=horiz, 2=vert
    uint8_t size;     // 0-3 (combined with shape gives pixel dims)
    uint8_t bpp;      // 0=4bpp, 1=8bpp
    uint8_t affineMode;
};

#ifdef __cplusplus
extern "C" {
#endif

int DebugSprites_GetCount(void);
void DebugSprites_GetInfo(int index, struct DebugSpriteInfo *out);

#ifdef __cplusplus
}
#endif

#endif
