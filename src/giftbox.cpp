// GiftBox v4 - mystery gift box for Insaniquarium CN
//
// History:
//   v1-v2  overlay self-drawing (ULW then SLWA) - never visible.  Root cause
//          found in the v2.7 logs: the worker message loop never called
//          DispatchMessage, so WM_TIMER/WM_PAINT were swallowed and the
//          overlay never painted a single frame.  ddraw was never the
//          problem (StoreRefresh proves SLWA+WM_PAINT works in-game).
//   v3     native drops only - works (fish/shells land), but no gift visual.
//   v4     v2 gift state machine (fall -> land -> open -> burst) rendered on
//          a dedicated overlay thread using StoreRefresh's proven recipe:
//          owned popup window, SLWA colorkey, WM_TIMER-driven repaint, FULL
//          message pump.  Prize drops stay native (v3 DoDrop).
//   v4.1   three fixes from the first live test:
//          - AND/OR mask drawing is fundamentally broken on a colorkey
//            background (transparent holes showed BLACK, art tinted by the
//            key colour; coin sprites had NO mask bits at all -> solid black
//            rectangles).  Sprites are now BAKED at load: near-black pixels
//            are repainted with the magenta key colour, WM_PAINT is a plain
//            SRCCOPY onto a magenta-filled surface.
//          - DoDrop moved back to the worker thread (calling game spawn
//            functions from the overlay thread crashed C0000005 on a game
//            thread; overlay now posts WM_APP+9 and the worker drops).
//          - KeyChar prologue bytes corrected (55 8B EC 83 EC 08 53 56).
//
// Press G in the tank (any mode except virtual tank, store closed) to drop a
// mystery gift box.  It falls from the top, lands on the tank floor, pauses,
// bursts open with a flash + prize puffs, and the prize is spawned natively:
// fish via Board::Spawn*Bought, pets via Board::KeyChar (sandbox) or a shell
// payout fallback, coins via UserProfile::AddShells.

#include <windows.h>
#include <gdiplus.h>
using namespace Gdiplus;   // GdiplusStartup, Ok
#include <stdio.h>
#include <stdarg.h>
#include <math.h>
#include <crtdbg.h>
#include "gift_sprites.h"
#include "gb_menuicon.h"
#include "../include/modmenu_api.h"
#include "../include/gameprofile.h"

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "kernel32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "gdiplus.lib")

// ---------------------------------------------------------------- logging
// v7.8: dedicated GiftBox log (user request):
//   <game dir>\logs\giftbox_YYYYMMDD_HHMMSS.log   (fallback <cwd>\logs\...)
// Line shape: [HH:MM:SS.mmm] [STAGE] message
// LOGS() is crash-proofed: formatting runs inside SEH, so a bad %s / bad
// vararg can never take the game down - the line is written with a
// <FORMAT FAULT> marker instead.
static HANDLE g_log = INVALID_HANDLE_VALUE;
static CRITICAL_SECTION g_logCS;
static BOOL g_logInit = FALSE;
static char g_logPath[MAX_PATH * 2] = "(not opened)";
static const char* volatile g_lastStage = "BOOT";
static char g_lastLine[200] = "";

static void CreateDirRecursive(const char* path) {
    if (!path || !path[0]) return;
    char tmp[MAX_PATH * 2];
    int len = (int)strlen(path);
    if (len <= 0 || len >= (int)sizeof(tmp)) return;
    memcpy(tmp, path, (size_t)len + 1);
    for (int i = 1; i < len; i++) {
        if (tmp[i] == '\\' || tmp[i] == '/') {
            if (tmp[i - 1] == ':') continue;
            char c = tmp[i];
            tmp[i] = 0;
            CreateDirectoryA(tmp, NULL);
            tmp[i] = c;
        }
    }
    CreateDirectoryA(tmp, NULL);
}

static HANDLE OpenAppendHandle(const char* path) {
    return CreateFileA(path, FILE_APPEND_DATA,
                       FILE_SHARE_READ | FILE_SHARE_WRITE,
                       NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
}

static void OpenLog() {
    InitializeCriticalSection(&g_logCS);
    // v7.9: log stays in <game dir>\logs\, one file per run, name carries the
    // start time: logs\giftbox_YYYYMMDD_HHMMSS.log  (fallback .\logs\...)
    SYSTEMTIME st;
    GetLocalTime(&st);
    char name[64];
    sprintf(name, "giftbox_%04u%02u%02u_%02u%02u%02u.log",
            st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    char base[MAX_PATH * 2]; base[0] = 0;
    char exe[MAX_PATH]; exe[0] = 0;
    DWORD n = GetModuleFileNameA(NULL, exe, MAX_PATH);
    if (n > 0 && n < MAX_PATH) {
        char full[MAX_PATH * 2];
        DWORD fn = GetFullPathNameA(exe, MAX_PATH * 2, full, NULL);
        strcpy(base, (fn > 0 && fn < MAX_PATH * 2) ? full : exe);
        char* slash = strrchr(base, '\\');
        if (slash) *slash = 0;
    }
    if (base[0]) {
        sprintf(g_logPath, "%s\\logs", base);
        CreateDirRecursive(g_logPath);
        strcat(g_logPath, "\\");
        strcat(g_logPath, name);
        g_log = OpenAppendHandle(g_logPath);
    }
    if (!g_log || g_log == INVALID_HANDLE_VALUE) {
        strcpy(g_logPath, "logs");
        CreateDirRecursive(g_logPath);
        strcat(g_logPath, "\\");
        strcat(g_logPath, name);
        g_log = OpenAppendHandle(g_logPath);
    }
    g_logInit = TRUE;
}

static void LogRawLocked(const char* s, DWORD n) {
    if (g_log && g_log != INVALID_HANDLE_VALUE) {
        DWORD w = 0;
        WriteFile(g_log, s, n, &w, NULL);
    }
}

static void LogWrite(const char* s, DWORD n) {
    if (!g_logInit) return;
    EnterCriticalSection(&g_logCS);
    LogRawLocked(s, n);
    LeaveCriticalSection(&g_logCS);
}

static char* LogTs(char* p) {
    SYSTEMTIME st;
    GetLocalTime(&st);
    return p + sprintf(p, "[%02u:%02u:%02u.%03u] ",
                       st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
}

// SEH-guarded formatter: never lets a bad format argument kill the game.
static int FormatSafe(char* out, size_t cap, const char* fmt, va_list args) {
    int n;
    __try {
        n = _vsnprintf_s(out, cap, _TRUNCATE, fmt, args);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        n = -2;
    }
    return n;
}

static void LOGS(const char* stage, const char* fmt, ...) {
    if (!g_logInit) return;
    char buf[2048];
    char* p = LogTs(buf);
    p += sprintf(p, "[%s] ", stage ? stage : "?");
    g_lastStage = stage ? stage : "?";
    va_list args;
    va_start(args, fmt);
    int n = FormatSafe(p, (size_t)(sizeof(buf) - (size_t)(p - buf) - 4), fmt, args);
    va_end(args);
    if (n < 0) {
        int len = (int)strlen(p);
        if (len > (int)(sizeof(buf) - (size_t)(p - buf) - 24))
            len = (int)(sizeof(buf) - (size_t)(p - buf) - 24);
        p += len;
        p += sprintf(p, n == -2 ? " <FORMAT FAULT>" : " <TRUNCATED>");
    } else {
        p += n;
    }
    {
        const char* body = strchr(buf, ']');
        if (body && body[1] == ' ') body += 2; else body = buf;
        lstrcpynA(g_lastLine, body, sizeof(g_lastLine));
    }
    *p++ = '\r';
    *p++ = '\n';
    LogWrite(buf, (DWORD)(p - buf));
}

#define LOG(fmt, ...) LOGS("INFO", fmt, ##__VA_ARGS__)

static void InvalidParamHandler(const wchar_t*, const wchar_t*,
                                const wchar_t*, unsigned int, uintptr_t) {}
static void PureCallHandler() {}

static LONG WINAPI CrashFilter(EXCEPTION_POINTERS* ep) {
    if (ep && ep->ContextRecord && ep->ExceptionRecord) {
        char b[512];
        char* p = LogTs(b);
        p += sprintf(p, "[CRASH] EXCEPTION %08X @%08X (tid %u eip=%08X ebp=%08X esp=%08X) stage=%s last=%.150s",
                     (unsigned)ep->ExceptionRecord->ExceptionCode,
                     (unsigned)(uintptr_t)ep->ExceptionRecord->ExceptionAddress,
                     (unsigned)GetCurrentThreadId(),
                     (unsigned)ep->ContextRecord->Eip,
                     (unsigned)ep->ContextRecord->Ebp,
                     (unsigned)ep->ContextRecord->Esp,
                     (const char*)g_lastStage,
                     g_lastLine);
        *p++ = '\r'; *p++ = '\n';
        // never take the log critical section here: the faulting thread may own it
        LogRawLocked(b, (DWORD)(p - b));
        if (g_log && g_log != INVALID_HANDLE_VALUE) FlushFileBuffers(g_log);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

// ---------------------------------------------------------------- helpers
typedef unsigned int u32;
typedef int s32;

static u32 Rd32(u32 addr) { return *(volatile u32*)addr; }

// v7.7: dual-build (CN 怪怪水族箱.exe / EN Insaniquarium.exe).  The active
// profile is chosen from the host PE image at load (see gameprofile.h);
// every CN address below is read through g_gp so one mod.dll serves both.
static const GameProfile* g_gp = &GP_CN;

static u32 AppGlobal()      { return Rd32(g_gp->APP_GLOBAL); }
static u32 GetBoard()       { u32 app = AppGlobal(); return app ? Rd32(app + g_gp->OFF_BOARD) : 0; }
static u32 GetMode()        { u32 app = AppGlobal(); return app ? Rd32(app + g_gp->OFF_MODE) : 0; }
static u32 GetProfile()     { u32 app = AppGlobal(); return app ? Rd32(app + g_gp->OFF_PROFILE) : 0; }
static u32 GetStoreScreen() { u32 app = AppGlobal(); return app ? Rd32(app + g_gp->OFF_STORE) : 0; }

// v7.10: Board::mPause (u8) - the game sets it when the player is in the
// ESC pause menu or the window is in the background (update counter stops).
static u32 BoardPaused() {
    u32 b = GetBoard();
    if (!b) return 0;
    unsigned char p = 0;
    __try { p = *(volatile unsigned char*)(uintptr_t)(b + g_gp->OFF_BOARD_PAUSE); }
    __except (EXCEPTION_EXECUTE_HANDLER) { p = 0; }
    return p ? 1u : 0u;
}

// LCG - avoid CRT rand (shared CRT state with the game)
static u32 g_seed;
static u32 MyRand() { g_seed = g_seed * 1664525u + 1013904223u; return g_seed >> 8; }

// ---------------------------------------------------------------- spawn table
// v6.2: the first stack slot is INERT in every Spawn*Bought (`ret`, never
// reads [ebp+8]) - we pass a feed-seq id there so the fastcall edx
// placeholder is dethroned and eax (the new Fish*) survives the call.
typedef void* (__fastcall* SpawnFn)(void* board, void* edx, int unused, void* stackArg);
typedef int  (__fastcall* KeyCharFn)(void* board, void* edx, int ch);
typedef int  (__fastcall* AddShellsFn)(void* profile, void* edx, int amount);
// Board::SpawnThing 0x4AD840 __thiscall(this, int type, int x, int y, int flag)
// no mode gate: type 1..7 single alien, 8 gus, 9..12 combos, 0x15 the box
typedef void (__fastcall* SpawnThingFn)(void* board, void* edx,
                                        int type, int x, int y, int flag);
// Board::PlaySample wrapper 0x49D3B0 (CN): __thiscall(this, id, ?, dbl vol)
// id 0x113 = "can't afford" buzzer (used by Board::Buy 0x4A8B70 fail path),
// id 0x123 = grow/success sample.
typedef void (__fastcall* PlaySampleFn)(void* board, void* edx,
                                        int id, int unk, double vol);
// Board::SpawnPetDispatcher 0x4ACD30 __thiscall(this, petType, x, y, flag)
// no mode gate: picks FishTypePet/OtherTypePet by petType internally
typedef void (__fastcall* SpawnPetFn)(void* board, void* edx,
                                      int petType, int x, int y,
                                      int flag1, int flag2);
// Board::DropCoin 0x4AC4B0 __thiscall(this, int x, int y, double fallV,
//   double unk2, double unk3, int coinType, int flag, void* pet) ret 0x2C
// v4.7.1 arg semantics CONFIRMED (x87 stack walk):
//   x,y ints -> coin mX/mY ints AND mXD(coin+0x180 dbl)/mYD(coin+0x178 dbl)
//   dbl#1 -> coin+0x188 initial fall velocity (fish-death passes fish+0x188
//     velY, init -0.5; Coin::Update adds 1.8/frame gravity -> pop-up arc)
//   dbl#2 -> coin+0x190 (range-clamped vs 115/-3), dbl#3 -> coin+0x198
//   coinType -> ctor+0x30 -> coin+0x1bc; flag byte -> ctor+0x34 -> coin+0x170
//   push order at fish-death site: ecx(pet) eax(flag) edx(type) then 3 dbls
//   then 2 FTOL ints (x=FTOL(fish+0x170) y=FTOL(fish+0x178)).
// WinFish reference: Coin(theX,theY,type,unk,vel): mXD=X mYD=Y mVY=vel!=-1.
// v4.6.1 stack fix retained: NINE args (ret 0x2C pops 44B).
typedef void (__fastcall* DropCoinFn)(void* board, void* edx,
                                      int px, int py,
                                      double dx, double dy, double vel,
                                      int coinType, int flag, void* pet);
// v4.9.1: the REAL CN money spawner.  CN reworked money into its own
// class (vt 0x674A44, mType=0x19, Draw 0x4091B0 renders money.gif cels
// directly) — the WinFish-style Coin 0x4AC4B0 renders SMALLDIE corpses
// for types 1..9 (that was our "dead fish" bug).  Every live fish coin
// drop in CN goes through Board::SpawnMoneyCoin 0x4AC6E0 (19 callers):
// __thiscall(board, int x, int y, int type, int unk, double dbl, int arg6)
// ret 0x1C; allocs 0x1E0, ctor 0x418E40(x dbl->0x170 + FTOL->0x40,
// y dbl->0x178, type->0x1ac, unk->0x1a8, dbl->0x1a0 unless const),
// obj+0x38=arg6, AddGameObject 0x4AAFE0 + AddWidget + Sort 0x4A20D0.
// Draw type map ([esi+0x1ac], cel indexes into money.gif): 1/8=silver,
// 2/9=gold(shells flag switches IMAGE_SHELLS), 3/0xA=star, 4/0xB=star?/
// diamond row, 5/0xC=diamond, 6/0xD=pearl-ish, 7/0xe=moneybag.
// Live-fish reference sites push type 4 (0x404B9E) and 5 (0x4052A5).
typedef void* (__fastcall* SpawnMoneyCoinFn)(void* board, void* edx,
                                             int px, int py,
                                             int type, int unk,
                                             double dbl, int arg6);
static SpawnMoneyCoinFn g_SpawnMoneyCoin;   // v4.9.1: REAL money class

static SpawnFn       g_spawn[8];
static KeyCharFn     g_KeyChar;      // sandbox-only (mode==3 gate inside)
static AddShellsFn   g_AddShells;
static SpawnThingFn  g_SpawnThing;   // aliens + combos + the 0x15 box
static SpawnPetFn    g_SpawnPet;     // pets, any mode
static PlaySampleFn  g_PlaySample;   // v6.9.5: native buzzer on no-money
typedef void (__fastcall* RefreshMoneyFn)(void* board, void* edx);
static RefreshMoneyFn g_refreshMoney;  // 0x49E7E0 UpdateMoneyLabelText
static DropCoinFn    g_DropCoin;     // v4.6 corpse-coin (kept for reference)

struct DropKind { const char* name; int weight; };
// indices 0..7 fish, 8..9 pet/alien, 10..15 money
// v6.2: g_moneyOnly retired - the v5 config gates families; no debug flag.
static const DropKind kDrops[] = {
    {"guppy",        200}, {"queen",   90}, {"oscar",   110},
    {"starcatcher",  90}, {"starguppy",110}, {"ultra",   60},
    {"cruncher",     60}, {"muncher",  60},
    {"pet",          70},
    {"alien",        70},
    {"shells5",      90}, {"shells25",80}, {"shells40", 60},
    {"shells100",    40}, {"shells250",20}, {"shells300",10},
};
static const int kDropCount  = (int)(sizeof(kDrops) / sizeof(kDrops[0]));
// v7.8: safe name lookup - PickKind() can return -1 (all drop families off)
static const char* KindName(int kind) {
    return (kind >= 0 && kind < kDropCount) ? kDrops[kind].name : "?invalid?";
}
static const int kFishMax    = 8;
static const int kPetIdx     = 8;
static const int kAlienIdx   = 9;
static const int kMoneyFirst = 10;
static const int kShellValue[6] = {5, 25, 40, 100, 250, 300};

// ------------------------------------------------- v6 value-based odds
// All 8 tank fish priced by their Emporium cost (wiki Virtual Tank
// Fish page): the more the fish costs, the rarer the gift.  Weights
// are 10000 / price (a $100 guppy is 100x more likely than a $10000
// ultravore), hand-tuned so cheap fish stay common.
// CN buy slots (Board::HandleBuySlotPressed jump table):
//   0 guppy 0x4AF0A0 | 1 breeder 0x4AF380 | 4 carnivore 0x4ACEA0
//   6 starcatcher 0x4AD4A0 | 7 guppycruncher 0x4AD650
//   8 beetlemuncher 0x4AD2C0 | 9 ultravore 0x4AD0C0
// kDrops[k] fish order: 0 guppy, 1 queen(breeder $5000), 2 oscar
// (carnivore $1000), 3 starcatcher, 4 starguppy, 5 ultra, 6
// guppycruncher, 7 beetlemuncher  (v6.1 adds 6/7).
// v6.9.9: rarity from ADVENTURE-MODE STORE PRICES (user m04537/50: "妈妈鱼
// $200, 捕星者 $750" - per moegirl wiki + CN baike):
//   guppy $100 | breeder $200 | starcatcher $750 | guppycruncher $750
//   carnivore $1000 | beetlemuncher $2000 | ultravore $10000
// King guppy (钻石鱼) is not purchasable - it is a fully-fed large guppy
// ($100 base + feed-up cost), i.e. the CHEAPEST fish, but the user says it
// must be RARER than the shark ($1000): give it an effective price of $2500.
// weight = 10000 / price  (guppy-king 4, breeder 50, starcatcher 13,
// cruncher 13, carnivore 10, muncher 5, ultravore 1)
// v6.9.10: user rarity ranking (m04537/m04563, observed in game):
//   queen $200 most common < shark $1000 < king guppy < starcatcher rarest.
// Store price alone gives starcatcher($750) a HIGHER weight than
// shark($1000), which contradicts the user's experience - so the ranking
// is hand-set effective prices:
//   queen 200 (w=50) > shark 1000 (w=10) > king 2500 (w=4)
//   > starcatcher 5000 (w=2) > starguppy 250 (w=40)
//   > ultra 10000 (w=1) > cruncher 750 (w=13) > muncher 2000 (w=5)
static const int kFishPrice[8] = {2500, 200, 1000, 5000, 250, 10000, 750, 2000};
static int FishWeightOf(int i) {
    int p = (kFishPrice[i] > 0 ? kFishPrice[i] : 100);
    int w = 10000 / p;
    if (w < 1) w = 1;
    if (w > 100) w = 100;
    return w;
}
// Coin face values (money.gif types): 1 silver $5, 2 gold $25,
// 3 star $40, 4/5 diamond $100/$250, 6 pearl $300, 7 bag(chest) $300+.
// Rarity follows value: silver common ... bag/pearl rarest.
// v6.9: real game values per https://insaniquarium.fandom.com/wiki/Money -
// silver $15 (type 1), gold $35 (2), star $40 (3), beetle $150 (type 0xA?),
// diamond $200 (4/5), pearl $500 (6, code-rejected: crashes), chest $2000 (7).
// Weight = clamp(20000/value, 2..200): cheap money common, chest rare.
static const int kCoinValue[8] = {15, 35, 40, 200, 200, 500, 2000, 150};
static int CoinWeightOf(int t) {
    // type 1..8 -> weight 20000/value, clamped 2..200 (v6.9 real values)
    int v = (t >= 1 && t <= 8) ? kCoinValue[t - 1] : 15;
    int w = 20000 / v;
    if (w < 2) w = 2;
    if (w > 200) w = 200;
    return w;
}

// ------------------------------------------------- v6.2 keep-fed fixes
// Runtime proof: gift fish starve to a SMALLDIE corpse in 7-10s because
// mHunger [obj+0xB4] starts at Rand()%200+400 and one of the 7 fish-class
// Update fns decrements it every frame (UpdateHungerCounter 0x403760;
// ShouldDie = mHunger < 1, corpse via Fish::Die -> SpawnDeadFish).  The
// gift fish never find food (they chase pellets the user never drops).
//
// Two counters (WinFish Fish::Hungry/Food/Created):
//   eat   : mHunger += 100   (Food() 0x409F30 when the fish bites a pellet)
//   settle: mHunger = 500, frame-banked (-20) to 400  (Created() end)
// mHunger tops out at 999 (0x403760 clamps to -1000 at the floor; the
// cap at +999 comes from the eat/settle writes themselves).
//
// Config: KeepFedMode (General) 0 = natural hunger (DEFAULT), 1 = one full
// feed + a 2s repeating top-up to 900 while the fish lives.
// v7.1: the recurring top-up was on by default since v6.2 and kept every
// tracked fish at mHunger=900 forever -> fish never got hungry (no hunger
// icon, no eating, no starvation).  It is now OFF by default; the game's
// own Created() hunger runs normally.
static volatile LONG g_feedSeq = 0;        // passed to SpawnFn as stack arg

// 33ms worker-tick sweeps: fish born >2s ago get mHunger[0xB4] topped to 900.
static volatile LONG g_fedHead = 0;        // next fish list entry to sweep
struct FedFish { u32 obj; DWORD born; };
static FedFish g_fed[64];                  // 8 spawns/press, ~2s of history
static int g_keepFed = 0;                  // v7.1: off by default (top-up made fish never hungry)

static void FedRemember(u32 fish) {
    LONG seq = InterlockedIncrement(&g_feedSeq);
    FedFish& f = g_fed[seq % 64];
    f.obj = fish;
    f.born = GetTickCount();
}

static void FedSweep() {
    static DWORD s_last = 0;
    DWORD now = GetTickCount();
    if (now - s_last < 2000) return;
    s_last = now;
    if (!g_keepFed) return;
    int n = 0;
    for (int i = 0; i < 64; i++) {
        u32 o = g_fed[i].obj;
        if (!o || now - g_fed[i].born < 2000) continue;
        // alive check: vtable must still point into the game's class-vtable
        // region (0x660000-0x680000) - dead fish get removed and the
        // memory freed/reused, a stale pointer would fail this check
        u32 vt = Rd32(o);
        if (vt < g_gp->VT_LO || vt >= g_gp->VT_HI) { g_fed[i].obj = 0; continue; }
        *(volatile int*)(uintptr_t)(o + g_gp->OFF_HUNGER) = 900;   // mHunger = full
        if (++n >= 32) break;                          // cap work per sweep
    }
}
static void GiftLogChatter() {}   // (placeholder to keep section anchoring)

// ------------------------------------------------------------- config (v5)
// mods\GiftBox\mod.ini, re-read on every game start.  All values optional.
static struct {    int  fish;          // allow fish kinds (guppy/queen/oscar/...)
    int  pets;          // allow pet kind
    int  aliens;        // allow alien kind
    int  money;         // allow money kinds
    int  fishWeight;    // total weight scaler for fish entries (percent)
    int  petWeight;
    int  alienWeight;
    int  moneyWeight;
    int  coinBurstMin;  // coins per money gift
    int  coinBurstMax;
    int  coinTypes[8];  // money.gif type ids, -1 = unused slot
    int  hotKeyVk;      // virtual-key code (default 'G')
    int  giftsPerPress; // boxes spawned per key press
    int  keepFed;       // v6.2: 1 = keep gift fish fed (no starvation corpses)
    int  ignoreAliens;  // v7.2: 1 = fish keep getting hungry even with aliens in tank (v7.4: default OFF - vanilla freeze)
    int  jackpotPct;    // v6.9.2: 0.01% chance to burst 5 chests (x100 units)
    int  jackpotStep;   // per-box-open increase (x100 units; 10 = +0.1%)
} g_cfg;
static int g_jackpotAcc = 0;   // accumulated jackpot chance (x100 units)
static const char* kIniPath = "mods\\GiftBox\\mod.ini";

static int IniInt(const char* key, int def, const char* sect) {
    return GetPrivateProfileIntA(sect, key, def, kIniPath);
}

// v7.2: the game's 7 fish types only tick the hunger counter when the tank
// has no alien and no bilaterus (AliensInTank gate in Fish/Oscar/Ultra/
// Breeder/Grubber/Penta/Gekko::Hungry).  Gift boxes can drop aliens, which
// froze every fish's hunger for the rest of the level.  NOP the two short
// jne gates in front of each UpdateHungerCounter() call so the counter
// always ticks.  Verified byte patterns on the CN exe (base 0x400000).
static void InstallHungerPatch() {
    if (!g_cfg.ignoreAliens) {
        LOGS("HOOK", "hunger patch: disabled by config (HungerIgnoreAliens=0)");
        return;
    }
    // v7.7: site table comes from the active build profile (CN 14 sites at
    // 0x4079xx.. / EN 14 sites at 0x4DB95D..).
    int patched = 0, skipped = 0;
    for (int i = 0; i < g_gp->hungerN; i++) {
        u32 va = g_gp->hunger[i].va;
        unsigned char b0 = g_gp->hunger[i].b0, b1 = g_gp->hunger[i].b1;
        unsigned char* p = (unsigned char*)(uintptr_t)va;
        if (p[0] != b0 || p[1] != b1) {
            LOGS("HOOK", "hunger patch: site %08X has %02X%02X want %02X%02X -> skip",
                va, p[0], p[1], b0, b1);
            skipped++;
            continue;
        }
        DWORD old = 0;
        if (!VirtualProtect(p, 2, PAGE_EXECUTE_READWRITE, &old)) {
            LOGS("HOOK", "hunger patch: VirtualProtect %08X failed (%u)", va, (unsigned)GetLastError());
            skipped++;
            continue;
        }
        p[0] = 0x90; p[1] = 0x90;
        DWORD dummy = 0;
        VirtualProtect(p, 2, old, &dummy);
        patched++;
    }
    FlushInstructionCache(GetCurrentProcess(), NULL, 0);
    LOGS("HOOK", "hunger patch: %d sites patched, %d skipped (ignoreAliens=%d)",
        patched, skipped, g_cfg.ignoreAliens);
}

static void LoadConfig() {
    g_cfg.fish   = IniInt("Fish",    1, "Drops");
    g_cfg.pets   = IniInt("Pets",    1, "Drops");
    g_cfg.aliens = IniInt("Aliens",  1, "Drops");
    g_cfg.money  = IniInt("Money",   1, "Drops");
    g_cfg.fishWeight   = IniInt("FishWeight",   100, "Weights");
    g_cfg.petWeight    = IniInt("PetWeight",     70, "Weights");
    g_cfg.alienWeight  = IniInt("AlienWeight",   70, "Weights");
    g_cfg.moneyWeight  = IniInt("MoneyWeight",  300, "Weights");
    g_cfg.coinBurstMin = IniInt("CoinBurstMin",   1, "Coins");
    g_cfg.coinBurstMax = IniInt("CoinBurstMax",   3, "Coins");
    char buf[256];
    GetPrivateProfileStringA("Coins", "Types", "1,2,3,4,5,8,7",
                             buf, sizeof(buf), kIniPath);
    for (int i = 0; i < 8; i++) g_cfg.coinTypes[i] = -1;
    int n = 0; const char* p = buf;
    while (*p && n < 8) {
        int t = atoi(p);
        if (t >= 1 && t <= 8) g_cfg.coinTypes[n++] = t;  // 6=pearl OK (crash was vy/vx, not pearl)
        while (*p && *p != ',') p++;
        if (*p == ',') p++;
    }
    g_cfg.hotKeyVk      = IniInt("HotKeyVk",       'G', "General");
    g_cfg.giftsPerPress = IniInt("GiftsPerPress",   1, "General");
    g_cfg.keepFed       = IniInt("KeepFedMode",     0, "General");
    g_cfg.ignoreAliens  = IniInt("HungerIgnoreAliens", 0, "General");  // v7.4: default OFF, restore vanilla aliens-in-tank hunger freeze
    g_cfg.jackpotPct    = IniInt("JackpotChance", 1, "Jackpot");    // 0.01% = 1
    g_cfg.jackpotStep   = IniInt("JackpotStep",  10, "Jackpot");    // +0.1% = 10
    g_keepFed           = g_cfg.keepFed;
    InstallHungerPatch();
    LOGS("INIT", "cfg: fish=%d pets=%d aliens=%d money=%d w=%d/%d/%d/%d "
        "burst=%d..%d vk=%02X per=%d keepFed=%d ignoreAliens=%d jackpot=0.0%d%%+%d/box",
        g_cfg.fish, g_cfg.pets, g_cfg.aliens, g_cfg.money,
        g_cfg.fishWeight, g_cfg.petWeight, g_cfg.alienWeight,
        g_cfg.moneyWeight, g_cfg.coinBurstMin, g_cfg.coinBurstMax,
        g_cfg.hotKeyVk, g_cfg.giftsPerPress, g_cfg.keepFed, g_cfg.ignoreAliens,
        g_cfg.jackpotPct, g_cfg.jackpotStep);
}

static HWND g_hwnd;                        // game main window ("MainWindow")

static BOOL FindGameWindow() {
    struct Ctx { HWND found; };
    Ctx ctx; ctx.found = 0;
    // static callback: first top-level "MainWindow" of THIS process
    EnumWindows([](HWND h, LPARAM lp) -> BOOL {
        Ctx* c = (Ctx*)lp;
        char cls[64];
        if (GetClassNameA(h, cls, (int)sizeof(cls)) && !strcmp(cls, "MainWindow")) {
            DWORD pid = 0;
            GetWindowThreadProcessId(h, &pid);
            if (pid == GetCurrentProcessId()) { c->found = h; return FALSE; }
        }
        return TRUE;
    }, (LPARAM)&ctx);
    g_hwnd = ctx.found;
    return g_hwnd != 0;
}

// v7.10: only drop gift boxes while the game window owns the foreground
// (an owned dialog of the game counts as the game).
static BOOL GameIsForeground() {
    if (!g_hwnd || !IsWindow(g_hwnd)) return FALSE;
    HWND fg = GetForegroundWindow();
    if (!fg) return FALSE;
    if (fg == g_hwnd) return TRUE;
    return GetAncestor(fg, GA_ROOTOWNER) == g_hwnd;
}

static void InstallSpawnTable() {
    // fish spawn entry points (names confirmed via WinFish cross-ref
    // + CN buy-slot jump table; v6.1 adds cruncher/muncher)
    // v7.7: addresses come from the active build profile (CN 0x4AF0A0..
    // EN 0x546D70..; same prologue shape in both builds).
    // v1-verified prologue shared by all EH spawn functions
    static const unsigned char proSpawn[5] = {0x55, 0x8B, 0xEC, 0x6A, 0xFF};
    for (int i = 0; i < 8; i++) {
        u32 va = g_gp->spawnVa[i];
        if (memcmp((const void*)va, proSpawn, 5) == 0) {
            g_spawn[i] = (SpawnFn)va;
            LOGS("HOOK", "spawn[%d] @%08X OK (%s)", i, va, kDrops[i].name);
        } else {
            LOGS("HOOK", "spawn[%d] @%08X MISMATCH - disabled", i, va);
        }
    }
    // Board::KeyChar - sandbox pet/alien summon (dead CN trigger layer, body intact)
    u32 kc = g_gp->keyCharVa;
    static const unsigned char proKC[8] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x08, 0x53, 0x56};
    if (memcmp((const void*)kc, proKC, 8) == 0) {
        g_KeyChar = (KeyCharFn)kc;
        LOGS("HOOK", "KeyChar @%08X OK (sandbox pet/alien summon enabled)", kc);
    } else {
        LOGS("HOOK", "KeyChar @%08X MISMATCH - sandbox pet kind falls back to shells", kc);
    }
    // Board::SpawnThing - aliens/combos/box, NO mode gate (v4.4)
    u32 st = g_gp->spawnThingVa;
    static const unsigned char proST[6] = {0x55, 0x8B, 0xEC, 0x6A, 0xFF, 0x68};
    if (memcmp((const void*)st, proST, 6) == 0) {
        g_SpawnThing = (SpawnThingFn)st;
        LOGS("HOOK", "SpawnThing @%08X OK (alien summon, any mode)", st);
    } else {
        LOGS("HOOK", "SpawnThing @%08X MISMATCH - alien kind disabled", st);
    }
    // Board pet dispatcher - pets in ANY mode (v4.4)
    u32 sp = g_gp->spawnPetVa;
    static const unsigned char proSP[6] = {0x55, 0x8B, 0xEC, 0x6A, 0xFF, 0x68};
    if (memcmp((const void*)sp, proSP, 6) == 0) {
        g_SpawnPet = (SpawnPetFn)sp;
        LOGS("HOOK", "SpawnPet @%08X OK (pet summon, any mode)", sp);
    } else {
        LOGS("HOOK", "SpawnPet @%08X MISMATCH - pet kind disabled", sp);
    }
    // v6.9.5: Board::PlaySample wrapper - id buzzerId = the store's
    // "can't afford" buzzer (exact call Board::Buy makes on failure).
    u32 ps = g_gp->playSampleVa;
    static const unsigned char proPS[7] = {0x55, 0x8B, 0xEC, 0x8B, 0x55, 0x08, 0x8D};
    if (memcmp((const void*)ps, proPS, 7) == 0) {
        g_PlaySample = (PlaySampleFn)ps;
        LOGS("HOOK", "PlaySample @%08X OK (buzzer 0x%X)", ps, g_gp->buzzerId);
    } else {
        LOGS("HOOK", "PlaySample @%08X MISMATCH - no-money silent", ps);
    }
    // Board::UpdateMoneyLabelText (called by Buy after payment)
    u32 rm = g_gp->refreshMoneyVa;
    static const unsigned char proRM[8] = {0x55, 0x8B, 0xEC, 0x51, 0x56, 0x8B, 0xF1, 0x83};
    if (memcmp((const void*)rm, proRM, 8) == 0) {
        g_refreshMoney = (RefreshMoneyFn)rm;
        LOGS("HOOK", "RefreshMoney @%08X OK", rm);
    } else {
        LOGS("HOOK", "RefreshMoney @%08X MISMATCH - money label not refreshed", rm);
    }
    // UserProfile::AddShells: [profile+0x48] += amount, clamp 0..0x98967f
    u32 as = g_gp->addShellsVa;
    static const unsigned char proAS[8] = {0x55, 0x8B, 0xEC, 0x8B, 0x45, 0x08, 0x01, 0x41};
    if (memcmp((const void*)as, proAS, 8) == 0) {
        g_AddShells = (AddShellsFn)as;
        LOGS("HOOK", "AddShells @%08X OK", as);
    } else {
        LOGS("HOOK", "AddShells @%08X MISMATCH - money kinds disabled", as);
    }
    // Board::DropCoin - native clickable Coin (v4.6)
    u32 dc = g_gp->dropCoinVa;
    static const unsigned char proDC[6] = {0x55, 0x8B, 0xEC, 0x6A, 0xFF, 0x68};
    if (memcmp((const void*)dc, proDC, 6) == 0) {
        g_DropCoin = (DropCoinFn)dc;
        LOGS("HOOK", "DropCoin @%08X OK (corpse-coin class, unused in v4.9.1)", dc);
    } else {
        LOGS("HOOK", "DropCoin @%08X MISMATCH", dc);
    }
    // v4.9.1: Board::SpawnMoneyCoin - the REAL money class.
    // Prologue: push ebp; mov ebp,esp; push -1; push -1 (EH frame)
    // v7.7: the EH imm32 differs per build (CN 0x66 20eb / EN 0x58 9a2b), so
    // only the shared 6-byte shape is compared here.
    u32 smc = g_gp->spawnMoneyCoinVa;
    static const unsigned char proSMC[6] =
        {0x55, 0x8B, 0xEC, 0x6A, 0xFF, 0x68};
    if (memcmp((const void*)smc, proSMC, 6) == 0) {
        g_SpawnMoneyCoin = (SpawnMoneyCoinFn)smc;
        LOGS("HOOK", "SpawnMoneyCoin @%08X OK (real money class, money.gif cels)", smc);
    } else {
        LOGS("HOOK", "SpawnMoneyCoin @%08X MISMATCH - money kinds fall back to shells", smc);
    }
}

// v4.5: game-thread executor.  Runs inside the game's message pump via the
// WH_CALLWNDPROC hook below; g_execKind carries the pending drop kind.
static volatile LONG g_execPending = 0;
static int g_execKind = 0;
static int g_execX = 0;              // v4.9.2: burst origin (tank coords)
static int g_execY = 0;
#define WM_GB_DROP (WM_APP + 0x52)         // w=drop kind, l=gift slot idx
#define WM_GB_EXEC (WM_APP + 0x53)         // v4.5: sent to the GAME window,
                                           // executed on the game thread
static DWORD g_workerTid;                  // set by WorkerProc, read by TickGifts
static u32 g_diagCoin;                     // v4.8.3: coin diag (read at T+1s)
static DWORD g_diagTick;
static HHOOK g_cwpHook;                    // v4.5: WH_CALLWNDPROC on game thread

// v4.5: DoDrop MUST run on the GAME thread.  Calling the native spawns from
// our own threads races the game's object lists (v4.1: C0000005 @00000000 on
// the game thread; v4.4: challenge-mode tank wipe).  StoreRefresh's proven
// channel: WH_CALLWNDPROC + SendMessageA -- sent messages are delivered
// synchronously inside the target thread's pump and cannot be swallowed by
// a hijacked GetMessage/PeekMessage.
// v6.3: call a Spawn*Bought (thiscall-with-fastcall-args, bare `ret`) and
// get eax back without corrupting the stack.  Layout: ecx=board, edx=0
// (dethrones the edx placeholder), push stackArg last so it sits at [esp]
// (the callee's [ebp+8] slot - never read).  The bare `ret` pops the
// return address only; we pop the pushed arg ourselves - esp ends
// balanced, eax = the new Fish*.
static u32 SpawnFishRaw(SpawnFn fn, u32 board, u32 stackArg) {
    // v6.5: v6.3/6.4 declared this __fastcall(fn, edxArg, ...) so MSVC put
    // fn in ECX - spawn got ecx=fn as `this` and died at 0x4AF0CE reading
    // [fn+0xA4].  Now plain cdecl; we set ecx=board, edx=0 explicitly.
    // Spawn*Bought is a bare `ret` thiscall: it never reads [esp+4] (the
    // stackArg) and never pops it, so we push one slot and pop it back to
    // keep esp balanced.  eax = Fish* survives as our return value.
    u32 rv = 0;
    __asm {
        push stackArg
        mov ecx, board
        xor edx, edx
        mov eax, fn
        call eax
        pop ecx
        mov rv, eax
    }
    return rv;
}

static void DoDrop(u32 board, int kind) {
    LOGS("DROP", "entry board=%08X kind=%d(%s)", board, kind, KindName(kind));
    if (kind < 0 || kind >= kDropCount) {
        LOGS("DROP", "no reward: kind=%d out of range (all drop families off?)", kind);
        return;
    }
    u32 profile = GetProfile();
    // v6.4: the gift box takes ~3s to fall+open; the tank can END in that
    // window (level cleared / user left) and the board pointer we queued
    // becomes dangling.  The crash @004AF0CE is spawn reading
    // [board+0xA4] as the app ptr on a freed board.  Re-fetch the board
    // at drop time and validate [board+0xA4] == app (the game's own
    // caller relies on that invariant: mov edx,[esi+0xa0]... ecx=[edx+0x830]).
    u32 app = AppGlobal();
    if (!app) { LOGS("DROP", "drop skipped: no app"); return; }
    u32 live = Rd32(app + g_gp->OFF_BOARD);
    if (!live) { LOGS("DROP", "drop skipped: left tank before open (board=0)"); return; }
    if (live != board) {
        LOGS("DROP", "board refresh: queued=%08X live=%08X (tank changed mid-fall)", board, live);
        board = live;
    }
    u32 a4 = Rd32(board + g_gp->OFF_BOARD_APP);
    if (a4 != app) {
        LOGS("DROP", "drop skipped: board=%08X [board+%X]=%08X != app=%08X (board not ready)",
            board, g_gp->OFF_BOARD_APP, a4, app);
        return;
    }
    if (kind < kFishMax) {
        if (g_spawn[kind] && board) {
            // v6.3: Spawn*Bought tail is a bare `ret` - it never reads the
            // stack arg AND never pops one, so the call must balance esp
            // exactly (v6.2's direct 4-arg fastcall left 8 bytes uncleansed:
            // return address shifted, EIP landed on 0 -> the crash).
            u32 fish = 0;
            LONG seq = InterlockedIncrement(&g_feedSeq);
            LOGS("DROP", "Before SpawnFishRaw fn=%08X board=%08X kind=%s seq=%d",
                 (unsigned)(uintptr_t)g_spawn[kind], board, KindName(kind), (int)seq);
            __try {
                fish = SpawnFishRaw((SpawnFn)(uintptr_t)g_spawn[kind], board, (u32)(uintptr_t)seq);
            } __except (CrashFilter(GetExceptionInformation())) {
                LOGS("DROP", "SpawnFishRaw raised - function disabled kind=%s", KindName(kind));
                g_spawn[kind] = 0;
                return;
            }
            LOGS("DROP", "After SpawnFishRaw fish=%08X", fish);
            // eax = Fish* (v6.2 proved this works once the stack is right);
            // sanity-check it looks like a heap GameObject.  CN vtables live
            // in 0x660000-0x680000 (vt=00674E34 seen in the v6.2 log).
            if (fish) {
                LOGS("DROP", "Before vtable read fish=%08X", fish);
                u32 vt = Rd32(fish);
                LOGS("DROP", "After vtable read vt=%08X (valid range %08X..%08X)",
                     vt, g_gp->VT_LO, g_gp->VT_HI);
                BOOL fishLike = (vt >= g_gp->VT_LO && vt < g_gp->VT_HI);
                if (fishLike) {
                    // settle-hunger semantics (Created() end): 500, and the
                    // spawn already banked -20/frame to 400.  v6.9.7: leave
                    // the game's own value - fish get hungry naturally.
                }
                // v6.9.6: King Guppy on guppy AND starguppy drops, even when
                // the vt gate failed (starguppy's spawn 0x4AF5F0 returns a
                // heap-stored object; pointer is valid, just not
                // vt-verifiable).  WinFish Fish.cpp:809-812: kings are
                // guppies with mSize==SIZE_CROWNED(4) at [fish+0x1B8].
                if (fishLike && (kind == 0 || kind == 4)) {
                    LOGS("DROP", "Before king write fish=%08X +%X = 4", fish, g_gp->OFF_FISHSIZE);
                    *(volatile int*)(uintptr_t)(fish + g_gp->OFF_FISHSIZE) = 4;
                    LOGS("DROP", "After king write");
                }
                if (fishLike) {
                    // v6.9.7: spawn fish behave NORMALLY - no forced feeding.
                    // The v6.2 keep-fed hack is retired: the corpse bug was
                    // traced to the spawn call itself (fixed in v6.5+), not
                    // to starvation.  Fish now spawn with the game's own
                    // Created() settle-hunger and live like store-bought fish.
                    LOGS("DROP", "Before FedRemember fish=%08X", fish);
                    FedRemember(fish);
                    LOGS("DROP", "After FedRemember");
                    LOGS("DROP", "reward ok kind=%s board=%08X fish=%08X king=%d",
                        KindName(kind), board, fish, (kind == 0 || kind == 4) ? 1 : 0);
                } else {
                    LOGS("DROP", "drop %s board=%08X (fish=%08X vt=%08X not fish-like; king flag skipped)",
                        KindName(kind), board, fish, vt);
                }
            } else {
                LOGS("DROP", "drop %s board=%08X", KindName(kind), board);
            }
        }
    } else if (kind == kPetIdx) {
        // v4.5: only OtherTypePet (snail/jellyfish/etc.) - these cannot be
        // EATEN.  FishTypePet (everything else) inherits Fish and aliens hunt
        // Fish, so pet types like Gash/Itchy died minutes after landing.
        // OtherTypePet per WinFish Board::SpawnPet + CN 0x4ACD30 branch:
        // 0 STINKY, 1 NIKO, 5 CLYDE, 7 RUFUS, 14 RHUBARB
        if (g_SpawnPet && board) {
            // v4.7.2: full 24-pet roster (user confirmed pets are only
            // eaten in the 5-1 boss fight, not by regular aliens)
            static const int pets[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11,
                                       12, 13, 14, 15, 16, 17, 18, 19,
                                       20, 21, 22, 23};
            int pt = pets[MyRand() % (sizeof(pets) / sizeof(pets[0]))];
            int x = 40 + (int)(MyRand() % 520);
            int y = 50 + (int)(MyRand() % 60);
            LOGS("DROP", "Before SpawnPet type=%d at %d,%d board=%08X", pt, x, y, board);
            __try {
                // v6.6: SpawnPet epilogue is `ret 0x14` = FIVE stack args
                // (type,x,y,flag1,flag2) like the game's own push 1/0/y/x/type.
                // v6.5 passed only four -> esp drifted 4 bytes -> game thread
                // stack corruption -> hard crash shortly after (no EXCEPTION).
                g_SpawnPet((void*)board, 0, pt, x, y, 0, 1);
            } __except (CrashFilter(GetExceptionInformation())) {
                LOGS("DROP", "SpawnPet %d raised - disabled", pt);
                g_SpawnPet = 0;
                return;
            }
            LOGS("DROP", "After SpawnPet");
            LOGS("DROP", "reward ok pet type=%d at %d,%d board=%08X", pt, x, y, board);
        } else if (g_AddShells && profile) {
            int v = kShellValue[MyRand() % 6];
            LOGS("DROP", "Before AddShells pet fallback +%d", v);
            g_AddShells((void*)profile, 0, v);
            LOGS("DROP", "After AddShells pet fallback");
            LOGS("DROP", "pet drop (no dispatcher) -> shells +%d", v);
        }
    } else if (kind == kAlienIdx) {
        // v4.4: SpawnThing types 1..7 single aliens, 8 gus - native warp + sfx
        if (g_SpawnThing && board) {
            static const int types[] = {1, 2, 3, 4, 5, 6, 7, 8};
            int ty = types[MyRand() % (sizeof(types) / sizeof(types[0]))];
            int x = 40 + (int)(MyRand() % 520);
            int y = 50 + (int)(MyRand() % 60);
            LOGS("DROP", "Before SpawnThing type=%d at %d,%d board=%08X", ty, x, y, board);
            __try {
                g_SpawnThing((void*)board, 0, ty, x, y, 1);
            } __except (CrashFilter(GetExceptionInformation())) {
                LOGS("DROP", "SpawnThing %d raised - disabled", ty);
                g_SpawnThing = 0;
                return;
            }
            LOGS("DROP", "After SpawnThing");
            LOGS("DROP", "reward ok alien type=%d at %d,%d board=%08X", ty, x, y, board);
        }
    } else {
        // v4.9.2: user request - money kinds burst 1..3 RANDOM coins
        // (silver/gold/diamond/star mix) AT THE GIFT BOX position.
        // CN money = the reworked class (vt 0x674A44) spawned via
        // Board::SpawnMoneyCoin 0x4AC6E0; Draw 0x4091B0 type map:
        // 1/8 silver, 2/9 gold, 3/0xA star, 4/0xB + 5/0xC diamond,
        // 6/0xD pearl, 7/0xE moneybag.  Reference sites pass type 4
        // and 5 - both diamond-row cels; silver/gold are 1/2.
        int mi = kind - kMoneyFirst;
        if (g_SpawnMoneyCoin && board) {
            // burst origin = the gift box location; caller passes it via
            // g_execX/g_execY (set from the Gift slot before WM_GB_DROP).
            int bx = g_execX, by = g_execY;
            if (bx <= 0) { bx = 40 + (int)(MyRand() % 520); by = 60; }
            int lo = g_cfg.coinBurstMin, hi = g_cfg.coinBurstMax;
            if (lo < 1) lo = 1;
            if (hi < lo) hi = lo;
            int n = lo + (int)(MyRand() % (u32)(hi - lo + 1));  // config burst
            // v6.9.2 jackpot: start 0.01%, +0.1% per box opened (stacking),
            // on hit burst 5 chests instead of the normal mix.
            g_jackpotAcc += g_cfg.jackpotStep;   // this box adds its step
            int jp = g_cfg.jackpotPct + (g_jackpotAcc / 100);
            BOOL jackpot = FALSE;
            if (jp > 0 && (int)(MyRand() % 100000) < jp * 100) {
                jackpot = TRUE;
                n = 5;
                LOGS("REWARD", "*** JACKPOT! chance=%.2f%% (base 0.0%d%% + accumulated %d) -> 5 CHESTS ***",
                    jp / 100.0, g_cfg.jackpotPct, g_jackpotAcc / 100);
                g_jackpotAcc = 0;   // reset after a hit
            }
            else {
                LOGS("REWARD", "jackpot roll: chance=%.2f%% acc=%d (no hit)", jp / 100.0, g_jackpotAcc / 100);
            }
            int ctPool[8], ctW[8], ctTotal = 0, ctN = 0;
            for (int i = 0; i < 6; i++) {
                int t = g_cfg.coinTypes[i];
                if (t >= 1 && t <= 7) {          // v6: face-value odds
                    ctPool[ctN] = t;
                    ctW[ctN] = CoinWeightOf(t);
                    ctTotal += ctW[ctN];
                    ctN++;
                }
            }
            if (!ctN) { ctPool[0] = 1; ctW[0] = 200; ctTotal = 200; ctN = 1; }
            BOOL raised = FALSE;
            __try {
                for (int c = 0; c < n; c++) {
                    // weighted pick from the value table; jackpot forces all-chest
                    int ct = ctPool[0];
                    if (jackpot) { ct = 7; }
                    else {
                        int rw = (int)(MyRand() % (u32)ctTotal);
                        for (int i = 0; i < ctN; i++) {
                            rw -= ctW[i];
                            if (rw < 0) { ct = ctPool[i]; break; }
                        }
                    }
                    // v4.9.5: coins must spawn MID-AIR.  The box opens at
                    // the floor (by~390); coins spawned there are already
                    // "landed" (runtime proof: iy=391..403 at spawn, vy
                    // written to [0x188] gets zeroed by the floor handler
                    // and physics stops).  Spawn 130..230px above the box
                    // and let native gravity drop them onto the floor =
                    // the pop-out arc.  Small upward vy adds a hop.
                    int ox = bx + (int)(MyRand() % 61) - 30;              // scatter +-30
                    int oy = by - 130 - (int)(MyRand() % 101);            // 130..230 above box
                    // v6.8: DO NOT write [0x188]/[0x190].  Every coin burst
                    // since v4.9.5 ends in an STL-corruption crash
                    // (EXCEPTION @004FE810 / @005ABF92 = _STL_VERIFY inside
                    // container walks right after the spawn).  Static
                    // analysis of the REAL money class says X dbl=[0x170],
                    // Y dbl=[0x178]; fields [0x188]/[0x190] belong to
                    // something else (likely a SexyString/vector member) -
                    // our double writes were trashing it.  Native gravity
                    // alone gives the fall; no custom velocity.
                    LOGS("DROP", "Before SpawnMoneyCoin type=%d at %d,%d (%d/%d)", ct, ox, oy, c + 1, n);
                    void* obj = g_SpawnMoneyCoin((void*)board, 0, ox, oy, ct, 0, 0.0, 0);
                    LOGS("DROP", "After SpawnMoneyCoin obj=%08X", (unsigned)(uintptr_t)obj);
                    if (obj && c == 0) {   // arm 5-sample diag on first coin
                        g_diagCoin = (u32)(uintptr_t)obj;
                        g_diagTick = GetTickCount() + 300;
                    }
                    double vy = 0.0, vx = 0.0;
                    LOGS("DROP", "drop moneycoin type=%d at %d,%d vy=%.1f vx=%.1f (burst %d/%d)",
                        ct, ox, oy, vy, vx, c + 1, n);
                }
            } __except (CrashFilter(GetExceptionInformation())) {
                LOGS("DROP", "SpawnMoneyCoin burst raised - disabled");
                g_SpawnMoneyCoin = 0;
                raised = TRUE;
            }
            if (!raised) return;
        }
        if (g_AddShells && profile) {
            LOGS("DROP", "Before AddShells +%d", kShellValue[mi]);
            g_AddShells((void*)profile, 0, kShellValue[mi]);
            LOGS("DROP", "After AddShells");
            LOGS("DROP", "drop shells +%d (%s)", kShellValue[mi], KindName(kind));
        }
    }
}

#define CK_KEY RGB(254, 0, 254)            // magenta = fully transparent

// v4.5: game-thread executor.  Runs inside the game's message pump via the
// WH_CALLWNDPROC hook below; g_execKind carries the pending drop kind.
static void ExecDropIfPending() {
    if (GetCurrentThreadId() != GetWindowThreadProcessId(g_hwnd, NULL)) return;
    if (!InterlockedExchange(&g_execPending, 0)) return;
    u32 board = GetBoard();
    if (!board) { LOGS("EXEC", "exec: board gone, drop %s skipped", KindName(g_execKind)); return; }
    LOGS("EXEC", "exec: DoDrop %s on game thread tid=%08X",
        KindName(g_execKind), (unsigned)GetCurrentThreadId());
    DoDrop(board, g_execKind);
}

// v6.2: worker-tick fed sweep (game-thread DoDrop only touches the fish once
// at spawn; the repeat top-up runs here at 2s cadence while fish are alive)
static void FedTick() { FedSweep(); }

static LRESULT CALLBACK CWPProc(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION && lp) {
        const CWPSTRUCT* c = (const CWPSTRUCT*)lp;
        if (c->message == WM_GB_EXEC && c->hwnd == g_hwnd)
            ExecDropIfPending();
    }
    return CallNextHookEx(g_cwpHook, code, wp, lp);
}

// v7.1: ModMenu pre-mod bridge (registry driven).  At load we register our
// button with ModMenu (IQModMenuRegisterBtn): icon g_dib_MENUICON + trigger
// code 6.  ModMenu draws one slot per registered button and, on click,
// publishes the button's trigger code in Local\ModMenu_Selection; the poll
// below turns trigger 6 into "press G" (the gift button).
#define GIFT_TRIGGER 6
#define GIFT_COST    150
#define GIFT_PRICE   "$150"      // v7.5: shown under the ModMenu slot icon
static HANDLE g_mmMap, g_mmEvent;
static DWORD  g_mmSeq;            // last consumed seq (0 = nothing yet)
static IqModMenuSel* g_mmView;
static volatile LONG g_mmTrigger; // gift button pressed (= press G)

static void RegisterWithModMenu() {
    BOOL ok = IQModMenuRegisterBtnPrice("GiftBox", GIFT_TRIGGER, g_dib_MENUICON,
                                        GIFT_PRICE);
    LOGS("HOOK", "modmenu register: %s (trigger=%d price=%s)",
        ok ? "ok" : "FAILED (ModMenu registry busy/unavailable?)", GIFT_TRIGGER,
        GIFT_PRICE);
}

static void ModMenuPoll() {
    if (!IQModMenuPollSel(&g_mmMap, &g_mmEvent, &g_mmView, &g_mmSeq)) return;
    IqModMenuSel* p = g_mmView;
    if (p->button == GIFT_TRIGGER) {
        InterlockedExchange(&g_mmTrigger, 1);
        LOGS("CLICK", "modmenu trigger: gift button (seq=%u)", (unsigned)p->seq);
    } else {
        LOGS("CLICK", "modmenu: foreign trigger %u ignored (seq=%u)",
            (unsigned)p->button, (unsigned)p->seq);
    }
}

static int PickKind() {
    // v6 value-based odds: fish weighted by Emporium price (cheap =
    // common), money by face value (silver common, bag rarest), pets
    // and aliens fixed medium weights from mod.ini.
    int wFish[kFishMax];
    int total = 0;
    if (g_cfg.fish && g_cfg.fishWeight > 0) {
        for (int i = 0; i < kFishMax; i++) {
            wFish[i] = FishWeightOf(i);
            total += wFish[i];
        }
    } else {
        for (int i = 0; i < kFishMax; i++) wFish[i] = 0;
    }
    int wPet   = (g_cfg.pets   && g_cfg.petWeight   > 0) ? g_cfg.petWeight   : 0;
    int wAlien = (g_cfg.aliens && g_cfg.alienWeight > 0) ? g_cfg.alienWeight : 0;
    int wMoney = (g_cfg.money  && g_cfg.moneyWeight  > 0) ? g_cfg.moneyWeight : 0;
    total += wPet + wAlien + wMoney;
    // v6.7: all families off = user wants NO drops; return -1 so the box
    // opens empty instead of forcing money coins.
    if (total <= 0) return -1;
    int r = (int)(MyRand() % (u32)total);
    for (int i = 0; i < kFishMax; i++) {
        r -= wFish[i];
        if (r < 0) return i;
    }
    r -= wPet;   if (r < 0) return kPetIdx;
    r -= wAlien; if (r < 0) return kAlienIdx;
    return kMoneyFirst;
}

// ---------------------------------------------------------------- sprites
// gift_sprites.h provides, per sprite NAME:
//   g_dib_<NAME>  : 40-byte BITMAPINFOHEADER (biHeight NEGATIVE = top-down)
//                   followed by 24bpp top-down pixel rows
//   g_mask_<NAME> : 1bpp top-down rows, 32-bit aligned, bit=1 transparent
enum SprId {
    SPR_GIFT_CLOSED = 0, SPR_GIFT_OPEN,
    SPR_SILVER, SPR_GOLD, SPR_STAR, SPR_DIAMOND, SPR_CHEST, SPR_BUG,
    SPR_PEARL,                                     // v4.5: pearl.gif 48x48
    SPR_COUNT
};

struct SprSet {
    const unsigned char* dib;
    const unsigned char* mask;                     // unused since v4.1 baking
};
static const SprSet kSpr[SPR_COUNT] = {
    {g_dib_GIFT_CLOSED, g_mask_GIFT_CLOSED},
    {g_dib_GIFT_OPEN,   g_mask_GIFT_OPEN},
    {g_dib_SP_SILVER,   g_mask_SP_SILVER},
    {g_dib_SP_GOLD,     g_mask_SP_GOLD},
    {g_dib_SP_STAR,     g_mask_SP_STAR},
    {g_dib_SP_DIAMOND,  g_mask_SP_DIAMOND},
    {g_dib_SP_CHEST,    g_mask_SP_CHEST},
    {g_dib_SP_BUG,      g_mask_SP_BUG},
    {(const unsigned char*)g_dib_SPR_PEARL, 0},    // appended v4.5, no mask
};

static HBITMAP g_bmpCol[SPR_COUNT];        // BAKED DIB section (magenta bg)
static int g_sprW[SPR_COUNT];
static int g_sprH[SPR_COUNT];

#define BAKE_MAGIC RGB(0, 0, 4)            // near-black source pixels -> key

// bake: optionally pre-scale the RAW art first (HALFTONE, once at load),
// THEN key pixels - scaling the already-keyed art averaged magenta key
// pixels into the silhouette edge = pink fringe (v4.8.1 regression).
// Scaling raw art blends black background into edges instead, which the
// key rules then remove cleanly.
static HBITMAP BakeSprite(const unsigned char* dib, int w, int h, int scalePct) {
    const BITMAPINFOHEADER* bh = (const BITMAPINFOHEADER*)dib;
    int stride = ((w * 3 + 3) / 4) * 4;
    unsigned char* buf = (unsigned char*)malloc(stride * h);
    if (!buf) return NULL;
    memcpy(buf, dib + sizeof(BITMAPINFOHEADER), stride * h);
    BOOL bufIsDib = FALSE;      // v4.8.2: buf may point at DIB memory after
                                // scaling - never free() that with free()
    if (scalePct < 100) {
        int nw = w * scalePct / 100, nh = h * scalePct / 100;
        int ns = ((nw * 3 + 3) / 4) * 4;
        BITMAPINFOHEADER si = *bh;
        si.biBitCount = 24; si.biCompression = BI_RGB;
        si.biHeight = -h; si.biSizeImage = stride * h;
        BITMAPINFOHEADER so = si;
        so.biWidth = nw; so.biHeight = -nh; so.biSizeImage = ns * nh;
        HDC sdc = GetDC(NULL);
        void *sbitsRaw = NULL, *sbitsOut = NULL;
        HBITMAP hsrc = CreateDIBSection(sdc, (const BITMAPINFO*)&si,
                                        DIB_RGB_COLORS, &sbitsRaw, NULL, 0);
        HBITMAP hdst = CreateDIBSection(sdc, (const BITMAPINFO*)&so,
                                        DIB_RGB_COLORS, &sbitsOut, NULL, 0);
        BOOL ok = FALSE;
        if (hsrc && sbitsRaw && hdst && sbitsOut) {
            memcpy(sbitsRaw, buf, stride * h);
            HDC mdc = CreateCompatibleDC(sdc);
            HDC dst = CreateCompatibleDC(sdc);
            HGDIOBJ o1 = SelectObject(mdc, hsrc);
            HGDIOBJ o2 = SelectObject(dst, hdst);
            SetStretchBltMode(dst, HALFTONE);
            SetBrushOrgEx(dst, 0, 0, NULL);
            ok = StretchBlt(dst, 0, 0, nw, nh, mdc, 0, 0, w, h, SRCCOPY);
            SelectObject(mdc, o1);
            SelectObject(dst, o2);
            DeleteDC(mdc);
            DeleteDC(dst);
        }
        if (hsrc) DeleteObject(hsrc);
        ReleaseDC(NULL, sdc);
        if (ok) {
            free(buf);
            buf = (unsigned char*)sbitsOut;
            bufIsDib = TRUE;
            w = nw; h = nh;
            stride = ns;
        } else {
            if (hdst) DeleteObject(hdst);
            LOGS("INIT", "sprite prescale failed, using 100%%");
        }
        // fall through to keying with (possibly scaled) raw pixels in buf
    }
    // ---- keying on RAW (or scaled-raw) pixels, then wrap in DIB section
    // v4.3: the generator stored RGB triples verbatim, but DIB pixels are
    // BGR - swap R<->B so the red box renders red (white ribbon unaffected).
    // v4.8.2: runs on the (optionally pre-scaled) RAW art - scaling BEFORE
    // keying means edges blend with black (keyable), not magenta (fringe).
    const BYTE kr = GetRValue(CK_KEY), kg = GetGValue(CK_KEY), kb = GetBValue(CK_KEY);
    for (int y = 0; y < h; y++) {
        unsigned char* row = buf + y * stride;
        for (int x = 0; x < w; x++) {
            unsigned char* px = row + x * 3;   // stored R, G, B (bug) -> treat as such
            unsigned char r = px[0], g = px[1], b = px[2];
            px[0] = b;                         // DIB wants B first
            px[1] = g;
            px[2] = r;
            if (b <= 4 && g <= 4 && r <= 4) {  // near-black source -> key colour
                px[0] = (BYTE)kb;
                px[1] = (BYTE)kg;
                px[2] = (BYTE)kr;
            }
            // v4.7.4: the art has dark purple-grey anti-aliased fringe
            // (R==B, G<=12, R<=120 ring pixels) around the box silhouette.
            // Key them out: box body has R!=B (dark red 128..151 vs B 0..9),
            // ribbon R!=B, so R==B is exclusively background AA.
            else if (r == b && g <= 12 && r <= 120) {
                px[0] = (BYTE)kb;
                px[1] = (BYTE)kg;
                px[2] = (BYTE)kr;
            }
        }
    }
    HDC sdc = GetDC(NULL);
    void* bits = NULL;
    BITMAPINFOHEADER out;
    memset(&out, 0, sizeof(out));
    out.biSize = sizeof(out);
    out.biWidth = w;
    out.biHeight = -h;                 // top-down
    out.biPlanes = 1;
    out.biBitCount = 24;
    out.biCompression = BI_RGB;
    out.biSizeImage = stride * h;
    HBITMAP hb = CreateDIBSection(sdc, (const BITMAPINFO*)&out,
                                  DIB_RGB_COLORS, &bits, NULL, 0);
    if (hb && bits) memcpy(bits, buf, out.biSizeImage);
    if (!bufIsDib) free(buf);          // DIB memory must NOT be free()d
    ReleaseDC(NULL, sdc);
    return hb;
}

static BOOL LoadSprites() {
    BOOL all = TRUE;
    for (int i = 0; i < SPR_COUNT; i++) {
        const BITMAPINFOHEADER* bh = (const BITMAPINFOHEADER*)kSpr[i].dib;
        int w = bh->biWidth, h = -bh->biHeight;
        // v4.8.1: gift box sprites baked at 75% (user: box was too big);
        // everything else at 100%.  DrawSprite then does a 1:1 copy.
        int pct = (i == SPR_GIFT_CLOSED || i == SPR_GIFT_OPEN) ? 75 : 100;
        g_sprW[i] = w * pct / 100;
        g_sprH[i] = h * pct / 100;
        g_bmpCol[i] = BakeSprite(kSpr[i].dib, w, h, pct);
        if (!g_bmpCol[i]) {
            all = FALSE;
            LOGS("INIT", "sprite %d bake failed", i);
        }
    }
    LOGS("INIT", "sprites %s baked (closed %dx%d, open %dx%d, coin %dx%d)",
        all ? "loaded" : "PARTIAL",
        g_sprW[SPR_GIFT_CLOSED], g_sprH[SPR_GIFT_CLOSED],
        g_sprW[SPR_GIFT_OPEN], g_sprH[SPR_GIFT_OPEN],
        g_sprW[SPR_SILVER], g_sprH[SPR_SILVER]);
    return all;
}

// plain 1:1 copy: sprites are pre-scaled at bake time - no StretchBlt in
// the paint path (fringe + flicker fix v4.8.1)
static void DrawSprite(HDC dc, int spr, int x, int y, int dw, int dh) {
    if (spr < 0 || spr >= SPR_COUNT) return;
    if (!g_bmpCol[spr]) return;
    (void)dw; (void)dh;                    // sizes fixed at bake time
    HDC mdc = CreateCompatibleDC(dc);
    HGDIOBJ oc = SelectObject(mdc, g_bmpCol[spr]);
    BitBlt(dc, x, y, g_sprW[spr], g_sprH[spr], mdc, 0, 0, SRCCOPY);
    SelectObject(mdc, oc);
    DeleteDC(mdc);
}

// ---------------------------------------------------------------- gift state machine
// phases: 0 falling -> 1 landed (pause) -> 2 open (flash + puffs + prize) -> gone
struct Gift {
    BOOL  active;
    int   phase;
    float x, y;          // top-left of the closed box, game-client coords
    float vy;            // falling speed px/s
    int   kind;          // prize index into kDrops
    DWORD phaseTick;     // tick when the current phase started
    BOOL  flashDone;     // v7.8: 250ms flash-end already logged (anim state)
};

#define GIFT_MAX 4                          // multiple boxes allowed; native
                                            // spawn calls must not overlap
static Gift g_gifts[GIFT_MAX];

static const int FLOOR_BOTTOM = 442;       // tank floor line (game coords,
                                           // Coin::Update lands ~370+72)
static DWORD g_lastTick = 0;

static BOOL AnyGiftActive() {
    for (int i = 0; i < GIFT_MAX; i++)
        if (g_gifts[i].active) return TRUE;
    return FALSE;
}

static HWND g_ov;                          // overlay window (created later)
#define WM_GB_VIS (WM_APP + 0x51)          // w=1 show, w=0 hide

// ---------------------------------------------------------------- in-game renderer (v8.0)
// Draw the gift boxes INSIDE the game's own frame instead of the layered
// overlay window: a Sexy::MemoryImage (created with the game's own
// constructor, filled with our BGRA pixels) is blitted through
// Image::BltRotated from a Board::Draw (vtable slot 26) hook - the same
// native path ZumaPet proved on the CN build
// (zumapet-mod/src/zuma_native_render.cpp).  What lands on the game's own
// surface is recorded by OBS game capture.
//   CN: MemoryImage ctor 0x5584E0, vtable 0x699E3C
//   EN: MemoryImage ctor 0x45DA10, vtable 0x5B13B4 (from the exe's RTTI)
// The ctor writes its vtable, so a wrong address is detected before the
// image object is used.
#define ING_IMG_SIZE       0x70
#define ING_IMG_W_OFF      0x24
#define ING_IMG_H_OFF      0x28
#define ING_IMG_BITS_OFF   0x38
#define ING_GFX_IMAGE_OFF  0x04
#define ING_GFX_CLIP_OFF   0x20
#define ING_GFX_MODE_OFF   0x44
#define ING_SLOT_BLT       11
#define ING_SLOT_BITS      25
#define ING_SLOT_DRAW      26
#define ING_SLOT_CREATE    30
#define ING_SLOT_GETBITS   31
#define ING_SLOT_SETMODE   32
#define ING_RING_PX        96

typedef void (__thiscall *IngCtorFn)(void*, void*);
typedef void (__thiscall *IngCreateFn)(void*, int, int);
typedef void* (__thiscall *IngGetBitsFn)(void*);
typedef void (__thiscall *IngSetModeFn)(void*, int, int);
typedef void (__thiscall *IngVoidFn)(void*);
typedef void (__thiscall *IngDrawFn)(void*, void*);
struct IngRect  { int x, y, w, h; };
// Sexy::Color is four ints (16 bytes), NOT four bytes - a 4-byte struct here
// made BltRotated read garbage as the multiply colour (grey/washed-out box).
struct IngColor { int r, g, b, a; };
typedef void (__thiscall *IngBltFn)(void*, void*, float, float,
                                    const IngRect*, const IngRect*,
                                    const IngColor*, int, double, float, float);

static volatile BOOL g_ingOk;          // images built -> overlay window unused
static BOOL g_ingTried;
static BOOL g_ingAttached;
static BOOL g_ingLogOnce;
static u32  g_ingBase;
static u32  g_ingImgSize;
static void* g_ingOrigDraw;
static void* g_ingImg[SPR_COUNT];
static int   g_ingW[SPR_COUNT], g_ingH[SPR_COUNT];
static void* g_ingRing;
static unsigned char* g_ingRingBuf;
static CRITICAL_SECTION g_giftCS;
static BOOL g_giftCSInit;

static BOOL IngReadable(const void* p, size_t n) {
    uintptr_t a = (uintptr_t)p, end = a + n;
    if (!a || end < a) return FALSE;
    while (a < end) {
        MEMORY_BASIC_INFORMATION mbi;
        if (!VirtualQuery((const void*)a, &mbi, sizeof(mbi))) return FALSE;
        if (mbi.State != MEM_COMMIT) return FALSE;
        if (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) return FALSE;
        a = (uintptr_t)mbi.BaseAddress + mbi.RegionSize;
    }
    return TRUE;
}

// Raw sprite (40-byte BITMAPINFOHEADER + 24bpp rows, stored R,G,B, top-down)
// -> straight-alpha BGRA for the game image.  Pre-scale + key rules are the
// same as BakeSprite (v4.8.x), but keyed pixels become alpha 0 instead of
// the magenta colour key.
static unsigned char* BakeIngPixels(const unsigned char* dib, int w, int h,
                                    int scalePct, int* outW, int* outH) {
    const BITMAPINFOHEADER* bh = (const BITMAPINFOHEADER*)dib;
    int stride = ((w * 3 + 3) / 4) * 4;
    unsigned char* buf = (unsigned char*)malloc((size_t)stride * h);
    if (!buf) return NULL;
    memcpy(buf, dib + sizeof(BITMAPINFOHEADER), (size_t)stride * h);
    HBITMAP hdst = NULL;
    BOOL bufIsDib = FALSE;
    if (scalePct < 100) {
        int nw = w * scalePct / 100, nh = h * scalePct / 100;
        int ns = ((nw * 3 + 3) / 4) * 4;
        BITMAPINFOHEADER si = *bh;
        si.biBitCount = 24; si.biCompression = BI_RGB;
        si.biHeight = -h; si.biSizeImage = stride * h;
        BITMAPINFOHEADER so = si;
        so.biWidth = nw; so.biHeight = -nh; so.biSizeImage = ns * nh;
        HDC sdc = GetDC(NULL);
        void *sbitsRaw = NULL, *sbitsOut = NULL;
        HBITMAP hsrc = CreateDIBSection(sdc, (const BITMAPINFO*)&si,
                                        DIB_RGB_COLORS, &sbitsRaw, NULL, 0);
        HBITMAP hdst2 = CreateDIBSection(sdc, (const BITMAPINFO*)&so,
                                         DIB_RGB_COLORS, &sbitsOut, NULL, 0);
        BOOL ok = FALSE;
        if (hsrc && sbitsRaw && hdst2 && sbitsOut) {
            memcpy(sbitsRaw, buf, (size_t)stride * h);
            HDC mdc = CreateCompatibleDC(sdc);
            HDC dst = CreateCompatibleDC(sdc);
            HGDIOBJ o1 = SelectObject(mdc, hsrc);
            HGDIOBJ o2 = SelectObject(dst, hdst2);
            SetStretchBltMode(dst, HALFTONE);
            SetBrushOrgEx(dst, 0, 0, NULL);
            ok = StretchBlt(dst, 0, 0, nw, nh, mdc, 0, 0, w, h, SRCCOPY);
            SelectObject(mdc, o1);
            SelectObject(dst, o2);
            DeleteDC(mdc);
            DeleteDC(dst);
        }
        if (hsrc) DeleteObject(hsrc);
        ReleaseDC(NULL, sdc);
        if (ok) {
            free(buf);
            buf = (unsigned char*)sbitsOut;
            bufIsDib = TRUE;
            hdst = hdst2;
            w = nw; h = nh; stride = ns;
        } else {
            if (hdst2) DeleteObject(hdst2);
            LOGS("ING", "sprite prescale failed, using 100%%");
        }
    }
    unsigned char* out = (unsigned char*)malloc((size_t)w * h * 4);
    if (out) {
        for (int y = 0; y < h; y++) {
            const unsigned char* row = buf + (size_t)y * stride;
            unsigned char* o = out + (size_t)y * w * 4;
            for (int x = 0; x < w; x++) {
                const unsigned char* px = row + x * 3;
                unsigned char r = px[0], g = px[1], b = px[2];
                BOOL key = (b <= 4 && g <= 4 && r <= 4) ||
                           (r == b && g <= 12 && r <= 120);
                if (key) { o[0] = o[1] = o[2] = o[3] = 0; }
                else { o[0] = b; o[1] = g; o[2] = r; o[3] = 255; }
                o += 4;
            }
        }
        *outW = w; *outH = h;
    }
    if (bufIsDib) { if (hdst) DeleteObject(hdst); }
    else free(buf);
    return out;
}

static void* IngMakeImage(u32 app, int w, int h, const unsigned char* bgra) {
    u32 base = g_ingBase;
    u32 ctor = base + (g_gp->en ? 0x5DA10u : 0x1584E0u);
    u32 expected = base + (g_gp->en ? 0x1B13B4u : 0x299E3Cu);
    u32 obj = (u32)(uintptr_t)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, ING_IMG_SIZE);
    if (!obj) return NULL;
    ((IngCtorFn)(uintptr_t)ctor)((void*)(uintptr_t)obj, (void*)(uintptr_t)app);
    if (Rd32(obj) != expected) {
        LOGS("ING", "MemoryImage ctor check FAILED: vptr=%08X want %08X", Rd32(obj), expected);
        return NULL;
    }
    ((IngCreateFn)(uintptr_t)Rd32(expected + ING_SLOT_CREATE * 4))((void*)(uintptr_t)obj, w, h);
    ((IngGetBitsFn)(uintptr_t)Rd32(expected + ING_SLOT_GETBITS * 4))((void*)(uintptr_t)obj);
    ((IngSetModeFn)(uintptr_t)Rd32(expected + ING_SLOT_SETMODE * 4))((void*)(uintptr_t)obj, 1, 1);
    u32 iw = Rd32(obj + ING_IMG_W_OFF), ih = Rd32(obj + ING_IMG_H_OFF);
    u32 bits = Rd32(obj + ING_IMG_BITS_OFF);
    if (iw != (u32)w || ih != (u32)h || !bits ||
        !IngReadable((void*)(uintptr_t)bits, (size_t)w * h * 4)) {
        LOGS("ING", "MemoryImage bad: %ux%u bits=%08X (want %dx%d)", iw, ih, bits, w, h);
        return NULL;
    }
    memcpy((void*)(uintptr_t)bits, bgra, (size_t)w * h * 4);
    ((IngVoidFn)(uintptr_t)Rd32(expected + ING_SLOT_BITS * 4))((void*)(uintptr_t)obj);
    return (void*)(uintptr_t)obj;
}

// ---- external sprite files: mods\GiftBox\sprites\*.png (GDI+, alpha kept) ----
static ULONG_PTR g_gdipToken = 0;
static BOOL GdipInit(void) {
    if (g_gdipToken) return TRUE;
    GdiplusStartupInput in;
    in.GdiplusVersion = 1; in.DebugEventCallback = NULL;
    in.SuppressBackgroundThread = FALSE; in.SuppressExternalCodecs = FALSE;
    return GdiplusStartup(&g_gdipToken, &in, NULL) == Ok;
}
// Loads a PNG into a top-down BGRA buffer (per-pixel alpha preserved). Caller frees.
static unsigned char* LoadPngBgra(const char* path, int* outW, int* outH) {
    *outW = *outH = 0;
    if (!GdipInit()) return NULL;
    WCHAR wpath[MAX_PATH * 2];
    if (!MultiByteToWideChar(CP_ACP, 0, path, -1, wpath, MAX_PATH * 2)) return NULL;
    Bitmap bmp(wpath, FALSE);
    if (bmp.GetLastStatus() != Ok) return NULL;
    const UINT w = bmp.GetWidth(), h = bmp.GetHeight();
    unsigned char* out = NULL;
    if (w && h && w <= 512 && h <= 512) {
        Rect r(0, 0, (INT)w, (INT)h);
        BitmapData bd;
        if (bmp.LockBits(&r, ImageLockModeRead, PixelFormat32bppARGB, &bd) == Ok) {
            out = (unsigned char*)malloc((size_t)w * h * 4);
            if (out) for (UINT y = 0; y < h; y++)
                memcpy(out + (size_t)y * w * 4,
                       (const unsigned char*)bd.Scan0 + (INT_PTR)y * bd.Stride, (size_t)w * 4);
            bmp.UnlockBits(&bd);
        }
    }
    if (out) { *outW = (int)w; *outH = (int)h; }
    return out;
}
// mods\GiftBox\sprites\<name>: absolute (next to the game exe) first, then relative.
static BOOL LoadModSprite(const char* name, unsigned char** bgra, int* w, int* h) {
    char exe[MAX_PATH]; exe[0] = 0;
    char path[MAX_PATH * 2];
    DWORD n = GetModuleFileNameA(NULL, exe, MAX_PATH);
    if (n > 0 && n < MAX_PATH) {
        char* slash = strrchr(exe, '\\');
        if (slash) {
            *slash = 0;
            sprintf(path, "%s\\mods\\GiftBox\\sprites\\%s", exe, name);
            *bgra = LoadPngBgra(path, w, h);
            if (*bgra) return TRUE;
        }
    }
    sprintf(path, "mods\\GiftBox\\sprites\\%s", name);
    *bgra = LoadPngBgra(path, w, h);
    return *bgra != NULL;
}

static BOOL IngInitImages(u32 app) {
    static const char* const kPngName[SPR_GIFT_OPEN + 1] = { "gift_closed.png", "gift_open.png" };
    for (int i = 0; i < SPR_COUNT; i++) {
        const BITMAPINFOHEADER* bh = (const BITMAPINFOHEADER*)kSpr[i].dib;
        int w0 = bh->biWidth, h0 = -bh->biHeight;
        int pct = (i == SPR_GIFT_CLOSED || i == SPR_GIFT_OPEN) ? 75 : 100;
        int w = 0, h = 0;
        unsigned char* bgra = NULL;
        if (i <= SPR_GIFT_OPEN) {
            if (LoadModSprite(kPngName[i], &bgra, &w, &h))
                LOGS("ING", "sprite %d from file %s %dx%d", i, kPngName[i], w, h);
            else
                LOGS("ING", "sprite %d: %s missing, using built-in", i, kPngName[i]);
        }
        if (!bgra) {
        bgra = BakeIngPixels(kSpr[i].dib, w0, h0, pct, &w, &h);
        if (!bgra) { LOGS("ING", "bake %d failed", i); return FALSE; }
        }
        if (i == SPR_GIFT_CLOSED && GetEnvironmentVariableA("GIFTBOX_INGTEST", NULL, 0)) {
            // debug swatch: red | green | blue | white | grey | red@50% alpha
            static const unsigned char sw[6][4] = {
                {0,0,255,255},{0,255,0,255},{255,0,0,255},{255,255,255,255},
                {128,128,128,255},{0,0,255,128}};
            for (int y = 0; y < h; y++) for (int x = 0; x < w; x++)
                memcpy(bgra + ((size_t)y * w + x) * 4, sw[(x * 6) / w], 4);
        }
        g_ingImg[i] = IngMakeImage(app, w, h, bgra);
        free(bgra);
        if (!g_ingImg[i]) { LOGS("ING", "image %d failed", i); return FALSE; }
        g_ingW[i] = w; g_ingH[i] = h;
    }
    g_ingRingBuf = (unsigned char*)calloc((size_t)ING_RING_PX * ING_RING_PX * 4, 1);
    if (g_ingRingBuf)
        g_ingRing = IngMakeImage(app, ING_RING_PX, ING_RING_PX, g_ingRingBuf);
    LOGS("ING", "in-game images ready: closed %dx%d open %dx%d ring=%s",
         g_ingW[SPR_GIFT_CLOSED], g_ingH[SPR_GIFT_CLOSED],
         g_ingW[SPR_GIFT_OPEN], g_ingH[SPR_GIFT_OPEN],
         g_ingRing ? "ok" : "none");
    return TRUE;
}

static void IngFillRing(int radius) {
    const int S = ING_RING_PX, c = S / 2;
    memset(g_ingRingBuf, 0, (size_t)S * S * 4);
    for (int y = 0; y < S; y++) {
        for (int x = 0; x < S; x++) {
            float dx = (float)(x - c), dy = (float)(y - c);
            float d = sqrtf(dx * dx + dy * dy);
            float a = 0.0f;
            if (d >= radius - 1.0f && d <= radius + 1.0f) a = 1.0f;
            else if (d >= radius - 2.0f && d < radius - 1.0f) a = d - (radius - 2.0f);
            else if (d > radius + 1.0f && d <= radius + 2.0f) a = (radius + 2.0f) - d;
            if (a <= 0.0f) continue;
            unsigned char* o = g_ingRingBuf + ((size_t)y * S + x) * 4;
            o[0] = 210; o[1] = 255; o[2] = 255;   // B,G,R -> RGB(255,255,210)
            o[3] = (unsigned char)(a * 255.0f + 0.5f);
        }
    }
    u32 ring = (u32)(uintptr_t)g_ingRing;
    u32 bits = Rd32(ring + ING_IMG_BITS_OFF);
    if (bits && IngReadable((void*)(uintptr_t)bits, (size_t)S * S * 4)) {
        memcpy((void*)(uintptr_t)bits, g_ingRingBuf, (size_t)S * S * 4);
        u32 rvt = Rd32(ring);
        if (rvt) ((IngVoidFn)(uintptr_t)Rd32(rvt + ING_SLOT_BITS * 4))((void*)(uintptr_t)ring);
    }
}

static void IngDrawGifts(void* graphics) {
    u32 gfx = (u32)(uintptr_t)graphics;
    if (!IngReadable((void*)(uintptr_t)gfx, 0x48)) return;
    u32 dest = Rd32(gfx + ING_GFX_IMAGE_OFF);
    if (!dest) return;
    u32 dvt = Rd32(dest);
    if (dvt < g_ingBase || dvt >= g_ingBase + g_ingImgSize) return;
    u32 blt = Rd32(dvt + ING_SLOT_BLT * 4);
    if (blt < g_ingBase || blt >= g_ingBase + g_ingImgSize) return;
    IngRect clip;
    clip.x = (int)Rd32(gfx + ING_GFX_CLIP_OFF);
    clip.y = (int)Rd32(gfx + ING_GFX_CLIP_OFF + 4);
    clip.w = (int)Rd32(gfx + ING_GFX_CLIP_OFF + 8);
    clip.h = (int)Rd32(gfx + ING_GFX_CLIP_OFF + 12);
    if (clip.w <= 0 || clip.h <= 0) { clip.x = 0; clip.y = 0; clip.w = 640; clip.h = 480; }
    int mode = (int)Rd32(gfx + ING_GFX_MODE_OFF);
    IngColor white = { 255, 255, 255, 255 };

    if (!g_ingLogOnce) {
        g_ingLogOnce = TRUE;
        LOGS("ING", "first in-game draw: graphics=%08X dest=%08X dvt=%08X blt=%08X mode=%d clip=%d,%d,%d,%d",
             gfx, dest, dvt, blt, mode, clip.x, clip.y, clip.w, clip.h);
    }
    Gift snap[GIFT_MAX];
    if (g_giftCSInit) EnterCriticalSection(&g_giftCS);
    memcpy(snap, g_gifts, sizeof(snap));
    if (g_giftCSInit) LeaveCriticalSection(&g_giftCS);

    DWORD now = GetTickCount();
    for (int i = 0; i < GIFT_MAX; i++) {
        Gift& g = snap[i];
        if (!g.active) continue;
        int gw = g_ingW[SPR_GIFT_CLOSED], gh = g_ingH[SPR_GIFT_CLOSED];
        if (g.phase < 2) {
            IngRect src = { 0, 0, gw, gh };
            ((IngBltFn)(uintptr_t)blt)((void*)(uintptr_t)dest, g_ingImg[SPR_GIFT_CLOSED],
                g.x, g.y, &src, &clip, &white, mode, 0.0, gw * 0.5f, gh * 0.5f);
        } else {
            int ow = g_ingW[SPR_GIFT_OPEN], oh = g_ingH[SPR_GIFT_OPEN];
            IngRect src = { 0, 0, ow, oh };
            ((IngBltFn)(uintptr_t)blt)((void*)(uintptr_t)dest, g_ingImg[SPR_GIFT_OPEN],
                g.x - 5.0f, g.y + gh - oh + 6.0f, &src, &clip, &white, mode, 0.0,
                ow * 0.5f, oh * 0.5f);
            DWORD age = now - g.phaseTick;
            if (age < 250 && g_ingRing) {
                int rc = ING_RING_PX / 2;
                int cx = (int)g.x + gw / 2 - rc;
                int cy = (int)g.y + gh / 2 - rc;
                IngFillRing(10 + (int)age * 2 / 5);
                IngRect rsrc = { 0, 0, ING_RING_PX, ING_RING_PX };
                ((IngBltFn)(uintptr_t)blt)((void*)(uintptr_t)dest, g_ingRing,
                    (float)cx, (float)cy, &rsrc, &clip, &white, mode, 0.0,
                    (float)rc, (float)rc);
            }
        }
    }
}

static void __fastcall IngBoardDrawHook(void* self, void* unused, void* graphics) {
    (void)unused;
    if (g_ingOrigDraw)
        ((IngDrawFn)g_ingOrigDraw)(self, graphics);
    if (!g_ingOk || !graphics) return;
    if (!AnyGiftActive()) return;
    if (BoardPaused() || !GameIsForeground()) return;
    IngDrawGifts(graphics);
}

static void IngAttach() {
    if (g_ingAttached) return;
    u32 board = GetBoard();
    if (!board) return;
    u32 vt = Rd32(board);
    if (vt < g_ingBase || vt >= g_ingBase + g_ingImgSize) return;
    if (!IngReadable((void*)(uintptr_t)vt, 0x80)) return;
    u32 orig = Rd32(vt + ING_SLOT_DRAW * 4);
    if (orig < g_ingBase || orig >= g_ingBase + g_ingImgSize) {
        // Another mod (ModMenu) may already have hooked this slot; chain on.
        MEMORY_BASIC_INFORMATION mbi;
        if (!VirtualQuery((void*)(uintptr_t)orig, &mbi, sizeof(mbi)) ||
            mbi.State != MEM_COMMIT ||
            !(mbi.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE))) {
            LOGS("ING", "board vt=%08X slot26=%08X not a code pointer - no hook", vt, orig);
            return;
        }
        LOGS("ING", "slot 26 already hooked by another module (%08X) - chaining", orig);
    }
    DWORD oldp = 0;
    if (!VirtualProtect((void*)(uintptr_t)(vt + ING_SLOT_DRAW * 4), 4, PAGE_READWRITE, &oldp)) {
        LOGS("ING", "VirtualProtect vtable failed gle=%u", (unsigned)GetLastError());
        return;
    }
    *(volatile u32*)(uintptr_t)(vt + ING_SLOT_DRAW * 4) = (u32)(uintptr_t)&IngBoardDrawHook;
    VirtualProtect((void*)(uintptr_t)(vt + ING_SLOT_DRAW * 4), 4, oldp, &oldp);
    g_ingOrigDraw = (void*)(uintptr_t)orig;
    g_ingAttached = TRUE;
    LOGS("ING", "board vt=%08X hooked: Draw slot 26 %08X -> %08X",
         vt, orig, (u32)(uintptr_t)&IngBoardDrawHook);
}

// called from the overlay thread's 33 ms WM_TIMER
static void IngTick() {
    if (!g_ingOk) {
        if (g_ingTried) return;
        u32 app = AppGlobal();
        if (!app || !GetBoard()) return;     // wait until a tank exists
        g_ingTried = TRUE;
        g_ingBase = (u32)(uintptr_t)GetModuleHandleA(NULL);
        g_ingImgSize = 0;
        {
            IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)(uintptr_t)g_ingBase;
            if (dos && dos->e_magic == IMAGE_DOS_SIGNATURE) {
                IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(uintptr_t)(g_ingBase + dos->e_lfanew);
                if (nt && nt->Signature == IMAGE_NT_SIGNATURE)
                    g_ingImgSize = nt->OptionalHeader.SizeOfImage;
            }
        }
        LOGS("ING", "init: base=%08X size=%08X app=%08X board=%08X profile=%s",
             g_ingBase, g_ingImgSize, app, GetBoard(), g_gp->name);
        if (!IngInitImages(app)) {
            LOGS("ING", "in-game renderer unavailable - keeping the overlay window");
            return;
        }
        g_ingOk = TRUE;
        if (g_ov && IsWindow(g_ov)) PostMessageA(g_ov, WM_GB_VIS, 0, 0);
    }
    if (!g_ingAttached) IngAttach();
}

// called every WM_TIMER (~33ms) on the overlay thread
static void TickGifts() {
    // v4.8.3 coin diag: 1s after a drop, dump the coin object's own fields
    // (x/y ints, y-pos dbl, y-vel dbl, floor counter, update state)
    // v4.9.4: 5 samples 150ms apart to SEE which fields move per frame
    // (money ctor maps x-dbl=[0x170] y-dbl=[0x178] vy=[0x188] vx=[0x190]
    //  state=[0x204]; corpse Coin had x-dbl=[0x180] instead — the
    //  physics 0x41D6F0 reads [0x180] as X, so which one actually
    //  drives the money object is what this diag answers)
    // v7.7: coin-field diag layout is CN-only (EN coin object is 0x1C8, the
    // CN field offsets below would read past the object) - skip on EN.
    if (g_diagCoin && g_gp->diagOn) {
        u32 c = g_diagCoin;
        DWORD nowd = GetTickCount();
        if (nowd >= g_diagTick) {
            static int s_diagSeq = 0;
            double xpos = *(volatile double*)(uintptr_t)(c + 0x170);
            double ypos = *(volatile double*)(uintptr_t)(c + 0x178);
            double f188 = *(volatile double*)(uintptr_t)(c + 0x188);
            double f190 = *(volatile double*)(uintptr_t)(c + 0x190);
            LOGS("REWARD", "coin diag %d: x=%d y=%d xd=%.2f yd=%.2f f188=%.2f f190=%.2f state=%d",
                s_diagSeq++, (s32)Rd32(c + 0x40), (s32)Rd32(c + 0x44),
                xpos, ypos, f188, f190,
                (s32)Rd32(c + 0x204));
            if (s_diagSeq >= 5) { s_diagSeq = 0; g_diagCoin = 0; }
            else g_diagTick = nowd + 150;
        }
    }
    DWORD now = GetTickCount();
    DWORD dt = now - g_lastTick;
    if (dt > 100) dt = 100;
    g_lastTick = now;
    // v4.4: scene gate - leaving the tank (menu / mode out of range / no board)
    // kills every entity and hides the overlay; fixes the "gift on the menu"
    // and "one box never disappears" reports (v4.3 had no gating at all)
    u32 board = GetBoard();
    u32 mode = GetMode();
    if (!board || mode > 4) {
        BOOL had = AnyGiftActive();
        if (had) LOGS("DESTROY", "scene gate: clearing active gift boxes (board=%08X mode=%u)", board, mode);
        if (g_giftCSInit) EnterCriticalSection(&g_giftCS);
        memset(g_gifts, 0, sizeof(g_gifts));
        if (g_giftCSInit) LeaveCriticalSection(&g_giftCS);
        if (g_ov && IsWindow(g_ov)) {
            if (had || IsWindowVisible(g_ov)) {
                InvalidateRect(g_ov, NULL, FALSE);
                PostMessageA(g_ov, WM_GB_VIS, 0, 0);
                LOGS("INIT", "scene gate: left tank (board=%08X mode=%u) - overlay hidden",
                    board, mode);
            }
        }
        g_lastTick = now;
        return;
    }
    // v7.10: paused (ESC pause menu / game in background) - freeze the
    // falling boxes and hide the overlay; spawning is blocked while paused
    if (BoardPaused()) {
        if (g_ov && IsWindow(g_ov) && IsWindowVisible(g_ov))
            PostMessageA(g_ov, WM_GB_VIS, 0, 0);
        g_lastTick = now;
        return;
    }
    // in-tank: make sure the overlay is visible again (overlay mode only -
    // once the in-game renderer is up the window stays hidden)
    if (!g_ingOk && g_ov && IsWindow(g_ov) && !IsWindowVisible(g_ov))
        PostMessageA(g_ov, WM_GB_VIS, 1, 0);
    if (g_giftCSInit) EnterCriticalSection(&g_giftCS);
    for (int i = 0; i < GIFT_MAX; i++) {
        Gift& g = g_gifts[i];
        if (!g.active) continue;
        int closedH = g_sprH[SPR_GIFT_CLOSED];  // v4.8.1: pre-scaled at bake
        int landY = FLOOR_BOTTOM - closedH;
        if (g.phase == 0) {
            g.y += g.vy * dt / 1000.0f;
            if (g.y >= landY) {
                g.y = (float)landY;
                g.phase = 1;
                g.phaseTick = now;
                LOGS("LAND", "gift #%d addr=%08X landed x=%.0f y=%.0f phase=FALL->LANDED state=active",
                     i, (unsigned)(uintptr_t)&g, g.x, g.y);
            }
        } else if (g.phase == 1) {
            if (now - g.phaseTick >= 900) {
                DWORD waitedOpen = now - g.phaseTick;
                g.phase = 2;
                g.phaseTick = now;
                g.flashDone = FALSE;
                // v4.9.2: carry the burst origin (gift box position, tank
                // coords) so money bursts spawn AT the box, not at random.
                // v7.8: write these BEFORE posting - the worker may run
                // before the next line otherwise.
                g_execX = (int)g.x;
                g_execY = (int)g.y + closedH / 2;
                LOGS("OPEN", "gift #%d addr=%08X phase LANDED->OPEN kind=%s anim=flash start (waited %lu ms)",
                     i, (unsigned)(uintptr_t)&g, KindName(g.kind), (unsigned long)waitedOpen);
                // burst visuals run here; the NATIVE drop must happen on the
                // worker thread (calling game spawns from this thread crashed
                // C0000005 racing the game thread's object lists)
                if (!PostThreadMessageA(g_workerTid, WM_GB_DROP, g.kind, i))
                    LOGS("OPEN", "gift #%d PostThreadMessage WM_GB_DROP FAILED gle=%u",
                         i, (unsigned)GetLastError());
                else
                    LOGS("OPEN", "gift #%d WM_GB_DROP posted to worker tid=%08X kind=%s",
                         i, (unsigned)g_workerTid, KindName(g.kind));
                // v4.8: NO overlay sprite burst - user wants ONLY the game's
                // own native coins/fish (no custom coin images at all).
                // The native DropCoin/spawn already provides the visuals.
            }
        } else if (g.phase == 2) {
            if (!g.flashDone && now - g.phaseTick >= 250) {
                g.flashDone = TRUE;
                LOGS("ANIM", "gift #%d flash ring end (250 ms) - open box visible", i);
            }
            if (now - g.phaseTick >= 1100) {
                g.active = FALSE;
                LOGS("DESTROY", "gift #%d addr=%08X open animation end (1100 ms) -> released active=0",
                     i, (unsigned)(uintptr_t)&g);
            }
        }
    }
    if (g_giftCSInit) LeaveCriticalSection(&g_giftCS);
}

// ---------------------------------------------------------------- overlay
// StoreRefresh-proven recipe: layered popup owned by the game window,
// SLWA colorkey, WM_TIMER repaint, full message pump on a dedicated thread.
// (g_ov / WM_GB_VIS declared before TickGifts - the scene gate needs them)
static volatile LONG g_paintOk;            // first successful paint sentinel

static RECT g_clientRect;
static BOOL g_clientValid = FALSE;

static void UpdateClientRect() {
    if (!g_hwnd || !IsWindow(g_hwnd)) { g_clientValid = FALSE; return; }
    RECT cl;
    if (!GetClientRect(g_hwnd, &cl) || cl.right < 400 || cl.bottom < 300) {
        g_clientValid = FALSE;
        return;
    }
    POINT pt = {0, 0};
    ClientToScreen(g_hwnd, &pt);
    g_clientRect.left   = pt.x;
    g_clientRect.top    = pt.y;
    g_clientRect.right  = pt.x + cl.right;
    g_clientRect.bottom = pt.y + cl.bottom;
    g_clientValid = TRUE;
}

static void RepositionOverlay() {
    if (!g_ov || !IsWindow(g_ov)) return;
    UpdateClientRect();
    if (!g_clientValid) return;
    // v4.7.4 anti-flicker: only call SetWindowPos when something actually
    // changed - an unconditional SetWindowPos every 33 ms forces a full
    // layered-window recomposite -> visible flicker while the box falls.
    RECT r = {g_clientRect.left, g_clientRect.top,
              g_clientRect.right, g_clientRect.bottom};
    RECT cur;
    if (GetWindowRect(g_ov, &cur) &&
        cur.left == r.left && cur.top == r.top &&
        cur.right == r.right && cur.bottom == r.bottom)
        return;
    SetWindowPos(g_ov, NULL,
                 g_clientRect.left, g_clientRect.top,
                 g_clientRect.right - g_clientRect.left,
                 g_clientRect.bottom - g_clientRect.top,
                 SWP_NOZORDER | SWP_NOACTIVATE);
}

// follow the game window pixel-for-pixel
static void CALLBACK OnGameMoved(HWINEVENTHOOK, DWORD, HWND hwnd,
                                 LONG idObject, LONG, DWORD, DWORD) {
    if (hwnd == g_hwnd && idObject == OBJID_WINDOW) RepositionOverlay();
}


static LRESULT CALLBACK OvProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CREATE:
        SetLayeredWindowAttributes(h, CK_KEY, 0, LWA_COLORKEY);
        SetTimer(h, 1, 33, NULL);
        return 0;
    case WM_ERASEBKGND:
        return 1;   // we paint the key colour ourselves - no flicker erase
    case WM_GB_VIS:
        if (g_ingOk) w = 0;              // in-game renderer owns the drawing
        ShowWindow(h, w ? SW_SHOWNOACTIVATE : SW_HIDE);
        if (w) InvalidateRect(h, NULL, FALSE);
        return 0;
    case WM_TIMER: {
        RepositionOverlay();
        IngTick();
        BOOL had = AnyGiftActive();
        TickGifts();
        BOOL now = AnyGiftActive();
        // v7.6: repaint on the tick that retires the LAST box too - otherwise
        // the overlay keeps the previous frame and the open box stays forever
        // ("开完之后总剩一个打开的礼盒不消失").
        if (!g_ingOk && (had || now)) InvalidateRect(h, NULL, FALSE);
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        if (g_ingOk) { EndPaint(h, &ps); return 0; }
        HBRUSH key = CreateSolidBrush(CK_KEY);
        FillRect(dc, &ps.rcPaint, key);    // colorkey: fully transparent
        DeleteObject(key);
        // overlay client == game client, so gift coords map 1:1
        // v4.8: puffs removed - native game objects provide all effects
        for (int i = 0; i < GIFT_MAX; i++) {
            const Gift& g = g_gifts[i];
            if (!g.active) continue;
            // v4.8.1: sprites are pre-scaled 75% at bake - plain 1:1 blit
            int gw = g_sprW[SPR_GIFT_CLOSED];
            int gh = g_sprH[SPR_GIFT_CLOSED];
            if (g.phase < 2) {
                DrawSprite(dc, SPR_GIFT_CLOSED, (int)g.x, (int)g.y, gw, gh);
            } else {
                // open box: bottom-aligned with where the closed box sat
                int ow = g_sprW[SPR_GIFT_OPEN];
                int oh = g_sprH[SPR_GIFT_OPEN];
                int oy = (int)g.y + gh - oh + 6;
                DrawSprite(dc, SPR_GIFT_OPEN, (int)g.x - 5, oy, ow, oh);
                // flash ring during the first 250 ms of the open phase
                DWORD age = GetTickCount() - g.phaseTick;
                if (age < 250) {
                    int cx = (int)g.x + g_sprW[SPR_GIFT_CLOSED] / 2;
                    int cy = (int)g.y + g_sprH[SPR_GIFT_CLOSED] / 2;
                    int r = 10 + (int)age * 2 / 5;
                    HPEN pen = CreatePen(PS_SOLID, 3, RGB(255, 255, 210));
                    HGDIOBJ op = SelectObject(dc, pen);
                    HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
                    Ellipse(dc, cx - r, cy - r, cx + r, cy + r);
                    SelectObject(dc, ob);
                    SelectObject(dc, op);
                    DeleteObject(pen);
                }
            }
        }
        EndPaint(h, &ps);
        if (!InterlockedExchange(&g_paintOk, 1)) LOGS("INIT", "paint ok (first frame)");
        return 0;
    }
    case WM_DESTROY:
        KillTimer(h, 1);
        return 0;
    }
    return DefWindowProcA(h, m, w, l);
}

static DWORD WINAPI OverlayThread(LPVOID) {
    LOGS("INIT", "overlay: thread start tid=%08X", (unsigned)GetCurrentThreadId());
    WNDCLASSA wc; memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc   = OvProc;
    wc.hInstance     = GetModuleHandleA(NULL);
    wc.hbrBackground = NULL;
    wc.lpszClassName = "GiftBoxOverlay";
    if (!RegisterClassA(&wc)) {
        LOGS("INIT", "overlay: RegisterClassA FAILED gle=%u", GetLastError());
        return 0;
    }
    LOGS("INIT", "overlay: RegisterClassA OK class=GiftBoxOverlay proc=%08X",
         (unsigned)(uintptr_t)&OvProc);
    if (!LoadSprites()) LOGS("INIT", "sprites PARTIAL - some art will be blank");

    // wait for the game window (up to ~15 s)
    for (int i = 0; i < 150 && !FindGameWindow(); i++) Sleep(100);
    if (!g_hwnd) { LOGS("INIT", "overlay: no game window, thread exits"); return 0; }
    UpdateClientRect();

    g_ov = CreateWindowExA(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW
                           | WS_EX_NOACTIVATE,
        "GiftBoxOverlay", "", WS_POPUP,
        g_clientValid ? g_clientRect.left : 0,
        g_clientValid ? g_clientRect.top : 0,
        g_clientValid ? (g_clientRect.right - g_clientRect.left) : 640,
        g_clientValid ? (g_clientRect.bottom - g_clientRect.top) : 480,
        g_hwnd, 0, wc.hInstance, 0);
    if (!g_ov) { LOGS("INFO", "overlay create failed gle=%u", GetLastError()); return 0; }
    RepositionOverlay();
    LOGS("INIT", "overlay hwnd=%08X owner=%08X rect=(%ld,%ld)-(%ld,%ld)",
        (unsigned)(uintptr_t)g_ov, (unsigned)(uintptr_t)g_hwnd,
        g_clientRect.left, g_clientRect.top,
        g_clientRect.right, g_clientRect.bottom);

    {
        HWINEVENTHOOK weh = SetWinEventHook(EVENT_OBJECT_LOCATIONCHANGE,
                                            EVENT_OBJECT_LOCATIONCHANGE,
                                            NULL, OnGameMoved, GetCurrentProcessId(), 0,
                                            WINEVENT_OUTOFCONTEXT);
        LOGS("HOOK", "SetWinEventHook LOCATIONCHANGE pid=%u proc=%08X -> handle=%08X (%s)",
             (unsigned)GetCurrentProcessId(), (unsigned)(uintptr_t)&OnGameMoved,
             (unsigned)(uintptr_t)weh, weh ? "OK" : "FAILED");
    }
    if (!g_ingOk) ShowWindow(g_ov, SW_SHOWNOACTIVATE);

    // FULL pump - the v2.7 fix: TranslateMessage + DispatchMessage
    MSG msg;
    while (GetMessageA(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    return 0;
}

// v7.3: the "press G" body, verbatim, shared by the G hotkey and the
// ModMenu gift button (same gates, same 150 cost, same drop flow).
static void SpawnGiftFlow(const char* src) {
    LOGS("CLICK", "gift trigger src=%s g_mmTrigger=%ld", src ? src : "(null)", g_mmTrigger);
    InterlockedExchange(&g_mmTrigger, 0);  // consume any pending button
    u32 board = GetBoard();
    u32 mode = GetMode();
    u32 store = GetStoreScreen();
    LOGS("CLICK", "G consumed: store=%08X mode=%u board=%08X", store, mode, board);
    if (!board) { LOGS("CLICK", "no board yet"); return; }
    if (mode == 5) { LOGS("CLICK", "virtual tank - gift disabled"); return; }
    if (store)   { LOGS("CLICK", "store open - gift disabled"); return; }
    if (BoardPaused())    { LOGS("CLICK", "game paused - gift disabled"); return; }
    if (!GameIsForeground()) { LOGS("CLICK", "game not foreground - gift disabled"); return; }
    // v6.9.3: each box costs 150 shells - paid ONLY when a slot is
    // actually secured (early no-slot presses must not be charged).
    // Profile shells live at [profile+0x48].
    Gift* slot = 0;
    for (int i = 0; i < GIFT_MAX; i++)
        if (!g_gifts[i].active) { slot = &g_gifts[i]; break; }
    if (!slot) { LOGS("CLICK", "no free gift slot (gift already falling)"); return; }
    // v6.9.4: pay from the CURRENT TANK money (board+0x41C, int),
    // not the profile's saved shells (profile+0x48).  Static proof:
    // Board::AddMoney 0x4A0550 does [board+0x41C] += eax with the
    // same 0..0x98967f clamp; the store's CanBuy compares prices
    // against [board+0x41C].
    {
        int money = (int)Rd32(board + g_gp->OFF_MONEY);
        LOGS("GIFT", "payment check money=%d cost=%d board=%08X", money, GIFT_COST, board);
        if (money < GIFT_COST) {
            LOGS("GIFT", "gift: not enough money (%d < %d) - box not placed", money, GIFT_COST);
            // v6.9.5: play the game's OWN "can't afford" buzzer
            // (the exact sample Board::Buy plays on failure).
            if (g_PlaySample) g_PlaySample((void*)board, 0, g_gp->buzzerId, 3, 1.0);
            return;
        }
        money -= GIFT_COST;
        if (money < 0) money = 0;
        *(volatile int*)(uintptr_t)(board + g_gp->OFF_MONEY) = money;
        // v6.9.5: refresh the money label the way Board::Buy does
        // after a successful purchase (0x49E7E0 = UpdateMoneyLabel).
        if (g_refreshMoney) {
            LOGS("GIFT", "Before UpdateMoneyLabelText board=%08X", board);
            g_refreshMoney((void*)board, 0);
            LOGS("GIFT", "After UpdateMoneyLabelText");
        }
        LOGS("GIFT", "gift: paid %d (tank money -> %d)", GIFT_COST, money);
    }
    memset(slot, 0, sizeof(*slot));
    slot->active = TRUE;
    slot->phase = 0;
    slot->x = (float)(40 + MyRand() % 460);
    slot->y = -60.0f;
    slot->vy = 230.0f;
    slot->kind = PickKind();
    slot->phaseTick = GetTickCount();
    LOGS("GIFT", "created #%d addr=%08X kind=%s(%d) x=%.0f y=%.0f vy=%.0f phase=FALL state=active",
         (int)(slot - g_gifts), (unsigned)(uintptr_t)slot, KindName(slot->kind),
         slot->kind, slot->x, slot->y, slot->vy);
    // v5: GiftsPerPress drops extra boxes staggered along the top
    int per = g_cfg.giftsPerPress;
    if (per > 8) per = 8;
    for (int extra = 1; extra < per; extra++) {
        Gift* s2 = 0;
        for (int i = 0; i < GIFT_MAX; i++)
            if (!g_gifts[i].active) { s2 = &g_gifts[i]; break; }
        if (!s2) break;
        memset(s2, 0, sizeof(*s2));
        s2->active = TRUE;
        s2->phase = 0;
        s2->x = (float)(40 + MyRand() % 460);
        s2->y = (float)(-60 - extra * 90);   // staggered above
        s2->vy = 230.0f;
        s2->kind = PickKind();
        s2->phaseTick = GetTickCount();
        LOGS("GIFT", "created extra #%d addr=%08X kind=%s(%d) x=%.0f y=%.0f vy=%.0f phase=FALL state=active (extra %d)",
             (int)(s2 - g_gifts), (unsigned)(uintptr_t)s2, KindName(s2->kind),
             s2->kind, s2->x, s2->y, s2->vy, extra);
    }
}


// ---------------------------------------------------------------- worker (LL keyboard hook)
static HHOOK g_llHook;
static volatile LONG g_spawnReq;

static LRESULT CALLBACK LLKeyProc(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION && wp == WM_KEYUP && lp) {
        const KBDLLHOOKSTRUCT* k = (const KBDLLHOOKSTRUCT*)lp;
        if (k->vkCode == (DWORD)g_cfg.hotKeyVk && !(k->flags & LLKHF_INJECTED)) {
            // v7.10: ignore G while another app owns the foreground or the
            // game is paused (menu / background)
            if (!GameIsForeground() || BoardPaused())
                return CallNextHookEx(g_llHook, code, wp, lp);
            LOGS("CLICK", "hotkey keyup vk=%02X -> spawn request", (unsigned)k->vkCode);
            InterlockedExchange(&g_spawnReq, 1);
            PostThreadMessageA(g_workerTid, WM_APP + 7, 0, 0);
        }
    }
    return CallNextHookEx(g_llHook, code, wp, lp);
}

static DWORD WINAPI WorkerProc(LPVOID) {
    LOGS("INIT", "worker: thread start tid=%08X", (unsigned)GetCurrentThreadId());
    Sleep(1500);
    for (int i = 0; i < 60 && !FindGameWindow(); i++) Sleep(250);
    if (!g_hwnd) { LOGS("INIT", "worker: no game window, exit"); return 0; }
    Sleep(2500);                           // let the game finish booting
    g_workerTid = GetCurrentThreadId();
    // v4.5: hook the GAME thread so sent WM_GB_EXEC messages run DoDrop
    // inside the game's own pump (StoreRefresh-proven channel)
    DWORD gameTid = GetWindowThreadProcessId(g_hwnd, NULL);
    g_cwpHook = SetWindowsHookExA(WH_CALLWNDPROC, CWPProc,
                                  GetModuleHandleA(NULL), gameTid);
    LOGS("HOOK", "WH_CALLWNDPROC target_tid=%08X proc=%08X -> handle=%08X (%s)",
         (unsigned)gameTid, (unsigned)(uintptr_t)&CWPProc,
         (unsigned)(uintptr_t)g_cwpHook, g_cwpHook ? "OK" : "FAILED");
    MSG msg;
    PeekMessageA(&msg, NULL, WM_USER, WM_USER, PM_NOREMOVE);  // force queue
    g_llHook = SetWindowsHookExA(WH_KEYBOARD_LL, LLKeyProc,
                                 GetModuleHandleA(NULL), 0);
    LOGS("HOOK", "WH_KEYBOARD_LL target=global(0) proc=%08X -> handle=%08X (%s)",
         (unsigned)(uintptr_t)&LLKeyProc, (unsigned)(uintptr_t)g_llHook,
         g_llHook ? "OK" : "FAILED");
    LOGS("INIT", "ready: press G in the tank (not virtual tank) to drop a gift box");
    // v6.2: the fed sweep needs its own clock; GetMessageA blocks until a
    // key/WM_GB_DROP arrives, so drive it with a 33ms timer on this thread
    {
        UINT_PTR tmr = SetTimer(NULL, 0, 33, NULL);
        LOGS("HOOK", "SetTimer worker 33 ms -> %u (%s)", (unsigned)tmr, tmr ? "OK" : "FAILED");
    }
    while (GetMessageA(&msg, NULL, 0, 0) > 0) {
        if (msg.message == WM_TIMER && msg.hwnd == NULL) {
            ModMenuPoll();                 // v7.3: gift button arrives here
            if (InterlockedExchange(&g_mmTrigger, 0)) {
                LOGS("CLICK", "modmenu trigger: spawning (same as G)");
                SpawnGiftFlow("ModMenu button");
            }
            FedTick();
            continue;
        }
        // gift opened: forward the drop to the GAME thread via a sent
        // message (v4.5).  The overlay thread sends; our WH_CALLWNDPROC
        // hook (installed on the game thread) executes it inside the
        // game's own pump - no cross-thread object-list races.
        if (msg.message == WM_GB_DROP) {
            int kind = (int)msg.wParam;
            LOGS("OPEN", "gift #%ld opened -> %s kind=%d", (long)msg.lParam, KindName(kind), kind);
            g_execKind = kind;
            InterlockedExchange(&g_execPending, 1);
            LOGS("EXEC", "Before SendMessage WM_GB_EXEC (sync) kind=%s tid=%08X",
                 KindName(kind), (unsigned)GetCurrentThreadId());
            SendMessageA(g_hwnd, WM_GB_EXEC, 0, 0);   // synchronous
            LOGS("EXEC", "After SendMessage WM_GB_EXEC pending=%ld", g_execPending);
            // v4.5 fix: fallback ONLY when the hook missed.  Running both
            // paths double-spawns and races (the "drop guppy" x2 + pet
            // crash of the first v4.5 build).
            if (InterlockedExchange(&g_execPending, 0)) {
                LOGS("EXEC", "message path missed, running on worker (fallback) kind=%s", KindName(kind));
                DoDrop(GetBoard(), kind);
            }
            continue;
        }
        // wake-up carries WM_APP+7; spawnReq latch makes the G reliable
        if (msg.message == WM_APP + 7 || InterlockedExchange(&g_spawnReq, 0))
            SpawnGiftFlow("G");
    }
    return 0;
}

// ---------------------------------------------------------------- DllMain
static HANDLE g_killEvt;

BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hinst);
        static char mutexName[64];
        sprintf(mutexName, "Local\\GiftBox_%u", (unsigned)GetCurrentProcessId());
        CreateMutexA(NULL, TRUE, mutexName);
        if (GetLastError() == ERROR_ALREADY_EXISTS) return TRUE;
        // crash guards (v2.5 trio)
        _set_invalid_parameter_handler(InvalidParamHandler);
        _set_purecall_handler(PureCallHandler);
        PVOID oldFilter = SetUnhandledExceptionFilter(CrashFilter);
        _CrtSetReportMode(_CRT_ASSERT, 0);
        _CrtSetReportMode(_CRT_ERROR, 0);
        OpenLog();
        LOGS("HOOK", "SetUnhandledExceptionFilter proc=%08X old=%08X (installed)",
             (unsigned)(uintptr_t)&CrashFilter, (unsigned)(uintptr_t)oldFilter);
        LOGS("BOOT", "log file: %s", g_logPath);
        LOGS("BOOT", "=== GiftBox v8.0 dual-build (CN+EN) start base=%08X ===",
            (unsigned)(uintptr_t)GetModuleHandleA(NULL));
        LoadConfig();
        g_gp = GamePickProfile();
        LOGS("BOOT", "build profile: %s (app slot %08X)", g_gp->name, g_gp->APP_GLOBAL);
        InstallSpawnTable();
        RegisterWithModMenu();
        g_seed = GetTickCount() ^ GetCurrentProcessId();
        InitializeCriticalSection(&g_giftCS);
        g_giftCSInit = TRUE;
        g_killEvt = CreateEventA(NULL, TRUE, FALSE, NULL);
        CreateThread(NULL, 0, WorkerProc, NULL, 0, NULL);
        CreateThread(NULL, 0, OverlayThread, NULL, 0, NULL);
    } else if (reason == DLL_PROCESS_DETACH) {
        if (g_killEvt) SetEvent(g_killEvt);
    }
    return TRUE;
}
