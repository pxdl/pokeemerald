#ifdef PLATFORM_SDL2
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <time.h>
#include <signal.h>
#include <execinfo.h>

#ifdef _WIN32
#include <windows.h>
#include <xinput.h>
#endif

#include <SDL2/SDL.h>

#include "global.h"
#include <setjmp.h>
#include "platform.h"
#include "rtc.h"
#include "gba/defines.h"
#include "gba/m4a_internal.h"
#include "cgb_audio.h"
#include "gba/flash_internal.h"
#include "platform/dma.h"
#include "platform/framedraw.h"
#include "../../third_party/stb/stb_image_write.h"
#include "platform/savestates.h"
#ifdef __APPLE__
#include "platform/macos_menu.h"
#endif
#include "platform/imgui_shell.h"
#include "platform/debug_ui.h"
#include "platform/keybinds.h"
#include "platform/gamepad.h"

extern void (*const gIntrTable[])(void);

SDL_Thread *mainLoopThread;
SDL_Window *sdlWindow;
SDL_Renderer *sdlRenderer;
SDL_Texture *sdlTexture;
SDL_sem *vBlankSemaphore;
SDL_atomic_t isFrameAvailable;
bool speedUp = false;
unsigned int videoScale = 3;
bool videoScaleChanged = false;
bool isRunning = true;
bool paused = false;
double simTime = 0;
double lastGameTime = 0;
double curGameTime = 0;
double fixedTimestep = 1.0 / 60.0; // 16.666667ms
double timeScale = 1.0;
struct SiiRtcInfo internalClock;

// Video settings
static bool sIsFullscreen = false;
static bool sFullscreenChanged = false;
static bool sFilterLinear = false;
static bool sFilterChanged = false;
static bool sVsyncEnabled = true;
static bool sVsyncChanged = false;

// Widescreen rendering
int gRenderWidth = DISPLAY_WIDTH;  // current render width (read by renderer)
int gRenderPad = 0;               // extra pixels on each side
static bool sWidescreenEnabled = false;
static bool sWidescreenChanged = false;
#define WIDESCREEN_WIDTH 288       // 16:9 at 160px height (36 tiles)

// Audio settings
static float sAudioVolume = 1.0f;

// Screenshot
static bool sScreenshotPending = false;

// Save states
static volatile bool sSaveStatePending = false;
static volatile bool sLoadStatePending = false;
static Uint32 sLastLoadTime = 0;
#define LOAD_STATE_COOLDOWN_MS 200

// FPS tracking
static Uint64 sFpsFrameCount = 0;
static Uint64 sFpsMeasureStart = 0;
static double sCurrentFps = 60.0;

static FILE *sSaveFile = NULL;

extern void AgbMain(void);
extern void DoSoftReset(void);

static jmp_buf sSoftResetJmp;
volatile bool sSoftResetPending = false;
static float sAudioVolumeBeforeMute = 1.0f;

int DoMain(void *param);
void ProcessEvents(void);
void VDraw(SDL_Texture *texture);
static void RecreateRendererAndTexture(bool vsync);

static void ReadSaveFile(char *path);
static void StoreSaveFile(void);
static void CloseSaveFile(void);

static void UpdateInternalClock(void);

static void crashHandler(int sig) {
    void *frames[32];
    int n = backtrace(frames, 32);
    fprintf(stderr, "\n=== CRASH: signal %d (%s) ===\n", sig, strsignal(sig));
    backtrace_symbols_fd(frames, n, 2); // fd 2 = stderr
    fprintf(stderr, "===========================\n");
    fflush(stderr);
    _exit(128 + sig);
}

int main(int argc, char **argv)
{
    signal(SIGSEGV, crashHandler);
    signal(SIGBUS, crashHandler);
    signal(SIGABRT, crashHandler);

    // Open an output console on Windows
#ifdef _WIN32
    AllocConsole() ;
    AttachConsole( GetCurrentProcessId() ) ;
    freopen( "CON", "w", stdout ) ;
#endif

    ReadSaveFile("pokeemerald.sav");

    if(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) < 0)
    {
        DBGPRINTF("SDL could not initialize! SDL_Error: %s\n", SDL_GetError());
        return 1;
    }

    sdlWindow = SDL_CreateWindow("pokeemerald [3x]", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, DISPLAY_WIDTH * videoScale, DISPLAY_HEIGHT * videoScale, SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
    if (sdlWindow == NULL)
    {
        DBGPRINTF("Window could not be created! SDL_Error: %s\n", SDL_GetError());
        return 1;
    }

    sdlRenderer = SDL_CreateRenderer(sdlWindow, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (sdlRenderer == NULL)
    {
        DBGPRINTF("Renderer could not be created! SDL_Error: %s\n", SDL_GetError());
        return 1;
    }

    SDL_SetRenderDrawColor(sdlRenderer, 0, 0, 0, 255);
    SDL_RenderClear(sdlRenderer);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, sFilterLinear ? "1" : "0");
    SDL_RenderSetLogicalSize(sdlRenderer, gRenderWidth, DISPLAY_HEIGHT);

    sdlTexture = SDL_CreateTexture(sdlRenderer,
                                   SDL_PIXELFORMAT_ABGR1555,
                                   SDL_TEXTUREACCESS_STREAMING,
                                   gRenderWidth, DISPLAY_HEIGHT);
    if (sdlTexture == NULL)
    {
        DBGPRINTF("Texture could not be created! SDL_Error: %s\n", SDL_GetError());
        return 1;
    }

    simTime = curGameTime = lastGameTime = sFpsMeasureStart = SDL_GetPerformanceCounter();

    isFrameAvailable.value = 0;
    vBlankSemaphore = SDL_CreateSemaphore(0);

    SDL_AudioSpec want;

    SDL_memset(&want, 0, sizeof(want)); /* or SDL_zero(want) */
    want.freq = 42048;
    want.format = AUDIO_F32;
    want.channels = 2;
    want.samples = 1024;
    cgb_audio_init(want.freq);


    if (SDL_OpenAudio(&want, 0) < 0)
        SDL_Log("Failed to open audio: %s", SDL_GetError());
    else
    {
        if (want.format != AUDIO_F32) /* we let this one thing change. */
            SDL_Log("We didn't get Float32 audio format.");
        SDL_PauseAudio(0);
    }

#ifdef __APPLE__
    Platform_InstallMenuBar();
#endif

    Keybinds_LoadConfig("keybinds.cfg");
    Gamepad_Init();
    ImGuiShell_Init(sdlWindow, sdlRenderer);

    VDraw(sdlTexture);
    mainLoopThread = SDL_CreateThread(DoMain, "AgbMain", NULL);

    double accumulator = 0.0;

    memset(&internalClock, 0, sizeof(internalClock));
    internalClock.status = SIIRTCINFO_24HOUR;
    UpdateInternalClock();

    while (isRunning)
    {
        ProcessEvents();

        if (!paused)
        {
            double dt = fixedTimestep / timeScale;

            curGameTime = SDL_GetPerformanceCounter();
            double deltaTime = (double)((curGameTime - lastGameTime) / (double)SDL_GetPerformanceFrequency());
            if (deltaTime > (dt * 5))
                deltaTime = dt;
            lastGameTime = curGameTime;

            accumulator += deltaTime;

            bool frameProcessed = false;
            while (accumulator >= dt)
            {
                if (SDL_AtomicGet(&isFrameAvailable))
                {
                    VDraw(sdlTexture);
                    SDL_AtomicSet(&isFrameAvailable, 0);

                    REG_DISPSTAT |= INTR_FLAG_VBLANK;

                    RunDMAs(DMA_HBLANK);

                    if (REG_DISPSTAT & DISPSTAT_VBLANK_INTR)
                        gIntrTable[4]();
                    REG_DISPSTAT &= ~INTR_FLAG_VBLANK;

                    // Save/load state while AgbMain is blocked on semaphore
                    if (sSaveStatePending)
                    {
                        sSaveStatePending = false;
                        Platform_SaveState(Platform_GetSaveStateSlot());
                    }
                    if (sLoadStatePending)
                    {
                        sLoadStatePending = false;
                        Platform_LoadState(Platform_GetSaveStateSlot());
                        sSaveStatePending = false;
                        sLastLoadTime = SDL_GetTicks();
                        SDL_ClearQueuedAudio(1);
                        SDL_SemPost(vBlankSemaphore);
                        lastGameTime = SDL_GetPerformanceCounter();
                        accumulator = 0.0;
                        goto frame_loop_end;
                    }

                    SDL_SemPost(vBlankSemaphore);
                    frameProcessed = true;

                    // FPS tracking
                    sFpsFrameCount++;

                    accumulator -= dt;

                    // During speed-up, spin-wait for the next frame so we can
                    // process multiple game frames between screen presents
                    if (speedUp && accumulator >= dt)
                    {
                        Uint32 spinStart = SDL_GetTicks();
                        while (!SDL_AtomicGet(&isFrameAvailable))
                        {
                            if (SDL_GetTicks() - spinStart > 100)
                                break; // safety timeout — avoid deadlock
                            SDL_Delay(0); // yield to OS
                        }
                        if (SDL_AtomicGet(&isFrameAvailable))
                            continue;
                    }
                }
                else
                    break;
            }

            // Present once per main loop iteration (not per game frame)
            // This lets speed-up process multiple game frames between presents
            if (frameProcessed)
            {
                SDL_RenderClear(sdlRenderer);
                SDL_RenderCopy(sdlRenderer, sdlTexture, NULL, NULL);

                // ImGui overlay: disable logical size so ImGui draws in real window coords
                if (ImGuiShell_IsVisible())
                {
                    SDL_RenderSetLogicalSize(sdlRenderer, 0, 0);
                    ImGuiShell_BeginFrame();
                    ImGuiShell_EndFrame();
                    SDL_RenderSetLogicalSize(sdlRenderer, gRenderWidth, DISPLAY_HEIGHT);
                }

                SDL_RenderPresent(sdlRenderer);

                // Record present-to-present time for ImGui graph
                {
                    static Uint64 sLastPresentTime = 0;
                    Uint64 now = SDL_GetPerformanceCounter();
                    if (sLastPresentTime > 0)
                    {
                        double presentDelta = (double)(now - sLastPresentTime) / (double)SDL_GetPerformanceFrequency();
                        ImGuiShell_RecordFrameTime(presentDelta);
                    }
                    sLastPresentTime = now;
                }

                if (sFpsFrameCount >= 60)
                {
                    Uint64 now = SDL_GetPerformanceCounter();
                    double elapsed = (double)(now - sFpsMeasureStart) / SDL_GetPerformanceFrequency();
                    sCurrentFps = sFpsFrameCount / elapsed;
                    sFpsMeasureStart = now;
                    sFpsFrameCount = 0;

                    char title[128];
                    const char *scaleStr = sIsFullscreen ? "FS" : "";
                    char scaleBuf[8];
                    if (!sIsFullscreen) {
                        snprintf(scaleBuf, sizeof(scaleBuf), "%ux", videoScale);
                        scaleStr = scaleBuf;
                    }
                    snprintf(title, sizeof(title), "pokeemerald [%s] %.0f fps%s",
                             scaleStr, sCurrentFps, speedUp ? " [FAST]" : "");
                    SDL_SetWindowTitle(sdlWindow, title);
                }
            }
        }
        frame_loop_end:

        // Handle window/video changes (while AgbMain is blocked on semaphore)
        if (videoScaleChanged && !sIsFullscreen)
        {
            SDL_SetWindowSize(sdlWindow, gRenderWidth * videoScale, DISPLAY_HEIGHT * videoScale);
            videoScaleChanged = false;
        }
        if (sFullscreenChanged)
        {
            SDL_SetWindowFullscreen(sdlWindow, sIsFullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
            sFullscreenChanged = false;
        }
        if (sVsyncChanged)
        {
            // Vsync is active only when enabled AND not in speed-up mode
            RecreateRendererAndTexture(sVsyncEnabled && !speedUp);
            sVsyncChanged = false;
            sFilterChanged = false; // renderer recreate already applied filter
        }
        else if (sFilterChanged)
        {
            // Filter change only needs texture recreate, not full renderer
            SDL_DestroyTexture(sdlTexture);
            SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, sFilterLinear ? "1" : "0");
            sdlTexture = SDL_CreateTexture(sdlRenderer, SDL_PIXELFORMAT_ABGR1555,
                                           SDL_TEXTUREACCESS_STREAMING,
                                           gRenderWidth, DISPLAY_HEIGHT);
            sFilterChanged = false;
        }
        if (sWidescreenChanged)
        {
            // Recreate texture at new render width
            SDL_DestroyTexture(sdlTexture);
            sdlTexture = SDL_CreateTexture(sdlRenderer, SDL_PIXELFORMAT_ABGR1555,
                                           SDL_TEXTUREACCESS_STREAMING,
                                           gRenderWidth, DISPLAY_HEIGHT);
            SDL_RenderSetLogicalSize(sdlRenderer, gRenderWidth, DISPLAY_HEIGHT);
            // Resize window to fit new render width
            if (!sIsFullscreen)
                SDL_SetWindowSize(sdlWindow, gRenderWidth * videoScale, DISPLAY_HEIGHT * videoScale);
            sWidescreenChanged = false;
        }
    }

    //StoreSaveFile();
    CloseSaveFile();

    ImGuiShell_Shutdown();
    Gamepad_Shutdown();

    SDL_DestroyWindow(sdlWindow);
    SDL_Quit();
    return 0;
}

static void ReadSaveFile(char *path)
{
    // Check whether the saveFile exists, and create it if not
    sSaveFile = fopen(path, "r+b");
    if (sSaveFile == NULL)
    {
        sSaveFile = fopen(path, "w+b");
    }

    fseek(sSaveFile, 0, SEEK_END);
    int fileSize = ftell(sSaveFile);
    fseek(sSaveFile, 0, SEEK_SET);

    // Only read as many bytes as fit inside the buffer
    // or as many bytes as are in the file
    int bytesToRead = (fileSize < sizeof(FLASH_BASE)) ? fileSize : sizeof(FLASH_BASE);

    int bytesRead = fread(FLASH_BASE, 1, bytesToRead, sSaveFile);

    // Fill the buffer if the savefile was just created or smaller than the buffer itself
    for (int i = bytesRead; i < sizeof(FLASH_BASE); i++)
    {
        FLASH_BASE[i] = 0xFF;
    }
}

static void StoreSaveFile()
{
    if (sSaveFile != NULL)
    {
        fseek(sSaveFile, 0, SEEK_SET);
        fwrite(FLASH_BASE, 1, sizeof(FLASH_BASE), sSaveFile);
    }
}

void Platform_StoreSaveFile(void)
{
    StoreSaveFile();
}

void Platform_ReadFlash(u16 sectorNum, u32 offset, u8 *dest, u32 size)
{
    DBGPRINTF("ReadFlash(sectorNum=0x%04X,offset=0x%08X,size=0x%02X)\n",sectorNum,offset,size);
    if (sSaveFile == NULL)
    {
        puts("Error opening save file.");
        return;
    }
    if (fseek(sSaveFile, (sectorNum << gFlash->sector.shift) + offset, SEEK_SET))
        return;
    fread(dest, 1, size, sSaveFile);
}

void Platform_QueueAudio(float *audioBuffer, s32 samplesPerFrame)
{
    if (sAudioVolume == 0.0f)
        return; // muted — don't queue anything
    if (sAudioVolume < 1.0f)
    {
        // Apply volume by mixing into a silent buffer
        static float mixBuf[4096];
        u32 bytes = (u32)samplesPerFrame;
        if (bytes > sizeof(mixBuf)) bytes = sizeof(mixBuf);
        memset(mixBuf, 0, bytes);
        SDL_MixAudioFormat((Uint8 *)mixBuf, (const Uint8 *)audioBuffer,
                           AUDIO_F32, bytes,
                           (int)(sAudioVolume * SDL_MIX_MAXVOLUME));
        SDL_QueueAudio(1, mixBuf, bytes);
    }
    else
    {
        SDL_QueueAudio(1, audioBuffer, samplesPerFrame);
    }
}


static void CloseSaveFile()
{
    if (sSaveFile != NULL)
    {
        fclose(sSaveFile);
    }
}

static void RecreateRendererAndTexture(bool vsync)
{
    // Free ImGui font texture while old renderer is still valid
    ImGuiShell_OnRendererDestroying();

    SDL_DestroyTexture(sdlTexture);
    SDL_DestroyRenderer(sdlRenderer);

    Uint32 flags = SDL_RENDERER_ACCELERATED;
    if (vsync)
        flags |= SDL_RENDERER_PRESENTVSYNC;
    sdlRenderer = SDL_CreateRenderer(sdlWindow, -1, flags);
    if (!sdlRenderer)
    {
        DBGPRINTF("Failed to recreate renderer: %s\n", SDL_GetError());
        return;
    }
    SDL_SetRenderDrawColor(sdlRenderer, 0, 0, 0, 255);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, sFilterLinear ? "1" : "0");
    SDL_RenderSetLogicalSize(sdlRenderer, gRenderWidth, DISPLAY_HEIGHT);
    sdlTexture = SDL_CreateTexture(sdlRenderer, SDL_PIXELFORMAT_ABGR1555,
                                   SDL_TEXTUREACCESS_STREAMING,
                                   gRenderWidth, DISPLAY_HEIGHT);

    // Re-init ImGui backend with new renderer
    ImGuiShell_OnRendererCreated(sdlRenderer);
}

static u16 keys;

// GBA button bindings — map BindAction to GBA key bit
static const struct { enum BindAction action; u16 bit; } sGameButtonBinds[] = {
    { BIND_A_BUTTON,   A_BUTTON },
    { BIND_B_BUTTON,   B_BUTTON },
    { BIND_START,      START_BUTTON },
    { BIND_SELECT,     SELECT_BUTTON },
    { BIND_L_BUTTON,   L_BUTTON },
    { BIND_R_BUTTON,   R_BUTTON },
    { BIND_DPAD_UP,    DPAD_UP },
    { BIND_DPAD_DOWN,  DPAD_DOWN },
    { BIND_DPAD_LEFT,  DPAD_LEFT },
    { BIND_DPAD_RIGHT, DPAD_RIGHT },
};
#define NUM_GAME_BUTTON_BINDS (sizeof(sGameButtonBinds) / sizeof(sGameButtonBinds[0]))

void ProcessEvents(void)
{
    SDL_Event event;

    // Check once per poll cycle — these values don't change between events
    bool imguiWantsKb = ImGuiShell_WantsKeyboard() || DebugUI_IsRebinding();

    while (SDL_PollEvent(&event))
    {
        // Forward all events to ImGui first
        ImGuiShell_ProcessEvent(&event);

        // Forward gamepad events
        Gamepad_HandleEvent(&event);

        switch (event.type)
        {
        case SDL_QUIT:
            isRunning = false;
            break;
        case SDL_KEYUP:
            if (!imguiWantsKb)
            {
                // Release GBA buttons via keybind table
                for (unsigned i = 0; i < NUM_GAME_BUTTON_BINDS; i++)
                {
                    if (Keybinds_MatchKeyUp(&event.key, sGameButtonBinds[i].action))
                        keys &= ~sGameButtonBinds[i].bit;
                }
            }
            break;
        case SDL_KEYDOWN:
        {
            // F1 always toggles debug UI (even when ImGui has focus)
            if (event.key.keysym.sym == SDLK_F1 && !event.key.repeat)
            {
                ImGuiShell_Toggle();
                break;
            }
            // F2 toggles widescreen
            if (event.key.keysym.sym == SDLK_F2 && !event.key.repeat)
            {
                Platform_ToggleWidescreen();
                break;
            }

            if (imguiWantsKb)
                break;

            // GBA game buttons via keybind table
            for (unsigned i = 0; i < NUM_GAME_BUTTON_BINDS; i++)
            {
                if (Keybinds_MatchEvent(&event.key, sGameButtonBinds[i].action))
                    keys |= sGameButtonBinds[i].bit;
            }

            // System actions — delegate to Platform_* accessors
            if (Keybinds_MatchEvent(&event.key, BIND_SPEED_TOGGLE))
                Platform_SetSpeed(speedUp ? 1.0 : 5.0);
            else if (Keybinds_MatchEvent(&event.key, BIND_FULLSCREEN))
                Platform_ToggleFullscreen();
            else if (Keybinds_MatchEvent(&event.key, BIND_SOFT_RESET))
                Platform_RequestSoftReset();
            else if (Keybinds_MatchEvent(&event.key, BIND_PAUSE))
                Platform_TogglePause();
            else if (Keybinds_MatchEvent(&event.key, BIND_VSYNC_TOGGLE))
                Platform_ToggleVsync();
            else if (Keybinds_MatchEvent(&event.key, BIND_FILTER_TOGGLE))
                Platform_ToggleFilter();
            else if (Keybinds_MatchEvent(&event.key, BIND_VOLUME_UP))
                Platform_SetVolume(sAudioVolume + 0.05f);
            else if (Keybinds_MatchEvent(&event.key, BIND_VOLUME_DOWN))
                Platform_SetVolume(sAudioVolume - 0.05f);
            else if (Keybinds_MatchEvent(&event.key, BIND_SCREENSHOT))
                Platform_TakeScreenshot();
            else if (!event.key.repeat && Keybinds_MatchEvent(&event.key, BIND_SAVE_STATE))
                sSaveStatePending = true;
            else if (!event.key.repeat && Keybinds_MatchEvent(&event.key, BIND_LOAD_STATE)
                     && (SDL_GetTicks() - sLastLoadTime) > LOAD_STATE_COOLDOWN_MS)
                sLoadStatePending = true;
            else if (!event.key.repeat && Keybinds_MatchEvent(&event.key, BIND_SLOT_PREV))
                Platform_SetSaveStateSlot(Platform_GetSaveStateSlot() - 1);
            else if (!event.key.repeat && Keybinds_MatchEvent(&event.key, BIND_SLOT_NEXT))
                Platform_SetSaveStateSlot(Platform_GetSaveStateSlot() + 1);

            // Window scale 1x-5x (not rebindable, and guard against double-fire with keybinds)
            else if (event.key.keysym.sym >= SDLK_1 && event.key.keysym.sym <= SDLK_5
                && !sIsFullscreen
                && !(event.key.keysym.mod & (KMOD_CTRL | KMOD_ALT)))
                Platform_SetScale(event.key.keysym.sym - SDLK_0);
            break;
        }
        case SDL_WINDOWEVENT:
            if (event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED)
            {
                // Don't fight native fullscreen — only update scale in windowed mode
                if (!(SDL_GetWindowFlags(sdlWindow) & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_FULLSCREEN_DESKTOP)))
                {
                    unsigned int w = event.window.data1;
                    unsigned int h = event.window.data2;
                    videoScale = w / gRenderWidth;
                    if (h / DISPLAY_HEIGHT < videoScale)
                        videoScale = h / DISPLAY_HEIGHT;
                    if (videoScale < 1)
                        videoScale = 1;
                }
            }
            break;
        }
    }
}

u16 Platform_GetKeyInput(void)
{
    u16 gamepadKeys = Gamepad_GetKeys();
    return keys | gamepadKeys;
}

void VDraw(SDL_Texture *texture)
{
    static uint16_t image[DISPLAY_WIDTH_MAX * DISPLAY_HEIGHT];
    int rw = gRenderWidth;
    int totalPixels = rw * DISPLAY_HEIGHT;

    if (REG_DISPCNT & DISPCNT_FORCED_BLANK) {
        memset(image, 0xFF, totalPixels * sizeof(uint16_t));
    } else {
        memset(image, 0, totalPixels * sizeof(uint16_t));
        DrawFrame(image);
    }
    SDL_UpdateTexture(texture, NULL, image, rw * sizeof(Uint16));
    REG_VCOUNT = 161;

    if (sScreenshotPending)
    {
        sScreenshotPending = false;

        static uint8_t rgb[DISPLAY_WIDTH_MAX * DISPLAY_HEIGHT * 3];
        for (int i = 0; i < totalPixels; i++)
        {
            uint16_t c = image[i];
            rgb[i * 3 + 0] = (c & 0x1F) << 3;
            rgb[i * 3 + 1] = ((c >> 5) & 0x1F) << 3;
            rgb[i * 3 + 2] = ((c >> 10) & 0x1F) << 3;
        }
        time_t t = time(NULL);
        struct tm *tm = localtime(&t);
        char filename[64];
        strftime(filename, sizeof(filename), "screenshot_%Y%m%d_%H%M%S.png", tm);
        stbi_write_png(filename, rw, DISPLAY_HEIGHT, 3, rgb, rw * 3);
        printf("Screenshot saved: %s\n", filename);
    }
}

int DoMain(void *data)
{
    if (setjmp(sSoftResetJmp))
    {
        // Returned here from SoftReset — restart the game
        // Reset frame sync state left inconsistent by longjmp
        SDL_AtomicSet(&isFrameAvailable, 0);
        SDL_ClearQueuedAudio(1);
        SDL_PauseAudio(0);
        puts("Soft reset: restarting AgbMain");
    }
    AgbMain();
    return 0;
}

void VBlankIntrWait(void)
{
    if (sSoftResetPending)
    {
        sSoftResetPending = false;
        longjmp(sSoftResetJmp, 1);
    }
    SDL_AtomicSet(&isFrameAvailable, 1);
    SDL_SemWait(vBlankSemaphore);
}

u8 BinToBcd(u8 bin)
{
    int placeCounter = 1;
    u8 out = 0;
    do
    {
        out |= (bin % 10) * placeCounter;
        placeCounter *= 16;
    }
    while ((bin /= 10) > 0);

    return out;
}

void Platform_GetStatus(struct SiiRtcInfo *rtc)
{
    rtc->status = internalClock.status;
}

void Platform_SetStatus(struct SiiRtcInfo *rtc)
{
    internalClock.status = rtc->status;
}

static void UpdateInternalClock(void)
{
    time_t rawTime = time(NULL);
    struct tm *time = localtime(&rawTime);

    internalClock.year = BinToBcd(time->tm_year - 100);
    internalClock.month = BinToBcd(time->tm_mon + 1);
    internalClock.day = BinToBcd(time->tm_mday);
    internalClock.dayOfWeek = BinToBcd(time->tm_wday);
    internalClock.hour = BinToBcd(time->tm_hour);
    internalClock.minute = BinToBcd(time->tm_min);
    internalClock.second = BinToBcd(time->tm_sec);
}

void Platform_GetDateTime(struct SiiRtcInfo *rtc)
{
    UpdateInternalClock();

    rtc->year = internalClock.year;
    rtc->month = internalClock.month;
    rtc->day = internalClock.day;
    rtc->dayOfWeek = internalClock.dayOfWeek;
    rtc->hour = internalClock.hour;
    rtc->minute = internalClock.minute;
    rtc->second = internalClock.second;
    DBGPRINTF("GetDateTime: %d-%02d-%02d %02d:%02d:%02d\n", ConvertBcdToBinary(rtc->year),
                                                         ConvertBcdToBinary(rtc->month),
                                                         ConvertBcdToBinary(rtc->day),
                                                         ConvertBcdToBinary(rtc->hour),
                                                         ConvertBcdToBinary(rtc->minute),
                                                         ConvertBcdToBinary(rtc->second));
}

void Platform_SetDateTime(struct SiiRtcInfo *rtc)
{
    internalClock.month = rtc->month;
    internalClock.day = rtc->day;
    internalClock.dayOfWeek = rtc->dayOfWeek;
    internalClock.hour = rtc->hour;
    internalClock.minute = rtc->minute;
    internalClock.second = rtc->second;
}

void Platform_GetTime(struct SiiRtcInfo *rtc)
{
    UpdateInternalClock();

    rtc->hour = internalClock.hour;
    rtc->minute = internalClock.minute;
    rtc->second = internalClock.second;
    DBGPRINTF("GetTime: %02d:%02d:%02d\n", ConvertBcdToBinary(rtc->hour),
                                        ConvertBcdToBinary(rtc->minute),
                                        ConvertBcdToBinary(rtc->second));
}

void Platform_SetTime(struct SiiRtcInfo *rtc)
{
    internalClock.hour = rtc->hour;
    internalClock.minute = rtc->minute;
    internalClock.second = rtc->second;
}

void Platform_SetAlarm(u8 *alarmData)
{
    // TODO
}

void SoftReset(u32 resetFlags)
{
    // If called from the AgbMain thread, longjmp directly.
    // If called from elsewhere (e.g., main thread via Ctrl+R), set a flag
    // and let VBlankIntrWait do the longjmp from the correct thread.
    sSoftResetPending = true;
}

// --- Platform state preservation for save states ---
// These globals live in __common/__bss and get overwritten by section-level save state loads.
// We save/restore them to prevent corruption of SDL handles.

// PlatformState stored in caller-provided buffer (stack, NOT data section)
struct PlatformState {
    SDL_Window *window;
    SDL_Renderer *renderer;
    SDL_Texture *texture;
    SDL_sem *semaphore;
    SDL_atomic_t frameAvailable;
    SDL_Thread *thread;
    FILE *saveFile;
    jmp_buf resetJmp;
    bool softResetPending;
    bool running;
    bool isPaused;
    bool isSpeedUp;
    double tScale;
    float volume;
    float volumeBeforeMute;
    bool fullscreen;
    bool filterLin;
};

_Static_assert(sizeof(struct PlatformState) <= PLATFORM_STATE_BUF_SIZE,
               "Increase PLATFORM_STATE_BUF_SIZE");

void Platform_SavePlatformState(void *buf)
{
    struct PlatformState *s = (struct PlatformState *)buf;
    s->window = sdlWindow;
    s->renderer = sdlRenderer;
    s->texture = sdlTexture;
    s->semaphore = vBlankSemaphore;
    s->frameAvailable = isFrameAvailable;
    s->thread = mainLoopThread;
    s->saveFile = sSaveFile;
    memcpy(s->resetJmp, sSoftResetJmp, sizeof(jmp_buf));
    s->softResetPending = sSoftResetPending;
    s->running = isRunning;
    s->isPaused = paused;
    s->isSpeedUp = speedUp;
    s->tScale = timeScale;
    s->volume = sAudioVolume;
    s->volumeBeforeMute = sAudioVolumeBeforeMute;
    s->fullscreen = sIsFullscreen;
    s->filterLin = sFilterLinear;
}

void Platform_RestorePlatformState(const void *buf)
{
    const struct PlatformState *s = (const struct PlatformState *)buf;
    sdlWindow = s->window;
    sdlRenderer = s->renderer;
    sdlTexture = s->texture;
    vBlankSemaphore = s->semaphore;
    isFrameAvailable = s->frameAvailable;
    mainLoopThread = s->thread;
    sSaveFile = s->saveFile;
    memcpy(sSoftResetJmp, s->resetJmp, sizeof(jmp_buf));
    sSoftResetPending = s->softResetPending;
    isRunning = s->running;
    paused = s->isPaused;
    speedUp = s->isSpeedUp;
    timeScale = s->tScale;
    sAudioVolume = s->volume;
    sAudioVolumeBeforeMute = s->volumeBeforeMute;
    sIsFullscreen = s->fullscreen;
    sFilterLinear = s->filterLin;
}

// --- Platform accessor functions for menu bar / external UI ---

void Platform_RequestSoftReset(void) { sSoftResetPending = true; }
void Platform_RequestQuit(void) { isRunning = false; }

void Platform_SetScale(int scale)
{
    if (scale >= 1 && scale <= 5 && !sIsFullscreen)
    {
        videoScale = scale;
        videoScaleChanged = true;
    }
}

void Platform_ToggleFullscreen(void)
{
    sIsFullscreen = !sIsFullscreen;
    sFullscreenChanged = true;
}

void Platform_ToggleFilter(void)
{
    sFilterLinear = !sFilterLinear;
    sFilterChanged = true;
}

void Platform_TogglePause(void)
{
    paused = !paused;
    if (paused)
        SDL_SetWindowTitle(sdlWindow, "pokeemerald [PAUSED]");
}

void Platform_SetSpeed(double speed)
{
    timeScale = speed;
    speedUp = (speed > 1.0);
    if (speedUp)
        SDL_PauseAudio(1);
    else
    {
        SDL_ClearQueuedAudio(1);
        SDL_PauseAudio(0);
    }
}

void Platform_SetVolume(float vol)
{
    if (vol < 0.0f) vol = 0.0f;
    if (vol > 1.0f) vol = 1.0f;
    sAudioVolume = vol;
}

void Platform_TakeScreenshot(void) { sScreenshotPending = true; }

void Platform_ToggleMute(void)
{
    if (sAudioVolume > 0.0f)
    {
        sAudioVolumeBeforeMute = sAudioVolume;
        sAudioVolume = 0.0f;
    }
    else
        sAudioVolume = sAudioVolumeBeforeMute;
}

void Platform_ToggleDebugUI(void) { ImGuiShell_Toggle(); }

void Platform_ToggleWidescreen(void)
{
    sWidescreenEnabled = !sWidescreenEnabled;
    if (sWidescreenEnabled)
    {
        gRenderPad = (WIDESCREEN_WIDTH - DISPLAY_WIDTH) / 2;
        gRenderWidth = WIDESCREEN_WIDTH;
    }
    else
    {
        gRenderPad = 0;
        gRenderWidth = DISPLAY_WIDTH;
    }
    sWidescreenChanged = true;
}

int Platform_IsWidescreen(void) { return sWidescreenEnabled; }

int Platform_GetScale(void) { return videoScale; }
int Platform_IsFullscreen(void) { return sIsFullscreen; }
int Platform_IsFilterLinear(void) { return sFilterLinear; }
int Platform_IsPaused(void) { return paused; }
double Platform_GetSpeed(void) { return timeScale; }
float Platform_GetVolume(void) { return sAudioVolume; }
int Platform_IsMuted(void) { return sAudioVolume == 0.0f; }
int Platform_IsVsyncEnabled(void) { return sVsyncEnabled; }
void Platform_ToggleVsync(void)
{
    sVsyncEnabled = !sVsyncEnabled;
    sVsyncChanged = true;
}

#endif