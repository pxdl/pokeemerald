#include "imgui.h"
#include "imgui_memory_editor.h"
#include <SDL2/SDL.h>
#include <cstdio>
#include <cstring>

extern "C" {
#include "platform/debug_ui.h"
#include "platform/keybinds.h"
#include "platform/gamepad.h"
#include "platform/macos_menu.h"
#include "platform/savestates.h"
#include "platform/debug_sprites.h"
#include "gba/defines.h"

// GBA memory arrays (defined in bios.c)
extern unsigned char REG_BASE[];
extern unsigned char PLTT[];
extern unsigned char VRAM_[];
extern unsigned char OAM[];
extern unsigned char FLASH_BASE[];
}

// Frame timing data from imgui_shell.cpp
extern const float *ImGuiShell_GetFrameTimes(void);
extern int ImGuiShell_GetFrameTimeIndex(void);
extern int ImGuiShell_GetFrameTimeCount(void);
extern int ImGuiShell_GetFrameHistorySize(void);

// Window visibility toggles
static bool sShowFrameTiming = true;
static bool sShowKeyBindings = false;
static bool sShowController = false;
static bool sShowMemoryViewer = false;
static bool sShowSpriteViewer = false;
static bool sShowPaletteViewer = false;
static bool sShowDemoWindow = false;

// Key rebinding state
static bool sIsRebinding = false;
static int sRebindAction = -1;

// Memory viewer state
static MemoryEditor sMemEdit;
static int sMemRegion = 0;
static bool sMemWritable = false;

// Sprite tile preview
static SDL_Renderer *sRenderer = nullptr;

// GBA OAM shape/size → pixel dimensions lookup
// shape: 0=square, 1=horiz, 2=vert; size: 0-3
static const int sSpriteWidths[3][4] = {
    { 8, 16, 32, 64 },  // square
    { 16, 32, 32, 64 },  // horiz
    { 8,  8, 16, 32 },  // vert
};
static const int sSpriteHeights[3][4] = {
    { 8, 16, 32, 64 },  // square
    { 8, 8,  16, 32 },  // horiz
    { 16, 32, 32, 64 },  // vert
};

extern "C" bool DebugUI_IsRebinding(void)
{
    return sIsRebinding;
}

void DebugUI_Init(void)
{
    sMemEdit.ReadOnly = true;
}

static void InvalidateTileCache(void);

void DebugUI_SetRenderer(SDL_Renderer *renderer)
{
    // Old textures are destroyed with the old renderer — null out dangling pointers
    if (renderer != sRenderer)
        InvalidateTileCache();
    sRenderer = renderer;
}

// --- Frame Timing Window ---
static void DrawFrameTimingWindow(void)
{
    if (!sShowFrameTiming) return;

    ImGui::SetNextWindowSize(ImVec2(350, 180), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Frame Timing", &sShowFrameTiming))
    {
        ImGui::End();
        return;
    }

    const float *times = ImGuiShell_GetFrameTimes();
    int count = ImGuiShell_GetFrameTimeCount();
    int idx = ImGuiShell_GetFrameTimeIndex();
    int histSize = ImGuiShell_GetFrameHistorySize();

    if (count > 0)
    {
        // Calculate stats
        float sum = 0, minT = 9999, maxT = 0;
        for (int i = 0; i < count; i++)
        {
            float t = times[i];
            sum += t;
            if (t < minT) minT = t;
            if (t > maxT) maxT = t;
        }
        float avg = sum / count;
        float fps = (avg > 0) ? 1000.0f / avg : 0;

        ImGui::Text("FPS: %.1f  |  Avg: %.2fms  |  Min: %.2fms  |  Max: %.2fms", fps, avg, minT, maxT);

        // Plot with custom getter for circular buffer
        struct PlotData { const float *buf; int offset; int size; };
        PlotData pd = { times, idx, histSize };

        auto getter = [](void *data, int i) -> float {
            PlotData *d = (PlotData *)data;
            return d->buf[(d->offset + i) % d->size];
        };

        char overlay[32];
        snprintf(overlay, sizeof(overlay), "%.1f fps", fps);
        ImGui::PlotLines("##frametimes", getter, &pd, count, 0, overlay, 0.0f, 33.33f, ImVec2(-1, 80));

        // Reference line info
        ImGui::TextDisabled("16.67ms = 60fps target");
    }
    else
    {
        ImGui::Text("No frame data yet...");
    }

    ImGui::End();
}

// --- Key Binding Window ---
static void DrawKeyBindingWindow(void)
{
    if (!sShowKeyBindings) return;

    ImGui::SetNextWindowSize(ImVec2(400, 500), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Key Bindings", &sShowKeyBindings))
    {
        ImGui::End();
        sIsRebinding = false;
        return;
    }

    if (ImGui::Button("Reset Defaults"))
    {
        Keybinds_SetDefaults();
        sIsRebinding = false;
        sRebindAction = -1;
    }
    ImGui::SameLine();
    if (ImGui::Button("Save"))
        Keybinds_SaveConfig("keybinds.cfg");

    ImGui::Separator();

    if (ImGui::BeginTable("keybinds", 3, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_RowBg))
    {
        ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthFixed, 140);
        ImGui::TableSetupColumn("Key", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("##rebind", ImGuiTableColumnFlags_WidthFixed, 70);
        ImGui::TableHeadersRow();

        for (int i = 0; i < BIND_COUNT; i++)
        {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::Text("%s", Keybinds_GetActionName((enum BindAction)i));

            ImGui::TableNextColumn();
            if (sIsRebinding && sRebindAction == i)
            {
                ImGui::TextColored(ImVec4(1, 1, 0, 1), "Press a key... (Esc to cancel)");
            }
            else
            {
                // Format current binding
                char buf[128] = "";
                if (gKeyBinds[i].mod & KMOD_CTRL) strcat(buf, "Ctrl+");
                if (gKeyBinds[i].mod & KMOD_ALT)  strcat(buf, "Alt+");
                if (gKeyBinds[i].mod & KMOD_SHIFT) strcat(buf, "Shift+");
                strcat(buf, SDL_GetKeyName(gKeyBinds[i].key));
                ImGui::Text("%s", buf);
            }

            ImGui::TableNextColumn();
            ImGui::PushID(i);
            if (sIsRebinding && sRebindAction == i)
            {
                if (ImGui::Button("Cancel"))
                {
                    sIsRebinding = false;
                    sRebindAction = -1;
                }
            }
            else
            {
                if (ImGui::Button("Rebind"))
                {
                    sIsRebinding = true;
                    sRebindAction = i;
                }
            }
            ImGui::PopID();
        }

        ImGui::EndTable();
    }

    // Handle rebinding input
    if (sIsRebinding && sRebindAction >= 0)
    {
        ImGuiIO &io = ImGui::GetIO();
        for (int k = ImGuiKey_NamedKey_BEGIN; k < ImGuiKey_NamedKey_END; k++)
        {
            ImGuiKey key = (ImGuiKey)k;
            if (ImGui::IsKeyPressed(key, false))
            {
                // Map ImGui key back to SDL keycode
                // Escape cancels
                if (key == ImGuiKey_Escape)
                {
                    sIsRebinding = false;
                    sRebindAction = -1;
                    break;
                }

                // We need the actual SDL scancode. Use the SDL event queue approach.
                // Since ImGui processes events, we get the key through ImGui.
                // Map common ImGui keys to SDL keycodes
                SDL_Keycode sdlKey = SDLK_UNKNOWN;

                // Use SDL_GetKeyFromScancode for the mapping
                const Uint8 *state = SDL_GetKeyboardState(NULL);
                for (int s = 0; s < SDL_NUM_SCANCODES; s++)
                {
                    if (state[s])
                    {
                        SDL_Scancode scancode = (SDL_Scancode)s;
                        // Skip modifier-only scancodes
                        if (scancode == SDL_SCANCODE_LCTRL || scancode == SDL_SCANCODE_RCTRL ||
                            scancode == SDL_SCANCODE_LALT || scancode == SDL_SCANCODE_RALT ||
                            scancode == SDL_SCANCODE_LSHIFT || scancode == SDL_SCANCODE_RSHIFT ||
                            scancode == SDL_SCANCODE_LGUI || scancode == SDL_SCANCODE_RGUI)
                            continue;

                        sdlKey = SDL_GetKeyFromScancode(scancode);
                        break;
                    }
                }

                if (sdlKey != SDLK_UNKNOWN)
                {
                    uint16_t mod = 0;
                    SDL_Keymod sdlMod = SDL_GetModState();
                    if (sdlMod & (KMOD_LCTRL | KMOD_RCTRL)) mod |= KMOD_CTRL;
                    if (sdlMod & (KMOD_LALT | KMOD_RALT))   mod |= KMOD_ALT;
                    if (sdlMod & (KMOD_LSHIFT | KMOD_RSHIFT)) mod |= KMOD_SHIFT;

                    gKeyBinds[sRebindAction].key = sdlKey;
                    gKeyBinds[sRebindAction].mod = mod;
                    sIsRebinding = false;
                    sRebindAction = -1;
                }
                break;
            }
        }
    }

    ImGui::End();
}

// --- Controller Window ---
static void DrawControllerWindow(void)
{
    if (!sShowController) return;

    // Only poll visualization data (right stick, triggers, button mask) when window is open
    Gamepad_UpdateVisualization();

    ImGui::SetNextWindowSize(ImVec2(380, 350), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Controller", &sShowController))
    {
        ImGui::End();
        return;
    }

    ImGui::Text("Status: %s", Gamepad_IsConnected() ? "Connected" : "Disconnected");
    if (Gamepad_IsConnected())
        ImGui::Text("Name: %s", Gamepad_GetName());

    // Deadzone slider
    float dz = Gamepad_GetDeadzone();
    if (ImGui::SliderFloat("Deadzone", &dz, 0.0f, 0.5f, "%.2f"))
        Gamepad_SetDeadzone(dz);

    ImGui::Separator();

    if (!Gamepad_IsConnected())
    {
        ImGui::TextDisabled("Connect a controller to see visualization");
        ImGui::End();
        return;
    }

    ImDrawList *draw = ImGui::GetWindowDrawList();

    // Draw stick circles
    auto DrawStick = [&](const char *label, float x, float y) {
        ImGui::Text("%s", label);
        ImVec2 p = ImGui::GetCursorScreenPos();
        float radius = 50.0f;
        ImVec2 center = ImVec2(p.x + radius, p.y + radius);

        // Background circle
        draw->AddCircle(center, radius, IM_COL32(80, 80, 80, 255), 32, 2.0f);
        // Deadzone circle
        draw->AddCircle(center, radius * Gamepad_GetDeadzone(), IM_COL32(60, 60, 60, 128), 32, 1.0f);
        // Crosshair
        draw->AddLine(ImVec2(center.x - radius, center.y), ImVec2(center.x + radius, center.y), IM_COL32(50, 50, 50, 128));
        draw->AddLine(ImVec2(center.x, center.y - radius), ImVec2(center.x, center.y + radius), IM_COL32(50, 50, 50, 128));
        // Dot (stick position)
        ImVec2 dotPos = ImVec2(center.x + x * radius, center.y + y * radius);
        draw->AddCircleFilled(dotPos, 6.0f, IM_COL32(0, 200, 0, 255));

        ImGui::Dummy(ImVec2(radius * 2, radius * 2));
    };

    ImGui::Columns(2, nullptr, false);
    DrawStick("Left Stick", Gamepad_GetAxisLX(), Gamepad_GetAxisLY());
    ImGui::NextColumn();
    DrawStick("Right Stick", Gamepad_GetAxisRX(), Gamepad_GetAxisRY());
    ImGui::Columns(1);

    // Trigger bars
    ImGui::Text("L Trigger"); ImGui::SameLine(100);
    ImGui::ProgressBar(Gamepad_GetTriggerL(), ImVec2(-1, 0));
    ImGui::Text("R Trigger"); ImGui::SameLine(100);
    ImGui::ProgressBar(Gamepad_GetTriggerR(), ImVec2(-1, 0));

    // Button grid
    ImGui::Separator();
    ImGui::Text("Buttons:");
    uint32_t mask = Gamepad_GetButtonMask();
    static const char *btnNames[] = {
        "A", "B", "X", "Y", "Back", "Guide", "Start",
        "LS", "RS", "LB", "RB", "Up", "Down", "Left", "Right"
    };
    for (int i = 0; i < 15; i++)
    {
        if (i > 0) ImGui::SameLine();
        if (i == 7 || i == 11) { ImGui::NewLine(); } // wrap

        bool pressed = (mask & (1u << i)) != 0;
        if (pressed)
            ImGui::TextColored(ImVec4(0, 1, 0, 1), "[%s]", btnNames[i]);
        else
            ImGui::TextDisabled("[%s]", btnNames[i]);
    }

    ImGui::End();
}

// --- Memory Viewer Window ---
static void DrawMemoryViewerWindow(void)
{
    if (!sShowMemoryViewer) return;

    ImGui::SetNextWindowSize(ImVec2(570, 400), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Memory Viewer", &sShowMemoryViewer))
    {
        ImGui::End();
        return;
    }

    const char *regions[] = { "VRAM (96KB)", "OAM (1KB)", "Palette (1KB)", "IO Registers (1KB)", "Flash/Save (128KB)" };
    ImGui::Combo("Region", &sMemRegion, regions, 5);

    if (ImGui::Checkbox("Writable", &sMemWritable))
        sMemEdit.ReadOnly = !sMemWritable;

    unsigned char *data = nullptr;
    size_t size = 0;

    switch (sMemRegion)
    {
    case 0: data = VRAM_;      size = VRAM_SIZE; break;
    case 1: data = OAM;        size = OAM_SIZE; break;
    case 2: data = PLTT;       size = PLTT_SIZE; break;
    case 3: data = REG_BASE;   size = 0x400; break;
    case 4: data = FLASH_BASE; size = 131072; break;
    }

    if (data && size > 0)
        sMemEdit.DrawContents(data, size);

    ImGui::End();
}

// --- Palette Viewer ---
static void DrawPaletteViewerWindow(void)
{
    if (!sShowPaletteViewer) return;

    ImGui::SetNextWindowSize(ImVec2(420, 500), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Palette Viewer", &sShowPaletteViewer))
    {
        ImGui::End();
        return;
    }

    ImDrawList *draw = ImGui::GetWindowDrawList();
    float swatchSize = 18.0f;
    float spacing = 2.0f;

    auto DrawPaletteBlock = [&](const char *label, const unsigned char *palData, int numRows) {
        ImGui::Text("%s", label);
        for (int row = 0; row < numRows; row++)
        {
            ImVec2 p = ImGui::GetCursorScreenPos();
            for (int col = 0; col < 16; col++)
            {
                int idx = row * 16 + col;
                uint16_t bgr555 = ((const uint16_t *)palData)[idx];

                // Convert BGR555 to RGB8
                int r = (bgr555 & 0x1F) << 3;
                int g = ((bgr555 >> 5) & 0x1F) << 3;
                int b = ((bgr555 >> 10) & 0x1F) << 3;

                ImVec2 tl = ImVec2(p.x + col * (swatchSize + spacing), p.y);
                ImVec2 br = ImVec2(tl.x + swatchSize, tl.y + swatchSize);
                draw->AddRectFilled(tl, br, IM_COL32(r, g, b, 255));
                draw->AddRect(tl, br, IM_COL32(80, 80, 80, 255));

                // Tooltip on hover
                if (ImGui::IsMouseHoveringRect(tl, br))
                {
                    ImGui::BeginTooltip();
                    ImGui::Text("Pal %d, Color %d", row, col);
                    ImGui::Text("BGR555: 0x%04X", bgr555);
                    ImGui::Text("RGB: (%d, %d, %d)", r, g, b);
                    ImGui::EndTooltip();
                }
            }
            ImGui::Dummy(ImVec2(16 * (swatchSize + spacing), swatchSize + spacing));
        }
    };

    DrawPaletteBlock("Background Palettes (16x16)", PLTT, 16);
    ImGui::Separator();
    DrawPaletteBlock("Sprite Palettes (16x16)", PLTT + BG_PLTT_SIZE, 16);

    ImGui::End();
}

// --- Sprite tile decoding ---

// Decode a single 8x8 4bpp tile from OBJ VRAM into RGBA8888 pixels
// tileData: 32 bytes (8x8 pixels, 4bpp packed)
// palette: 16 BGR555 colors
// outRGBA: output buffer, 8*8*4 bytes
static void DecodeTile4bpp(const uint8_t *tileData, const uint16_t *palette, uint32_t *outRGBA)
{
    for (int py = 0; py < 8; py++)
    {
        for (int px = 0; px < 8; px += 2)
        {
            uint8_t byte = tileData[py * 4 + px / 2];
            uint8_t lo = byte & 0x0F;
            uint8_t hi = (byte >> 4) & 0x0F;

            for (int sub = 0; sub < 2; sub++)
            {
                uint8_t palIdx = (sub == 0) ? lo : hi;
                uint32_t color;
                if (palIdx == 0)
                {
                    color = 0; // transparent
                }
                else
                {
                    uint16_t bgr = palette[palIdx];
                    uint8_t r = (bgr & 0x1F) << 3;
                    uint8_t g = ((bgr >> 5) & 0x1F) << 3;
                    uint8_t b = ((bgr >> 10) & 0x1F) << 3;
                    color = (0xFFu << 24) | (b << 16) | (g << 8) | r; // ABGR8888
                }
                outRGBA[py * 8 + px + sub] = color;
            }
        }
    }
}

// Decode a sprite's tiles into a full RGBA pixel buffer
// Returns pixel dimensions via outW/outH
static void DecodeSpritePixels(const struct DebugSpriteInfo *spr,
                               uint32_t *pixelBuf, int maxW, int maxH,
                               int *outW, int *outH)
{
    int shape = spr->shape & 3;
    int sz = spr->size & 3;
    int w = sSpriteWidths[shape][sz];
    int h = sSpriteHeights[shape][sz];
    if (w > maxW) w = maxW;
    if (h > maxH) h = maxH;
    *outW = w;
    *outH = h;

    memset(pixelBuf, 0, w * h * 4);

    // OBJ tiles start at VRAM + 0x10000 (text mode OBJ base)
    const uint8_t *objVram = VRAM_ + 0x10000;
    // OBJ palette is PLTT + 0x200 (256 bytes after BG palettes)
    const uint16_t *objPalBase = (const uint16_t *)(PLTT + BG_PLTT_SIZE);
    const uint16_t *palette = &objPalBase[spr->paletteNum * 16];

    int tilesX = w / 8;
    int tilesY = h / 8;

    for (int ty = 0; ty < tilesY; ty++)
    {
        for (int tx = 0; tx < tilesX; tx++)
        {
            // 1D tile mapping (GBA default for pokeemerald)
            int tileIdx = spr->tileNum + ty * tilesX + tx;
            int tileOffset = tileIdx * 32; // 32 bytes per 4bpp tile

            // Bounds check
            if (tileOffset + 32 > OBJ_VRAM0_SIZE)
                continue;

            uint32_t tileBuf[64]; // 8x8
            DecodeTile4bpp(objVram + tileOffset, palette, tileBuf);

            // Blit tile into sprite pixel buffer
            for (int py = 0; py < 8; py++)
            {
                for (int px = 0; px < 8; px++)
                {
                    int destX = tx * 8 + px;
                    int destY = ty * 8 + py;
                    if (destX < w && destY < h)
                        pixelBuf[destY * w + destX] = tileBuf[py * 8 + px];
                }
            }
        }
    }
}

// --- Sprite Viewer ---

// Cache textures to avoid recreating every frame
struct SpriteTileCache {
    SDL_Texture *tex;
    int w, h;
    uint16_t tileNum;
    uint8_t paletteNum;
    uint8_t shape;
    uint8_t size;
};
static SpriteTileCache sTileCache[DEBUG_MAX_SPRITES] = {};

static void InvalidateTileCache(void)
{
    for (int i = 0; i < DEBUG_MAX_SPRITES; i++)
        sTileCache[i].tex = nullptr; // textures already destroyed with old renderer
}

static void DrawSpriteViewerWindow(void)
{
    if (!sShowSpriteViewer) return;

    ImGui::SetNextWindowSize(ImVec2(750, 550), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Sprite Viewer", &sShowSpriteViewer))
    {
        ImGui::End();
        return;
    }

    static const char *shapeNames[] = { "Square", "Horiz", "Vert", "???" };
    static const char *affModeNames[] = { "Off", "Affine", "Hidden", "AffDouble" };

    int totalSprites = DebugSprites_GetCount();
    int activeCount = 0;
    for (int i = 0; i < totalSprites; i++)
    {
        struct DebugSpriteInfo info;
        DebugSprites_GetInfo(i, &info);
        if (info.inUse)
            activeCount++;
    }

    ImGui::Text("Active sprites: %d / %d", activeCount, totalSprites);
    ImGui::Separator();

    if (ImGui::BeginTable("sprites", 10,
        ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_RowBg |
        ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable,
        ImVec2(0, 0)))
    {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Preview", ImGuiTableColumnFlags_WidthFixed, 40);
        ImGui::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed, 30);
        ImGui::TableSetupColumn("X", ImGuiTableColumnFlags_WidthFixed, 45);
        ImGui::TableSetupColumn("Y", ImGuiTableColumnFlags_WidthFixed, 45);
        ImGui::TableSetupColumn("Tile", ImGuiTableColumnFlags_WidthFixed, 50);
        ImGui::TableSetupColumn("Pal", ImGuiTableColumnFlags_WidthFixed, 35);
        ImGui::TableSetupColumn("Prio", ImGuiTableColumnFlags_WidthFixed, 35);
        ImGui::TableSetupColumn("Shape", ImGuiTableColumnFlags_WidthFixed, 55);
        ImGui::TableSetupColumn("Affine", ImGuiTableColumnFlags_WidthFixed, 65);
        ImGui::TableSetupColumn("Flags", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableHeadersRow();

        for (int i = 0; i < totalSprites; i++)
        {
            struct DebugSpriteInfo spr;
            DebugSprites_GetInfo(i, &spr);
            if (!spr.inUse)
                continue;

            ImGui::TableNextRow();

            // Preview column: decode and display sprite tile
            ImGui::TableNextColumn();
            if (sRenderer && spr.bpp == 0) // only 4bpp for now
            {
                SpriteTileCache *cache = &sTileCache[i];

                // Check if cache is stale
                bool needsUpdate = !cache->tex
                    || cache->tileNum != spr.tileNum
                    || cache->paletteNum != spr.paletteNum
                    || cache->shape != spr.shape
                    || cache->size != spr.size;

                if (needsUpdate)
                {
                    // Free old texture
                    if (cache->tex)
                    {
                        SDL_DestroyTexture(cache->tex);
                        cache->tex = nullptr;
                    }

                    uint32_t pixels[64 * 64]; // max sprite size
                    int pw, ph;
                    DecodeSpritePixels(&spr, pixels, 64, 64, &pw, &ph);

                    if (pw > 0 && ph > 0)
                    {
                        SDL_Texture *tex = SDL_CreateTexture(sRenderer,
                            SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC,
                            pw, ph);
                        if (tex)
                        {
                            SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
                            SDL_UpdateTexture(tex, nullptr, pixels, pw * 4);
                            cache->tex = tex;
                            cache->w = pw;
                            cache->h = ph;
                            cache->tileNum = spr.tileNum;
                            cache->paletteNum = spr.paletteNum;
                            cache->shape = spr.shape;
                            cache->size = spr.size;
                        }
                    }
                }

                if (cache->tex)
                {
                    // Scale preview to fit in ~32px box
                    float scale = 32.0f / (float)(cache->w > cache->h ? cache->w : cache->h);
                    ImGui::Image((ImTextureID)cache->tex,
                                 ImVec2(cache->w * scale, cache->h * scale));
                }
                else
                {
                    ImGui::TextDisabled("--");
                }
            }
            else
            {
                ImGui::TextDisabled(spr.bpp ? "8bpp" : "--");
            }

            ImGui::TableNextColumn(); ImGui::Text("%d", i);
            ImGui::TableNextColumn(); ImGui::Text("%d", spr.x);
            ImGui::TableNextColumn(); ImGui::Text("%d", spr.y);
            ImGui::TableNextColumn(); ImGui::Text("%d", spr.tileNum);
            ImGui::TableNextColumn(); ImGui::Text("%d", spr.paletteNum);
            ImGui::TableNextColumn(); ImGui::Text("%d", spr.priority);
            ImGui::TableNextColumn(); ImGui::Text("%s", shapeNames[spr.shape & 3]);
            ImGui::TableNextColumn(); ImGui::Text("%s", affModeNames[spr.affineMode & 3]);
            ImGui::TableNextColumn();
            if (spr.invisible) ImGui::TextDisabled("INV ");
            if (spr.mosaic) ImGui::SameLine(), ImGui::TextDisabled("MOS ");
            if (spr.hFlip) ImGui::SameLine(), ImGui::TextDisabled("HFLIP ");
            if (spr.vFlip) ImGui::SameLine(), ImGui::TextDisabled("VFLIP ");
        }

        ImGui::EndTable();
    }

    ImGui::End();
}

// --- Main Menu Bar (within ImGui overlay) ---
static void DrawMainMenuBar(void)
{
    if (ImGui::BeginMainMenuBar())
    {
        if (ImGui::BeginMenu("Windows"))
        {
            ImGui::MenuItem("Frame Timing",   nullptr, &sShowFrameTiming);
            ImGui::MenuItem("Key Bindings",   nullptr, &sShowKeyBindings);
            ImGui::MenuItem("Controller",     nullptr, &sShowController);
            ImGui::MenuItem("Memory Viewer",  nullptr, &sShowMemoryViewer);
            ImGui::MenuItem("Palette Viewer", nullptr, &sShowPaletteViewer);
            ImGui::MenuItem("Sprite Viewer",  nullptr, &sShowSpriteViewer);
            ImGui::Separator();
            ImGui::MenuItem("ImGui Demo",     nullptr, &sShowDemoWindow);
            ImGui::EndMenu();
        }
        ImGui::EndMainMenuBar();
    }
}

// --- Public interface ---
void DebugUI_DrawAll(void)
{
    DrawMainMenuBar();
    DrawFrameTimingWindow();
    DrawKeyBindingWindow();
    DrawControllerWindow();
    DrawMemoryViewerWindow();
    DrawPaletteViewerWindow();
    DrawSpriteViewerWindow();

    if (sShowDemoWindow)
        ImGui::ShowDemoWindow(&sShowDemoWindow);
}
