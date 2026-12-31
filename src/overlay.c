/*
 * overlay.c - the windows that show a pet.
 *
 * Life of a break:
 *   overlay_show   loads GDI+, opens one window per monitor (or a small one
 *                  in the corner) and starts a timer for the animation
 *   on_frame       draws the next picture and counts down
 *   overlay_close  destroys the windows, frees the pictures, unloads GDI+
 * Between breaks nothing in this file is running or using memory.
 */
#include "eyebreak.h"
#include "scenes.h"
#include <mmsystem.h>
#include <dwmapi.h>

#define FRAME_MS    30                  /* about 30 pictures a second     */
#define FADE_MS     400                 /* gentle fade in and out         */
#define FADE_STEP   33
#define MAX_VIEWS   16
#define TIMER_FRAME 1
#define TIMER_FADE  2
#define HOTKEY_ESC  1

#define BACK      0x141B2B              /* calm dark blue, as 0xRRGGBB    */
#define CARD      0x1E283B
#define ARGB(rgb) (0xFF000000u | (rgb))
#define GDI(rgb)  RGB(((rgb) >> 16) & 255, ((rgb) >> 8) & 255, (rgb) & 255)

/* One window. The picture ("canvas") is smaller than a full-screen window;
 * the rest of the window is just filled with the background colour. */
typedef struct {
    HWND    hwnd;
    Surface canvas;
    float   scale;                      /* design units -> pixels         */
    int     x, y;                       /* where the canvas sits          */
    HFONT   countFont;
    int     lastCount;
} View;

static View   views[MAX_VIEWS];
static int    viewCount;
static ShowAs mode;
static int    thePet, theScene, theSeconds;
static WCHAR  theText[161];
static Ms     startedAt, fadeOutAt;     /* fadeOutAt 0 = not fading out   */
static BOOL   mouseWentDown;

/* ---- the soft sound ---------------------------------------------------- */

/*
 * Makes two gentle bell notes as a .wav in memory and plays them. It runs on
 * a short-lived thread, so everything is freed as soon as the sound ends.
 */
static DWORD WINAPI chime_thread(void *unused)
{
    enum { RATE = 22050, COUNT = RATE * 2 };
#pragma pack(push, 1)
    typedef struct {
        char riff[4]; DWORD size; char wavefmt[8]; DWORD fmtSize;
        WORD format, channels; DWORD rate, bytesPerSec; WORD align, bits;
        char data[4]; DWORD dataSize; short sample[COUNT];
    } Wav;
#pragma pack(pop)
    HMODULE dll = LoadLibraryExW(L"winmm.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    Wav *w = HeapAlloc(GetProcessHeap(), 0, sizeof *w);
    BOOL (WINAPI *play)(LPCWSTR, HMODULE, DWORD) = NULL;
    int i;

    (void)unused;
    if (dll) play = (BOOL (WINAPI *)(LPCWSTR, HMODULE, DWORD))(void *)GetProcAddress(dll, "PlaySoundW");
    if (w && play) {
        CopyMemory(w->riff, "RIFF", 4);
        w->size = sizeof *w - 8;
        CopyMemory(w->wavefmt, "WAVEfmt ", 8);
        w->fmtSize = 16;  w->format = 1;  w->channels = 1;
        w->rate = RATE;   w->bytesPerSec = RATE * 2;
        w->align = 2;     w->bits = 16;
        CopyMemory(w->data, "data", 4);
        w->dataSize = sizeof w->sample;
        for (i = 0; i < COUNT; i++) {
            float t = (float)i / RATE, t2 = t - 0.35f, v;
            float rise = t < 0.02f ? t / 0.02f : 1;     /* no click at the start */
            v = rise * expf(-3.0f * t) * sinf(TAU * 523.25f * t);           /* C */
            if (t2 > 0) {
                rise = t2 < 0.02f ? t2 / 0.02f : 1;
                v += rise * expf(-3.0f * t2) * sinf(TAU * 783.99f * t2);    /* G */
            }
            w->sample[i] = (short)(v * 5000);           /* 32767 would be full volume */
        }
        play((LPCWSTR)w, NULL, SND_MEMORY | SND_SYNC | SND_NODEFAULT);
    }
    if (w) HeapFree(GetProcessHeap(), 0, w);
    if (dll) FreeLibrary(dll);
    return 0;
}

static void play_chime(void)
{
    HANDLE t = CreateThread(NULL, 0, chime_thread, NULL, 0, NULL);
    if (t) CloseHandle(t);
}

/* ---- text -------------------------------------------------------------- */

static HFONT make_font(int px, int weight)
{
    return CreateFontW(-px, 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                       ANTIALIASED_QUALITY, 0, L"Segoe UI");
}

/* Draws wrapped text in the middle of box, shrinking it until it fits. */
static void draw_text(HDC dc, const WCHAR *text, RECT box, int px, int weight,
                      COLORREF color, UINT align)
{
    UINT flags = DT_WORDBREAK | DT_NOPREFIX | DT_EDITCONTROL | align;
    int w = box.right - box.left, h = box.bottom - box.top;

    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    for (;; px = px * 9 / 10) {
        HFONT font = make_font(px, weight);
        HGDIOBJ old = SelectObject(dc, font);
        RECT need = { 0, 0, w, 0 };
        BOOL fits;
        DrawTextW(dc, text, -1, &need, flags | DT_CALCRECT);
        fits = (need.bottom <= h && need.right <= w) || px < 9;
        if (fits) {
            box.top += max(0, (h - need.bottom) / 2);
            DrawTextW(dc, text, -1, &box, flags);
        }
        SelectObject(dc, old);
        DeleteObject(font);
        if (fits) break;
    }
    GdiFlush();
}

/* ---- drawing ----------------------------------------------------------- */

static RECT scaled(const View *v, float l, float t, float r, float b)
{
    RECT rc = { (int)(l * v->scale), (int)(t * v->scale), (int)(r * v->scale), (int)(b * v->scale) };
    return rc;
}

static void fill(HDC dc, const RECT *rc, int rgb)
{
    HBRUSH b = CreateSolidBrush(GDI(rgb));
    FillRect(dc, rc, b);
    DeleteObject(b);
    GdiFlush();
}

/* The parts that stay the same are drawn once, when the window opens. */
static void draw_static(View *v)
{
    HDC dc = v->canvas.dc;
    RECT all = { 0, 0, v->canvas.w, v->canvas.h };

    if (mode == SHOW_CORNER) {
        fill(dc, &all, CARD);
        draw_text(dc, theText, scaled(v, 128, 10, 330, 114), (int)(17 * v->scale),
                  FW_SEMIBOLD, GDI(0xE6EAF2), DT_LEFT);
    } else {
        fill(dc, &all, BACK);
        draw_text(dc, theText, scaled(v, 20, 540, 660, 636), (int)(29 * v->scale),
                  FW_NORMAL, GDI(0xD5DCE8), DT_CENTER);
        draw_text(dc, L"Press Esc or click to skip", scaled(v, 20, 650, 660, 680),
                  (int)(15 * v->scale), FW_NORMAL, GDI(0x6F7D94), DT_CENTER);
    }
}

/* The moving parts: the pet, and for full screen also the ring and number. */
static void draw_frame(View *v, float t)
{
    HDC dc = v->canvas.dc;
    G *g = v->canvas.g;
    const Pet *p = &PETS[thePet];
    const Scene *sc = &SCENES[theScene];
    float s = v->scale;

    if (mode == SHOW_CORNER) {
        RECT r = scaled(v, 0, 0, 126, 124);
        fill(dc, &r, CARD);
        draw_scene(g, p, sc, t, 64 * s, 62 * s, 52 * s);
    } else {
        RECT r = scaled(v, 112, 0, 568, 456);
        float left = theSeconds - t;
        int count = (int)ceilf(left);
        if (left < 0) left = 0;
        fill(dc, &r, BACK);
        g_ellipse_line(g, 0xFF27324A, 9 * s, 340 * s, 230 * s, 214 * s, 214 * s);
        if (left > 0)
            g_arc(g, 0xFF86B8AE, 9 * s, 340 * s, 230 * s, 214 * s, 214 * s,
                  -90, 360 * left / theSeconds);
        draw_scene(g, p, sc, t, 340 * s, 230 * s, 197 * s);

        if (count < 0) count = 0;
        if (count != v->lastCount) {
            WCHAR num[12];
            HGDIOBJ old = SelectObject(dc, v->countFont);
            wsprintfW(num, L"%d", count);
            r = scaled(v, 200, 458, 480, 536);
            fill(dc, &r, BACK);
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, GDI(0xB5D6CF));
            DrawTextW(dc, num, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            GdiFlush();
            SelectObject(dc, old);
            v->lastCount = count;
        }
    }
}

static void on_paint(View *v)
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(v->hwnd, &ps);
    BitBlt(dc, v->x, v->y, v->canvas.w, v->canvas.h, v->canvas.dc, 0, 0, SRCCOPY);
    ExcludeClipRect(dc, v->x, v->y, v->x + v->canvas.w, v->y + v->canvas.h);
    fill(dc, &ps.rcPaint, mode == SHOW_CORNER ? CARD : BACK);
    EndPaint(v->hwnd, &ps);
}

/* ---- timing ------------------------------------------------------------ */

static void set_alpha(float a)
{
    int i;
    if (a > 1) a = 1;
    if (a < 0.02f) a = 0.02f;
    for (i = 0; i < viewCount; i++)
        SetLayeredWindowAttributes(views[i].hwnd, 0, (BYTE)(a * 255), LWA_ALPHA);
}

static void start_fade_timer(void)
{
    SetTimer(views[0].hwnd, TIMER_FADE, FADE_STEP, NULL);
}

static void on_fade(void)
{
    Ms now = now_ms();
    if (fadeOutAt) {
        if (now - fadeOutAt >= FADE_MS) overlay_close();
        else set_alpha(1 - (float)(now - fadeOutAt) / FADE_MS);
    } else {
        float a = (float)(now - startedAt) / FADE_MS;
        set_alpha(a);
        if (a >= 1) KillTimer(views[0].hwnd, TIMER_FADE);
    }
}

static void on_frame(void)
{
    float t = (float)(now_ms() - startedAt) / 1000;
    int i;

    if (t >= theSeconds) {                      /* time is up: fade away */
        KillTimer(views[0].hwnd, TIMER_FRAME);
        if (mode == SHOW_EYE_BREAK) play_chime();
        fadeOutAt = now_ms();
        start_fade_timer();
        return;
    }
    for (i = 0; i < viewCount; i++) {
        View *v = &views[i];
        /* Only repaint the part that moves. */
        RECT r = mode == SHOW_CORNER ? scaled(v, 0, 0, 126, 124) : scaled(v, 112, 0, 568, 536);
        OffsetRect(&r, v->x, v->y);
        draw_frame(v, t);
        InvalidateRect(v->hwnd, &r, FALSE);
    }
}

static LRESULT CALLBACK overlay_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    int i;
    switch (msg) {
    case WM_PAINT:
        for (i = 0; i < viewCount; i++)
            if (views[i].hwnd == h) { on_paint(&views[i]); return 0; }
        break;
    case WM_ERASEBKGND:
        return 1;                               /* on_paint covers everything */
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;                   /* never take keyboard focus  */
    case WM_TIMER:
        if (wp == TIMER_FADE) on_fade(); else on_frame();
        return 0;
    case WM_LBUTTONDOWN: case WM_RBUTTONDOWN:
        mouseWentDown = TRUE;
        return 0;
    case WM_LBUTTONUP: case WM_RBUTTONUP:
        /* Only a full click counts, not the end of a drag in another app. */
        if (mouseWentDown) overlay_close();
        return 0;
    case WM_HOTKEY:
        overlay_close();
        return 0;
    case WM_CLOSE:
        overlay_close();
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

/* ---- opening and closing ----------------------------------------------- */

static View *add_view(RECT rc)
{
    View *v = &views[viewCount];
    if (viewCount == MAX_VIEWS) return NULL;
    ZeroMemory(v, sizeof *v);
    v->lastCount = -1;
    /* NOACTIVATE: keep focus in your work. TOOLWINDOW: no taskbar button. */
    v->hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED,
                              L"EyeBreakOverlay", L"EyeBreak", WS_POPUP,
                              rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top,
                              NULL, NULL, g_inst, NULL);
    if (!v->hwnd) return NULL;
    viewCount++;
    return v;
}

static BOOL CALLBACK add_monitor(HMONITOR m, HDC dc, LPRECT rc, LPARAM ok)
{
    int w = rc->right - rc->left, h = rc->bottom - rc->top;
    View *v = add_view(*rc);
    (void)m; (void)dc;
    if (!v) { *(BOOL *)ok = FALSE; return FALSE; }
    v->scale = min(h / 860.0f, w / 760.0f);
    if (!surface_open(&v->canvas, (int)(680 * v->scale), (int)(690 * v->scale))) {
        *(BOOL *)ok = FALSE;
        return FALSE;
    }
    v->x = (w - v->canvas.w) / 2;
    v->y = (h - v->canvas.h) / 2;
    v->countFont = make_font((int)(62 * v->scale), FW_LIGHT);
    return TRUE;
}

static BOOL add_corner(void)
{
    RECT work, start = { 0, 0, 10, 10 };
    DWORD rounded = 2;                          /* DWMWCP_ROUND, Windows 11 */
    View *v = add_view(start);
    int w, h, gap;
    if (!v) return FALSE;
    v->scale = GetDpiForWindow(v->hwnd) / 96.0f;
    w = (int)(340 * v->scale);
    h = (int)(124 * v->scale);
    gap = (int)(16 * v->scale);
    if (!surface_open(&v->canvas, w, h)) return FALSE;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);    /* without the taskbar */
    SetWindowPos(v->hwnd, NULL, work.right - w - gap, work.bottom - h - gap, w, h,
                 SWP_NOZORDER | SWP_NOACTIVATE);
    DwmSetWindowAttribute(v->hwnd, 33, &rounded, sizeof rounded);
    return TRUE;
}

BOOL overlay_active(void)
{
    return viewCount > 0;
}

BOOL overlay_show(ShowAs how, int pet, int scene, const WCHAR *text, int seconds)
{
    static BOOL registered;
    BOOL ok = TRUE;
    int i;

    if (overlay_active() || !gfx_start()) return FALSE;
    if (!registered) {
        WNDCLASSW wc = {0};
        wc.lpfnWndProc = overlay_proc;
        wc.hInstance = g_inst;
        wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
        wc.lpszClassName = L"EyeBreakOverlay";
        registered = RegisterClassW(&wc) != 0;
    }

    mode = how;
    thePet = pet;
    theScene = scene;
    theSeconds = seconds;
    lstrcpynW(theText, text, ARRAYSIZE(theText));
    fadeOutAt = 0;
    mouseWentDown = FALSE;

    if (how == SHOW_CORNER) ok = add_corner();
    else EnumDisplayMonitors(NULL, NULL, add_monitor, (LPARAM)&ok);

    if (!ok || viewCount == 0) {
        for (i = 0; i < viewCount; i++) {
            DestroyWindow(views[i].hwnd);
            surface_close(&views[i].canvas);
            if (views[i].countFont) DeleteObject(views[i].countFont);
        }
        viewCount = 0;
        gfx_stop();
        return FALSE;
    }

    for (i = 0; i < viewCount; i++) {
        draw_static(&views[i]);
        draw_frame(&views[i], 0);
    }
    startedAt = now_ms();
    set_alpha(0);
    for (i = 0; i < viewCount; i++)
        ShowWindow(views[i].hwnd, SW_SHOWNOACTIVATE);
    start_fade_timer();
    SetTimer(views[0].hwnd, TIMER_FRAME, FRAME_MS, NULL);

    /* We have no keyboard focus, so ask Windows to tell us about Esc.
     * Only for full screen: a corner reminder must not steal your Esc. */
    if (how != SHOW_CORNER)
        RegisterHotKey(views[0].hwnd, HOTKEY_ESC, MOD_NOREPEAT, VK_ESCAPE);
    return TRUE;
}

void overlay_close(void)
{
    int i, n = viewCount;
    if (!n) return;
    viewCount = 0;
    UnregisterHotKey(views[0].hwnd, HOTKEY_ESC);
    for (i = 0; i < n; i++) {
        DestroyWindow(views[i].hwnd);           /* also stops its timers */
        surface_close(&views[i].canvas);
        if (views[i].countFont) DeleteObject(views[i].countFont);
    }
    gfx_stop();
    app_overlay_closed();
}

/* ---- small helpers so other files need not include pets.h -------------- */

int          pet_count(void)             { return PET_COUNT; }
const WCHAR *pet_name(int i)             { return PETS[i].name; }
const WCHAR *pet_key(int i)              { return PETS[i].key; }
int          scene_count(void)           { return SCENE_COUNT; }
const WCHAR *scene_name(int i)           { return SCENES[i].name; }
const WCHAR *scene_key(int i)            { return SCENES[i].key; }
const WCHAR *scene_suggestion(int i)     { return SCENES[i].suggestion; }

int scene_find(const WCHAR *key)
{
    int i;
    for (i = 0; i < SCENE_COUNT; i++)
        if (lstrcmpiW(key, SCENES[i].key) == 0) return i;
    return -1;
}

/*
 * Finds the scene that fits a message best. Each scene has a list of words;
 * the longest word found at the start of a word in the message wins, so
 * "water the plants" means plants, not a drink. No match: "Any task".
 */
int scene_for_text(const WCHAR *text)
{
    int i, best = SCENE_COUNT - 1, bestLen = 0;
    for (i = 1; i < SCENE_COUNT; i++) {
        const WCHAR *w = SCENES[i].words;
        while (w && *w) {
            const WCHAR *end = wcschr(w, L',');
            int len = end ? (int)(end - w) : lstrlenW(w), at;
            if (len > bestLen) {
                for (at = 0; text[at]; at++) {
                    if (at && IsCharAlphaNumericW(text[at - 1])) continue;
                    if (CompareStringOrdinal(text + at, min(len, lstrlenW(text + at)), w, len, TRUE) == CSTR_EQUAL) {
                        best = i;
                        bestLen = len;
                        break;
                    }
                }
            }
            w += len + (end ? 1 : 0);
        }
    }
    return best;
}

HICON pet_icon(int pet, int size)
{
    Surface s;
    HICON icon = NULL;
    if (!gfx_start()) return NULL;
    if (surface_open(&s, size, size)) {
        draw_icon(s.g, &PETS[pet], (float)size);
        icon = surface_to_icon(&s);
        surface_close(&s);
    }
    gfx_stop();
    return icon;
}

/* A still picture for the add/edit window. The caller deletes the bitmap. */
HBITMAP scene_picture(int pet, int scene, int w, int h, COLORREF back)
{
    Surface s;
    HBITMAP bmp = NULL;
    if (!gfx_start()) return NULL;
    if (surface_open(&s, w, h)) {
        RECT rc = { 0, 0, w, h };
        HBRUSH b = CreateSolidBrush(back);
        FillRect(s.dc, &rc, b);
        DeleteObject(b);
        GdiFlush();
        draw_scene(s.g, &PETS[pet], &SCENES[scene], SCENES[scene].previewTime,
                   w / 2.0f, h / 2.0f, min(w, h) / 2.0f - 1);
        bmp = s.bmp;                            /* keep the picture... */
        SelectObject(s.dc, s.oldBmp);
        s.oldBmp = NULL;
        s.bmp = NULL;                           /* ...free the rest    */
        surface_close(&s);
    }
    gfx_stop();
    return bmp;
}
