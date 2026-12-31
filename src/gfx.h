/*
 * gfx.h - a tiny wrapper around GDI+, the drawing library built into Windows.
 *
 * Why wrap it? To save memory. gdiplus.dll is loaded only when something has
 * to be drawn (gfx_start) and unloaded again straight after (gfx_stop), so it
 * costs nothing during the 20 minutes between breaks.
 *
 * Colours are 0xAARRGGBB: alpha (FF = solid), red, green, blue.
 */
#ifndef GFX_H
#define GFX_H

#include <windows.h>

typedef DWORD Color;
typedef struct GpGraphics G;            /* "the thing we draw on" */

/* A picture in memory that both GDI (for text) and GDI+ (for shapes) can use. */
typedef struct {
    int     w, h;
    HDC     dc;
    HBITMAP bmp;
    HGDIOBJ oldBmp;
    void   *gpBitmap;
    G      *g;
} Surface;

/* Calls may be nested: only the last gfx_stop really unloads GDI+. */
BOOL gfx_start(void);
void gfx_stop(void);

BOOL  surface_open(Surface *s, int w, int h);
void  surface_close(Surface *s);
void  surface_clear(Surface *s);                /* everything see-through   */
void  surface_solid(Surface *s, RECT rc);       /* after GDI text: no holes */
HICON surface_to_icon(Surface *s);
BOOL  surface_save_png(Surface *s, const WCHAR *file);  /* used by tools/ only */

/* Moving the "pen": everything drawn between push and pop is transformed. */
UINT g_push(G *g);
void g_pop(G *g, UINT saved);
void g_move(G *g, float x, float y);
void g_scale(G *g, float sx, float sy);
void g_rotate(G *g, float degrees);

/* Shapes. Ellipses are given by centre and radius. */
void g_ellipse(G *g, Color c, float cx, float cy, float rx, float ry);
void g_ellipse_line(G *g, Color c, float width, float cx, float cy, float rx, float ry);
void g_arc(G *g, Color c, float width, float cx, float cy, float rx, float ry,
           float startDeg, float sweepDeg);
void g_line(G *g, Color c, float width, float x1, float y1, float x2, float y2);
void g_poly(G *g, Color c, const float *xy, int points);
void g_blob(G *g, Color fill, Color line, float width, const float *xy, int points);
void g_box(G *g, Color c, float x, float y, float w, float h, float radius);
void g_clip_ellipse(G *g, float cx, float cy, float rx, float ry);

#endif
