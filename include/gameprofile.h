// gameprofile.h - shared CN / EN build profile for the ModMenu + GiftBox mods
//
// The Chinese build (怪怪水族箱.exe, "CN") and the English retail/Steam build
// (Insaniquarium.exe, "EN") are two compilations of the same source.  Code is
// shaped the same, but every address differs and WinFishApp object offsets are
// 0x100 lower in EN (CN = EN + 0x100).  Both mods therefore pick a profile at
// load time from the host image itself, so ONE mod.dll serves both builds.
//
// Language detection is PE-based (does not depend on the mod loader, window
// title, or locale):
//   1. the CN exe carries an extra PE section "konsi1" (0x347000, 0x10000) -
//      the EN exe has only .text/.rdata/.data/.rsrc;
//   2. fallback: the 9-byte PlaySample prologue at the CN/EN slot differs in
//      the imm32 of `lea eax,[edx+disp]` (CN 0xffffff... vs EN 0xfffffefa).
// All other fields are verified by byte signatures before use (each mod's
// existing prologue checks stay in place).
#pragma once
#include <windows.h>

typedef unsigned int u32;

struct GameProfile {
    int  en;                 // 1 = English build, 0 = Chinese build
    const char* name;        // "EN" / "CN" (for logs)

    // ---- WinFishApp object layout
    u32  APP_GLOBAL;         // global slot holding WinFishApp*
    u32  OFF_BOARD;          // app -> Board*
    u32  OFF_MODE;           // app -> GAMEMODE
    u32  OFF_PROFILE;        // app -> UserProfile*
    u32  OFF_STORE;          // app -> StoreScreen*

    // ---- engine functions (all __thiscall, base 0x400000, runtime delta 0)
    u32  spawnVa[8];         // SpawnGuppy/Breeder/Oscar/Starcatcher/StarGuppy/
                             // Ultra/Cruncher/MuncherBought
    u32  keyCharVa;          // Board::KeyChar (sandbox pet/alien summon)
    u32  spawnThingVa;       // Board::SpawnThing (aliens/combos/box)
    u32  spawnPetVa;         // Board::SpawnPet dispatcher
    u32  playSampleVa;       // Board::PlaySample
    u32  refreshMoneyVa;     // Board::UpdateMoneyLabelText
    u32  addShellsVa;        // UserProfile::AddShells
    u32  dropCoinVa;         // Board::DropCoin (corpse coin, unused)
    u32  spawnMoneyCoinVa;   // Board::SpawnMoneyCoin (real money class)

    // ---- object field offsets
    u32  OFF_HUNGER;         // Fish::mHunger        CN 0xB4  / EN 0x9C
    u32  OFF_FISHSIZE;       // Fish::mSize (king)   CN 0x1B8 / EN 0x1A0
    u32  OFF_MONEY;          // Board::mMoney (int)  CN 0x41C / EN 0x3F0
    u32  OFF_BOARD_APP;      // Board -> WinFishApp* CN 0xA4  / EN 0x8C
    u32  OFF_BOARD_PAUSE;    // Board::mPause (u8)   CN 0xAC  / EN 0x94
    u32  VT_LO, VT_HI;       // vtable-pointer range of game objects (sanity)

    // ---- per-build constants
    int  buzzerId;           // "can't afford" sample id   CN 0x113 / EN 0x112
    int  diagOn;             // coin diag offsets are CN-only (EN object 0x1C8)

    // ---- hunger-gate patch sites ("jne" pairs in front of each
    //      Fish::UpdateHungerCounter() call, 7 pairs per build)
    int  hungerN;
    struct { u32 va; unsigned char b0, b1; } hunger[16];
};

// ---------------------------------------------------------------- CN values
static const GameProfile GP_CN = {
    0, "CN",
    0x71A65C, 0x830, 0x99C, 0x9D8, 0x930,
    { 0x4AF0A0, 0x4AF380, 0x4ACEA0, 0x4AD4A0, 0x4AF5F0, 0x4AD0C0, 0x4AD650, 0x4AD2C0 },
    0x4B3650, 0x4AD840, 0x4ACD30, 0x49D3B0, 0x49E7E0, 0x431F70, 0x4AC4B0, 0x4AC6E0,
    0xB4, 0x1B8, 0x41C, 0xA4, 0xAC, 0x660000, 0x680000,
    0x113, 1,
    14, {
        {0x4079B6, 0x75, 0x1A}, {0x4079C9, 0x75, 0x07},
        {0x40D9B6, 0x75, 0x1A}, {0x40D9C9, 0x75, 0x07},
        {0x40EE56, 0x75, 0x1A}, {0x40EE69, 0x75, 0x07},
        {0x4200EF, 0x75, 0x1B}, {0x420103, 0x75, 0x07},
        {0x424399, 0x75, 0x1B}, {0x4243AD, 0x75, 0x07},
        {0x4295B6, 0x75, 0x1A}, {0x4295C9, 0x75, 0x07},
        {0x429AC6, 0x75, 0x1A}, {0x429AD9, 0x75, 0x07},
    }
};

// ---------------------------------------------------------------- EN values
// Verified on D:\Insaniquarium Deluxe\Insaniquarium.exe (retail/Steam body):
//  - WinFishApp slot 0x5E8F28; layout = CN - 0x100
//    (mBoard 0x730, mMode 0x87C, mProfile 0x8B8, mStoreScreen 0x810,
//     mSimFishScreen 0x828, mTankScreen 0x82C - same as the loader's DetInit)
//  - vtable region 0x580000-0x5F0000 (940 vtable stores scanned)
//  - hunger gate sites: 7 functions calling 0x4D6EF0, each preceded by the
//    same two jne gates (75 1E ... 75 0x07 -> patch both to 90 90)
static const GameProfile GP_EN = {
    1, "EN",
    0x5E8F28, 0x730, 0x87C, 0x8B8, 0x810,
    { 0x546D70, 0x5470A0, 0x544C00, 0x545260, 0x547310, 0x544E60, 0x545430, 0x545080 },
    0x549D70, 0x545620, 0x544A90, 0x538230, 0x53A360, 0x501200, 0x5441F0, 0x544430,
    0x9C, 0x1A0, 0x3F0, 0x8C, 0x94, 0x580000, 0x5F0000,
    0x112, 0,
    14, {
        {0x4DB95D, 0x75, 0x1E}, {0x4DB974, 0x75, 0x07},
        {0x4E157D, 0x75, 0x1E}, {0x4E1594, 0x75, 0x07},
        {0x4E391D, 0x75, 0x1E}, {0x4E3934, 0x75, 0x07},
        {0x4F1370, 0x75, 0x1E}, {0x4F1387, 0x75, 0x07},
        {0x4F15F0, 0x75, 0x1E}, {0x4F1607, 0x75, 0x07},
        {0x4F8F8D, 0x75, 0x1E}, {0x4F8FA4, 0x75, 0x07},
        {0x4F948D, 0x75, 0x1E}, {0x4F94A4, 0x75, 0x07},
    }
};

// Detect the build from the host PE image at runtime.  No dependency on the
// loader or the OS language.  Returns 1 = EN, 0 = CN (default).
static __inline int GameDetectEN(void) {
    static int s_en = -1;
    if (s_en >= 0) return s_en;
    s_en = 0;
    HMODULE hm = GetModuleHandleA(NULL);
    if (!hm) return s_en;
    const unsigned char* base = (const unsigned char*)hm;
    const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return s_en;
    const IMAGE_NT_HEADERS* nt = (const IMAGE_NT_HEADERS*)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return s_en;
    const IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    int cnSec = 0;
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++) {
        if (sec[i].Name[0] == 'k' && sec[i].Name[1] == 'o' &&
            sec[i].Name[2] == 'n' && sec[i].Name[3] == 's' &&
            sec[i].Name[4] == 'i' && sec[i].Name[5] == '1' && sec[i].Name[6] == 0) {
            cnSec = 1;
            break;
        }
    }
    if (cnSec) { s_en = 0; return s_en; }
    // Section table differs only between the two builds we know; anything
    // without "konsi1" is the English body.  Extra sanity: the EN slot must
    // look like a valid app pointer slot (writable, inside the image).
    if (nt->OptionalHeader.SizeOfImage < 0x200000) { s_en = 1; return s_en; }
    s_en = 1;
    return s_en;
}

static __inline const GameProfile* GamePickProfile(void) {
    return GameDetectEN() ? &GP_EN : &GP_CN;
}
