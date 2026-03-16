#ifdef PORTABLE
#include "global.h"
#include "main.h"
#include "load_save.h"
#include "gba/flash_internal.h"
#include "platform/savestates.h"

#include <stdio.h>
#include <string.h>

#ifdef __APPLE__
#include <mach-o/getsect.h>
#include <mach-o/dyld.h>
#endif

// GBA memory regions (defined in platform/bios.c)
extern unsigned char REG_BASE[0x400];
extern unsigned char PLTT[0x400];
extern unsigned char VRAM_[0x18000];
extern unsigned char OAM[0x400];

#define SAVESTATE_MAGIC "PESSTATE"
#define SAVESTATE_VERSION 2

struct SaveStateHeader {
    char magic[8];
    u32 version;
    u32 totalSize;
};

struct SaveStateBlockHeader {
    char tag[4];
    u32 size;
};

static int sCurrentSlot = 0;

// --- Section boundary discovery ---

struct SectionInfo {
    void *addr;
    unsigned long size;
};

#ifdef __APPLE__
static struct SectionInfo GetSection(const char *sectname)
{
    struct SectionInfo info = {NULL, 0};
    const struct mach_header_64 *header = (const struct mach_header_64 *)_dyld_get_image_header(0);
    if (header)
    {
        info.addr = (void *)getsectiondata(header, "__DATA", sectname, &info.size);
    }
    return info;
}
#else
// Linux: use __start_/__stop_ linker symbols
extern char __start_ewram_data, __stop_ewram_data;
extern char __start_common_data, __stop_common_data;
extern char __start_iwram_data, __stop_iwram_data;
static struct SectionInfo GetSection(const char *sectname)
{
    struct SectionInfo info = {NULL, 0};
    if (strcmp(sectname, "ewram_data") == 0)
    {
        info.addr = &__start_ewram_data;
        info.size = &__stop_ewram_data - &__start_ewram_data;
    }
    else if (strcmp(sectname, "common_data") == 0)
    {
        info.addr = &__start_common_data;
        info.size = &__stop_common_data - &__start_common_data;
    }
    else if (strcmp(sectname, "iwram_data") == 0)
    {
        info.addr = &__start_iwram_data;
        info.size = &__stop_iwram_data - &__start_iwram_data;
    }
    return info;
}
#endif

// --- File I/O helpers ---

static void GetSlotFilename(int slot, char *buf, size_t bufSize)
{
    snprintf(buf, bufSize, "savestate_%d.pess", slot);
}

static bool WriteBlock(FILE *f, const char *tag, const void *data, u32 size)
{
    struct SaveStateBlockHeader bh;
    memcpy(bh.tag, tag, 4);
    bh.size = size;
    if (fwrite(&bh, sizeof(bh), 1, f) != 1) return false;
    if (size > 0 && fwrite(data, size, 1, f) != 1) return false;
    return true;
}

static bool ReadBlock(FILE *f, const char *expectedTag, void *data, u32 expectedSize)
{
    struct SaveStateBlockHeader bh;
    if (fread(&bh, sizeof(bh), 1, f) != 1) return false;
    if (memcmp(bh.tag, expectedTag, 4) != 0)
    {
        fprintf(stderr, "SaveState: expected block '%s', got '%.4s'\n", expectedTag, bh.tag);
        return false;
    }
    if (bh.size != expectedSize)
    {
        fprintf(stderr, "SaveState: block '%s' size mismatch (%u vs %u)\n", expectedTag, bh.size, expectedSize);
        fseek(f, bh.size, SEEK_CUR);
        return false;
    }
    if (expectedSize > 0 && fread(data, expectedSize, 1, f) != 1) return false;
    return true;
}

// --- Save / Load ---

void Platform_SaveState(int slot)
{
    char filename[64];
    GetSlotFilename(slot, filename, sizeof(filename));

    struct SectionInfo ewram = GetSection("ewram_data");
    struct SectionInfo common = GetSection("common_data");
    struct SectionInfo iwram = GetSection("iwram_data");

    if (!ewram.addr || !common.addr)
    {
        fprintf(stderr, "Failed to locate memory sections for save state\n");
        return;
    }

    FILE *f = fopen(filename, "wb");
    if (!f)
    {
        fprintf(stderr, "Failed to save state to %s\n", filename);
        return;
    }

    // Write header
    struct SaveStateHeader header;
    memcpy(header.magic, SAVESTATE_MAGIC, 8);
    header.version = SAVESTATE_VERSION;
    header.totalSize = 0;
    long headerPos = ftell(f);
    fwrite(&header, sizeof(header), 1, f);

    // Write linker sections (captures ALL game globals)
    WriteBlock(f, "EWRM", ewram.addr, (u32)ewram.size);
    WriteBlock(f, "COMN", common.addr, (u32)common.size);
    if (iwram.addr && iwram.size > 0)
        WriteBlock(f, "IWRM", iwram.addr, (u32)iwram.size);
    else
        WriteBlock(f, "IWRM", NULL, 0);

    // Also capture __bss and __common sections (gMain, DMAList, etc.)
    struct SectionInfo bss = GetSection("__bss");
    struct SectionInfo comm = GetSection("__common");
    WriteBlock(f, "BSS_", bss.addr ? bss.addr : NULL, bss.addr ? (u32)bss.size : 0);
    WriteBlock(f, "COMM", comm.addr ? comm.addr : NULL, comm.addr ? (u32)comm.size : 0);

    // Write hardware memory regions (not in any data section)
    WriteBlock(f, "REGS", REG_BASE, 0x400);
    WriteBlock(f, "PLTT", PLTT, 0x400);
    WriteBlock(f, "VRAM", VRAM_, 0x18000);
    WriteBlock(f, "OAMM", OAM, 0x400);
    WriteBlock(f, "FLSH", FLASH_BASE, 131072);

    // Save ASLR pointer offsets
    uintptr_t offsets[3] = {
        (uintptr_t)gSaveBlock1Ptr - (uintptr_t)&gSaveblock1,
        (uintptr_t)gSaveBlock2Ptr - (uintptr_t)&gSaveblock2,
        (uintptr_t)gPokemonStoragePtr - (uintptr_t)&gPokemonStorage
    };
    WriteBlock(f, "PTRS", offsets, sizeof(offsets));

    // Update total size
    header.totalSize = (u32)ftell(f);
    fseek(f, headerPos, SEEK_SET);
    fwrite(&header, sizeof(header), 1, f);

    fclose(f);
    fprintf(stderr, "State saved to slot %d (%s, %u bytes)\n", slot, filename, header.totalSize);
}

void Platform_LoadState(int slot)
{
    char filename[64];
    GetSlotFilename(slot, filename, sizeof(filename));

    struct SectionInfo ewram = GetSection("ewram_data");
    struct SectionInfo common = GetSection("common_data");
    struct SectionInfo iwram = GetSection("iwram_data");

    if (!ewram.addr || !common.addr)
    {
        fprintf(stderr, "Failed to locate memory sections for load state\n");
        return;
    }

    FILE *f = fopen(filename, "rb");
    if (!f)
    {
        fprintf(stderr, "No save state in slot %d\n", slot);
        return;
    }

    // Validate header
    struct SaveStateHeader header;
    if (fread(&header, sizeof(header), 1, f) != 1 ||
        memcmp(header.magic, SAVESTATE_MAGIC, 8) != 0)
    {
        fprintf(stderr, "Invalid save state file: %s\n", filename);
        fclose(f);
        return;
    }
    if (header.version != SAVESTATE_VERSION)
    {
        fprintf(stderr, "Save state version mismatch (file: %u, expected: %u)\n",
               header.version, SAVESTATE_VERSION);
        fclose(f);
        return;
    }

    // Save SDL/platform state to STACK (not data section!) before overwriting sections
    char platformBuf[PLATFORM_STATE_BUF_SIZE];
    Platform_SavePlatformState(platformBuf);

    // Restore linker sections
    ReadBlock(f, "EWRM", ewram.addr, (u32)ewram.size);
    ReadBlock(f, "COMN", common.addr, (u32)common.size);
    if (iwram.addr && iwram.size > 0)
        ReadBlock(f, "IWRM", iwram.addr, (u32)iwram.size);
    else
    {
        struct SaveStateBlockHeader bh;
        fread(&bh, sizeof(bh), 1, f);
    }

    // Restore __bss and __common (contains gMain, DMAList, etc.)
    struct SectionInfo bss = GetSection("__bss");
    struct SectionInfo comm = GetSection("__common");
    if (bss.addr && bss.size > 0)
        ReadBlock(f, "BSS_", bss.addr, (u32)bss.size);
    else
    {
        struct SaveStateBlockHeader bh;
        fread(&bh, sizeof(bh), 1, f);
    }
    if (comm.addr && comm.size > 0)
        ReadBlock(f, "COMM", comm.addr, (u32)comm.size);
    else
    {
        struct SaveStateBlockHeader bh;
        fread(&bh, sizeof(bh), 1, f);
    }

    // Restore SDL/platform state that was overwritten by section loads
    Platform_RestorePlatformState(platformBuf);

    // Restore hardware memory
    ReadBlock(f, "REGS", REG_BASE, 0x400);
    ReadBlock(f, "PLTT", PLTT, 0x400);
    ReadBlock(f, "VRAM", VRAM_, 0x18000);
    ReadBlock(f, "OAMM", OAM, 0x400);
    ReadBlock(f, "FLSH", FLASH_BASE, 131072);

    // Restore ASLR pointer offsets
    uintptr_t offsets[3];
    if (ReadBlock(f, "PTRS", offsets, sizeof(offsets)))
    {
        gSaveBlock1Ptr = (struct SaveBlock1 *)((u8 *)&gSaveblock1 + offsets[0]);
        gSaveBlock2Ptr = (struct SaveBlock2 *)((u8 *)&gSaveblock2 + offsets[1]);
        gPokemonStoragePtr = (struct PokemonStorage *)((u8 *)&gPokemonStorage + offsets[2]);
    }

    fclose(f);
    fprintf(stderr, "State loaded from slot %d (%s)\n", slot, filename);
}

int Platform_GetSaveStateSlot(void) { return sCurrentSlot; }

void Platform_SetSaveStateSlot(int slot)
{
    if (slot < 0) slot = SAVESTATE_SLOT_COUNT - 1;
    if (slot >= SAVESTATE_SLOT_COUNT) slot = 0;
    sCurrentSlot = slot;
    fprintf(stderr, "Save state slot: %d\n", sCurrentSlot);
}

#endif // PORTABLE
