/*
 * companion.c - the pet that lives on your desktop.
 *
 * It is a small see-through window. Clicks on the empty area around the pet
 * go to whatever is behind it.
 *
 * ASLEEP MOST OF THE TIME
 * When nothing happens the pet sleeps and does not move at all. Windows
 * remembers the last picture we gave it, so a sleeping pet needs no drawing and
 * no timer. start_frames() begins an animation at about 30 pictures a second;
 * as soon as everything has come to rest, on_frame() stops it and frees the
 * drawing library again.
 *
 *   you hover, click or drag  \
 *                              > awake -> at rest -> a few seconds -> asleep
 *   a reminder is due         /
 */
#include "eyebreak.h"
#include <windowsx.h>
#include <shellapi.h>
#include <math.h>
#include <stdlib.h>

#define PET_SIZE      156               /* at 100% display scaling          */
#define BUBBLE_WIDTH  236
#define TAIL          10
#define FRAME_MS      30
#ifndef DOZE_AFTER
#define DOZE_AFTER    6000              /* awake this long after you played */
#endif
#ifndef TALK_FOR
#define TALK_FOR      20000             /* a reminder stays this long       */
#endif
#define STATUS_FOR    3000
#define GREET_AGAIN   20000             /* don't wave at every mouse pass   */

#define TIMER_FRAME   1
#define TIMER_DOZE    2
#define WM_APPBAR     (WM_APP + 2)

static HWND    pet, bubble;
static BOOL    hidden;                  /* a full-screen app is open        */
static BOOL    animating;
static Surface canvas, paper;           /* pictures of the pet and bubble   */

static Life    life;
static Ms      actStart, lastFrame;
static float   lookX, lookY;            /* where the eyes are heading       */
static BOOL    drowsy;                  /* nothing to do: sleep             */

static BOOL    hovering, greeted;       /* greeted: it noticed the mouse     */
static Ms      hoverStart, lastGreet;
static int     strokes;                 /* how far the mouse stroked it     */
static POINT   lastMouse;
static BOOL    pressed, dragging;
static POINT   grab;                    /* where in the window you grabbed  */

static BOOL    talking;                 /* a reminder is being shown        */
static int     talkScene = -1, talkId;
static WCHAR   talkText[161];
static Ms      talkStart;
static float   show;                    /* how far the backdrop is open     */

static BOOL    bubbleButtons;
static float   bubbleAlpha;
static Ms      bubbleUntil;             /* 0 = closing                      */
static RECT    doneButton, laterButton;

static void place_bubble(void);
static void open_bubble(const WCHAR *text, BOOL buttons);
static void drop_bubble(void);

/* ---- drawing ----------------------------------------------------------- */

static float scale_of(HWND h)
{
    return GetDpiForWindow(h) / 96.0f;
}

/* Gives the finished picture to Windows. alpha 0..1 is for fading. */
static void present(HWND h, Surface *s, float alpha)
{
    POINT zero = { 0, 0 };
    SIZE size = { s->w, s->h };
    BLENDFUNCTION b = { AC_SRC_OVER, 0, (BYTE)(alpha * 255), AC_SRC_ALPHA };
    GdiFlush();
    UpdateLayeredWindow(h, NULL, NULL, &size, s->dc, &zero, 0, &b, ULW_ALPHA);
}

static void draw_pet(void)
{
    int size = (int)(PET_SIZE * scale_of(pet));
    if (canvas.w != size) {
        surface_close(&canvas);
        if (!surface_open(&canvas, size, size)) return;
    }
    surface_clear(&canvas);
    art_life(canvas.g, app_pet(), &life, talkScene, (now_ms() - talkStart) / 1000.0f, show,
             size / 2.0f, size / 2.0f, size / 2.0f - 1);
    present(pet, &canvas, 1);
}

static void start_frames(void)
{
    if (!pet || hidden || animating || !gfx_start()) return;
    animating = TRUE;
    lastFrame = now_ms();
    SetTimer(pet, TIMER_FRAME, FRAME_MS, NULL);
}

static void stop_frames(void)
{
    if (!animating) return;
    animating = FALSE;
    KillTimer(pet, TIMER_FRAME);
    drop_bubble();
    surface_close(&canvas);
    gfx_stop();
}

/* ---- acting ------------------------------------------------------------ */

/* Something happened, so the pet is awake. */
static void wake_up(void)
{
    drowsy = FALSE;
    KillTimer(pet, TIMER_DOZE);
    start_frames();
}

static void act(int what)
{
    wake_up();
    life.act = what;
    life.t = 0;
    actStart = now_ms();
}

/* Nobody has played with it for a few seconds: one yawn, then sleep. */
static void doze_off(void)
{
    KillTimer(pet, TIMER_DOZE);
    if (hovering || talking || life.act) return;
    act(ACT_YAWN);
    drowsy = TRUE;
}

/* You clicked or stroked it: three happy reactions take turns. */
static void be_happy(void)
{
    static int turn;
    act(ACT_LOVE + turn);
    turn = (turn + 1) % 3;
}

/* Moves *v towards goal; returns TRUE when it has arrived. */
static BOOL glide(float *v, float goal, float k)
{
    *v += (goal - *v) * k;
    if (fabsf(goal - *v) > 0.01f) return FALSE;
    *v = goal;
    return TRUE;
}

static void on_frame(void)
{
    Ms now = now_ms();
    float k = 1 - expf(-(float)(now - lastFrame) / 110);    /* soft, at any speed */
    BOOL rest = TRUE;

    lastFrame = now;
    life.t = (now - actStart) / 1000.0f;
    if (life.act && life.t >= ACT_SECONDS[life.act]) life.act = ACT_NONE;

    /* Notice the mouse only if it stays, not when it just passes by. */
    if (hovering && !greeted && now - hoverStart > 250) {
        greeted = TRUE;
        wake_up();
        if (!talking && !life.act && now - lastGreet > GREET_AGAIN) act(ACT_GREET);
        lastGreet = now;
    }

    rest &= glide(&life.hover, hovering && greeted ? 1.0f : 0.0f, k);
    rest &= glide(&life.sleep, drowsy && !life.act ? 1.0f : 0.0f, k * 0.5f);
    rest &= glide(&life.lookX, lookX, k);
    rest &= glide(&life.lookY, lookY, k);
    rest &= glide(&show, talking ? 1.0f : 0.0f, k * 0.7f);
    if (!talking && show == 0) talkScene = -1;

    if (paper.g) {
        if (talking && now >= bubbleUntil && !hovering) companion_quiet();
        if (!talking && now >= bubbleUntil) bubbleUntil = 0;
        if (glide(&bubbleAlpha, bubbleUntil ? 1.0f : 0.0f, k) && !bubbleUntil) drop_bubble();
        else present(bubble, &paper, bubbleAlpha);
        rest = FALSE;
    }
    if (hovering && !greeted) rest = FALSE;

    draw_pet();
    if (rest && !life.act && !talking) {
        stop_frames();
        if (!drowsy && !hovering) SetCoalescableTimer(pet, TIMER_DOZE, DOZE_AFTER, NULL, 1000);
    }
}

/* ---- the speech bubble ------------------------------------------------- */

static HFONT bubble_font(float s, int px, int weight)
{
    return CreateFontW(-(int)(px * s), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                       ANTIALIASED_QUALITY, 0, L"Segoe UI");
}

static BOOL bubble_on_left(void)
{
    MONITORINFO mi = { .cbSize = sizeof mi };
    RECT r;
    GetWindowRect(pet, &r);
    GetMonitorInfoW(MonitorFromWindow(pet, MONITOR_DEFAULTTONEAREST), &mi);
    return (r.left + r.right) / 2 > (mi.rcWork.left + mi.rcWork.right) / 2;
}

static void draw_button(float s, RECT *r, float x, float y, float w, Color back, COLORREF ink,
                        const WCHAR *text)
{
    SetRect(r, (int)x, (int)y, (int)(x + w), (int)(y + 28 * s));
    g_box(paper.g, back, x, y, w, 28 * s, 8 * s);
    SetTextColor(paper.dc, ink);
    DrawTextW(paper.dc, text, -1, r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
}

static void open_bubble(const WCHAR *text, BOOL buttons)
{
    float s = scale_of(pet), left, h;
    BOOL onLeft = bubble_on_left();
    int pad = (int)(14 * s), wide = (int)(BUBBLE_WIDTH * s), tail = (int)(TAIL * s);
    HFONT big = bubble_font(s, 15, FW_SEMIBOLD), small = bubble_font(s, 13, FW_SEMIBOLD);
    HDC dc = GetDC(NULL);
    HGDIOBJ old = SelectObject(dc, big);
    RECT t = { 0, 0, wide - 2 * pad, 0 };

    drop_bubble();
    start_frames();
    DrawTextW(dc, text, -1, &t, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX | DT_EDITCONTROL);
    SelectObject(dc, old);
    ReleaseDC(NULL, dc);

    if (!buttons) wide = t.right + 2 * pad;             /* short: hug the text */
    h = t.bottom + 2 * pad + (buttons ? 40 * s : 0);
    if (animating && surface_open(&paper, wide + tail, (int)h)) {
        float mid = h / 2;
        left = onLeft ? 0 : (float)tail;
        {
            float x = onLeft ? wide - 1.0f : tail + 1.0f, d = onLeft ? (float)tail : -(float)tail;
            float tip[] = { x, mid - 8 * s, x + d, mid, x, mid + 8 * s };
            g_poly(paper.g, 0xFFCBD2DC, tip, 3);
        }
        g_box(paper.g, 0xFFCBD2DC, left, 0, (float)wide, h, 14 * s);
        g_box(paper.g, 0xFFF7F5EF, left + 1.2f, 1.2f, wide - 2.4f, h - 2.4f, 13 * s);

        old = SelectObject(paper.dc, big);
        SetBkMode(paper.dc, TRANSPARENT);
        SetTextColor(paper.dc, RGB(44, 52, 72));
        OffsetRect(&t, (int)left + pad, pad);
        t.right = (int)left + wide - pad;
        DrawTextW(paper.dc, text, -1, &t, DT_WORDBREAK | DT_NOPREFIX | DT_EDITCONTROL);
        surface_solid(&paper, t);
        SetRectEmpty(&doneButton);
        SetRectEmpty(&laterButton);
        if (buttons) {
            float y = h - pad - 28 * s;
            GdiFlush();
            SelectObject(paper.dc, small);
            draw_button(s, &doneButton, left + pad, y, 72 * s, 0xFF4B8577, RGB(255, 255, 255), L"Done");
            draw_button(s, &laterButton, left + pad + 80 * s, y, 122 * s, 0xFFE2E6EC, RGB(44, 52, 72),
                        L"In 5 minutes");
            /* the middle strip only: the round corners must stay see-through */
            t = doneButton;  InflateRect(&t, -(int)(8 * s), 0); surface_solid(&paper, t);
            t = laterButton; InflateRect(&t, -(int)(8 * s), 0); surface_solid(&paper, t);
        }
        SelectObject(paper.dc, old);

        bubbleButtons = buttons;
        bubbleAlpha = 0;
        bubbleUntil = now_ms() + (buttons ? TALK_FOR : STATUS_FOR);
        place_bubble();
        present(bubble, &paper, 0);
        ShowWindow(bubble, SW_SHOWNOACTIVATE);
    }
    DeleteObject(big);
    DeleteObject(small);
}

static void drop_bubble(void)
{
    if (!paper.g) return;
    ShowWindow(bubble, SW_HIDE);
    surface_close(&paper);
    bubbleUntil = 0;
}

static void place_bubble(void)
{
    MONITORINFO mi = { .cbSize = sizeof mi };
    float s = scale_of(pet);
    RECT r;
    int x, y;
    GetWindowRect(pet, &r);
    GetMonitorInfoW(MonitorFromWindow(pet, MONITOR_DEFAULTTONEAREST), &mi);
    /* a reminder's round backdrop is wider than the pet alone */
    x = (int)((talking ? 2 : 24) * s);
    x = bubble_on_left() ? r.left + x - paper.w : r.right - x;
    y = (r.top + r.bottom) / 2 - paper.h / 2;
    y = max(mi.rcWork.top, min(y, mi.rcWork.bottom - paper.h));
    SetWindowPos(bubble, HWND_TOPMOST, x, y, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
}

/* ---- where the pet sits ------------------------------------------------ */

/* Keeps the whole pet on the screen nearest to (x, y). */
static void move_pet(int x, int y)
{
    MONITORINFO mi = { .cbSize = sizeof mi };
    int size = (int)(PET_SIZE * scale_of(pet));
    RECT r = { x, y, x + size, y + size };
    GetMonitorInfoW(MonitorFromRect(&r, MONITOR_DEFAULTTONEAREST), &mi);
    x = max(mi.rcWork.left, min(x, mi.rcWork.right - size));
    y = max(mi.rcWork.top, min(y, mi.rcWork.bottom - size));
    SetWindowPos(pet, HWND_TOPMOST, x, y, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
}

static void save_place(void)
{
    WCHAR file[MAX_PATH], n[16];
    RECT r;
    GetWindowRect(pet, &r);
    app_file(file, L"settings.ini");
    wsprintfW(n, L"%d", r.left);
    WritePrivateProfileStringW(L"EyeBreak", L"petx", n, file);
    wsprintfW(n, L"%d", r.top);
    WritePrivateProfileStringW(L"EyeBreak", L"pety", n, file);
}

/* Without a saved place: bottom right, just above the taskbar. */
static void load_place(void)
{
    WCHAR file[MAX_PATH], n[16];
    int x, y;
    RECT work;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    app_file(file, L"settings.ini");
    GetPrivateProfileStringW(L"EyeBreak", L"petx", L"", n, 16, file);
    x = n[0] ? _wtoi(n) : work.right;
    GetPrivateProfileStringW(L"EyeBreak", L"pety", L"", n, 16, file);
    y = n[0] ? _wtoi(n) : work.bottom;
    move_pet(x, y);
}

static void set_hidden(BOOL hide)
{
    if (hide == hidden) return;
    if (hide) companion_quiet();
    hidden = hide;
    if (hide) {
        stop_frames();
        ShowWindow(pet, SW_HIDE);
    } else {
        ShowWindow(pet, SW_SHOWNOACTIVATE);
        start_frames();
    }
}

/* ---- mouse ------------------------------------------------------------- */

static void on_mouse_move(int x, int y)
{
    float half = canvas.w ? canvas.w / 2.0f : PET_SIZE / 2.0f * scale_of(pet);

    if (!hovering) {
        TRACKMOUSEEVENT tme = { sizeof tme, TME_LEAVE, pet, 0 };
        TrackMouseEvent(&tme);
        hovering = TRUE;
        greeted = FALSE;
        hoverStart = now_ms();
        strokes = 0;
        lastMouse.x = x;
        lastMouse.y = y;
    }
    lookX = max(-1, min(1, (x - half) / (half * 0.7f)));
    lookY = max(-1, min(1, (y - half * 0.95f) / (half * 0.7f)));

    if (pressed && !dragging && (abs(x - grab.x) > 5 || abs(y - grab.y) > 5)) {
        dragging = TRUE;                        /* you pick it up */
        drop_bubble();
        act(ACT_HELD);
    }
    if (dragging) {
        POINT p;
        GetCursorPos(&p);
        SetWindowPos(pet, NULL, p.x - grab.x, p.y - grab.y, 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    } else if (!pressed) {                      /* stroking without a click */
        strokes += abs(x - lastMouse.x) + abs(y - lastMouse.y);
        if (strokes > 7 * half && !life.act && !talking) {
            strokes = 0;
            act(ACT_LOVE);
        }
    }
    lastMouse.x = x;
    lastMouse.y = y;
    start_frames();
}

static void put_down(void)
{
    RECT r;
    dragging = FALSE;
    GetWindowRect(pet, &r);
    move_pet(r.left, r.top);
    save_place();
    act(ACT_BLINK);
    if (talking) open_bubble(talkText, TRUE);   /* on the right side again */
}

static void on_click(void)
{
    WCHAR text[80];
    if (talking) {
        companion_quiet();                      /* same as Done */
        act(ACT_LOVE);
        return;
    }
    be_happy();
    app_status(text);
    if (text[0]) open_bubble(text, FALSE);
}

/* ---- windows ----------------------------------------------------------- */

static LRESULT CALLBACK pet_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_TIMER:
        if (wp == TIMER_FRAME) on_frame(); else doze_off();
        return 0;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;                   /* never take keyboard focus */
    case WM_SETCURSOR:
        SetCursor(LoadCursorW(NULL, (LPCWSTR)IDC_HAND));
        return TRUE;
    case WM_MOUSEMOVE:
        on_mouse_move(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        return 0;
    case WM_MOUSELEAVE:
        hovering = FALSE;
        lookX = lookY = 0;
        start_frames();
        return 0;
    case WM_LBUTTONDOWN:
        pressed = TRUE;
        grab.x = GET_X_LPARAM(lp);
        grab.y = GET_Y_LPARAM(lp);
        SetCapture(h);
        return 0;
    case WM_LBUTTONUP:
        if (pressed && !dragging) on_click();
        ReleaseCapture();
        return 0;
    case WM_CAPTURECHANGED:
        pressed = FALSE;
        if (dragging) put_down();
        return 0;
    case WM_RBUTTONUP:
        app_menu();
        return 0;
    case WM_APPBAR:                             /* Windows tells us: no polling */
        if (wp == ABN_FULLSCREENAPP) set_hidden(lp != 0);
        return 0;
    case WM_SETTINGCHANGE:
    case WM_DISPLAYCHANGE:
    case WM_DPICHANGED: {
        RECT r;
        if (!dragging) {
            GetWindowRect(h, &r);
            move_pet(r.left, r.top);
        }
        start_frames();
        return 0;
    }
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static LRESULT CALLBACK bubble_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    POINT p = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
    switch (msg) {
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_SETCURSOR:
        SetCursor(LoadCursorW(NULL, bubbleButtons ? (LPCWSTR)IDC_HAND : (LPCWSTR)IDC_ARROW));
        return TRUE;
    case WM_LBUTTONUP:
        if (!talking) {
            bubbleUntil = 0;
        } else if (PtInRect(&laterButton, p)) {
            reminders_snooze(talkId);
            companion_quiet();
        } else if (PtInRect(&doneButton, p)) {
            companion_quiet();
            act(ACT_LOVE);
        }
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static HWND make_window(const WCHAR *cls, WNDPROC proc)
{
    WNDCLASSW wc = {0};
    wc.lpfnWndProc = proc;
    wc.hInstance = g_inst;
    wc.lpszClassName = cls;
    RegisterClassW(&wc);                        /* fails harmlessly the second time */
    return CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                           cls, L"EyeBreak pet", WS_POPUP, 0, 0, 1, 1, NULL, NULL, g_inst, NULL);
}

void companion_set(BOOL on)
{
    APPBARDATA ab = { .cbSize = sizeof ab };
    if (on == (pet != NULL)) return;
    if (on) {
        pet = make_window(L"EyeBreakPet", pet_proc);
        bubble = make_window(L"EyeBreakBubble", bubble_proc);
        if (!pet || !bubble) return;
        ZeroMemory(&life, sizeof life);
        hovering = pressed = dragging = hidden = FALSE;
        show = 0;
        load_place();
        ab.hWnd = pet;                          /* asks for WM_APPBAR messages */
        ab.uCallbackMessage = WM_APPBAR;
        SHAppBarMessage(ABM_NEW, &ab);
        ShowWindow(pet, SW_SHOWNOACTIVATE);
        act(ACT_GREET);
    } else {
        companion_quiet();
        stop_frames();
        ab.hWnd = pet;
        SHAppBarMessage(ABM_REMOVE, &ab);
        DestroyWindow(bubble);
        DestroyWindow(pet);
        pet = bubble = NULL;
    }
}

/* ---- used by eyebreak.c ------------------------------------------------ */

BOOL companion_ready(void)   { return pet && !hidden; }
BOOL companion_talking(void) { return talking; }

void companion_refresh(void)
{
    if (pet && !animating) start_frames();      /* draws the new pet once */
}

void companion_say(int scene, const WCHAR *text, int reminderId)
{
    talking = TRUE;
    talkScene = scene;
    talkId = reminderId;
    talkStart = now_ms();
    lstrcpynW(talkText, text, ARRAYSIZE(talkText));
    wake_up();
    if (!dragging) open_bubble(text, TRUE);     /* else when you put it down */
}

void companion_quiet(void)
{
    if (!talking) return;
    talking = FALSE;
    bubbleUntil = 0;
    app_overlay_closed();
}
