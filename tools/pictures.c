/*
 * pictures.c - a helper for developers, not part of the app.
 * Draws every pet and scene into docs\ and rebuilds src\app.ico.
 * Run it with:  build.bat pictures
 */
#include <stdio.h>
#include "../src/scenes.h"

/* The pets side by side, doing the eye break. */
static void pets_sheet(const WCHAR *file)
{
    Surface s;
    int x, cell = 300;
    if (!surface_open(&s, PET_COUNT * cell, cell)) return;
    g_box(s.g, 0xFF141B2B, 0, 0, (float)s.w, (float)s.h, 1);
    for (x = 0; x < PET_COUNT; x++)
        draw_scene(s.g, &PETS[x], &SCENES[0], 1, (x + .5f) * cell, .5f * cell, cell * .46f);
    surface_save_png(&s, file);
    surface_close(&s);
}

/* Reminder scenes in a grid. pet -1 = a different pet each time. */
static void scenes_sheet(const WCHAR *file, int pet, int cols, int cell)
{
    Surface s;
    int i, n = SCENE_COUNT - 1, label = 26;
    HFONT font = CreateFontW(-16, 0, 0, 0, 400, 0, 0, 0, 1, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI");
    HGDIOBJ old;
    if (!surface_open(&s, cols * cell, (n + cols - 1) / cols * (cell + label))) return;
    old = SelectObject(s.dc, font);
    SetBkMode(s.dc, TRANSPARENT);
    SetTextColor(s.dc, RGB(213, 220, 232));
    g_box(s.g, 0xFF141B2B, 0, 0, (float)s.w, (float)s.h, 1);
    for (i = 0; i < n; i++) {
        const Scene *sc = &SCENES[i + 1];
        int x = i % cols * cell, y = i / cols * (cell + label);
        RECT rc = { x, y + cell - 4, x + cell, y + cell + label };
        draw_scene(s.g, &PETS[pet < 0 ? (i + i / cols) % PET_COUNT : pet], sc, sc->previewTime,
                   x + .5f * cell, y + .5f * cell, cell * .46f);
        DrawTextW(s.dc, sc->name, -1, &rc, DT_CENTER | DT_TOP | DT_SINGLELINE);
        surface_solid(&s, rc);
    }
    SelectObject(s.dc, old);
    DeleteObject(font);
    surface_save_png(&s, file);
    surface_close(&s);
}

/* What the pet on the desktop does when you play with it. */
static void life_sheet(const WCHAR *file, int cell)
{
    static const struct { const WCHAR *name; Life life; } L[] = {
        { L"Sitting",        { ACT_NONE, 0, 0, 0, 0, 0 } },
        { L"Hover: hello!",  { ACT_GREET, 0.8f, 0.5f, -0.3f, 1, 0 } },
        { L"Eyes follow you",{ ACT_NONE, 0, -1, -0.8f, 1, 0 } },
        { L"Click: love",    { ACT_LOVE, 1.1f, 0, 0, 1, 0 } },
        { L"Click: giggle",  { ACT_GIGGLE, 0.75f, 0, 0, 1, 0 } },
        { L"Click: hooray",  { ACT_CHEER, 1.0f, 0, 0, 1, 0 } },
        { L"Carried",        { ACT_HELD, 0.4f, 0, 0, 1, 0 } },
        { L"Yawning",        { ACT_YAWN, 1.3f, 0, 0, 0, 0 } },
        { L"Asleep",         { ACT_NONE, 0, 0, 0, 0, 1 } },
    };
    Surface s;
    int i, y, n = ARRAYSIZE(L), label = 24;
    if (!surface_open(&s, n * cell, PET_COUNT * (cell + label))) return;
    SetBkMode(s.dc, TRANSPARENT);
    SetTextColor(s.dc, RGB(40, 48, 66));
    SelectObject(s.dc, GetStockObject(DEFAULT_GUI_FONT));
    g_box(s.g, 0xFFDDE5EC, 0, 0, (float)s.w, (float)s.h, 1);
    for (y = 0; y < PET_COUNT; y++)
        for (i = 0; i < n; i++) {
            RECT rc = { i * cell, y * (cell + label) + cell, (i + 1) * cell, (y + 1) * (cell + label) };
            draw_all(s.g, &PETS[y], NULL, 0, &L[i].life, 0, (i + .5f) * cell, y * (cell + label) + .5f * cell, cell * .48f);
            DrawTextW(s.dc, L[i].name, -1, &rc, DT_CENTER | DT_TOP | DT_SINGLELINE);
            surface_solid(&s, rc);
        }
    surface_save_png(&s, file);
    surface_close(&s);
}

static void icon_strip(const WCHAR *file)
{
    Surface s;
    int i, j;
    static const int size[] = { 16, 24, 32, 64 };
    if (!surface_open(&s, 170, 70 * PET_COUNT)) return;
    g_box(s.g, 0xFF20242C, 0, 0, (float)s.w, (float)s.h, 1);
    for (i = 0; i < PET_COUNT; i++) {
        float x = 4;
        for (j = 0; j < 4; j++) {
            UINT k = g_push(s.g);
            g_move(s.g, x, 70.f * i + 3);
            draw_icon(s.g, &PETS[i], (float)size[j]);
            g_pop(s.g, k);
            x += size[j] + 8;
        }
    }
    surface_save_png(&s, file);
    surface_close(&s);
}

/* An .ico file is a small header followed by one PNG per size. */
static void app_icon(const char *file)
{
    static const int size[] = { 16, 24, 32, 48, 256 };
    enum { N = 5 };
    BYTE *data[N];
    DWORD len[N], offset = 6 + 16 * N, got;
    WORD head[3] = { 0, 1, N };
    FILE *f;
    int i;

    for (i = 0; i < N; i++) {
        Surface s;
        HANDLE h;
        surface_open(&s, size[i], size[i]);
        draw_icon(s.g, &PETS[1], (float)size[i]);
        surface_save_png(&s, L"docs\\tmp.png");
        surface_close(&s);
        h = CreateFileW(L"docs\\tmp.png", GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
        len[i] = GetFileSize(h, NULL);
        data[i] = HeapAlloc(GetProcessHeap(), 0, len[i]);
        ReadFile(h, data[i], len[i], &got, NULL);
        CloseHandle(h);
        DeleteFileW(L"docs\\tmp.png");
    }
    f = fopen(file, "wb");
    if (!f) return;
    fwrite(head, 2, 3, f);
    for (i = 0; i < N; i++) {
        BYTE wh = (BYTE)size[i];            /* 256 is stored as 0 */
        BYTE e[4] = { wh, wh, 0, 0 };
        WORD w[2] = { 1, 32 };
        fwrite(e, 1, 4, f);
        fwrite(w, 2, 2, f);
        fwrite(&len[i], 4, 1, f);
        fwrite(&offset, 4, 1, f);
        offset += len[i];
    }
    for (i = 0; i < N; i++) fwrite(data[i], 1, len[i], f);
    fclose(f);
}

int main(int argc, char **argv)
{
    (void)argv;
    if (!gfx_start()) return 1;
    pets_sheet(L"docs\\pets.png");
    scenes_sheet(L"docs\\scenes.png", -1, 6, 220);
    life_sheet(L"docs\\desktop-pet.png", 150);
    if (argc > 1) {                         /* every pet in every scene, to check them */
        int i;
        for (i = 0; i < PET_COUNT; i++) {
            WCHAR name[40];
            wsprintfW(name, L"docs\\check-%s.png", PETS[i].key);
            scenes_sheet(name, i, 8, 170);
        }
    }
    icon_strip(L"docs\\tray-icons.png");
    app_icon("src\\app.ico");
    gfx_stop();
    puts("Pictures saved in docs\\, icon saved as src\\app.ico");
    return 0;
}
