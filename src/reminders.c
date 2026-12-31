/*
 * reminders.c - the user's own reminders.
 *
 *   Part 1  Times     when is each reminder shown next?
 *   Part 2  File      reading and writing reminders.txt
 *   Part 3  Editor    the add/edit window
 *   Part 4  List      the "My reminders" window
 *
 * This file never starts a timer. It only answers "which reminder is next?"
 * (reminders_next); eyebreak.c sets its single timer for that moment.
 */
#include "eyebreak.h"
#include "resource.h"
#include <commctrl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define MAX_REMINDERS  20
#define MAX_CHARS      80
#define MAX_MINUTES    1440             /* one day */
#define MIN_SECONDS    5
#define MAX_SECONDS    300
#define SHOW_LATE_FOR  (60 * 60)        /* missed by less than an hour? still show */

static Reminder list[MAX_REMINDERS];
static int      count;
static BOOL     fileDamaged;
static int      lastId;

static const char *DAY[7] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };

/* ======================================================================= */
/* Part 1: Times                                                           */
/* ======================================================================= */

/*
 * Works out when a reminder is shown next. `skip` seconds are jumped over, so
 * a reminder shown at 14:30:00 is not planned for 14:30 again.
 */
static void plan(Reminder *r, int skip)
{
    time_t now, at;
    int d;

    if (r->every) {
        r->due = now_ms() + (Ms)r->every * MINUTE;
        return;
    }
    now = time(NULL);
    for (d = 0; d <= 7; d++) {          /* today, tomorrow, ... */
        struct tm day = *localtime(&now);
        day.tm_mday += d;
        day.tm_hour = r->hour;
        day.tm_min = r->minute;
        day.tm_sec = 0;
        day.tm_isdst = -1;              /* let Windows handle summer time */
        at = mktime(&day);              /* also corrects the weekday      */
        if ((r->days >> day.tm_wday & 1) && at > now + skip) {
            r->due = now_ms() + (Ms)(at - now) * 1000;
            return;
        }
    }
    r->due = now_ms() + 24 * 60 * MINUTE;   /* not reached: a day is always set */
}

const Reminder *reminders_next(void)
{
    const Reminder *best = NULL;
    int i;
    for (i = 0; i < count; i++)
        if (list[i].on && (!best || list[i].due < best->due)) best = &list[i];
    return best;
}

BOOL reminders_use_intervals(void)
{
    int i;
    for (i = 0; i < count; i++)
        if (list[i].on && list[i].every) return TRUE;
    return FALSE;
}

/* "In 5 minutes". The reminder may have been deleted meanwhile. */
void reminders_snooze(int id)
{
    int i;
    for (i = 0; i < count; i++)
        if (list[i].id == id) list[i].due = now_ms() + SNOOZE_FOR;
}

void reminders_shown(const Reminder *r)
{
    Reminder *mine = &list[r - list];
    plan(mine, 60);
    if (mine->every) mine->due += (Ms)(mine->seconds ? mine->seconds : CORNER_SECONDS) * 1000;
}

/*
 * You are back, or pressed Resume. "Every X minutes" starts counting again.
 * A set time that passed while you were away is still shown if that was less
 * than an hour ago - unless you had paused the app on purpose (skipMissed).
 */
void reminders_restart(BOOL skipMissed)
{
    Ms now = now_ms();
    int i;
    for (i = 0; i < count; i++) {
        Reminder *r = &list[i];
        if (r->every || (r->due <= now && (skipMissed || now - r->due > SHOW_LATE_FOR * 1000ull)))
            plan(r, 0);
    }
}

void reminders_clock_changed(void)
{
    int i;
    _tzset();                           /* re-read the time zone */
    for (i = 0; i < count; i++)
        if (!list[i].every && list[i].due > now_ms()) plan(&list[i], 0);
}

/* ======================================================================= */
/* Part 2: File                                                            */
/* ======================================================================= */

/* Counts characters the way people do: an emoji pair is one, not two. */
static int char_count(const WCHAR *s)
{
    int n = 0;
    for (; *s; s++)
        if (!IS_LOW_SURROGATE(*s)) n++;
    return n;
}

/* Reads a whole number and checks its range; "12abc" is refused. */
static BOOL number(const char *s, int lo, int hi, int *out)
{
    char *end;
    long v = strtol(s, &end, 10);
    if (end == s || *end || v < lo || v > hi) return FALSE;
    *out = (int)v;
    return TRUE;
}

static BOOL save(void)
{
    enum { SIZE = 32 * 1024 };          /* 20 reminders need at most 15 KB */
    WCHAR file[MAX_PATH], temp[MAX_PATH];
    char *out = HeapAlloc(GetProcessHeap(), 0, SIZE), text[500], key[32];
    int n, i, d;
    HANDLE h;
    DWORD done = 0;
    BOOL ok = FALSE;

    if (!out) return FALSE;
    n = snprintf(out, SIZE, "# EyeBreak reminders. You can edit this file while EyeBreak is closed.\r\n"
                            "# when: \"every 45\" (minutes) or \"14:30 Mon Tue Fri\"\r\n"
                            "# show: \"corner\" or \"full 20\" (seconds)\r\n");
    for (i = 0; i < count; i++) {
        const Reminder *r = &list[i];
        WideCharToMultiByte(CP_UTF8, 0, r->text, -1, text, sizeof text, NULL, NULL);
        WideCharToMultiByte(CP_UTF8, 0, scene_key(r->scene), -1, key, sizeof key, NULL, NULL);
        n += snprintf(out + n, SIZE - n, "\r\n[reminder]\r\non = %s\r\nscene = %s\r\ntext = %s\r\n",
                      r->on ? "yes" : "no", key, text);
        if (r->every) {
            n += snprintf(out + n, SIZE - n, "when = every %d", r->every);
        } else {
            n += snprintf(out + n, SIZE - n, "when = %02d:%02d", r->hour, r->minute);
            for (d = 1; d <= 7; d++)    /* Monday first */
                if (r->days >> (d % 7) & 1) n += snprintf(out + n, SIZE - n, " %s", DAY[d % 7]);
        }
        if (r->seconds) n += snprintf(out + n, SIZE - n, "\r\nshow = full %d\r\n", r->seconds);
        else n += snprintf(out + n, SIZE - n, "\r\nshow = corner\r\n");
    }

    /* Write a new file first, then swap: a power cut can't leave half a file. */
    app_file(file, L"reminders.txt");
    app_file(temp, L"reminders.tmp");
    h = CreateFileW(temp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (h != INVALID_HANDLE_VALUE) {
        ok = WriteFile(h, out, n, &done, NULL) && done == (DWORD)n && FlushFileBuffers(h);
        CloseHandle(h);
        ok = ok && MoveFileExW(temp, file, MOVEFILE_REPLACE_EXISTING);
    }
    HeapFree(GetProcessHeap(), 0, out);
    return ok;
}

/* "every 45" or "14:30 Mon Tue" */
static BOOL parse_when(char *s, Reminder *r)
{
    char *word = strtok(s, " \t");
    int d;
    if (!word) return FALSE;
    if (_stricmp(word, "every") == 0) {
        word = strtok(NULL, " \t");
        return word && number(word, 1, MAX_MINUTES, &r->every) && !strtok(NULL, " \t");
    }
    if (strlen(word) != 5 || word[2] != ':') return FALSE;
    word[2] = 0;
    if (!number(word, 0, 23, &r->hour) || !number(word + 3, 0, 59, &r->minute)) return FALSE;
    r->every = 0;
    r->days = 0;
    while ((word = strtok(NULL, " \t")) != NULL) {
        for (d = 0; d < 7 && _stricmp(word, DAY[d]) != 0; d++) ;
        if (d == 7) return FALSE;
        r->days |= 1 << d;
    }
    return r->days != 0;
}

static char *trim(char *s)
{
    char *end = s + strlen(s);
    while (*s == ' ' || *s == '\t') s++;
    while (end > s && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r')) *--end = 0;
    return s;
}

/* Reads one "name = value" line. Returns which part was understood, 0 if none. */
static int parse_line(char *line, Reminder *r)
{
    char *value = strchr(line, '=');
    int i;
    if (!value) return 0;
    *value++ = 0;
    line = trim(line);
    value = trim(value);

    if (_stricmp(line, "on") == 0) {
        r->on = _stricmp(value, "yes") == 0;
        return r->on || _stricmp(value, "no") == 0 ? 1 : 0;
    }
    if (_stricmp(line, "scene") == 0) {
        WCHAR key[32];
        if (!MultiByteToWideChar(CP_UTF8, 0, value, -1, key, 32)) return 0;
        for (i = 1; i < scene_count(); i++)
            if (lstrcmpiW(key, scene_key(i)) == 0) { r->scene = i; return 2; }
        return 0;
    }
    if (_stricmp(line, "text") == 0)
        return *value && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value, -1,
                                             r->text, ARRAYSIZE(r->text)) &&
               char_count(r->text) <= MAX_CHARS ? 4 : 0;
    if (_stricmp(line, "when") == 0)
        return parse_when(value, r) ? 8 : 0;
    if (_stricmp(line, "show") == 0) {
        r->seconds = 0;
        if (_stricmp(value, "corner") == 0) return 16;
        return _strnicmp(value, "full ", 5) == 0 &&
               number(trim(value + 5), MIN_SECONDS, MAX_SECONDS, &r->seconds) ? 16 : 0;
    }
    return 0;
}

static void read_all(char *data, DWORD size)
{
    Reminder r;
    int parts = 0;                      /* 31 = all five lines were fine */
    BOOL inside = FALSE;
    char *line = data, *next;
    DWORD i;

    for (i = 0; i < size; i++)
        if (data[i] == 0) data[i] = '?';        /* zero bytes: not a text file */
    data[size] = 0;
    if (size >= 3 && memcmp(data, "\xEF\xBB\xBF", 3) == 0) line += 3;   /* Notepad's mark */

    for (; line; line = next) {
        next = strchr(line, '\n');
        if (next) *next++ = 0;
        line = trim(line);
        if (*line == '#' || !*line) continue;
        if (_stricmp(line, "[reminder]") == 0) {
            if (inside && parts != 31) fileDamaged = TRUE;
            inside = TRUE;
            parts = 0;
            ZeroMemory(&r, sizeof r);
            continue;
        }
        if (!inside) { fileDamaged = TRUE; continue; }
        parts |= parse_line(line, &r);
        if (parts == 31) {              /* complete */
            if (count < MAX_REMINDERS) { plan(&r, 0); r.id = ++lastId; list[count++] = r; }
            else fileDamaged = TRUE;
            inside = FALSE;
        }
    }
    if (inside) fileDamaged = TRUE;
}

/*
 * A damaged file never stops the app: every reminder that can be understood is
 * kept, and the original is copied to reminders.damaged.txt so nothing is lost.
 */
void reminders_load(void)
{
    enum { MAX_FILE = 256 * 1024 };
    WCHAR file[MAX_PATH], copy[MAX_PATH];
    HANDLE h;
    DWORD size, got = 0;
    char *data = NULL;

    app_file(file, L"reminders.txt");
    h = CreateFileW(file, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        DWORD e = GetLastError();
        fileDamaged = e != ERROR_FILE_NOT_FOUND && e != ERROR_PATH_NOT_FOUND;
    } else {
        size = GetFileSize(h, NULL);
        if (size <= MAX_FILE) data = HeapAlloc(GetProcessHeap(), 0, size + 1);
        if (data && ReadFile(h, data, size, &got, NULL)) read_all(data, got);
        else fileDamaged = TRUE;
        if (data) HeapFree(GetProcessHeap(), 0, data);
        CloseHandle(h);
    }
    if (fileDamaged) {
        app_file(copy, L"reminders.damaged.txt");
        CopyFileW(file, copy, FALSE);
    }
}

/* ======================================================================= */
/* Part 3: Editor                                                          */
/* ======================================================================= */

static BOOL    autoScene;               /* pick the scene from the typed words */
static HBITMAP picture;                 /* the preview; only while a window is open */

static void set_picture(HWND dlg, int scene)
{
    RECT rc;
    GetClientRect(GetDlgItem(dlg, IDC_PREVIEW), &rc);
    if (picture) DeleteObject(picture);
    picture = scene_picture(app_pet(), scene, rc.right, rc.bottom, GetSysColor(COLOR_BTNFACE));
    InvalidateRect(GetDlgItem(dlg, IDC_PREVIEW), NULL, FALSE);
}

static void draw_picture(const DRAWITEMSTRUCT *d)
{
    HDC mem = CreateCompatibleDC(d->hDC);
    HGDIOBJ old = SelectObject(mem, picture);
    BitBlt(d->hDC, 0, 0, d->rcItem.right, d->rcItem.bottom, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old);
    DeleteDC(mem);
}

static BOOL checked(HWND dlg, int id)
{
    return IsDlgButtonChecked(dlg, id) == BST_CHECKED;
}

/* Grey out the boxes that belong to the choice that is not selected. */
static void enable_fields(HWND dlg)
{
    BOOL at = checked(dlg, IDC_AT);
    int d;
    EnableWindow(GetDlgItem(dlg, IDC_MINUTES), !at);
    EnableWindow(GetDlgItem(dlg, IDC_TIME), at);
    for (d = 0; d < 7; d++) EnableWindow(GetDlgItem(dlg, IDC_DAY + d), at);
    EnableWindow(GetDlgItem(dlg, IDC_SECONDS), checked(dlg, IDC_FULL));
}

static void show_count(HWND dlg)
{
    WCHAR text[161], label[24];
    GetDlgItemTextW(dlg, IDC_TEXT, text, ARRAYSIZE(text));
    wsprintfW(label, L"%d / %d", char_count(text), MAX_CHARS);
    SetDlgItemTextW(dlg, IDC_COUNT, label);
}

static void editor_open(HWND dlg, const Reminder *r)
{
    SYSTEMTIME st;
    HWND scenes = GetDlgItem(dlg, IDC_SCENE);
    int i;

    for (i = 1; i < scene_count(); i++)
        SendMessageW(scenes, CB_ADDSTRING, 0, (LPARAM)scene_name(i));
    SendMessageW(scenes, CB_SETCURSEL, r->scene - 1, 0);

    SendDlgItemMessageW(dlg, IDC_TEXT, EM_LIMITTEXT, ARRAYSIZE(r->text) - 1, 0);
    SendDlgItemMessageW(dlg, IDC_MINUTES, EM_LIMITTEXT, 4, 0);
    SendDlgItemMessageW(dlg, IDC_SECONDS, EM_LIMITTEXT, 3, 0);
    SetDlgItemTextW(dlg, IDC_TEXT, r->text);

    CheckRadioButton(dlg, IDC_EVERY, IDC_AT, r->every ? IDC_EVERY : IDC_AT);
    SetDlgItemInt(dlg, IDC_MINUTES, r->every ? r->every : 60, FALSE);
    GetLocalTime(&st);
    st.wHour = (WORD)r->hour;
    st.wMinute = (WORD)r->minute;
    st.wSecond = 0;
    SendDlgItemMessageW(dlg, IDC_TIME, DTM_SETFORMATW, 0, (LPARAM)L"HH:mm");
    SendDlgItemMessageW(dlg, IDC_TIME, DTM_SETSYSTEMTIME, GDT_VALID, (LPARAM)&st);
    for (i = 0; i < 7; i++) CheckDlgButton(dlg, IDC_DAY + i, r->days >> i & 1);

    CheckRadioButton(dlg, IDC_CORNER, IDC_FULL, r->seconds ? IDC_FULL : IDC_CORNER);
    SetDlgItemInt(dlg, IDC_SECONDS, r->seconds ? r->seconds : 20, FALSE);

    show_count(dlg);
    enable_fields(dlg);
    set_picture(dlg, r->scene);
}

/* Suggest the new scene's message, but never overwrite the user's own words. */
static void scene_changed(HWND dlg)
{
    WCHAR text[161];
    int i, scene = (int)SendDlgItemMessageW(dlg, IDC_SCENE, CB_GETCURSEL, 0, 0) + 1;
    BOOL replace;

    GetDlgItemTextW(dlg, IDC_TEXT, text, ARRAYSIZE(text));
    replace = !text[0];
    for (i = 1; i < scene_count(); i++)
        if (lstrcmpW(text, scene_suggestion(i)) == 0) replace = TRUE;
    autoScene = FALSE;                  /* the user chose: don't change it again */
    if (replace) SetDlgItemTextW(dlg, IDC_TEXT, scene_suggestion(scene));
    set_picture(dlg, scene);
}

/* The user is typing: show the scene that fits the words. */
static void text_changed(HWND dlg)
{
    WCHAR text[161];
    int scene, now = (int)SendDlgItemMessageW(dlg, IDC_SCENE, CB_GETCURSEL, 0, 0) + 1;
    show_count(dlg);
    if (!autoScene || !GetDlgItemTextW(dlg, IDC_TEXT, text, ARRAYSIZE(text))) return;
    scene = scene_for_text(text);
    if (scene == now) return;
    SendDlgItemMessageW(dlg, IDC_SCENE, CB_SETCURSEL, scene - 1, 0);
    set_picture(dlg, scene);
}

static BOOL complain(HWND dlg, int field, const WCHAR *message)
{
    HWND w = GetDlgItem(dlg, field);
    SetDlgItemTextW(dlg, IDC_ERROR, message);
    SendMessageW(dlg, WM_NEXTDLGCTL, (WPARAM)w, TRUE);      /* jump to the problem */
    return FALSE;
}

/* Reads the window into *r. Explains the problem and returns FALSE if wrong. */
static BOOL editor_read(HWND dlg, Reminder *r)
{
    Reminder n = *r;
    SYSTEMTIME st;
    BOOL ok;
    int i, first, len;

    n.scene = (int)SendDlgItemMessageW(dlg, IDC_SCENE, CB_GETCURSEL, 0, 0) + 1;

    GetDlgItemTextW(dlg, IDC_TEXT, n.text, ARRAYSIZE(n.text));
    for (i = 0; n.text[i]; i++) if (n.text[i] < ' ') n.text[i] = ' ';
    len = lstrlenW(n.text);
    while (len && n.text[len - 1] == ' ') n.text[--len] = 0;
    for (first = 0; n.text[first] == ' '; first++) ;
    MoveMemory(n.text, n.text + first, (len - first + 1) * sizeof(WCHAR));
    if (!n.text[0])
        return complain(dlg, IDC_TEXT, L"Please write a message for your pet to show.");
    if (char_count(n.text) > MAX_CHARS)
        return complain(dlg, IDC_TEXT, L"The message is too long. Please use 80 characters or fewer.");

    if (checked(dlg, IDC_EVERY)) {
        n.every = GetDlgItemInt(dlg, IDC_MINUTES, &ok, FALSE);
        if (!ok || n.every < 1 || n.every > MAX_MINUTES)
            return complain(dlg, IDC_MINUTES, L"Minutes must be a number from 1 to 1440 (one day).");
    } else {
        n.every = 0;
        SendDlgItemMessageW(dlg, IDC_TIME, DTM_GETSYSTEMTIME, 0, (LPARAM)&st);
        n.hour = st.wHour;
        n.minute = st.wMinute;
        n.days = 0;
        for (i = 0; i < 7; i++) if (checked(dlg, IDC_DAY + i)) n.days |= 1 << i;
        if (!n.days) return complain(dlg, IDC_DAY + 1, L"Please tick at least one day.");
    }

    n.seconds = 0;
    if (checked(dlg, IDC_FULL)) {
        n.seconds = GetDlgItemInt(dlg, IDC_SECONDS, &ok, FALSE);
        if (!ok || n.seconds < MIN_SECONDS || n.seconds > MAX_SECONDS)
            return complain(dlg, IDC_SECONDS, L"Seconds must be a number from 5 to 300.");
    }
    *r = n;
    return TRUE;
}

static INT_PTR CALLBACK editor_proc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_INITDIALOG:
        SetWindowLongPtrW(dlg, DWLP_USER, lp);              /* the Reminder to edit */
        SendMessageW(dlg, WM_SETICON, ICON_SMALL, (LPARAM)app_icon());
        autoScene = FALSE;
        editor_open(dlg, (Reminder *)lp);
        if (((Reminder *)lp)->on < 0) {
            ((Reminder *)lp)->on = TRUE;
            autoScene = TRUE;
        } else {
            SetWindowTextW(dlg, L"Edit reminder");
        }
        return TRUE;
    case WM_DRAWITEM:
        draw_picture((DRAWITEMSTRUCT *)lp);
        return TRUE;
    case WM_CTLCOLORSTATIC:
        if ((HWND)lp == GetDlgItem(dlg, IDC_ERROR)) {
            SetTextColor((HDC)wp, RGB(176, 32, 32));
            SetBkColor((HDC)wp, GetSysColor(COLOR_BTNFACE));
            return (INT_PTR)GetSysColorBrush(COLOR_BTNFACE);
        }
        break;
    case WM_COMMAND:
        /* Something was changed (EN_CHANGE) or clicked: the old complaint is out of date. */
        if (HIWORD(wp) == EN_CHANGE || HIWORD(wp) == BN_CLICKED)
            SetDlgItemTextW(dlg, IDC_ERROR, L"");
        switch (LOWORD(wp)) {
        case IDC_SCENE:
            if (HIWORD(wp) == CBN_SELCHANGE) scene_changed(dlg);
            break;
        case IDC_TEXT:
            if (HIWORD(wp) == EN_CHANGE) text_changed(dlg);
            break;
        case IDC_EVERY: case IDC_AT: case IDC_CORNER: case IDC_FULL:
            enable_fields(dlg);
            break;
        case IDOK:
            if (editor_read(dlg, (Reminder *)GetWindowLongPtrW(dlg, DWLP_USER)))
                EndDialog(dlg, IDOK);
            break;
        case IDCANCEL:
            EndDialog(dlg, IDCANCEL);
            break;
        }
        return TRUE;
    }
    return FALSE;
}

/* ======================================================================= */
/* Part 4: List                                                            */
/* ======================================================================= */

static HWND listWindow;
static BOOL filling;                    /* we are changing the list, not the user */

static void describe_when(const Reminder *r, WCHAR *out)
{
    int d;
    if (r->every) {
        wsprintfW(out, r->every == 1 ? L"Every minute" : L"Every %d minutes", r->every);
        return;
    }
    wsprintfW(out, L"%02d:%02d ", r->hour, r->minute);
    if (r->days == 0x7F) lstrcatW(out, L"every day");
    else if (r->days == 0x3E) lstrcatW(out, L"Mon-Fri");
    else for (d = 1; d <= 7; d++)
        if (r->days >> (d % 7) & 1) wsprintfW(out + lstrlenW(out), L" %hs", DAY[d % 7]);
}

static int selected(HWND dlg)
{
    return (int)SendDlgItemMessageW(dlg, IDC_LIST, LVM_GETNEXTITEM, -1, LVNI_SELECTED);
}

static void update_buttons(HWND dlg)
{
    BOOL any = selected(dlg) >= 0;
    EnableWindow(GetDlgItem(dlg, IDC_EDIT), any);
    EnableWindow(GetDlgItem(dlg, IDC_DELETE), any);
    EnableWindow(GetDlgItem(dlg, IDC_ADD), count < MAX_REMINDERS);
}

static void fill_list(HWND dlg, int select)
{
    HWND lv = GetDlgItem(dlg, IDC_LIST);
    int i, full = count ? SW_SHOW : SW_HIDE, empty = count ? SW_HIDE : SW_SHOW;

    filling = TRUE;
    SendMessageW(lv, LVM_DELETEALLITEMS, 0, 0);
    for (i = 0; i < count; i++) {
        WCHAR when[64], show[48];
        LVITEMW it = {0};
        describe_when(&list[i], when);
        if (list[i].seconds) wsprintfW(show, L"Full screen, %d s", list[i].seconds);
        else lstrcpyW(show, L"By your pet");

        it.mask = LVIF_TEXT;
        it.iItem = i;
        it.pszText = list[i].text;
        SendMessageW(lv, LVM_INSERTITEMW, 0, (LPARAM)&it);
        it.iSubItem = 1; it.pszText = when;
        SendMessageW(lv, LVM_SETITEMTEXTW, i, (LPARAM)&it);
        it.iSubItem = 2; it.pszText = show;
        SendMessageW(lv, LVM_SETITEMTEXTW, i, (LPARAM)&it);

        /* picture 2 is a ticked box, picture 1 an empty one */
        it.stateMask = LVIS_STATEIMAGEMASK | LVIS_SELECTED | LVIS_FOCUSED;
        it.state = INDEXTOSTATEIMAGEMASK(list[i].on ? 2 : 1) |
                   (i == select ? LVIS_SELECTED | LVIS_FOCUSED : 0);
        SendMessageW(lv, LVM_SETITEMSTATE, i, (LPARAM)&it);
    }
    if (select >= 0) SendMessageW(lv, LVM_ENSUREVISIBLE, select, FALSE);
    filling = FALSE;

    ShowWindow(lv, full);
    ShowWindow(GetDlgItem(dlg, IDC_EDIT), full);
    ShowWindow(GetDlgItem(dlg, IDC_DELETE), full);
    ShowWindow(GetDlgItem(dlg, IDC_PREVIEW), empty);
    ShowWindow(GetDlgItem(dlg, IDC_EMPTY), empty);
    if (!count) set_picture(dlg, scene_find(L"wave"));
    update_buttons(dlg);
}

static void changed(HWND dlg)
{
    if (!save())
        MessageBoxW(dlg, L"Your reminders could not be saved.\nThey will work until EyeBreak is closed.",
                    L"EyeBreak", MB_ICONWARNING);
    app_replan();
}

/* index -1 = add a new one */
static void edit(HWND dlg, int index)
{
    Reminder r = {0};
    if (index >= 0) {
        r = list[index];
    } else {
        r.id = ++lastId;
        r.on = -1;                      /* tells the editor this one is new */
        r.scene = 1;
        lstrcpyW(r.text, scene_suggestion(1));
        r.every = 60;
        r.hour = 9;
        r.days = 0x3E;                  /* Monday to Friday */
    }
    if (DialogBoxParamW(g_inst, MAKEINTRESOURCEW(IDD_EDITOR), dlg, editor_proc, (LPARAM)&r) == IDOK) {
        if (index < 0) index = count++;
        plan(&r, 0);
        list[index] = r;
        changed(dlg);
    }
    fill_list(dlg, index);
}

static void delete_selected(HWND dlg)
{
    int i = selected(dlg);
    if (i < 0) return;
    if (MessageBoxW(dlg, L"Delete this reminder?", L"EyeBreak", MB_YESNO | MB_ICONQUESTION) != IDYES)
        return;
    count--;
    MoveMemory(&list[i], &list[i + 1], (count - i) * sizeof list[0]);
    changed(dlg);
    fill_list(dlg, min(i, count - 1));
}

static void list_open(HWND dlg)
{
    HWND lv = GetDlgItem(dlg, IDC_LIST);
    static const WCHAR *title[3] = { L"Reminder", L"When", L"Shown" };
    static const int percent[3] = { 46, 31, 23 };
    RECT rc;
    int i, w;

    listWindow = dlg;
    SendMessageW(dlg, WM_SETICON, ICON_SMALL, (LPARAM)app_icon());
    SendMessageW(lv, LVM_SETEXTENDEDLISTVIEWSTYLE, 0,
                 LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
    GetClientRect(lv, &rc);
    w = rc.right - GetSystemMetricsForDpi(SM_CXVSCROLL, GetDpiForWindow(dlg));
    for (i = 0; i < 3; i++) {
        LVCOLUMNW c = {0};
        c.mask = LVCF_TEXT | LVCF_WIDTH;
        c.pszText = (WCHAR *)title[i];
        c.cx = w * percent[i] / 100;
        SendMessageW(lv, LVM_INSERTCOLUMNW, i, (LPARAM)&c);
    }
    if (fileDamaged)
        SetDlgItemTextW(dlg, IDC_NOTE,
                        L"Part of the file could not be read. A copy is kept as reminders.damaged.txt.");
    fill_list(dlg, count ? 0 : -1);
}

static INT_PTR CALLBACK list_proc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_INITDIALOG:
        list_open(dlg);
        return TRUE;
    case WM_DRAWITEM:
        draw_picture((DRAWITEMSTRUCT *)lp);
        return TRUE;
    case WM_NOTIFY: {
        NMLISTVIEW *n = (NMLISTVIEW *)lp;
        if (n->hdr.idFrom != IDC_LIST || filling) break;
        if (n->hdr.code == LVN_ITEMCHANGED && (n->uChanged & LVIF_STATE)) {
            UINT box = (n->uNewState & LVIS_STATEIMAGEMASK) >> 12;
            if (box && box != (n->uOldState & LVIS_STATEIMAGEMASK) >> 12) {
                Reminder *r = &list[n->iItem];              /* tick box clicked */
                r->on = box == 2;
                plan(r, 0);
                changed(dlg);
            }
            update_buttons(dlg);
        } else if (n->hdr.code == NM_DBLCLK && selected(dlg) >= 0) {
            edit(dlg, selected(dlg));
        } else if (n->hdr.code == LVN_KEYDOWN && ((NMLVKEYDOWN *)lp)->wVKey == VK_DELETE) {
            delete_selected(dlg);
        }
        break;
    }
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDC_ADD:    if (count < MAX_REMINDERS) edit(dlg, -1); break;
        case IDC_EDIT:   if (selected(dlg) >= 0) edit(dlg, selected(dlg)); break;
        case IDC_DELETE: delete_selected(dlg); break;
        case IDCANCEL:   EndDialog(dlg, 0); break;
        }
        return TRUE;
    }
    return FALSE;
}

/* Opens the list. Everything it used is freed when it closes. */
void reminders_window(void)
{
    INITCOMMONCONTROLSEX icc = { sizeof icc, ICC_LISTVIEW_CLASSES | ICC_DATE_CLASSES };
    BOOL (WINAPI *init)(const INITCOMMONCONTROLSEX *);
    HMODULE dll;

    if (listWindow) {                   /* already open: bring it to the front */
        SetForegroundWindow(GetLastActivePopup(listWindow));
        return;
    }
    dll = LoadLibraryW(L"comctl32.dll");
    if (!dll) return;
    init = (BOOL (WINAPI *)(const INITCOMMONCONTROLSEX *))(void *)GetProcAddress(dll, "InitCommonControlsEx");
    if (init) init(&icc);

    DialogBoxParamW(g_inst, MAKEINTRESOURCEW(IDD_LIST), NULL, list_proc, 0);

    listWindow = NULL;
    if (picture) DeleteObject(picture);
    picture = NULL;
    FreeLibrary(dll);
}
