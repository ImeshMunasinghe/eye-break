/*
 * pets.h - the pets. Every pet is drawn from simple shapes; no image files.
 *
 * HOW TO ADD A PET
 *   1. Write three small functions: tail, ears and face markings.
 *      (0,0) is the middle of the head; the head is about 100 wide, 84 tall.
 *      Negative y is up.
 *   2. Add one entry to PETS[] at the bottom with its name and colours.
 *   That's all - the menu, tray icon, break screen and every reminder scene
 *   pick it up automatically.
 */
#ifndef PETS_H
#define PETS_H

#include <math.h>
#include "gfx.h"

typedef struct Pet Pet;
struct Pet {
    const WCHAR *name;          /* shown in the menu                */
    const WCHAR *key;           /* stored in the settings file      */
    Color fur, line;            /* main colour and its outline      */
    Color belly;                /* tummy and muzzle                 */
    Color limb, limbLine;       /* arms and feet                    */
    Color nose;
    Color lid;                  /* colour of a closed eye           */
    float iconScale, iconY;     /* fits the head into the tray icon */
    void (*tail)(G *g, const Pet *p, float t);
    void (*ears)(G *g, const Pet *p, float t);
    void (*markings)(G *g, const Pet *p);
};

enum { EYES_OPEN, EYES_CLOSED };
enum { MOUTH_SMILE, MOUTH_SMALL };
enum { WEAR_NOTHING, WEAR_GLASSES, WEAR_HEADPHONES, WEAR_PARTY_HAT };

/* What the pet is doing in this frame. The scenes (scenes.h) fill this in. */
typedef struct {
    float headX, headY, tilt;       /* head position and angle          */
    float lookX, lookY;             /* where the eyes point, -1 to 1    */
    int   eyes, mouth;
    float happy;                    /* 0 = round eyes ... 1 = ^ ^       */
    float blink;                    /* 0 = open ... 1 = shut            */
    float talk;                     /* 0 = mouth closed ... 1 = open    */
    float handL[2], handR[2];       /* where the paws are               */
    float stretch;                  /* body height, 1 = normal          */
    float step;                     /* walking: -1 left foot, 1 right   */
    int   wear;
    BOOL  armsBehind;               /* raised arms go behind the head  */
} Pose;

#define INK 0xFF33272A              /* eyes and mouth */

/* ---- puppy ------------------------------------------------------------- */

static void puppy_tail(G *g, const Pet *p, float t)
{
    float wag = 4 * sinf(t * 2.5f);
    g_line(g, p->line, 17, 26, 78, 54 + wag, 52);
    g_line(g, p->fur, 12, 26, 78, 54 + wag, 52);
}

static void puppy_ears(G *g, const Pet *p, float t)
{
    /* Floppy ears are drawn over the sides of the head, in markings. */
    (void)g; (void)p; (void)t;
}

static void puppy_markings(G *g, const Pet *p)
{
    static const float patch[] = { 8,-18, 24,-26, 37,-10, 34,12, 18,17, 7,4 };
    static const float left[]  = { -27,-37, -45,-36, -61,-14, -63,14, -52,27, -43,12, -39,-12 };
    static const float right[] = {  27,-37,  45,-36,  61,-14,  63,14,  52,27,  43,12,  39,-12 };
    (void)p;
    g_blob(g, 0xFFC98A52, 0, 0, patch, 6);
    g_blob(g, 0xFF9A6240, 0xFF6E4229, 2.5f, left, 7);
    g_blob(g, 0xFF9A6240, 0xFF6E4229, 2.5f, right, 7);
}

/* ---- cat --------------------------------------------------------------- */

static void cat_tail(G *g, const Pet *p, float t)
{
    float s = 5 * sinf(t * 1.6f);
    g_arc(g, p->line, 17, 40, 62, 24, 26, 90, -150);
    g_arc(g, p->fur, 12, 40, 62, 24, 26, 90, -150);
    g_line(g, p->line, 17, 52, 39, 46 + s, 28);
    g_line(g, p->belly, 12, 52, 39, 46 + s, 28);
}

static void cat_ears(G *g, const Pet *p, float t)
{
    float twitch = 3 * powf(0.5f + 0.5f * sinf(t * 1.3f), 12);
    int side;
    for (side = -1; side <= 1; side += 2) {
        float a = side > 0 ? twitch : 0;
        float outer[] = { side*46.f,-12, side*(45.f+a),-40, side*(41.f+a),-58, side*31.f,-52, side*12.f,-34, side*22.f,-14 };
        float inner[] = { side*39.f,-26, side*(39.f+a),-42, side*(37.f+a),-49, side*31.f,-45, side*21.f,-34 };
        g_blob(g, p->fur, p->line, 2.5f, outer, 6);
        g_blob(g, 0xFFFFB9B0, 0, 0, inner, 5);
    }
}

static void cat_markings(G *g, const Pet *p)
{
    int side;
    g_line(g, 0xFFD0833F, 5, 0, -37, 0, -23);
    for (side = -1; side <= 1; side += 2) {
        g_line(g, 0xFFD0833F, 4.5f, side*11.f, -36, side*9.f, -26);
        g_line(g, 0xFFD0833F, 4, side*46.f, -4, side*39.f, -2);
        g_line(g, 0xFFD0833F, 4, side*46.f, 6, side*40.f, 6);
        g_line(g, 0xCCFFFFFF, 1.6f, side*38.f, 14, side*60.f, 10);
        g_line(g, 0xCCFFFFFF, 1.6f, side*38.f, 19, side*59.f, 21);
    }
    (void)p;
}

/* ---- bunny ------------------------------------------------------------- */

static void bunny_tail(G *g, const Pet *p, float t)
{
    (void)t;
    g_ellipse(g, p->line, 36, 80, 14, 13);
    g_ellipse(g, 0xFFFFFFFF, 36, 80, 11.5f, 10.5f);
}

static void bunny_ears(G *g, const Pet *p, float t)
{
    float sway = 3 * sinf(t * 1.3f);
    int side;
    for (side = -1; side <= 1; side += 2) {
        UINT s = g_push(g);
        g_move(g, side * 19.f, -30);
        g_rotate(g, side * 10 + sway);
        g_ellipse(g, p->line, 0, -29, 14.5f, 36);
        g_ellipse(g, p->fur, 0, -29, 12, 33.5f);
        g_ellipse(g, 0xFFFFB7C2, 0, -27, 6, 25);
        g_pop(g, s);
    }
}

static void bunny_markings(G *g, const Pet *p)
{
    (void)g; (void)p;                   /* the ears say it all */
}

/* ---- panda ------------------------------------------------------------- */

static void panda_tail(G *g, const Pet *p, float t)
{
    (void)g; (void)p; (void)t;          /* too small to see from the front */
}

static void panda_ears(G *g, const Pet *p, float t)
{
    int side;
    (void)t;
    for (side = -1; side <= 1; side += 2) {
        g_ellipse(g, p->limbLine, side*36.f, -34, 18, 17);
        g_ellipse(g, p->limb, side*36.f, -34, 15.5f, 14.5f);
        g_ellipse(g, 0xFF6C6F86, side*35.f, -32, 8, 7.5f);
    }
}

static void panda_markings(G *g, const Pet *p)
{
    int side;
    (void)p;
    for (side = -1; side <= 1; side += 2) {
        UINT s = g_push(g);
        g_move(g, side * 21.f, 4);
        g_rotate(g, side * 28.f);
        g_ellipse(g, 0xFF5A5F78, 0, 1, 13, 16.5f);
        g_pop(g, s);
    }
}

/* ---- the list of pets -------------------------------------------------- */

static const Pet PETS[] = {
    /* name      key       fur         line        belly       limb        limbLine    nose        lid         icon         */
    { L"Puppy", L"puppy", 0xFFF0C48A, 0xFFB07A48, 0xFFFFF3E0, 0xFFF0C48A, 0xFFB07A48, 0xFF4A3230, INK,        0.80f, 3,
      puppy_tail, puppy_ears, puppy_markings },
    { L"Cat",   L"cat",   0xFFF0AC64, 0xFFB57038, 0xFFFFF1DE, 0xFFF0AC64, 0xFFB57038, 0xFFE8737A, INK,        0.92f, 8,
      cat_tail, cat_ears, cat_markings },
    { L"Bunny", L"bunny", 0xFFFBF5F2, 0xFFC4AEB4, 0xFFFFFFFF, 0xFFFBF5F2, 0xFFC4AEB4, 0xFFF08A9B, INK,        0.70f, 30,
      bunny_tail, bunny_ears, bunny_markings },
    { L"Panda", L"panda", 0xFFFCFCFA, 0xFFA9AFBF, 0xFFFFFFFF, 0xFF3D4052, 0xFF262838, 0xFF33303A, 0xFFF4F4F8, 0.92f, 4,
      panda_tail, panda_ears, panda_markings },
};
#define PET_COUNT ((int)(sizeof PETS / sizeof PETS[0]))

/* ---- parts shared by every pet ----------------------------------------- */

static void draw_eye(G *g, const Pet *p, const Pose *o, float x)
{
    float y = 4, open;
    /* Eyes squash shut before changing shape, so nothing ever jumps. */
    open = 1 - o->blink;
    if (o->happy > 0) open = min(open, 1 - 2 * o->happy);
    if (o->eyes == EYES_CLOSED) {
        g_arc(g, p->lid, 3, x, y, 7, 5, 20, 140);           /* like a U */
    } else if (o->happy > 0.5f) {
        float k = 2 * o->happy - 1;                         /* like a ^ */
        g_arc(g, p->lid, 3.2f, x, y + 3 * k, 7, 1 + 6 * k, 200, 140);
    } else if (open < 0.12f) {
        g_line(g, p->lid, 3, x - 6, y + 1, x + 6, y + 1);
    } else {
        x += o->lookX * 3.2f;
        y += o->lookY * 2.8f;
        g_ellipse(g, 0xFF221A1E, x, y, 8, 9.5f * open);
        if (open < 0.6f) return;
        g_ellipse(g, 0xFFFFFFFF, x - 2.4f + o->lookX, y - 3.6f, 3.2f, 3.4f);
        g_ellipse(g, 0xD0FFFFFF, x + 2.8f + o->lookX, y + 3.4f, 1.6f, 1.6f);
    }
}

/* The head only. Also used on its own for the tray icon. */
static void draw_head(G *g, const Pet *p, const Pose *o, float t)
{
    int side;

    p->ears(g, p, t);
    g_ellipse(g, p->line, 0, 0, 52.5f, 44.5f);
    g_ellipse(g, p->fur, 0, 0, 50, 42);
    p->markings(g, p);

    g_ellipse(g, p->belly, 0, 20, 17, 12.5f);               /* muzzle */
    for (side = -1; side <= 1; side += 2)
        g_ellipse(g, 0x70FF7F8E, side * 35.f, 18, 8, 5);    /* blush  */

    draw_eye(g, p, o, -21);
    draw_eye(g, p, o, 21);

    if (o->talk > 0.15f) {
        float k = o->talk;
        g_ellipse(g, 0xFF8C3A44, 0, 18 + 6 * k, 4.5f + 2 * k, 6.5f * k);
        g_ellipse(g, 0xFFFF8E98, 0, 18 + 9 * k, 4.5f * k, 3 * k);
    } else if (o->mouth == MOUTH_SMALL) {
        g_ellipse(g, INK, 0, 22, 2.6f, 2.2f);
    } else {
        g_arc(g, INK, 2.2f, -4.5f, 18, 4.5f, 5, 10, 160);
        g_arc(g, INK, 2.2f, 4.5f, 18, 4.5f, 5, 10, 160);
    }
    g_ellipse(g, p->nose, 0, 13.5f, 5.2f, 3.8f);
    g_ellipse(g, 0x90FFFFFF, -1.5f, 12.3f, 1.6f, 1);

    if (o->wear == WEAR_GLASSES) {
        g_ellipse(g, 0x38D8EEFF, -21, 5, 15, 14);
        g_ellipse(g, 0x38D8EEFF, 21, 5, 15, 14);
        g_ellipse_line(g, 0xFF6F80A3, 2.6f, -21, 5, 15, 14);
        g_ellipse_line(g, 0xFF6F80A3, 2.6f, 21, 5, 15, 14);
        g_line(g, 0xFF6F80A3, 2.6f, -6, 3, 6, 3);
    } else if (o->wear == WEAR_HEADPHONES) {
        g_arc(g, 0xFF766AA6, 6, 0, 0, 53, 49, 190, 160);
        for (side = -1; side <= 1; side += 2) {
            g_ellipse(g, 0xFF5A4F88, side * 52.f, 4, 10, 16);
            g_ellipse(g, 0xFF958BC4, side * 52.f, 4, 6.5f, 12);
        }
    } else if (o->wear == WEAR_PARTY_HAT) {
        static const float hat[] = { -17,-36, 0,-76, 17,-36 };
        g_poly(g, 0xFF7E9FD0, hat, 3);
        g_line(g, 0xFFEBD595, 4, -9, -47, 6, -61);
        g_line(g, 0xFFEBD595, 4, 3, -40, 11, -48);
        g_line(g, 0xFFE0A0A8, 5, -17, -37, 17, -37);
        g_ellipse(g, 0xFFE0A0A8, 0, -77, 6, 6);
    }
}

static void draw_body(G *g, const Pet *p, const Pose *o, float t)
{
    UINT s = g_push(g);
    int side;

    p->tail(g, p, t);
    g_move(g, 0, 94);                   /* stretch upwards from the feet */
    g_scale(g, 1, o->stretch);
    g_ellipse(g, p->line, 0, -36, 38.5f, 38.5f);
    g_ellipse(g, p->fur, 0, -36, 36, 36);
    g_ellipse(g, p->belly, 0, -28, 23, 25);
    g_pop(g, s);

    for (side = -1; side <= 1; side += 2) {
        float y = 90 - 9 * max(0, side * o->step);
        g_ellipse(g, p->limbLine, side * 21.f, y, 17.5f, 11.5f);
        g_ellipse(g, p->limb, side * 21.f, y, 15, 9);
    }
}

static void draw_arms(G *g, const Pet *p, const Pose *o)
{
    float y = 94 - 52 * o->stretch;     /* shoulders move with the body */
    g_line(g, p->limbLine, 20, -28, y, o->handL[0], o->handL[1]);
    g_line(g, p->limb, 15, -28, y, o->handL[0], o->handL[1]);
    g_line(g, p->limbLine, 20, 28, y, o->handR[0], o->handR[1]);
    g_line(g, p->limb, 15, 28, y, o->handR[0], o->handR[1]);
}

#endif
