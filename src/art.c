/*
 * art.c - the only file that includes the drawings (pets.h and scenes.h), so
 * they end up in the program once. Other files draw through these functions.
 */
#include "eyebreak.h"
#include "scenes.h"

int          pet_count(void)             { return PET_COUNT; }
const WCHAR *pet_name(int i)             { return PETS[i].name; }
const WCHAR *pet_key(int i)              { return PETS[i].key; }
int          scene_count(void)           { return SCENE_COUNT; }
const WCHAR *scene_name(int i)           { return SCENES[i].name; }
const WCHAR *scene_key(int i)            { return SCENES[i].key; }
const WCHAR *scene_suggestion(int i)     { return SCENES[i].suggestion; }

void art_scene(G *g, int pet, int scene, float t, float cx, float cy, float radius)
{
    draw_scene(g, &PETS[pet], &SCENES[scene], t, cx, cy, radius);
}

void art_life(G *g, int pet, const Life *life, int scene, float t, float show,
              float cx, float cy, float radius)
{
    draw_all(g, &PETS[pet], scene >= 0 ? &SCENES[scene] : NULL, t, life, show, cx, cy, radius);
}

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
