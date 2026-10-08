/*
 * Child-window scaling for Gangsters' native menu controls.
 *
 * Background: the game's menus use real Win32 child controls (owner-drawn BUTTONs, STATICs) positioned in *game*
 * coordinates (e.g. 640x480) on top of its DirectDraw picture. The game paints the button art (the metal bars)
 * onto its DirectDraw surface and only draws the label text on the control itself, relying on exclusive
 * fullscreen mode where the controls were effectively transparent. cnc-ddraw upscales the picture, so:
 *   1. controls must be moved/resized into the scaled, letterboxed area (WH_CBT hook + SetWindowPos hook);
 *   2. the game derives the bar position from GetWindowRect(button), so that call must report game-space
 *      coordinates (call-site patch, see patches.c);
 *   3. the controls must not cover the art with a white face: each owner-drawn button becomes a per-pixel-alpha
 *      layered window that we render ourselves (label text only, ~transparent elsewhere but still hit-testable).
 * Layered child windows need the Windows 8+ manifest (payload/gangsters.exe.manifest).
 */
#include <windows.h>
#include <string.h>
#include "mci_music.h"

BOOL (WINAPI *g_next_SetWindowPos)(HWND, HWND, int, int, int, int, UINT);
BOOL (WINAPI *g_next_GetClientRect)(HWND, LPRECT);
BOOL (WINAPI *g_next_GetWindowRect)(HWND, LPRECT);

typedef struct { double sx, sy; int ox, oy; } Map;

static int g_enabled = 1;
static int g_maintain_ar = 1;
static int g_render_labels = 1;
static int g_verbose;
static HHOOK g_cbt, g_ret;

/* genuine user32 entry points, used to break recursion if another hook (cnc-ddraw) chains back to us */
static BOOL (WINAPI *real_SetWindowPos)(HWND, HWND, int, int, int, int, UINT);
static BOOL (WINAPI *real_GetClientRect)(HWND, LPRECT);
static BOOL (WINAPI *real_GetWindowRect)(HWND, LPRECT);
static int g_in_swp, g_in_gcr, g_in_gwr;

void window_fix_configure(int enabled, int maintain_ar, int verbose) {
    g_enabled = enabled; g_maintain_ar = maintain_ar; g_verbose = verbose;
}
void window_fix_set_render_labels(int on) { g_render_labels = on; }

/* ---------- geometry ---------- */

/* Game-space -> client-space mapping for the top-level window containing `w`. Returns 0 if identity/unknown. */
static int get_map(HWND w, Map *m) {
    HWND top = GetAncestor(w, GA_ROOT);
    if (!top) return 0;
    WINDOWINFO wi = {sizeof wi};
    if (!GetWindowInfo(top, &wi)) return 0;
    int rw = wi.rcClient.right - wi.rcClient.left, rh = wi.rcClient.bottom - wi.rcClient.top;
    RECT lr;
    if (!real_GetClientRect(top, &lr)) return 0;   /* cnc-ddraw reports the game's logical size here */
    int lw = lr.right, lh = lr.bottom;
    if (lw <= 0 || lh <= 0 || rw <= 0 || rh <= 0) return 0;
    if (lw == rw && lh == rh) return 0;
    m->sx = (double)rw / lw;
    m->sy = (double)rh / lh;
    if (g_maintain_ar) m->sx = m->sy = (m->sx < m->sy ? m->sx : m->sy);
    m->ox = (int)((rw - lw * m->sx) / 2);
    m->oy = (int)((rh - lh * m->sy) / 2);
    return 1;
}

/* Only direct children of the top-level window get the letterbox offset; deeper descendants (controls inside a
 * dialog) are positioned relative to their already-scaled parent. */
static int get_child_map(HWND parent, Map *m) {
    if (!get_map(parent, m)) return 0;
    if (GetAncestor(parent, GA_ROOT) != parent) m->ox = m->oy = 0;
    return 1;
}

static void map_rect(const Map *m, int *x, int *y, int *w, int *h) {
    if (x) *x = m->ox + (int)(*x * m->sx + 0.5);
    if (y) *y = m->oy + (int)(*y * m->sy + 0.5);
    if (w) *w = (int)(*w * m->sx + 0.5);
    if (h) *h = (int)(*h * m->sy + 0.5);
}

/* ---------- label rendering ---------- */

static int is_owner_draw_button(HWND h, const char *cls) {
    return !lstrcmpiA(cls, "BUTTON") && (GetWindowLongA(h, GWL_STYLE) & BS_TYPEMASK) == BS_OWNERDRAW;
}

typedef struct { HWND h; unsigned key; } LabelState;
static LabelState g_labels[64];

static unsigned label_key(const char *txt, int disabled, int w, int hgt) {
    unsigned k = 2166136261u ^ (disabled ? 0x9e3779b1u : 0) ^ (unsigned)(w * 7919 + hgt);
    for (; *txt; txt++) k = (k ^ (unsigned char)*txt) * 16777619u;
    return k ? k : 1;
}

/* Renders the control's label into a 32-bit premultiplied-alpha DIB and applies it with UpdateLayeredWindow. */
static void render_label(HWND h) {
    RECT rc;
    if (!real_GetWindowRect(h, &rc)) return;
    int w = rc.right - rc.left, hgt = rc.bottom - rc.top;
    if (w <= 0 || hgt <= 0 || !(GetWindowLongA(h, GWL_EXSTYLE) & WS_EX_LAYERED)) return;
    char txt[128] = "";
    GetWindowTextA(h, txt, sizeof txt);
    int disabled = !IsWindowEnabled(h);
    unsigned key = label_key(txt, disabled, w, hgt);

    LabelState *slot = NULL;
    for (int i = 0; i < 64; i++) {
        if (g_labels[i].h == h) { slot = &g_labels[i]; break; }
        if (!slot && !g_labels[i].h) slot = &g_labels[i];
    }
    if (slot && slot->h == h && slot->key == key) return;   /* nothing changed */
    if (slot) { slot->h = h; slot->key = key; }

    HDC screen = GetDC(NULL), mem = CreateCompatibleDC(screen);
    BITMAPINFO bi = {{sizeof(BITMAPINFOHEADER), w, -hgt, 1, 32, BI_RGB, 0, 0, 0, 0, 0}};
    unsigned char *bits = NULL;
    HBITMAP bmp = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, (void **)&bits, NULL, 0);
    if (bmp && bits) {
        HGDIOBJ old = SelectObject(mem, bmp);
        memset(bits, 0, (size_t)w * hgt * 4);
        /* white text on black; the green channel becomes the glyph coverage */
        HFONT font = CreateFontA(-(int)(hgt * 0.50), 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS,
                                 CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, "Arial");
        HGDIOBJ oldf = SelectObject(mem, font);
        SetBkMode(mem, TRANSPARENT);
        SetTextColor(mem, RGB(255, 255, 255));
        RECT tr = {0, 0, w, hgt};
        DrawTextA(mem, txt, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(mem, oldf);
        DeleteObject(font);
        GdiFlush();

        const int cr = disabled ? 78 : 24, cg = disabled ? 78 : 24, cb = disabled ? 78 : 24;
        unsigned char *p = bits;
        for (int i = 0; i < w * hgt; i++, p += 4) {
            int a = p[1];                 /* coverage */
            if (a < 1) a = 1;             /* keep every pixel hit-testable (alpha 0 is click-through) */
            p[0] = (unsigned char)(cb * a / 255);
            p[1] = (unsigned char)(cg * a / 255);
            p[2] = (unsigned char)(cr * a / 255);
            p[3] = (unsigned char)a;
        }
        POINT src = {0, 0};
        SIZE sz = {w, hgt};
        BLENDFUNCTION bf = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        BOOL ok = UpdateLayeredWindow(h, screen, NULL, &sz, mem, &src, 0, &bf, ULW_ALPHA);
        if (g_verbose) shim_log("render_label %p '%s' %dx%d disabled=%d ok=%d err=%lu", (void *)h, txt, w, hgt, disabled, ok,
                                ok ? 0 : GetLastError());
        SelectObject(mem, old);
        DeleteObject(bmp);
    }
    DeleteDC(mem);
    ReleaseDC(NULL, screen);
}

/*
 * Layered (UpdateLayeredWindow) windows never get WM_PAINT, but the game's painter - which draws the button art
 * onto the DirectDraw surface - only runs in response to the WM_DRAWITEM the button's paint produces. So we
 * emulate the repaint: on a light timer, send each owner-drawn button the WM_DRAWITEM the system would have sent.
 * The painter alternates between "invalidate" and "draw" on successive calls (global toggle), hence two sends.
 */
static HWND g_game_root;

static BOOL CALLBACK repaint_child(HWND h, LPARAM lp) {
    char cls[32] = "";
    HWND root = (HWND)lp;
    if (GetParent(h) != root || !IsWindowVisible(h)) return TRUE;
    GetClassNameA(h, cls, sizeof cls);
    if (!is_owner_draw_button(h, cls)) return TRUE;
    RECT rc;
    real_GetClientRect(h, &rc);
    Map m;
    int dw = rc.right, dh = rc.bottom;
    if (get_child_map(root, &m)) { dw = (int)(dw / m.sx + 0.5); dh = (int)(dh / m.sy + 0.5); }
    UINT state = 0;
    if (!IsWindowEnabled(h)) state |= ODS_DISABLED;
    if (GetFocus() == h) state |= ODS_FOCUS;
    if ((GetAsyncKeyState(VK_LBUTTON) & 0x8000)) {
        POINT p; GetCursorPos(&p);
        RECT wr; real_GetWindowRect(h, &wr);
        if (PtInRect(&wr, p)) state |= ODS_SELECTED;
    }
    HDC dc = GetDC(h);
    DRAWITEMSTRUCT d = {ODT_BUTTON, (UINT)GetDlgCtrlID(h), 0, ODA_DRAWENTIRE, state, h, dc, {0, 0, dw, dh}, 0};
    for (int i = 0; i < 2; i++) SendMessageA(root, WM_DRAWITEM, d.CtlID, (LPARAM)&d);
    ReleaseDC(h, dc);
    return TRUE;
}

static VOID CALLBACK repaint_tick(HWND unused, UINT msg, UINT_PTR id, DWORD now) {
    (void)unused; (void)msg; (void)id; (void)now;
    static int busy;
    if (busy || !g_game_root || !IsWindow(g_game_root)) return;
    busy = 1;
    EnumChildWindows(g_game_root, repaint_child, (LPARAM)g_game_root);
    busy = 0;
}

/* ---------- hooks ---------- */

/* Runs before a window exists: rewrite the creation geometry of child windows. */
static LRESULT CALLBACK cbt_proc(int code, WPARAM wp, LPARAM lp) {
    if (code == HCBT_CREATEWND && g_enabled) {
        CBT_CREATEWNDA *cw = (CBT_CREATEWNDA *)lp;
        CREATESTRUCTA *cs = cw->lpcs;
        if ((cs->style & WS_CHILD) && cs->hwndParent) {
            Map m;
            if (get_child_map(cs->hwndParent, &m)) {
                if (GetAncestor(cs->hwndParent, GA_ROOT) == cs->hwndParent) g_game_root = cs->hwndParent;
                int x = cs->x, y = cs->y, w = cs->cx, h = cs->cy;
                map_rect(&m, &x, &y, &w, &h);
                if (g_verbose)
                    shim_log("CBT child %p class=%s style=%#lx (%d,%d %dx%d) -> (%d,%d %dx%d)", (void *)wp,
                             (ULONG_PTR)cs->lpszClass < 0x10000 ? "<atom>" : cs->lpszClass, (unsigned long)cs->style,
                             cs->x, cs->y, cs->cx, cs->cy, x, y, w, h);
                cs->x = x; cs->y = y; cs->cx = w; cs->cy = h;
            }
        }
    }
    return CallNextHookEx(g_cbt, code, wp, lp);
}

/* Runs after a message was handled: turn owner-drawn buttons into self-rendered layered windows. */
static LRESULT CALLBACK ret_proc(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION && g_enabled && g_render_labels) {
        const CWPRETSTRUCT *r = (const CWPRETSTRUCT *)lp;
        switch (r->message) {
        case WM_CREATE: {
            char cls[32] = "";
            HWND h = r->hwnd;
            GetClassNameA(h, cls, sizeof cls);
            Map m;
            if (GetParent(h) && is_owner_draw_button(h, cls) && get_child_map(GetParent(h), &m)) {
                SetWindowLongA(h, GWL_EXSTYLE, GetWindowLongA(h, GWL_EXSTYLE) | WS_EX_LAYERED);
                render_label(h);
            }
            break;
        }
        case WM_SETTEXT:
        case WM_ENABLE:
        case WM_SIZE:
        case WM_SHOWWINDOW:
        case WM_DRAWITEM:
        case WM_PAINT: {
            HWND h = r->message == WM_DRAWITEM ? ((const DRAWITEMSTRUCT *)r->lParam)->hwndItem : r->hwnd;
            if (h && (GetWindowLongA(h, GWL_EXSTYLE) & WS_EX_LAYERED)) {
                char cls[32] = "";
                GetClassNameA(h, cls, sizeof cls);
                if (is_owner_draw_button(h, cls)) render_label(h);
            }
            break;
        }
        }
    }
    return CallNextHookEx(g_ret, code, wp, lp);
}

BOOL WINAPI fix_SetWindowPos(HWND hwnd, HWND after, int x, int y, int cx, int cy, UINT flags) {
    Map m;
    if (g_in_swp) return real_SetWindowPos(hwnd, after, x, y, cx, cy, flags);
    if (g_enabled && hwnd && (GetWindowLongA(hwnd, GWL_STYLE) & WS_CHILD)) {
        HWND parent = GetParent(hwnd);
        if (parent && get_child_map(parent, &m)) {
            int *px = (flags & SWP_NOMOVE) ? NULL : &x, *py = (flags & SWP_NOMOVE) ? NULL : &y;
            int *pw = (flags & SWP_NOSIZE) ? NULL : &cx, *ph = (flags & SWP_NOSIZE) ? NULL : &cy;
            if (g_verbose) shim_log("SetWindowPos child %p (%d,%d %dx%d) flags=%#x [scaled]", (void *)hwnd, x, y, cx, cy, flags);
            map_rect(&m, px, py, pw, ph);
        }
    }
    g_in_swp = 1;
    BOOL r = g_next_SetWindowPos(hwnd, after, x, y, cx, cy, flags);
    g_in_swp = 0;
    return r;
}

/* The game believes its controls still have their design size: report design-space client sizes. */
BOOL WINAPI fix_GetClientRect(HWND hwnd, LPRECT r) {
    if (g_in_gcr) return real_GetClientRect(hwnd, r);
    g_in_gcr = 1;
    BOOL ok = g_next_GetClientRect(hwnd, r);
    g_in_gcr = 0;
    Map m;
    if (ok && g_enabled && hwnd && r && (GetWindowLongA(hwnd, GWL_STYLE) & WS_CHILD)) {
        HWND parent = GetParent(hwnd);
        if (parent && get_child_map(parent, &m)) {
            r->right = (int)(r->right / m.sx + 0.5);
            r->bottom = (int)(r->bottom / m.sy + 0.5);
        }
    }
    return ok;
}

/* ... and design-space window rectangles (screen-relative, as the real API would report in exclusive fullscreen). */
static void to_design_rect(HWND hwnd, HWND parent, const Map *m, LPRECT r) {
    WINDOWINFO wi = {sizeof wi};
    GetWindowInfo(GetAncestor(parent, GA_ROOT), &wi);
    int Ox = wi.rcClient.left, Oy = wi.rcClient.top;
    if (GetAncestor(parent, GA_ROOT) != parent) {   /* nested control: relative to its own (scaled) dialog */
        RECT pr;
        real_GetWindowRect(parent, &pr);
        Ox = pr.left; Oy = pr.top;
    }
    int l = (int)((r->left - Ox - m->ox) / m->sx + 0.5) + Ox, t = (int)((r->top - Oy - m->oy) / m->sy + 0.5) + Oy;
    int w = (int)((r->right - r->left) / m->sx + 0.5), h = (int)((r->bottom - r->top) / m->sy + 0.5);
    SetRect(r, l, t, l + w, t + h);
    (void)hwnd;
}

BOOL WINAPI fix_GetWindowRect(HWND hwnd, LPRECT r) {
    if (g_in_gwr) return real_GetWindowRect(hwnd, r);
    g_in_gwr = 1;
    BOOL ok = g_next_GetWindowRect(hwnd, r);
    g_in_gwr = 0;
    Map m;
    if (ok && g_enabled && hwnd && r && (GetWindowLongA(hwnd, GWL_STYLE) & WS_CHILD)) {
        HWND parent = GetParent(hwnd);
        if (parent && get_child_map(parent, &m)) to_design_rect(hwnd, parent, &m, r);
    }
    return ok;
}

/* Call-site hook (patches.c) for the owner-draw painter, which feeds GetWindowRect straight into DirectDraw blits. */
BOOL WINAPI fix_GetWindowRect_game_space(HWND hwnd, LPRECT r) {
    BOOL ok = real_GetWindowRect(hwnd, r);
    Map m;
    HWND parent = hwnd ? GetParent(hwnd) : NULL;
    if (ok && g_enabled && parent && (GetWindowLongA(hwnd, GWL_STYLE) & WS_CHILD) && get_child_map(parent, &m))
        to_design_rect(hwnd, parent, &m, r);
    return ok;
}

void window_fix_install(void) {
    HMODULE u = GetModuleHandleA("user32.dll");
    real_SetWindowPos = (void *)GetProcAddress(u, "SetWindowPos");
    real_GetClientRect = (void *)GetProcAddress(u, "GetClientRect");
    real_GetWindowRect = (void *)GetProcAddress(u, "GetWindowRect");
    DWORD tid = GetCurrentThreadId();
    g_cbt = SetWindowsHookExA(WH_CBT, cbt_proc, NULL, tid);
    g_ret = SetWindowsHookExA(WH_CALLWNDPROCRET, ret_proc, NULL, tid);
    if (g_render_labels) SetTimer(NULL, 0, 50, repaint_tick);   /* runs on this (the game's) thread */
    shim_log("window fix: hooks CBT=%p RET=%p (thread %lu)", (void *)g_cbt, (void *)g_ret, (unsigned long)tid);
}
