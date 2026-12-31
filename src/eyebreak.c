/*
 * eyebreak.c - start-up, tray icon and the plan of what comes next.
 *
 * HOW IT STAYS ASLEEP
 * There is one Windows timer. plan_next() works out the next moment anything
 * has to happen and sets the timer for exactly then. Until that moment the
 * program is inside GetMessage(), where Windows gives it no CPU time at all.
 *
 *   timer rings -> on_wake() -> show something, or wait -> plan_next()
 */
#include "eyebreak.h"
#include <shellapi.h>
#include <wtsapi32.h>
#include <stdlib.h>
#include <string.h>

#define WM_TRAY      (WM_APP + 1)
#define TIMER_NEXT   1

enum { CMD_BREAK = 1, CMD_EYE, CMD_REMINDERS, CMD_PAUSE, CMD_STARTUP, CMD_EXIT, CMD_DESKTOP,
       CMD_SURPRISE = 99, CMD_PET = 100 };

static const WCHAR RUN_KEY[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";

HINSTANCE g_inst;
HWND      g_main;

static NOTIFYICONDATAW tray;
static UINT  taskbarCreated;            /* sent when Explorer restarts       */
static int   chosenPet;                 /* -1 = "Surprise me"                */
static int   currentPet;
static BOOL  eyeOn = TRUE;
static BOOL  petOnDesktop = TRUE;

static Ms    eyeDue;                    /* when the next eye break is        */
static Ms    holdUntil;                 /* show nothing before this moment   */
static Ms    pauseUntil;                /* 0 = not paused                    */
static Ms    timerDue;                  /* when the timer should ring        */
static BOOL  eyeShowing;                /* the eye break is on screen now   */
static BOOL  away, locked, asleep;
static DWORD awayInput;                 /* last input when you went away     */
static BOOL  testPending;               /* started with /test                */

Ms    now_ms(void)   { return GetTickCount64(); }
int   app_pet(void)  { return currentPet; }
HICON app_icon(void) { return tray.hIcon; }

/* Hand memory we are not using back to Windows while we sleep. */
static void trim_memory(void)
{
    HeapCompact(GetProcessHeap(), 0);
    SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
}

/* ---- settings ---------------------------------------------------------- */

void app_file(WCHAR *out, const WCHAR *name)
{
    WCHAR dir[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"APPDATA", dir, MAX_PATH - 40);
    if (n == 0 || n >= MAX_PATH - 40) lstrcpyW(dir, L".");
    lstrcatW(dir, L"\\EyeBreak");
    CreateDirectoryW(dir, NULL);        /* does nothing if it exists */
    wsprintfW(out, L"%s\\%s", dir, name);
}

static void load_settings(void)
{
    WCHAR file[MAX_PATH], key[32];
    int i;
    app_file(file, L"settings.ini");
    eyeOn = GetPrivateProfileIntW(L"EyeBreak", L"eyebreak", 1, file) != 0;
    petOnDesktop = GetPrivateProfileIntW(L"EyeBreak", L"desktop", 1, file) != 0;
    GetPrivateProfileStringW(L"EyeBreak", L"pet", L"puppy", key, 32, file);
    chosenPet = lstrcmpiW(key, L"surprise") == 0 ? -1 : 0;
    for (i = 0; i < pet_count(); i++)
        if (lstrcmpiW(key, pet_key(i)) == 0) chosenPet = i;
}

static void save_settings(void)
{
    WCHAR file[MAX_PATH];
    app_file(file, L"settings.ini");
    WritePrivateProfileStringW(L"EyeBreak", L"pet", chosenPet < 0 ? L"surprise" : pet_key(chosenPet), file);
    WritePrivateProfileStringW(L"EyeBreak", L"eyebreak", eyeOn ? L"1" : L"0", file);
    WritePrivateProfileStringW(L"EyeBreak", L"desktop", petOnDesktop ? L"1" : L"0", file);
}

/* "Start with Windows" is one value in the registry: the path of this exe. */
static void startup_command(WCHAR *cmd)
{
    WCHAR exe[MAX_PATH];
    GetModuleFileNameW(NULL, exe, MAX_PATH);
    wsprintfW(cmd, L"\"%s\"", exe);
}

static BOOL starts_with_windows(void)
{
    WCHAR want[MAX_PATH + 3], have[MAX_PATH + 3];
    DWORD size = sizeof have;
    startup_command(want);
    return RegGetValueW(HKEY_CURRENT_USER, RUN_KEY, L"EyeBreak", RRF_RT_REG_SZ,
                        NULL, have, &size) == ERROR_SUCCESS && lstrcmpiW(want, have) == 0;
}

static void toggle_startup(void)
{
    WCHAR cmd[MAX_PATH + 3];
    LONG err;
    if (starts_with_windows()) {
        err = RegDeleteKeyValueW(HKEY_CURRENT_USER, RUN_KEY, L"EyeBreak");
    } else {
        startup_command(cmd);
        err = RegSetKeyValueW(HKEY_CURRENT_USER, RUN_KEY, L"EyeBreak", REG_SZ, cmd,
                              (lstrlenW(cmd) + 1) * sizeof(WCHAR));
    }
    if (err) MessageBoxW(NULL, L"Windows did not allow this change.", L"EyeBreak", MB_ICONWARNING);
}

/* ---- tray icon --------------------------------------------------------- */

static void update_tray(BOOL newIcon)
{
    HICON old = tray.hIcon;
    if (newIcon) {
        HICON icon = pet_icon(currentPet, GetSystemMetricsForDpi(SM_CXSMICON, GetDpiForSystem()));
        if (icon) tray.hIcon = icon;
    }
    if (pauseUntil) lstrcpyW(tray.szTip, L"EyeBreak - paused");
    else if (!eyeOn) lstrcpyW(tray.szTip, L"EyeBreak - eye break is off");
    else lstrcpyW(tray.szTip, L"EyeBreak");
    Shell_NotifyIconW(NIM_MODIFY, &tray);
    if (old && old != tray.hIcon) DestroyIcon(old);
}

/* For "Surprise me": pick a pet other than the one we just had. */
static void pick_pet(void)
{
    int before = currentPet;
    if (chosenPet >= 0) currentPet = chosenPet;
    else currentPet = (currentPet + 1 + rand() % (pet_count() - 1)) % pet_count();
    if (currentPet != before || !tray.hIcon) {
        update_tray(TRUE);
        companion_refresh();
    }
}

/* ---- are you busy or away? --------------------------------------------- */

static DWORD last_input(void)
{
    LASTINPUTINFO li = { sizeof li, 0 };
    GetLastInputInfo(&li);
    return li.dwTime;
}

/* Does a borderless window (video, game, slides) cover this whole monitor? */
static BOOL CALLBACK check_monitor(HMONITOR m, HDC dc, LPRECT rc, LPARAM found)
{
    POINT mid = { (rc->left + rc->right) / 2, (rc->top + rc->bottom) / 2 };
    HWND w = GetAncestor(WindowFromPoint(mid), GA_ROOT);
    WCHAR cls[32] = L"";
    RECT r;
    (void)m; (void)dc;
    if (!w || !GetWindowRect(w, &r)) return TRUE;
    GetClassNameW(w, cls, 32);
    if (lstrcmpW(cls, L"Progman") == 0 || lstrcmpW(cls, L"WorkerW") == 0) return TRUE;  /* desktop */
    if ((GetWindowLongW(w, GWL_STYLE) & WS_CAPTION) == WS_CAPTION) return TRUE;
    if (r.left <= rc->left && r.top <= rc->top && r.right >= rc->right && r.bottom >= rc->bottom)
        *(BOOL *)found = TRUE;
    return TRUE;
}

static BOOL full_screen_app(void)
{
    QUERY_USER_NOTIFICATION_STATE q;
    BOOL found = FALSE;
    if (SUCCEEDED(SHQueryUserNotificationState(&q)) &&
        (q == QUNS_BUSY || q == QUNS_RUNNING_D3D_FULL_SCREEN || q == QUNS_PRESENTATION_MODE))
        return TRUE;
    /* The question above is about the active window; also look at the others. */
    EnumDisplayMonitors(NULL, NULL, check_monitor, (LPARAM)&found);
    return found;
}

/*
 * While you are away we ask Windows to send us one message as soon as the
 * mouse or keyboard is used (WM_INPUT). It is switched off again at once, so
 * your normal typing and mouse moves never wake this program. We only learn
 * that something moved; the keys themselves are never read.
 */
static void listen_for_return(BOOL start)
{
    RAWINPUTDEVICE d[2] = {
        { 1, 2, start ? RIDEV_INPUTSINK : RIDEV_REMOVE, start ? g_main : NULL },  /* mouse    */
        { 1, 6, start ? RIDEV_INPUTSINK : RIDEV_REMOVE, start ? g_main : NULL },  /* keyboard */
    };
    RegisterRawInputDevices(d, 2, sizeof d[0]);
}

/* ---- the plan ---------------------------------------------------------- */

/* Is a break or a reminder being shown right now? Only one at a time. */
static BOOL showing(void)
{
    return overlay_active() || companion_talking();
}

static void stop_showing(void)
{
    overlay_close();
    companion_quiet();
}

static void plan_next(void)
{
    const Reminder *r = reminders_next();
    BOOL eye = eyeOn || testPending;
    Ms now = now_ms(), next = 0, wait;

    KillTimer(g_main, TIMER_NEXT);
    timerDue = 0;
    if (locked || asleep || showing()) return;   /* an event will wake us */

    if (pauseUntil) {
        next = pauseUntil;
    } else if (away) {
        next = now + AWAY_AFTER;        /* a backup; normally WM_INPUT is first */
    } else {
        if (eye) next = eyeDue;
        if (r && (!next || r->due < next)) next = r->due;
        if (!next) return;              /* everything is off: no timer at all */
        if (next < holdUntil) next = holdUntil;
        /* Countdowns restart after 5 minutes away, so also wake up at the
         * first moment you could have been away that long. */
        if (eye || reminders_use_intervals()) {
            DWORD idle = GetTickCount() - last_input();
            Ms check = now + (idle < AWAY_AFTER ? AWAY_AFTER - idle : 0);
            if (check < next && !testPending) next = check;
        }
    }

    wait = next > now ? next - now : 0;
    if (wait < 10) wait = 10;
    if (wait > 0x7FFFFFF0) wait = 0x7FFFFFF0;
    timerDue = now + wait;
    /* The last number lets Windows ring up to 5 s late, together with other
     * timers, so that the processor is woken less often. */
    SetCoalescableTimer(g_main, TIMER_NEXT, (UINT)wait, NULL, wait > 60000 ? 5000 : 0);
}

/* You're back (or resumed): all countdowns start from the beginning. */
static void start_over(BOOL skipMissed)
{
    if (away) listen_for_return(FALSE);
    away = FALSE;
    eyeDue = now_ms() + EYE_EVERY;
    holdUntil = now_ms() + 3000;        /* let you sit down first */
    reminders_restart(skipMissed);
}

static void eye_break(void)
{
    testPending = FALSE;
    pick_pet();
    eyeShowing = overlay_show(SHOW_EYE_BREAK, currentPet, 0, L"Look at something 20 feet (6 metres) away", EYE_SECONDS);
    if (!eyeShowing)
        eyeDue = now_ms() + EYE_EVERY;  /* could not open: try next time */
}

static void show_reminder(const Reminder *r)
{
    pick_pet();
    if (r->seconds)
        overlay_show(SHOW_FULL, currentPet, r->scene, r->text, r->seconds);
    else if (companion_ready())
        companion_say(r->scene, r->text, r->id);
    else                                /* no pet on the desktop: a small card */
        overlay_show(SHOW_CORNER, currentPet, r->scene, r->text, CORNER_SECONDS);
    reminders_shown(r);                 /* works out its next time */
}

/* The timer rang. */
static void on_wake(void)
{
    const Reminder *r;
    Ms now = now_ms();
    BOOL eyeReady, reminderReady;

    if (locked || asleep || showing()) return;

    if (pauseUntil && now >= pauseUntil) {
        pauseUntil = 0;
        start_over(TRUE);
        update_tray(FALSE);
    } else if (timerDue && now > timerDue + AWAY_AFTER) {
        start_over(FALSE);              /* rang far too late: PC was asleep */
    } else if (away) {
        if (last_input() != awayInput) start_over(FALSE);
    } else if (!pauseUntil && !testPending && GetTickCount() - last_input() >= AWAY_AFTER) {
        away = TRUE;
        awayInput = last_input();
        listen_for_return(TRUE);
    }

    r = reminders_next();
    eyeReady = (eyeOn || testPending) && now >= eyeDue;
    reminderReady = r && now >= r->due;

    if (!pauseUntil && !away && now >= holdUntil && (eyeReady || reminderReady)) {
        if (full_screen_app()) holdUntil = now + BUSY_RETRY;
        else if (eyeReady) eye_break();
        else show_reminder(r);          /* another one due? it comes next */
    }
    plan_next();
}

/* What the pet says when you click it. */
void app_status(WCHAR *text)
{
    const Reminder *r = reminders_next();
    Ms now = now_ms(), due = eyeOn ? eyeDue : r ? r->due : 0;
    int minutes = due > now ? (int)((due - now + 59999) / 60000) : 1;
    text[0] = 0;
    if (pauseUntil) lstrcpyW(text, L"We're on a break. Resume me in the menu!");
    else if (due && minutes < 60)
        wsprintfW(text, L"Next %s in %d min", eyeOn ? L"eye break" : L"reminder", minutes);
}

void app_replan(void)
{
    plan_next();
}

/* A break or reminder has just left the screen. */
void app_overlay_closed(void)
{
    Ms now = now_ms();
    if (eyeShowing) eyeDue = now + EYE_EVERY;
    eyeShowing = FALSE;
    holdUntil = now + 1000;             /* a breath before the next one */
    plan_next();
    trim_memory();
}

/* ---- tray menu --------------------------------------------------------- */

void app_menu(void)
{
    HMENU menu = CreatePopupMenu(), pets = CreatePopupMenu();
    POINT pt;
    int i;

    for (i = 0; i < pet_count(); i++)
        AppendMenuW(pets, MF_STRING, CMD_PET + i, pet_name(i));
    AppendMenuW(pets, MF_SEPARATOR, 0, NULL);
    AppendMenuW(pets, MF_STRING, CMD_SURPRISE, L"Surprise me");
    CheckMenuItem(pets, chosenPet < 0 ? CMD_SURPRISE : CMD_PET + chosenPet, MF_CHECKED);

    AppendMenuW(menu, MF_STRING, CMD_BREAK, L"Take a break now");
    AppendMenuW(menu, MF_STRING | (eyeOn ? MF_CHECKED : 0), CMD_EYE, L"Eye break every 20 minutes");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, CMD_REMINDERS, L"My reminders...");
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)pets, L"Choose your pet");
    AppendMenuW(menu, MF_STRING | (petOnDesktop ? MF_CHECKED : 0), CMD_DESKTOP, L"Show pet on desktop");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, CMD_PAUSE, pauseUntil ? L"Resume" : L"Pause for 1 hour");
    AppendMenuW(menu, MF_STRING | (starts_with_windows() ? MF_CHECKED : 0), CMD_STARTUP, L"Start with Windows");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, CMD_EXIT, L"Exit");

    GetCursorPos(&pt);
    SetForegroundWindow(g_main);        /* so the menu closes when you click away */
    TrackPopupMenu(menu, TPM_RIGHTBUTTON, pt.x, pt.y, 0, g_main, NULL);
    PostMessageW(g_main, WM_NULL, 0, 0);
    DestroyMenu(menu);                  /* also destroys the pets submenu */
}

static void on_command(int cmd)
{
    switch (cmd) {
    case CMD_BREAK:
        stop_showing();
        eye_break();
        plan_next();
        break;
    case CMD_EYE:
        eyeOn = !eyeOn;
        eyeDue = now_ms() + EYE_EVERY;
        save_settings();
        update_tray(FALSE);
        plan_next();
        break;
    case CMD_DESKTOP:
        petOnDesktop = !petOnDesktop;
        save_settings();
        companion_set(petOnDesktop);
        break;
    case CMD_REMINDERS:
        reminders_window();             /* returns when the window is closed */
        trim_memory();
        break;
    case CMD_PAUSE:
        if (pauseUntil) {
            pauseUntil = 0;
            start_over(TRUE);
        } else {
            pauseUntil = now_ms() + PAUSE_FOR;
        }
        update_tray(FALSE);
        plan_next();
        break;
    case CMD_STARTUP:
        toggle_startup();
        break;
    case CMD_EXIT:
        DestroyWindow(g_main);
        break;
    default:
        if (cmd == CMD_SURPRISE) chosenPet = -1;
        else if (cmd >= CMD_PET && cmd < CMD_PET + pet_count()) chosenPet = cmd - CMD_PET;
        else break;
        save_settings();
        pick_pet();
        trim_memory();
    }
}

/* ---- messages from Windows --------------------------------------------- */

static LRESULT CALLBACK main_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_TIMER:
        if (wp == TIMER_NEXT) on_wake();
        return 0;

    case WM_INPUT:                      /* you are back */
        if (away) {
            start_over(FALSE);
            plan_next();
        }
        break;

    case WM_WTSSESSION_CHANGE:
        if (wp == WTS_SESSION_LOCK) {
            locked = TRUE;
            stop_showing();
            plan_next();
        } else if (wp == WTS_SESSION_UNLOCK) {
            locked = FALSE;
            start_over(FALSE);
            plan_next();
        }
        return 0;

    case WM_POWERBROADCAST:
        if (wp == PBT_APMSUSPEND) {
            asleep = TRUE;
            stop_showing();
            plan_next();
        } else if (wp == PBT_APMRESUMEAUTOMATIC) {
            asleep = FALSE;
            reminders_clock_changed();
            start_over(FALSE);
            plan_next();
        }
        return TRUE;

    case WM_TIMECHANGE:                 /* clock or time zone was changed */
        reminders_clock_changed();
        plan_next();
        return 0;

    case WM_TRAY:
        if (lp == WM_RBUTTONUP || lp == WM_LBUTTONUP) app_menu();
        return 0;

    case WM_COMMAND:
        on_command(LOWORD(wp));
        return 0;

    case WM_DESTROY:
        overlay_close();
        companion_set(FALSE);
        KillTimer(h, TIMER_NEXT);
        WTSUnRegisterSessionNotification(h);
        Shell_NotifyIconW(NIM_DELETE, &tray);
        if (tray.hIcon) DestroyIcon(tray.hIcon);
        PostQuitMessage(0);
        return 0;
    }
    if (msg == taskbarCreated && taskbarCreated)
        Shell_NotifyIconW(NIM_ADD, &tray);      /* Explorer restarted */
    return DefWindowProcW(h, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR args, int show)
{
    WNDCLASSW wc = {0};
    MSG msg;

    (void)prev; (void)show;
    g_inst = inst;

    /* Only one copy: a named mutex can be created just once per user. */
    CreateMutexW(NULL, FALSE, L"Local\\EyeBreak-single-instance");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        MessageBoxW(NULL, L"EyeBreak is already running.\nLook for the pet next to the clock.",
                    L"EyeBreak", MB_ICONINFORMATION);
        return 0;
    }

    srand((unsigned)GetTickCount());
    load_settings();
    reminders_load();
    currentPet = chosenPet >= 0 ? chosenPet : rand() % pet_count();

    taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    wc.lpfnWndProc = main_proc;
    wc.hInstance = inst;
    wc.lpszClassName = L"EyeBreakMain";
    RegisterClassW(&wc);
    g_main = CreateWindowExW(WS_EX_TOOLWINDOW, L"EyeBreakMain", L"EyeBreak", WS_POPUP,
                             0, 0, 0, 0, NULL, NULL, inst, NULL);
    if (!g_main) return 1;
    WTSRegisterSessionNotification(g_main, NOTIFY_FOR_THIS_SESSION);

    tray.cbSize = sizeof tray;
    tray.hWnd = g_main;
    tray.uID = 1;
    tray.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    tray.uCallbackMessage = WM_TRAY;
    update_tray(TRUE);
    Shell_NotifyIconW(NIM_ADD, &tray);

    testPending = strstr(args, "/test") != NULL;
    eyeDue = now_ms() + (testPending ? TEST_DELAY : EYE_EVERY);
    companion_set(petOnDesktop);
    plan_next();
    trim_memory();

    while (GetMessageW(&msg, NULL, 0, 0) > 0) {     /* sleeps until needed */
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
