/*
 * eyebreak.h - what the source files know about each other.
 *
 *   eyebreak.c   start-up, tray icon, and THE timer that decides what is next
 *   companion.c  the pet that lives on your desktop, and its speech bubble
 *   overlay.c    the break screen, and the corner card when the pet is hidden
 *   art.c        lets the other files use the drawings below
 *   reminders.c  the user's own reminders: file, times, list and edit windows
 *   gfx.c/.h     loads GDI+ only while something is being drawn
 *   pets.h       the pets        scenes.h   what the pets do
 */
#ifndef EYEBREAK_H
#define EYEBREAK_H

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00             /* Windows 10 or newer */
#endif
#include <windows.h>
#include "gfx.h"
#include "life.h"

/* All waiting times in one place, in milliseconds. Tests can shorten them:
 * gcc -DEYE_EVERY=10000 ...                                                */
#ifndef EYE_EVERY
#define EYE_EVERY    (20 * 60 * 1000)   /* an eye break every 20 minutes    */
#endif
#ifndef AWAY_AFTER
#define AWAY_AFTER   (5 * 60 * 1000)    /* no input this long = you're away */
#endif
#ifndef BUSY_RETRY
#define BUSY_RETRY   (2 * 60 * 1000)    /* full-screen app: try again later */
#endif
#ifndef PAUSE_FOR
#define PAUSE_FOR    (60 * 60 * 1000)   /* "Pause for 1 hour"               */
#endif
#ifndef MINUTE
#define MINUTE       (60 * 1000)        /* used by "every X minutes"        */
#endif
#ifndef SNOOZE_FOR
#define SNOOZE_FOR   (5 * 60 * 1000)    /* "In 5 minutes"                   */
#endif
#define EYE_SECONDS     20
#define CORNER_SECONDS  8
#define TEST_DELAY      5000

typedef ULONGLONG Ms;                   /* milliseconds since Windows started */

/* ---- eyebreak.c ---- */
extern HINSTANCE g_inst;
extern HWND      g_main;                /* hidden window that gets messages   */
Ms    now_ms(void);
void  app_replan(void);                 /* something changed: set timer again */
void  app_overlay_closed(void);         /* called by overlay.c                */
int   app_pet(void);                    /* the pet in use right now           */
HICON app_icon(void);
void  app_menu(void);                   /* the tray menu, at the mouse       */
void  app_status(WCHAR *text);          /* "Next eye break in 12 min"        */
void  app_file(WCHAR *out, const WCHAR *name);  /* path in %APPDATA%\EyeBreak */

/* ---- companion.c ---- */
void companion_set(BOOL on);            /* show or remove the desktop pet    */
BOOL companion_ready(void);             /* on the desktop and visible?       */
void companion_say(int scene, const WCHAR *text, int reminderId);
BOOL companion_talking(void);
void companion_quiet(void);
void companion_refresh(void);           /* another pet was chosen            */

/* ---- overlay.c ---- */
typedef enum { SHOW_EYE_BREAK, SHOW_FULL, SHOW_CORNER } ShowAs;
BOOL overlay_show(ShowAs how, int pet, int scene, const WCHAR *text, int seconds);
BOOL overlay_active(void);
void overlay_close(void);

/* ---- art.c ---- */
void art_scene(G *g, int pet, int scene, float t, float cx, float cy, float radius);
void art_life(G *g, int pet, const Life *life, int scene, float t, float show,
              float cx, float cy, float radius);
int          pet_count(void);
const WCHAR *pet_name(int pet);
const WCHAR *pet_key(int pet);
HICON        pet_icon(int pet, int size);
int          scene_count(void);
const WCHAR *scene_name(int scene);
const WCHAR *scene_key(int scene);
const WCHAR *scene_suggestion(int scene);
int          scene_find(const WCHAR *key);          /* -1 = no such scene */
int          scene_for_text(const WCHAR *text);     /* best match for a message */
HBITMAP      scene_picture(int pet, int scene, int w, int h, COLORREF back);

/* ---- reminders.c ---- */
typedef struct {
    BOOL  on;
    int   scene;                        /* number in SCENES[]; 0 is reserved */
    WCHAR text[161];                    /* 80 characters; an emoji uses 2 places */
    int   every;                        /* minutes, or 0 = use the time below */
    int   hour, minute;
    int   days;                         /* bit 0 = Sunday ... bit 6 = Saturday */
    int   seconds;                      /* full screen this long, 0 = by the desktop pet */
    int   id;                           /* stays the same while the app runs */
    Ms    due;                          /* when it is next shown (not saved)  */
} Reminder;

void            reminders_load(void);
const Reminder *reminders_next(void);           /* earliest one, or NULL */
BOOL            reminders_use_intervals(void);  /* any "every X minutes"? */
void            reminders_shown(const Reminder *r);
void            reminders_snooze(int id);
void            reminders_restart(BOOL skipMissed);
void            reminders_clock_changed(void);
void            reminders_window(void);

#endif
