/* gfx.c - see gfx.h. Loads GDI+ on demand and offers simple shape functions. */
#include "gfx.h"

/*
 * The GDI+ functions we need. This list is used twice: once to declare a
 * pointer for each function, and once to look each one up in gdiplus.dll.
 */
#define GDIP_LIST(X) \
    X(GdiplusStartup,            (ULONG_PTR *, const void *, void *)) \
    X(GdipCreateBitmapFromScan0, (INT, INT, INT, INT, BYTE *, void **)) \
    X(GdipGetImageGraphicsContext,(void *, G **)) \
    X(GdipCreateHICONFromBitmap, (void *, HICON *)) \
    X(GdipSaveImageToFile,       (void *, const WCHAR *, const CLSID *, const void *)) \
    X(GdipDisposeImage,          (void *)) \
    X(GdipDeleteGraphics,        (G *)) \
    X(GdipSetSmoothingMode,      (G *, INT)) \
    X(GdipSetPixelOffsetMode,    (G *, INT)) \
    X(GdipSaveGraphics,          (G *, UINT *)) \
    X(GdipRestoreGraphics,       (G *, UINT)) \
    X(GdipTranslateWorldTransform,(G *, float, float, INT)) \
    X(GdipScaleWorldTransform,   (G *, float, float, INT)) \
    X(GdipRotateWorldTransform,  (G *, float, INT)) \
    X(GdipCreateSolidFill,       (Color, void **)) \
    X(GdipDeleteBrush,           (void *)) \
    X(GdipCreatePen1,            (Color, float, INT, void **)) \
    X(GdipSetPenLineCap197819,   (void *, INT, INT, INT)) \
    X(GdipSetPenLineJoin,        (void *, INT)) \
    X(GdipDeletePen,             (void *)) \
    X(GdipFillEllipse,           (G *, void *, float, float, float, float)) \
    X(GdipDrawArc,               (G *, void *, float, float, float, float, float, float)) \
    X(GdipDrawEllipse,           (G *, void *, float, float, float, float)) \
    X(GdipDrawLine,              (G *, void *, float, float, float, float)) \
    X(GdipFillPolygon,           (G *, void *, const float *, INT, INT)) \
    X(GdipFillClosedCurve,       (G *, void *, const float *, INT)) \
    X(GdipDrawClosedCurve,       (G *, void *, const float *, INT)) \
    X(GdipCreatePath,            (INT, void **)) \
    X(GdipAddPathArc,            (void *, float, float, float, float, float, float)) \
    X(GdipAddPathEllipse,        (void *, float, float, float, float)) \
    X(GdipClosePathFigure,       (void *)) \
    X(GdipFillPath,              (G *, void *, void *)) \
    X(GdipSetClipPath,           (G *, void *, INT)) \
    X(GdipDeletePath,            (void *))

#define DECLARE(name, args) static INT (WINAPI *name) args;
GDIP_LIST(DECLARE)
static void (WINAPI *GdiplusShutdown)(ULONG_PTR);

static HMODULE   dll;
static ULONG_PTR token;
static int       users;          /* how many gfx_start calls are still open */

static void unload(void)
{
    FreeLibrary(dll);
    dll = NULL;
}

BOOL gfx_start(void)
{
    struct { UINT32 version; void *debug; BOOL noThread, noCodecs; } in = { 1, NULL, FALSE, FALSE };
    BOOL ok = TRUE;

    if (users > 0) { users++; return TRUE; }

    dll = LoadLibraryExW(L"gdiplus.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!dll) return FALSE;

#define LOOKUP(name, args) \
    name = (INT (WINAPI *) args)(void *)GetProcAddress(dll, #name); ok = ok && name;
    GDIP_LIST(LOOKUP)
    GdiplusShutdown = (void (WINAPI *)(ULONG_PTR))(void *)GetProcAddress(dll, "GdiplusShutdown");

    if (!ok || !GdiplusShutdown || GdiplusStartup(&token, &in, NULL) != 0) {
        unload();
        return FALSE;
    }
    users = 1;
    return TRUE;
}

void gfx_stop(void)
{
    if (users == 0 || --users > 0) return;
    GdiplusShutdown(token);
    unload();
}

/* ---- surfaces ---------------------------------------------------------- */

BOOL surface_open(Surface *s, int w, int h)
{
    BITMAPINFO bi = {0};
    void *bits = NULL;

    ZeroMemory(s, sizeof *s);
    s->w = w;
    s->h = h;
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;             /* negative = first row on top */
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;

    s->dc = CreateCompatibleDC(NULL);
    s->bmp = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!s->dc || !s->bmp) { surface_close(s); return FALSE; }
    s->oldBmp = SelectObject(s->dc, s->bmp);

    /* GDI+ draws straight into the same pixels. 0xE200B = 32-bit colour with
     * alpha already multiplied in, the format Windows wants for see-through
     * windows. It also gives smooth edges on top of a plain GDI background. */
    if (GdipCreateBitmapFromScan0(w, h, w * 4, 0xE200B, bits, &s->gpBitmap) != 0 ||
        GdipGetImageGraphicsContext(s->gpBitmap, &s->g) != 0) {
        surface_close(s);
        return FALSE;
    }
    GdipSetSmoothingMode(s->g, 4);          /* smooth edges */
    GdipSetPixelOffsetMode(s->g, 4);
    return TRUE;
}

/* GDI text knows nothing about alpha and leaves holes. This makes an area solid. */
void surface_solid(Surface *s, RECT rc)
{
    DIBSECTION d;
    int x, y;
    GdiFlush();
    if (!GetObjectW(s->bmp, sizeof d, &d)) return;
    for (y = max(rc.top, 0); y < min(rc.bottom, s->h); y++) {
        DWORD *row = (DWORD *)d.dsBm.bmBits + y * s->w;
        for (x = max(rc.left, 0); x < min(rc.right, s->w); x++) row[x] |= 0xFF000000;
    }
}

void surface_clear(Surface *s)
{
    DIBSECTION d;
    GdiFlush();
    if (GetObjectW(s->bmp, sizeof d, &d)) ZeroMemory(d.dsBm.bmBits, (SIZE_T)s->w * s->h * 4);
}

void surface_close(Surface *s)
{
    if (s->g) GdipDeleteGraphics(s->g);
    if (s->gpBitmap) GdipDisposeImage(s->gpBitmap);
    if (s->oldBmp) SelectObject(s->dc, s->oldBmp);
    if (s->bmp) DeleteObject(s->bmp);
    if (s->dc) DeleteDC(s->dc);
    ZeroMemory(s, sizeof *s);
}

HICON surface_to_icon(Surface *s)
{
    HICON icon = NULL;
    GdipCreateHICONFromBitmap(s->gpBitmap, &icon);
    return icon;
}

BOOL surface_save_png(Surface *s, const WCHAR *file)
{
    static const CLSID png = { 0x557cf406, 0x1a04, 0x11d3,
                               { 0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e } };
    return GdipSaveImageToFile(s->gpBitmap, file, &png, NULL) == 0;
}

/* ---- transforms -------------------------------------------------------- */

UINT g_push(G *g)                          { UINT s = 0; GdipSaveGraphics(g, &s); return s; }
void g_pop(G *g, UINT saved)               { GdipRestoreGraphics(g, saved); }
void g_move(G *g, float x, float y)        { GdipTranslateWorldTransform(g, x, y, 0); }
void g_scale(G *g, float sx, float sy)     { GdipScaleWorldTransform(g, sx, sy, 0); }
void g_rotate(G *g, float degrees)         { GdipRotateWorldTransform(g, degrees, 0); }

/* ---- shapes ------------------------------------------------------------ */

static void *new_brush(Color c)
{
    void *b = NULL;
    GdipCreateSolidFill(c, &b);
    return b;
}

static void *new_pen(Color c, float width)
{
    void *p = NULL;
    GdipCreatePen1(c, width, 0, &p);
    GdipSetPenLineCap197819(p, 2, 2, 0);    /* round ends  */
    GdipSetPenLineJoin(p, 2);               /* round joins */
    return p;
}

void g_ellipse(G *g, Color c, float cx, float cy, float rx, float ry)
{
    void *b = new_brush(c);
    GdipFillEllipse(g, b, cx - rx, cy - ry, rx * 2, ry * 2);
    GdipDeleteBrush(b);
}

void g_ellipse_line(G *g, Color c, float width, float cx, float cy, float rx, float ry)
{
    void *p = new_pen(c, width);
    GdipDrawEllipse(g, p, cx - rx, cy - ry, rx * 2, ry * 2);
    GdipDeletePen(p);
}

void g_arc(G *g, Color c, float width, float cx, float cy, float rx, float ry,
           float startDeg, float sweepDeg)
{
    void *p = new_pen(c, width);
    GdipDrawArc(g, p, cx - rx, cy - ry, rx * 2, ry * 2, startDeg, sweepDeg);
    GdipDeletePen(p);
}

void g_line(G *g, Color c, float width, float x1, float y1, float x2, float y2)
{
    void *p = new_pen(c, width);
    GdipDrawLine(g, p, x1, y1, x2, y2);
    GdipDeletePen(p);
}

void g_poly(G *g, Color c, const float *xy, int points)
{
    void *b = new_brush(c);
    GdipFillPolygon(g, b, xy, points, 0);
    GdipDeleteBrush(b);
}

/* A smooth closed shape through the given points. width 0 = no outline. */
void g_blob(G *g, Color fill, Color line, float width, const float *xy, int points)
{
    void *b = new_brush(fill);
    GdipFillClosedCurve(g, b, xy, points);
    GdipDeleteBrush(b);
    if (width > 0) {
        void *p = new_pen(line, width);
        GdipDrawClosedCurve(g, p, xy, points);
        GdipDeletePen(p);
    }
}

/* A filled rectangle with rounded corners. */
void g_box(G *g, Color c, float x, float y, float w, float h, float r)
{
    void *path = NULL, *b = new_brush(c);
    float d = r * 2;
    GdipCreatePath(0, &path);
    GdipAddPathArc(path, x, y, d, d, 180, 90);
    GdipAddPathArc(path, x + w - d, y, d, d, 270, 90);
    GdipAddPathArc(path, x + w - d, y + h - d, d, d, 0, 90);
    GdipAddPathArc(path, x, y + h - d, d, d, 90, 90);
    GdipClosePathFigure(path);
    GdipFillPath(g, b, path);
    GdipDeletePath(path);
    GdipDeleteBrush(b);
}

/* From now on, only draw inside this ellipse (until g_pop). */
void g_clip_ellipse(G *g, float cx, float cy, float rx, float ry)
{
    void *path = NULL;
    GdipCreatePath(0, &path);
    GdipAddPathEllipse(path, cx - rx, cy - ry, rx * 2, ry * 2);
    GdipSetClipPath(g, path, 1);
    GdipDeletePath(path);
}
