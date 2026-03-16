#ifdef PLATFORM_SDL2
#include "global.h"
#include "sprite.h"
#include "platform/debug_sprites.h"

int DebugSprites_GetCount(void)
{
    return MAX_SPRITES + 1;
}

void DebugSprites_GetInfo(int index, struct DebugSpriteInfo *out)
{
    if (index < 0 || index > MAX_SPRITES)
    {
        out->inUse = false;
        return;
    }

    struct Sprite *spr = &gSprites[index];
    out->inUse      = spr->inUse;
    out->invisible  = spr->invisible;
    out->hFlip      = spr->hFlip;
    out->vFlip      = spr->vFlip;
    out->mosaic     = spr->oam.mosaic;
    out->x          = spr->x + spr->x2;
    out->y          = spr->y + spr->y2;
    out->tileNum    = spr->oam.tileNum;
    out->paletteNum = spr->oam.paletteNum;
    out->priority   = spr->oam.priority;
    out->shape      = spr->oam.shape;
    out->size       = spr->oam.size;
    out->bpp        = spr->oam.bpp;
    out->affineMode = spr->oam.affineMode;
}

#endif // PLATFORM_SDL2
