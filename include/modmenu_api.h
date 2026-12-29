// modmenu_api.h - ModMenu v7.1 button registration ABI (shared contract)
//
// ModMenu is the generic pre-mod button framework.  Any other mod that
// wants a button in the ModMenu slot bar calls IQModMenuRegisterBtn() once
// during load (DllMain is fine - it only writes a named shared section).
// ModMenu polls Local\ModMenu_Registry, draws one slot per registered
// button (in registration order), and on click publishes the button's
// trigger code through Local\ModMenu_Selection / Local\ModMenu_Selection_Event.
// The owning mod watches that section (exactly like GiftBox does) and runs
// its action when its own trigger code comes back.
//
// Icon format: 58x60, 24bpp top-down DIB (40-byte BITMAPINFOHEADER + BGR
// rows, stride 176), magenta RGB(254,0,254) is the transparent key.
// Trigger: 0..255, unique per button (GiftBox uses 6).
// Price label (v2): optional short ASCII string shown under the icon in
// the slot's purple capsule using the game's own FONT_TINY glyphs (Pix118,
// '0'..'9' and '$'), e.g. "$150".  Pass "" / NULL for none.
#pragma once
#include <windows.h>

#define IQM_REG_NAME   "Local\\ModMenu_Registry"
#define IQM_REG_MAGIC  0x4D4D5247u   // 'MMRG'
#define IQM_REG_VER    2u   // v2: per-button price label (char price[16])
#define IQM_REG_SLOTS  8
#define IQM_ICON_W      58
#define IQM_ICON_H      60
#define IQM_ICON_STRIDE (((IQM_ICON_W * 3) + 3) & ~3)   // 176 (DIB rows 4-aligned)
#define IQM_ICON_ROWBYTES (IQM_ICON_STRIDE * IQM_ICON_H) // 10560
#define IQM_ICON_BYTES  (40 + IQM_ICON_ROWBYTES)         // 10600

#pragma pack(push, 1)
typedef struct IqModMenuBtn {
    DWORD used;                 // 0 = free, 1 = live (set last)
    DWORD trigger;              // published code when clicked
    char  name[32];             // debug label
    char  price[16];            // v2: price label, e.g. "$150" ("" = none)
    DWORD iconW, iconH;         // must be 58 / 60
    unsigned char icon[IQM_ICON_BYTES];
} IqModMenuBtn;

typedef struct IqModMenuRegistry {
    DWORD magic, version;
    volatile LONG gen;          // bumped on every change
    DWORD reserved;
    IqModMenuBtn btn[IQM_REG_SLOTS];
} IqModMenuRegistry;
#pragma pack(pop)

static __inline BOOL IQModMenuRegisterBtnPrice(const char* name, DWORD trigger,
                                               const unsigned char* dib,
                                               const char* price) {
    if (!dib) return FALSE;
    const BITMAPINFOHEADER* bh = (const BITMAPINFOHEADER*)dib;
    if (bh->biBitCount != 24 || bh->biHeight != -IQM_ICON_H ||
        (int)bh->biWidth != IQM_ICON_W || bh->biSizeImage != (DWORD)IQM_ICON_ROWBYTES)
        return FALSE;
    // Keep the section alive: if we created it first, closing our last
    // handle would destroy it before ModMenu (loaded later) attaches.
    static HANDLE s_keep;
    HANDLE h = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0,
                                  sizeof(IqModMenuRegistry), IQM_REG_NAME);
    if (!h) return FALSE;
    IqModMenuRegistry* r = (IqModMenuRegistry*)MapViewOfFile(h, FILE_MAP_ALL_ACCESS,
                                                            0, 0, sizeof(IqModMenuRegistry));
    if (!r) { CloseHandle(h); return FALSE; }
    if (!s_keep) s_keep = h; else CloseHandle(h);
    BOOL ok = FALSE;
    if (r->magic == 0) { r->magic = IQM_REG_MAGIC; r->version = IQM_REG_VER; }
    if (r->magic == IQM_REG_MAGIC && r->version == IQM_REG_VER) {
        for (int i = 0; i < IQM_REG_SLOTS; i++) {
            if (r->btn[i].used && r->btn[i].trigger == trigger) { ok = TRUE; break; }
            if (!r->btn[i].used) {
                r->btn[i].trigger = trigger;
                _snprintf(r->btn[i].name, sizeof(r->btn[i].name) - 1, "%s",
                          name ? name : "");
                r->btn[i].name[sizeof(r->btn[i].name) - 1] = 0;
                _snprintf(r->btn[i].price, sizeof(r->btn[i].price) - 1, "%s",
                          price ? price : "");
                r->btn[i].price[sizeof(r->btn[i].price) - 1] = 0;
                r->btn[i].iconW = IQM_ICON_W;
                r->btn[i].iconH = IQM_ICON_H;
                memcpy(r->btn[i].icon, dib, IQM_ICON_BYTES);
                InterlockedExchange((volatile LONG*)&r->btn[i].used, 1);
                InterlockedIncrement(&r->gen);
                ok = TRUE;
                break;
            }
        }
    }
    UnmapViewOfFile(r);
    return ok;
}

// v1-compatible wrapper: no price label
static __inline BOOL IQModMenuRegisterBtn(const char* name, DWORD trigger,
                                          const unsigned char* dib) {
    return IQModMenuRegisterBtnPrice(name, trigger, dib, "");
}

// drop-in watcher for the ModMenu -> mod direction (same section/event
// ModMenu has always used).  Call from a polling thread, e.g. every 33 ms.
#pragma pack(push, 1)
typedef struct IqModMenuSel {
    DWORD magic;      // 'MMEN'
    DWORD seq;
    DWORD button;     // trigger code of the clicked button
    DWORD tick;
} IqModMenuSel;
#pragma pack(pop)

static __inline BOOL IQModMenuPollSel(HANDLE* map, HANDLE* evt, IqModMenuSel** view,
                                      DWORD* seenSeq) {
    if (!*map) {
        *map = OpenFileMappingA(FILE_MAP_ALL_ACCESS, FALSE, "Local\\ModMenu_Selection");
        if (!*map) return FALSE;
        if (evt) *evt = OpenEventA(SYNCHRONIZE, FALSE, "Local\\ModMenu_Selection_Event");
    }
    if (!*view) {
        *view = (IqModMenuSel*)MapViewOfFile(*map, FILE_MAP_READ, 0, 0, sizeof(IqModMenuSel));
        if (!*view) return FALSE;
    }
    IqModMenuSel* p = *view;
    if (p->magic == 0x4D4D454Eu && p->seq && p->seq != *seenSeq) {
        *seenSeq = p->seq;
        return TRUE;
    }
    return FALSE;
}
