/*
 * scenes.h - what the pets can do: drink, stretch, sleep...
 *
 * A scene never knows which pet it has. It only sets the pose (where the head,
 * eyes and paws are at time t) and draws the props, so all scenes work with
 * all pets.
 *
 * HOW TO ADD A SCENE: write a pose function and, if needed, props; then add
 * one line to SCENES[]. Pets are drawn in this order:
 *   back props, body, head, middle props, arms, front props.
 */
#ifndef SCENES_H
#define SCENES_H

#include "pets.h"
#include "life.h"

#define DISC 112.0f                     /* radius of the round backdrop */
#define SKY  0xFF48617F               /* soft colours: calm, not flashy */
#define TAU  6.2831853f

typedef struct {
    const WCHAR *name;                  /* shown in the list            */
    const WCHAR *key;                   /* stored in the reminders file */
    const WCHAR *suggestion;            /* suggested message            */
    const WCHAR *words;                 /* words that fit this scene    */
    float previewTime;                  /* a good moment for a still    */
    void (*pose)(Pose *o, float t);
    void (*back)(G *g, float t);
    void (*middle)(G *g, float t);
    void (*front)(G *g, float t);
} Scene;

/* Goes smoothly 0 -> 1 -> 0 once every `period` seconds. */
static float swing(float t, float period)
{
    return 0.5f - 0.5f * cosf(t * TAU / period);
}

/* Goes smoothly from 0 to 1 while x moves from a to b. */
static float ease(float a, float b, float x)
{
    x = (x - a) / (b - a);
    x = x < 0 ? 0 : x > 1 ? 1 : x;
    return x * x * (3 - 2 * x);
}

/* The same colour, but see-through: a = 0 invisible ... 1 solid. */
static Color fade(Color c, float a)
{
    return (c & 0x00FFFFFF) | (Color)((c >> 24) * a) << 24;
}

static void set_hands(Pose *o, float lx, float ly, float rx, float ry)
{
    o->handL[0] = lx; o->handL[1] = ly;
    o->handR[0] = rx; o->handR[1] = ry;
}

static void star(G *g, Color c, float x, float y, float r)
{
    float k = r * 0.28f;
    float p[] = { x,y-r, x+k,y-k, x+r,y, x+k,y+k, x,y+r, x-k,y+k, x-r,y, x-k,y-k };
    g_poly(g, c, p, 8);
}

/* ---- look into the distance (the eye break) ---------------------------- */

static void look_pose(Pose *o, float t)
{
    float turn = sinf(t * TAU / 8);     /* slowly left, then right */
    o->tilt = 8 * turn;
    o->lookX = turn;
    o->lookY = -0.7f;
    set_hands(o, -22, 66, 22, 66);
}

static void look_back(G *g, float t)
{
    static const float far1[] = { -130,60, -70,-6, -30,40, 10,12, 60,50, 130,60 };
    static const float far2[] = { -10,60, 52,2, 86,32, 130,8, 130,60 };
    float tw = swing(t, 3);
    g_ellipse(g, 0xFFFFF0C2, 74, -58, 13, 13);
    g_ellipse(g, SKY, 80, -62, 11, 11);              /* makes it a crescent */
    star(g, 0xFFFFF0C2, -76, -50, 4 + 2 * tw);
    star(g, 0xFFFFF0C2, -52, -84, 5 - 2 * tw);
    star(g, 0xFFFFF0C2, 56, -88, 3 + tw);
    g_poly(g, 0xFF3F5773, far1, 6);
    g_poly(g, 0xFF384E69, far2, 5);
}

/* ---- drink ------------------------------------------------------------- */

static void drink_pose(Pose *o, float t)
{
    o->happy = ease(0.45f, 0.65f, swing(t, 5));
    o->lookY = 0.8f;
    o->mouth = MOUTH_SMALL;
    o->headY = 1.5f * swing(t, 3);
    set_hands(o, -19, 62, 19, 62);
}

static void drop(G *g, float x, float y, float r)
{
    float p[] = { x,y-r*1.7f, x+r*0.85f,y-r*0.1f, x+r*0.6f,y+r*0.8f, x,y+r, x-r*0.6f,y+r*0.8f, x-r*0.85f,y-r*0.1f };
    g_blob(g, 0xFF8CC3E0, 0, 0, p, 6);
    g_ellipse(g, 0xB0FFFFFF, x - r*0.3f, y + r*0.2f, r*0.2f, r*0.3f);
}

static void drink_back(G *g, float t)
{
    float b = 4 * swing(t, 5);
    drop(g, -82, 0 - b, 9);
    drop(g, 82, -8 + b, 11);
    drop(g, 76, 36 - b, 6);
}

static void drink_middle(G *g, float t)
{
    float level = 50 + 14 * swing(t, 16);                   /* it gets emptier */
    float f = (level - 42) / 40;
    float glass[] = { -19,42, 19,42, 15,82, -15,82 };
    float water[] = { -19 + 4*f,level, 19 - 4*f,level, 14.5f,80, -14.5f,80 };
    g_line(g, 0xFFFF7F8E, 5, 7, 74, 1, 17);                 /* straw */
    g_poly(g, 0x70E8F7FF, glass, 4);
    g_poly(g, 0xE06DB5DB, water, 4);
    g_line(g, 0xFFE8F7FF, 2.2f, -19, 42, -15, 82);
    g_line(g, 0xFFE8F7FF, 2.2f, 19, 42, 15, 82);
    g_line(g, 0xFFE8F7FF, 2.2f, -15, 82, 15, 82);
}

/* ---- stretch ----------------------------------------------------------- */

static void stretch_pose(Pose *o, float t)
{
    float s = swing(t, 5);
    o->armsBehind = TRUE;
    o->stretch = 1 + 0.12f * s;
    o->headY = -7 * s;
    o->happy = ease(0.3f, 0.5f, s);
    o->talk = ease(0.6f, 0.9f, s);
    set_hands(o, -50 - 24*s, 50 - 74*s, 50 + 24*s, 50 - 74*s);
}

static void stretch_back(G *g, float t)
{
    float s = swing(t, 5);
    Color c = fade(0xFFEBD595, ease(0.5f, 0.8f, s));
    int side;
    g_box(g, 0xFF766AA6, -86, 92, 172, 11, 5);              /* yoga mat */
    for (side = -1; side <= 1; side += 2) {
        g_line(g, c, 3.5f, side*80.f, -42, side*84.f, -53);
        g_line(g, c, 3.5f, side*89.f, -32, side*98.f, -39);
    }
}

/* ---- sit straight ------------------------------------------------------ */

static void sit_pose(Pose *o, float t)
{
    float slump = 1 - swing(t, 5);
    slump *= slump;
    o->stretch = 1.08f - 0.18f * slump;
    o->headY = -5 + 15 * slump;
    o->tilt = 9 * slump;
    o->lookY = 0.8f * slump;
    o->happy = 1 - ease(0.08f, 0.3f, slump);
    o->mouth = slump > 0.6f ? MOUTH_SMALL : MOUTH_SMILE;
    set_hands(o, -25, 78, 25, 78);
}

static void sit_back(G *g, float t)
{
    float up = swing(t, 5);
    int side;
    /* a chair with a tall, straight back */
    g_box(g, 0xFF8A5F49, -53, 12, 106, 82, 14);
    g_box(g, 0xFFB98564, -47, 18, 94, 76, 10);
    g_box(g, 0xFF8A5F49, -58, 92, 116, 14, 6);
    for (side = -1; side <= 1; side += 2) {                 /* "sit up!" arrows */
        float x = side * 83.f, y = 24 - 22 * up;
        g_line(g, 0xFF93C79B, 6, x, y + 26, x, y);
        g_line(g, 0xFF93C79B, 6, x - 9, y + 9, x, y);
        g_line(g, 0xFF93C79B, 6, x + 9, y + 9, x, y);
    }
}

/* ---- sleep ------------------------------------------------------------- */

static void sleep_pose(Pose *o, float t)
{
    o->eyes = EYES_CLOSED;
    o->mouth = MOUTH_SMALL;
    o->tilt = -7;
    o->headY = 12 + 2.5f * swing(t, 4);                     /* breathing */
    set_hands(o, -24, 60, 24, 60);
}

static void letter_z(G *g, Color c, float x, float y, float r)
{
    g_line(g, c, r * 0.45f, x - r, y - r, x + r, y - r);
    g_line(g, c, r * 0.45f, x + r, y - r, x - r, y + r);
    g_line(g, c, r * 0.45f, x - r, y + r, x + r, y + r);
}

static void sleep_back(G *g, float t)
{
    (void)t;
    g_ellipse(g, 0xFFFFF0C2, -74, -54, 15, 15);
    g_ellipse(g, SKY, -67, -59, 13, 13);
    star(g, 0xFFFFF0C2, -40, -92, 4);
    star(g, 0xFFFFF0C2, -94, -18, 3);
    g_box(g, 0xFFC9D3EA, -80, 0, 160, 72, 26);              /* pillow */
    g_box(g, 0xFFEEF2FC, -76, 3, 152, 64, 24);
}

static void sleep_front(G *g, float t)
{
    static const float dots[] = { -62,92, -34,76, -6,94, 22,78, 48,94, 70,78 };
    int i;
    g_box(g, 0xFF655C9A, -106, 66, 212, 80, 22);            /* blanket */
    g_box(g, 0xFF958BC4, -106, 60, 212, 15, 7);
    for (i = 0; i < 6; i++) star(g, 0xFFFFE9A8, dots[i*2], dots[i*2+1] + 4, 5);
    for (i = 0; i < 3; i++) {                               /* z z z float up */
        float k = fmodf(t / 6 + i / 3.0f, 1);
        letter_z(g, fade(0xFFE3ECFF, sinf(k * TAU / 2)), 64 + 8 * sinf(k * 5), -18 - 64 * k, 4 + 4 * k);
    }
}

/* ---- eat --------------------------------------------------------------- */

static void eat_pose(Pose *o, float t)
{
    float s = swing(t, 5);                                  /* bowl -> mouth */
    o->talk = ease(0.4f, 0.8f, s);
    o->happy = ease(0.8f, 0.97f, s);
    o->lookY = 0.9f - s;
    o->headY = 1.5f * sinf(t * TAU / 2) * (1 - ease(0.1f, 0.5f, s));    /* chewing */
    set_hands(o, -36, 72, 40 - 8*s, 58 - 22*s);
}

static void eat_middle(G *g, float t)
{
    (void)t;
    g_ellipse(g, 0xFFFFF6DC, -10, 60, 15, 10);              /* rice */
    g_ellipse(g, 0xFFFFF6DC, 10, 60, 15, 10);
    g_ellipse(g, 0xFFFFF6DC, 0, 55, 14, 9);
    g_ellipse(g, 0xFF7CC96F, -14, 57, 5, 4);
    g_ellipse(g, 0xFFFF8B5E, 2, 51, 5, 4);
    g_ellipse(g, 0xFF7CC96F, 15, 58, 4, 4);
}

static void eat_front(G *g, float t)
{
    static const float bowl[] = { -35,63, 35,63, 31,78, 22,90, -22,90, -31,78 };
    float s = swing(t, 5);
    float hx = 40 - 8*s, hy = 58 - 22*s;                    /* the right paw   */
    float sx = 14 - 9*s, sy = 54 - 32*s;                    /* the spoon's tip */
    g_poly(g, 0xFFCF7377, bowl, 6);
    g_line(g, 0xFFE39C9C, 6, -35, 64, 35, 64);
    star(g, 0xFFFFE0D6, 0, 78, 6);
    g_line(g, 0xFFDDE6F2, 4, hx, hy, sx + 6, sy + 1);
    g_ellipse(g, 0xFFDDE6F2, sx, sy, 8, 5);
    g_ellipse(g, 0xFFFFF6DC, sx, sy - 2, 6, 4);
}

/* ---- work on laptop ---------------------------------------------------- */

static void laptop_pose(Pose *o, float t)
{
    float tap = 2 * sinf(t * TAU / 1.2f);                   /* paws take turns */
    o->wear = WEAR_GLASSES;
    o->lookX = 0.6f * sinf(t * 1.5f);
    o->lookY = 0.7f;
    set_hands(o, -46, 80 + tap, 46, 80 - tap);
}

static void laptop_middle(G *g, float t)
{
    (void)t;
    g_box(g, 0xFF8995AD, -61, 88, 122, 11, 5);              /* keyboard half */
}

static void laptop_front(G *g, float t)
{
    (void)t;
    g_box(g, 0xFF8D9AB3, -38, 42, 76, 52, 7);               /* lid */
    g_box(g, 0xFFC9D3E3, -36, 44, 72, 48, 6);
    g_ellipse(g, 0xFFFFFFFF, 0, 72, 7, 6);                  /* a paw as the logo */
    g_ellipse(g, 0xFFFFFFFF, -8.5f, 64, 3, 3.6f);
    g_ellipse(g, 0xFFFFFFFF, -3, 60.5f, 3, 3.6f);
    g_ellipse(g, 0xFFFFFFFF, 3, 60.5f, 3, 3.6f);
    g_ellipse(g, 0xFFFFFFFF, 8.5f, 64, 3, 3.6f);
}

/* ---- wave -------------------------------------------------------------- */

static void wave_pose(Pose *o, float t)
{
    o->tilt = -6;
    o->armsBehind = TRUE;
    o->talk = 0.9f;
    o->happy = ease(0.6f, 0.8f, swing(t, 5));
    set_hands(o, -24, 68, 74 + 7 * sinf(t * TAU / 2.5f), -14);
}

static void wave_back(G *g, float t)
{
    (void)t;
    g_arc(g, 0xFFEBD595, 3.5f, 74, -10, 26, 26, 235, 28);
    g_arc(g, 0xFFEBD595, 3.5f, 74, -10, 26, 26, 280, 28);
    star(g, 0xFFEBD595, -80, -30, 6);
    star(g, 0xFFEBD595, -68, -62, 4);
}

/* ---- coffee or tea ----------------------------------------------------- */

static void coffee_pose(Pose *o, float t)
{
    o->happy = ease(0.4f, 0.6f, swing(t, 5));
    o->lookY = 0.7f;
    set_hands(o, -20, 68, 20, 68);
}

static void coffee_middle(G *g, float t)
{
    int i;
    for (i = -1; i <= 1; i++) {                             /* steam */
        float k = fmodf(t / 4 + (i + 1) / 3.0f, 1);
        float x = i * 9.f + 2 * sinf(k * 6);
        g_line(g, fade(0xC0FFFFFF, sinf(k * TAU / 2)), 3, x, 50 - 12 * k, x + 2, 44 - 12 * k);
    }
    g_ellipse_line(g, 0xFFE9DCC9, 5, 21, 68, 9, 9);
    g_box(g, 0xFFE9DCC9, -20, 52, 40, 34, 8);
    g_box(g, 0xFF8A5F49, -16, 53, 32, 5, 2);
    g_ellipse(g, 0xFFCF7377, 0, 72, 5, 5);
}

/* ---- medicine ---------------------------------------------------------- */

static void medicine_pose(Pose *o, float t)
{
    float s = swing(t, 5);
    o->lookX = 0.8f;
    o->lookY = -0.1f;
    o->happy = ease(0.85f, 1, s);
    set_hands(o, -24, 68, 62, 34 - 6 * s);
}

static void medicine_back(G *g, float t)
{
    (void)t;
    g_box(g, 0xFFD9A05B, -92, 48, 36, 46, 7);               /* bottle */
    g_box(g, 0xFFF2EEE6, -92, 60, 36, 24, 1);
    g_box(g, 0xFFE8EDF5, -95, 38, 42, 13, 4);
    g_line(g, 0xFFCF7377, 5, -74, 65, -74, 79);
    g_line(g, 0xFFCF7377, 5, -81, 72, -67, 72);
}

static void medicine_front(G *g, float t)
{
    UINT s = g_push(g);
    g_move(g, 68, 16 - 6 * swing(t, 5));
    g_rotate(g, 35);
    g_line(g, 0xFFF5F2EC, 15, 0, -8, 0, 8);                 /* capsule */
    g_line(g, 0xFFCF7377, 15, 0, -8, 0, -4);
    g_line(g, 0x90FFFFFF, 2.5f, -3, -9, -3, 7);
    g_pop(g, s);
}

/* ---- exercise ---------------------------------------------------------- */

static void exercise_pose(Pose *o, float t)
{
    float s = swing(t, 3);
    o->happy = ease(0.6f, 0.85f, s);
    o->talk = 0.6f * ease(0.5f, 0.9f, s);
    o->headY = -2 * s;
    set_hands(o, -64, 52 - 56 * s, 64, 52 - 56 * s);
}

static void exercise_front(G *g, float t)
{
    float y = 52 - 56 * swing(t, 3);
    int side, k;
    for (side = -1; side <= 1; side += 2) {                 /* two dumbbells */
        float x = side * 66.f;
        g_line(g, 0xFFC4CCDA, 5, x - 16, y, x + 16, y);
        for (k = -1; k <= 1; k += 2) g_box(g, 0xFF6F7FA0, x + k * 15 - 5, y - 13, 10, 26, 4);
    }
}

/* ---- walk -------------------------------------------------------------- */

static void walk_pose(Pose *o, float t)
{
    float s = sinf(t * TAU / 1.8f);
    o->step = s;
    o->tilt = 2.5f * s;
    o->headY = -2 * fabsf(s);
    o->talk = 0.5f;
    set_hands(o, -46, 62 + 8 * s, 46, 62 - 8 * s);
}

static void cloud(G *g, float x, float y)
{
    g_ellipse(g, 0xFFB4C4D8, x - 14, y + 3, 13, 9);
    g_ellipse(g, 0xFFB4C4D8, x + 14, y + 3, 13, 9);
    g_ellipse(g, 0xFFB4C4D8, x, y - 2, 16, 13);
}

static void tree(G *g, float x, float y)
{
    g_line(g, 0xFF7A5A48, 8, x, y, x, y - 30);
    g_ellipse(g, 0xFF5F9377, x, y - 48, 22, 26);
    g_ellipse(g, 0xFF73A689, x - 6, y - 55, 9, 10);
}

static void walk_back(G *g, float t)
{
    static const float path[] = { -26,62, 26,62, 74,114, -74,114 };
    g_ellipse(g, 0xFFEBD595, 70, -62, 15, 15);
    cloud(g, fmodf(t * 5 + 90, 300) - 150, -72);
    tree(g, -78, 72);
    tree(g, 84, 70);
    g_poly(g, 0xFFB9A585, path, 4);
}

/* ---- read or study ----------------------------------------------------- */

static void read_pose(Pose *o, float t)
{
    o->wear = WEAR_GLASSES;
    o->lookX = 0.9f * sinf(t * TAU / 4);                    /* line by line */
    o->lookY = 0.9f;
    o->tilt = 2 * sinf(t * TAU / 8);
    set_hands(o, -40, 70, 40, 70);
}

static void read_middle(G *g, float t)
{
    static const float cover[] = { -44,46, 0,54, 44,46, 44,86, 0,94, -44,86 };
    static const float left[]  = { -39,43, 0,51, 0,88, -39,80 };
    static const float right[] = {  39,43, 0,51, 0,88,  39,80 };
    int i, side;
    (void)t;
    g_poly(g, 0xFF7E9FD0, cover, 6);
    g_poly(g, 0xFFF7F2E6, left, 4);
    g_poly(g, 0xFFECE5D5, right, 4);
    for (i = 0; i < 3; i++)
        for (side = -1; side <= 1; side += 2)
            g_line(g, 0xFFB9AF9C, 2, side * 32.f, 53.f + i * 9, side * 8.f, 58.f + i * 9);
}

/* ---- phone call -------------------------------------------------------- */

static void call_pose(Pose *o, float t)
{
    o->tilt = 5;
    o->talk = 0.25f + 0.6f * swing(t, 1.6f) * swing(t, 5);
    o->lookX = -0.6f;
    o->lookY = -0.4f;
    set_hands(o, -24, 68, 58, 20);
}

static void call_front(G *g, float t)
{
    int i;
    UINT s = g_push(g);
    g_move(g, 58, 6);
    g_rotate(g, 14);
    g_box(g, 0xFF39435C, -9, -22, 18, 42, 5);
    g_box(g, 0xFF9CC3D9, -6, -17, 12, 30, 2);
    g_pop(g, s);
    for (i = 0; i < 3; i++)                                 /* sound waves */
        g_arc(g, fade(0xFFEBD595, 0.25f + 0.75f * swing(t - i * 0.4f, 2.4f)), 3.5f,
              66, -14, 14 + 9.f * i, 14 + 9.f * i, -70, 60);
}

/* ---- meeting ----------------------------------------------------------- */

static void meeting_pose(Pose *o, float t)
{
    float s = swing(t, 6);
    o->talk = 0.8f * swing(t, 1.5f) * (1 - s);
    o->lookX = 0.8f * (2 * s - 1);
    o->tilt = 4 * (2 * s - 1);
    set_hands(o, -26, 70, 26, 70);
}

static void bubble(G *g, float x, float y, float dir, Color c, float a)
{
    float tail[] = { x - 6*dir,y + 12, x + 8*dir,y + 12, x + 13*dir,y + 26 };
    int i;
    g_poly(g, fade(c, a), tail, 3);
    g_box(g, fade(c, a), x - 25, y - 15, 50, 30, 13);
    for (i = -1; i <= 1; i++) g_ellipse(g, fade(0xFF48617F, a), x + i * 12.f, y, 3.4f, 3.4f);
}

static void meeting_back(G *g, float t)
{
    float s = swing(t, 6);
    bubble(g, -62, -68, 1, 0xFFF2EEE6, 0.35f + 0.65f * (1 - s));
    bubble(g, 62, -68, -1, 0xFFB5D6CF, 0.35f + 0.65f * s);
}

static void meeting_middle(G *g, float t)
{
    static const float tie[] = { -5,45, 5,45, 9,74, 0,84, -9,74 };
    (void)t;
    g_poly(g, 0xFF6C86B8, tie, 5);
    g_ellipse(g, 0xFF55709F, 0, 43, 7, 5.5f);
}

/* ---- clean up ---------------------------------------------------------- */

static void clean_pose(Pose *o, float t)
{
    float s = sinf(t * TAU / 2.6f);
    o->tilt = 3 * s;
    o->lookX = 0.5f + 0.4f * s;
    o->lookY = 0.7f;
    set_hands(o, -28, 66, 54 + 3 * s, 46);
}

static void clean_back(G *g, float t)
{
    star(g, fade(0xFFEBD595, swing(t, 4)), -78, -28, 9);
    star(g, fade(0xFFEBD595, swing(t + 1.3f, 4)), -88, 20, 7);
    star(g, fade(0xFFEBD595, swing(t + 2.6f, 4)), 76, -52, 9);
}

static void clean_middle(G *g, float t)
{
    float x = 70 + 9 * sinf(t * TAU / 2.6f);
    float brush[] = { x - 8,70, x + 6,70, x + 16,97, x - 20,97 };
    g_line(g, 0xFFA97C5C, 5, 48, 2, x, 72);
    g_poly(g, 0xFFE3C27C, brush, 4);
    g_line(g, 0xFFCF7377, 5, x - 8, 71, x + 6, 71);
}

/* ---- wash -------------------------------------------------------------- */

static void wash_pose(Pose *o, float t)
{
    o->headY = 4 + 1.5f * sinf(t * TAU / 5);
    o->tilt = 3 * sinf(t * TAU / 5);
    o->happy = ease(0.3f, 0.5f, swing(t, 6));
    set_hands(o, -48, 56, 48, 56);
}

static void wash_back(G *g, float t)
{
    static const float x[] = { -78, 80, -60, 66 };
    int i;
    for (i = 0; i < 4; i++) {                               /* rising bubbles */
        float k = fmodf(t / 9 + i / 4.0f, 1), a = sinf(k * TAU / 2);
        float bx = x[i] + 4 * sinf(k * 9), by = 40 - 110 * k, r = 7 + 2.f * (i % 3);
        g_ellipse(g, fade(0x60CFE8F5, a), bx, by, r, r);
        g_ellipse_line(g, fade(0xFFCFE8F5, a), 1.6f, bx, by, r, r);
        g_ellipse(g, fade(0xFFFFFFFF, a), bx - r * 0.35f, by - r * 0.35f, 1.8f, 1.8f);
    }
}

static void wash_middle(G *g, float t)
{
    static const float foam[] = { -56,60,13, -34,56,14, -11,60,14, 12,57,14, 35,59,14, 56,61,12 };
    int i;
    (void)t;
    for (i = 0; i < 6; i++) g_ellipse(g, 0xFFF4F9FC, foam[i*3], foam[i*3+1], foam[i*3+2], foam[i*3+2] * 0.8f);
}

static void wash_front(G *g, float t)
{
    (void)t;
    g_box(g, 0xFFD5DEEA, -76, 64, 152, 40, 18);             /* bath tub */
    g_box(g, 0xFFF0F4F9, -82, 60, 164, 12, 6);
}

/* ---- listen to music --------------------------------------------------- */

static void music_pose(Pose *o, float t)
{
    o->wear = WEAR_HEADPHONES;
    o->tilt = 7 * sinf(t * TAU / 3);
    o->headY = 2 * swing(t, 1.5f);
    o->happy = 1;
    set_hands(o, -24, 68, 24, 68);
}

static void note(G *g, Color c, float x, float y)
{
    g_ellipse(g, c, x, y, 6, 4.6f);
    g_line(g, c, 3, x + 5, y - 1, x + 5, y - 20);
    g_line(g, c, 4, x + 5, y - 20, x + 13, y - 15);
}

static void music_back(G *g, float t)
{
    int i;
    for (i = 0; i < 4; i++) {
        float k = fmodf(t / 7 + i / 4.0f, 1);
        note(g, fade(i & 1 ? 0xFFEBD595 : 0xFFB5D6CF, sinf(k * TAU / 2)),
             (i & 1 ? 78 : -86) + 5 * sinf(k * 7), 34 - 90 * k);
    }
}

/* ---- shopping ---------------------------------------------------------- */

static void shop_pose(Pose *o, float t)
{
    float s = sinf(t * TAU / 3);
    o->tilt = 3 * s;
    o->happy = ease(0.6f, 0.8f, swing(t, 6));
    o->talk = 0.7f;
    set_hands(o, -58, 48, 58, 48);
}

static void shop_front(G *g, float t)
{
    int side;
    for (side = -1; side <= 1; side += 2) {
        UINT s = g_push(g);
        g_move(g, side * 62.f, 48);
        g_rotate(g, 4 * sinf(t * TAU / 3));
        g_arc(g, 0xFFE8EDF5, 3, 0, 15, 9, 13, 180, 180);
        g_box(g, side > 0 ? 0xFF7E9FD0 : 0xFFCF7377, -18, 14, 36, 36, 4);
        star(g, 0xFFF7F2E6, 0, 32, 9);
        g_pop(g, s);
    }
}

/* ---- pay bills --------------------------------------------------------- */

static void bills_pose(Pose *o, float t)
{
    o->lookX = -0.6f;
    o->lookY = 0.7f;
    o->tilt = -3 + 2 * sinf(t * TAU / 5);
    set_hands(o, -44, 62, 48, 62);
}

static void bills_middle(G *g, float t)
{
    int i;
    (void)t;
    g_box(g, 0xFFF7F2E6, -78, 30, 42, 58, 4);               /* the bill */
    g_line(g, 0xFF6C86B8, 4, -70, 40, -52, 40);
    for (i = 0; i < 3; i++) g_line(g, 0xFFB9AF9C, 2.4f, -70, 51.f + i * 8, -44, 51.f + i * 8);
    g_line(g, 0xFFCF7377, 4, -58, 78, -44, 78);
}

static void bills_front(G *g, float t)
{
    int i;
    for (i = 0; i < 4; i++) {                               /* pile of coins */
        g_ellipse(g, 0xFFB08B45, 72, 92 - i * 8.f, 19, 7);
        g_ellipse(g, 0xFFE3C27C, 72, 90 - i * 8.f, 19, 7);
    }
    {
        float w = cosf(t * TAU / 4), y = 34 - 3 * sinf(t * TAU / 4);    /* a turning coin */
        g_ellipse(g, 0xFFB08B45, 72, y, 2 + 14 * fabsf(w), 16);
        g_ellipse(g, 0xFFE3C27C, 72, y, 1 + 11.5f * fabsf(w), 13);
    }
}

/* ---- water the plants -------------------------------------------------- */

static void plant_pose(Pose *o, float t)
{
    o->lookX = 1;
    o->lookY = 0.7f;
    o->tilt = 4;
    o->happy = ease(0.75f, 0.9f, swing(t, 6));
    set_hands(o, -24, 68, 40, 40);
}

static void plant_front(G *g, float t)
{
    static const float pot[] = { 58,80, 90,80, 85,101, 63,101 };
    static const float spout[] = { 50,38, 74,24, 77,29, 54,50 };
    float sway = 2 * sinf(t * TAU / 4);
    int i;
    UINT s;
    g_line(g, 0xFF73A689, 4, 74, 80, 74 + sway, 62);
    s = g_push(g);
    g_move(g, 74 + sway, 62);
    g_rotate(g, -28); g_ellipse(g, 0xFF86BC98, -9, -2, 10, 5.5f);
    g_rotate(g, 56);  g_ellipse(g, 0xFF86BC98, 9, -2, 10, 5.5f);
    g_pop(g, s);
    g_poly(g, 0xFFBE7A5C, pot, 4);
    g_line(g, 0xFFD08F70, 6, 58, 80, 90, 80);
    for (i = 0; i < 3; i++) {
        float k = fmodf(t / 1.8f + i / 3.0f, 1);
        g_ellipse(g, fade(0xFF8CC3E0, sinf(k * TAU / 2)), 79 + 3 * k, 31 + 24 * k * k, 2.4f, 3.4f);
    }
    s = g_push(g);
    g_move(g, 42, 44);
    g_rotate(g, 10);
    g_move(g, -42, -44);
    g_ellipse_line(g, 0xFF7E9FD0, 4, 24, 44, 9, 12);        /* handle */
    g_poly(g, 0xFF7E9FD0, spout, 4);
    g_box(g, 0xFF9AB6DD, 26, 30, 32, 30, 6);
    g_pop(g, s);
}

/* ---- celebrate --------------------------------------------------------- */

static void party_pose(Pose *o, float t)
{
    float s = swing(t, 3);
    o->wear = WEAR_PARTY_HAT;
    o->tilt = 4 * sinf(t * TAU / 6);
    o->happy = ease(0.3f, 0.5f, swing(t, 6));
    o->talk = 0.8f;
    set_hands(o, -36, 66 - 3 * s, 36, 66 - 3 * s);
}

static void party_back(G *g, float t)
{
    static const Color c[] = { 0xFFEBD595, 0xFFE0A0A8, 0xFFB5D6CF, 0xFF9AB6DD };
    int i;
    for (i = 0; i < 12; i++) {                              /* slow confetti */
        float k = fmodf(t / 12 + i * 0.29f, 1);
        float x = (i * 53 % 200) - 100.f;
        UINT s = g_push(g);
        g_move(g, x + 5 * sinf(k * 9 + i), -112 + 200 * k);
        g_rotate(g, k * 300 + i * 40);
        g_box(g, c[i % 4], -4, -2.5f, 8, 5, 1.5f);
        g_pop(g, s);
    }
}

static void party_middle(G *g, float t)
{
    float y = -3 * swing(t, 3);                             /* a present */
    g_box(g, 0xFF9A8FCB, -29, 60 + y, 58, 36, 4);
    g_box(g, 0xFFB3A9DE, -33, 52 + y, 66, 13, 4);
    g_box(g, 0xFFEBD595, -5, 52 + y, 10, 44, 1);
    g_ellipse_line(g, 0xFFEBD595, 4, -9, 46 + y, 8, 5);
    g_ellipse_line(g, 0xFFEBD595, 4, 9, 46 + y, 8, 5);
}

/* ---- meditate or pray -------------------------------------------------- */

static void calm_pose(Pose *o, float t)
{
    float s = swing(t, 7);                                  /* slow breathing */
    o->eyes = EYES_CLOSED;
    o->stretch = 1 + 0.04f * s;
    o->headY = -3 * s;
    set_hands(o, -5, 62 - 2 * s, 5, 62 - 2 * s);            /* paws together */
}

static void calm_back(G *g, float t)
{
    float s = swing(t, 7);
    g_ellipse(g, 0x18FFF0C2, 0, 4, 88 + 14 * s, 88 + 14 * s);
    g_ellipse(g, 0x20FFF0C2, 0, 4, 68 + 11 * s, 68 + 11 * s);
    g_ellipse(g, 0xFF766AA6, 0, 97, 62, 11);                /* cushion */
}

/* ---- any task ---------------------------------------------------------- */

static void task_pose(Pose *o, float t)
{
    o->lookX = 0.5f * sinf(t * TAU / 6);
    o->lookY = 0.4f;
    o->tilt = 3 * sinf(t * TAU / 6);
    o->happy = ease(0.85f, 0.97f, swing(t, 8));
    set_hands(o, -34, 66, 34, 66);
}

static void task_middle(G *g, float t)
{
    int i;
    g_box(g, 0xFFA97C5C, -34, 40, 68, 58, 6);               /* clipboard */
    g_box(g, 0xFFF7F2E6, -29, 46, 58, 48, 3);
    g_box(g, 0xFF8D9AB3, -13, 36, 26, 10, 4);
    for (i = 0; i < 3; i++) {
        float y = 57.f + i * 13, k = ease(0.15f + i * 0.2f, 0.3f + i * 0.2f, swing(t, 8));
        g_line(g, 0xFFB9AF9C, 3, -5, y, 20, y);
        g_ellipse_line(g, 0xFFB9AF9C, 2, -18, y, 5, 5);
        g_line(g, fade(0xFF5F9377, k), 3.4f, -21, y, -18, y + 3);       /* tick */
        g_line(g, fade(0xFF5F9377, k), 3.4f, -18, y + 3, -12, y - 5);
    }
}

/* ---- the list of scenes ------------------------------------------------ */

/*
 * SCENES[0] belongs to the eye break; the others can be used by reminders.
 * The last one is the fallback when no word in a message matches.
 *
 * `words`: while a new reminder is typed, the scene whose words appear in it is
 * chosen. A word matches from its beginning, so "walk" also finds "walking".
 */
static const Scene SCENES[] = {
    { L"Look far away",    L"look",     L"", NULL, 1,
      look_pose, look_back, NULL, NULL },
    { L"Drink",            L"drink",    L"Time for a glass of water!",
      L"drink,water,juice,hydrate,thirst,වතුර,බොන්න,தண்ணீர்,நீர்,குடி", 1.7f,
      drink_pose, drink_back, drink_middle, NULL },
    { L"Stretch",          L"stretch",  L"Stand up and have a good stretch!",
      L"stretch,stand up,yoga,move around,get up", 2.5f,
      stretch_pose, stretch_back, NULL, NULL },
    { L"Sit straight",     L"sit",      L"Sit up straight. Your back will thank you!",
      L"sit,posture,straight,slouch,your back", 2.5f,
      sit_pose, sit_back, NULL, NULL },
    { L"Sleep",            L"sleep",    L"It's getting late. Time to sleep!",
      L"sleep,bed,nap,rest,good night,නිදා,නින්ද,தூங்க,உறங்க", 2,
      sleep_pose, sleep_back, NULL, sleep_front },
    { L"Eat",              L"eat",      L"Time to eat something yummy!",
      L"eat,food,lunch,dinner,breakfast,snack,meal,cook,fruit,rice,කෑම,කන්න,சாப்பி,உணவு", 1.7f,
      eat_pose, NULL, eat_middle, eat_front },
    { L"Work on laptop",   L"laptop",   L"Back to work. You can do it!",
      L"work,laptop,computer,code,coding,email,e-mail,report,project,write,deadline,backup,update,වැඩ,வேலை", 1,
      laptop_pose, NULL, laptop_middle, laptop_front },
    { L"Wave",             L"wave",     L"Hello! Just checking in on you.",
      L"hello,hi,hey,smile,friend,visit", 1,
      wave_pose, wave_back, NULL, NULL },
    { L"Coffee or tea",    L"coffee",   L"Time for a warm cup of tea!",
      L"coffee,tea,cocoa,break time,take a break,තේ,කෝපි,தேநீர்,காபி", 1,
      coffee_pose, NULL, coffee_middle, NULL },
    { L"Medicine",         L"medicine", L"Time to take your medicine.",
      L"medicine,medication,pill,tablet,vitamin,doctor,dose,eye drops,dentist,clinic,hospital,බෙහෙත්,மருந்து,மாத்திரை", 1,
      medicine_pose, medicine_back, NULL, medicine_front },
    { L"Exercise",         L"exercise", L"Time to exercise. Let's go!",
      L"exercise,gym,workout,work out,train,push-up,pushup,squat,sport,fitness,ව්‍යායාම,உடற்பயிற்சி", 1.5f,
      exercise_pose, NULL, NULL, exercise_front },
    { L"Walk",             L"walk",     L"Let's go for a little walk outside!",
      L"walk,run,jog,outside,fresh air,go home,leave,bus,train station,steps,travel,ඇවිදි,நடை", 0.4f,
      walk_pose, walk_back, NULL, NULL },
    { L"Read or study",    L"read",     L"Time to read a few pages!",
      L"read,book,study,studies,learn,homework,exam,class,lesson,revise,school,assignment,පාඩම්,පොත,කියව,படிக்க,படிப்பு,புத்தக", 1,
      read_pose, NULL, read_middle, NULL },
    { L"Phone call",       L"call",     L"Don't forget to make that call!",
      L"call,phone,ring,message mum,text mum,whatsapp,ඇමතුම,கதைக்க,அழை", 1.2f,
      call_pose, NULL, NULL, call_front },
    { L"Meeting",          L"meeting",  L"Your meeting is about to start!",
      L"meeting,meet,zoom,teams,interview,stand-up,standup,talk,discuss,presentation,appointment,රැස්වීම,கூட்ட", 0.9f,
      meeting_pose, meeting_back, meeting_middle, NULL },
    { L"Clean up",         L"clean",    L"Let's tidy up a little!",
      L"clean,tidy,sweep,dust,vacuum,trash,rubbish,garbage,bins,dishes,room,පිරිසිදු,අතුගා,சுத்த", 0.6f,
      clean_pose, clean_back, clean_middle, NULL },
    { L"Wash",             L"wash",     L"Time for a nice warm bath!",
      L"wash,bath,shower,brush,teeth,face,laundry,clothes,නාන්න,සෝදන්න,குளி", 1,
      wash_pose, wash_back, wash_middle, wash_front },
    { L"Listen to music",  L"music",    L"Relax and play your favourite song!",
      L"music,song,listen,podcast,piano,guitar,sing,dance,practise,practice,සංගීත,සින්දු,இசை,பாட்டு", 0.8f,
      music_pose, music_back, NULL, NULL },
    { L"Shopping",         L"shop",     L"Time to go shopping!",
      L"shop,buy,grocer,market,order,pick up,store,කඩේ,ගන්න,கடை,வாங்க", 1,
      shop_pose, NULL, NULL, shop_front },
    { L"Pay bills",        L"bills",    L"Don't forget to pay the bill!",
      L"pay,bill,money,bank,rent,salary,tax,budget,invoice,ගෙවන්න,බිල,සල්ලි,பணம்,கட்டண", 0.4f,
      bills_pose, NULL, bills_middle, bills_front },
    { L"Water the plants", L"plant",    L"The plants are thirsty. Water them!",
      L"plant,water the plant,water plant,garden,flower,water the flower,water the garden,මල්,පැල,செடி", 1,
      plant_pose, NULL, NULL, plant_front },
    { L"Celebrate",        L"party",    L"It's a special day. Celebrate!",
      L"birthday,party,celebrat,anniversary,gift,present for,wish,congrat,wedding,උපන්දින,பிறந்தநாள்", 2.8f,
      party_pose, party_back, party_middle, NULL },
    { L"Meditate or pray", L"calm",     L"Close your eyes and breathe slowly.",
      L"meditat,pray,breathe,breath,relax,calm,temple,church,mosque,mindful,භාවනා,වඳින්න,தியான,பிரார்த்த", 2,
      calm_pose, calm_back, NULL, NULL },
    { L"Any task",         L"task",     L"Time for the next thing on your list!",
      NULL, 3,
      task_pose, NULL, task_middle, NULL },
};
#define SCENE_COUNT ((int)(sizeof SCENES / sizeof SCENES[0]))

/* ---- living on the desktop --------------------------------------------- */

/* 0 -> 1 at the start of an act and 1 -> 0 at its end, so acts blend in. */
static float in_and_out(float t, float length)
{
    return ease(0, 0.35f, t) * (1 - ease(length - 0.4f, length, t));
}

static float mix(float a, float b, float k)
{
    return a + (b - a) * k;
}

static void mix_hands(Pose *o, float k, float lx, float ly, float rx, float ry)
{
    set_hands(o, mix(o->handL[0], lx, k), mix(o->handL[1], ly, k),
                 mix(o->handR[0], rx, k), mix(o->handR[1], ry, k));
}

static void life_pose(Pose *o, const Life *f)
{
    float t = f->t, e = in_and_out(t, ACT_SECONDS[f->act]);

    set_hands(o, -22, 66, 22, 66);
    o->lookX = f->lookX * f->hover;
    o->lookY = f->lookY * f->hover;
    o->tilt = 5 * f->lookX * f->hover - 7 * f->sleep;
    o->headY = 5 * f->sleep - 1.5f * f->hover;
    o->blink = min(1, 2 * f->sleep);
    if (f->sleep > 0.5f) o->eyes = EYES_CLOSED;

    switch (f->act) {
    case ACT_BLINK:
        o->blink = max(o->blink, sinf(TAU / 2 * min(1, t / ACT_SECONDS[ACT_BLINK])));
        break;
    case ACT_YAWN:
        o->talk = e;
        o->blink = ease(0.2f, 0.7f, e);
        o->headY -= 3 * e;
        o->tilt += 5 * e;
        mix_hands(o, e, -22, 66, 26, 38);
        break;
    case ACT_GREET:
        mix_hands(o, e, -22, 66, 70 + 7 * sinf(t * TAU / 0.9f), 0);
        o->talk = 0.8f * e;
        break;
    case ACT_LOVE:
        o->happy = e;
        o->headY -= 2 * e;
        o->tilt += 6 * e * sinf(t * TAU / 2.4f);
        mix_hands(o, e, -9, 52, 9, 52);
        break;
    case ACT_GIGGLE:
        o->happy = e;
        o->talk = 0.7f * e;
        o->tilt += 7 * e * sinf(t * TAU / 0.7f);
        o->stretch = 1 + 0.025f * e * sinf(t * TAU / 0.35f);
        mix_hands(o, e, -30, 60, 30, 60);
        break;
    case ACT_CHEER:
        o->happy = e;
        o->talk = e;
        o->stretch = 1 + 0.07f * e;
        o->headY -= 5 * e;
        o->armsBehind = TRUE;
        mix_hands(o, e, -70, -10, 70, -10);
        break;
    case ACT_HELD:
        e = ease(0, 0.25f, t);
        o->tilt = 5 * sinf(t * TAU / 1.6f) * e;
        o->talk = 0.45f * e;
        o->lookX = 0;
        o->lookY = -0.7f * e;
        o->step = sinf(t * TAU / 1.2f) * e;
        o->armsBehind = TRUE;
        mix_hands(o, e, -62, 4, 62, 4);
        break;
    }
}

static void heart(G *g, Color c, float x, float y, float r)
{
    float p[] = { x,y + r*1.15f, x - r*1.05f,y - r*0.05f, x - r*0.95f,y - r*0.7f, x - r*0.45f,y - r*0.85f,
                  x,y - r*0.4f, x + r*0.45f,y - r*0.85f, x + r*0.95f,y - r*0.7f, x + r*1.05f,y - r*0.05f };
    g_blob(g, c, 0, 0, p, 8);
}

/* Hearts, stars and z's around the pet. */
static void life_extras(G *g, const Life *f)
{
    float t = f->t, e = in_and_out(t, ACT_SECONDS[f->act]);
    int i, side;

    if (f->act == ACT_LOVE)
        for (i = 0; i < 4; i++) {
            float k = (t - i * 0.3f) / 1.4f;
            if (k <= 0 || k >= 1) continue;
            heart(g, fade(0xFFE88A98, sinf(k * TAU / 2)), (i & 1 ? 70 : -70) + 6 * sinf(k * 6 + i),
                  (i < 2 ? 0 : -30) - 48 * k, 9 + 2.f * (i % 3));
        }
    if (f->act == ACT_CHEER)
        for (side = -1; side <= 1; side += 2) {
            star(g, fade(0xFFE9B949, e), side * 90.f, -44 - 4 * e, 9);
            star(g, fade(0xFFE9B949, e * 0.9f), side * 76.f, -72 - 6 * e, 6);
        }
    if (f->sleep > 0) {
        letter_z(g, fade(0xFF8FA3C8, f->sleep), 62, -44, 5);
        letter_z(g, fade(0xFF8FA3C8, f->sleep), 78, -68, 7);
    }
}

/* Moves pose a towards pose b; k = 0 gives a, k = 1 gives b. */
static void mix_pose(Pose *a, const Pose *b, float k)
{
    a->headX = mix(a->headX, b->headX, k);
    a->headY = mix(a->headY, b->headY, k);
    a->tilt = mix(a->tilt, b->tilt, k);
    a->lookX = mix(a->lookX, b->lookX, k);
    a->lookY = mix(a->lookY, b->lookY, k);
    a->happy = mix(a->happy, b->happy, k);
    a->blink = mix(a->blink, b->blink, k);
    a->talk = mix(a->talk, b->talk, k);
    a->stretch = mix(a->stretch, b->stretch, k);
    a->step = mix(a->step, b->step, k);
    mix_hands(a, k, b->handL[0], b->handL[1], b->handR[0], b->handR[1]);
    if (k > 0.5f) {
        a->eyes = b->eyes;
        a->mouth = b->mouth;
        a->wear = b->wear;
        a->armsBehind = b->armsBehind;
    }
}

/* ---- putting it together ----------------------------------------------- */

/*
 * Draws a pet. (cx, cy) is the middle, radius the size of the round backdrop
 * in pixels, t the time in seconds.
 *
 *   show = 1   the scene with its backdrop (break screen, reminders)
 *   show = 0   only the pet, living on the desktop
 *   between    the backdrop opens like a curtain around the pet
 */
static void draw_all(G *g, const Pet *p, const Scene *s, float t, const Life *life,
                     float show, float cx, float cy, float radius)
{
    Pose o = {0};
    UINT all = g_push(g), part;
    float r = DISC * show;

    if (!s) show = r = 0;
    o.stretch = 1;
    if (life) life_pose(&o, life);
    if (s) {
        Pose q = {0};
        float b = fmodf(t + 1.5f, 4) / 0.26f;
        q.stretch = 1;
        s->pose(&q, t);
        if (q.eyes == EYES_OPEN && b < 1)
            q.blink = sinf(b * TAU / 2);    /* a soft blink every 4 seconds */
        if (life) mix_pose(&o, &q, show); else o = q;
    }

    g_move(g, cx, cy);
    g_scale(g, radius / DISC, radius / DISC);

    if (r > 1) {                            /* evening sky and a grassy hill */
        g_ellipse(g, SKY, 0, 0, r, r);
        part = g_push(g);
        g_clip_ellipse(g, 0, 0, r - 0.5f, r - 0.5f);
        if (s->back == look_back) s->back(g, t);
        g_ellipse(g, 0xFF4F7F6B, 0, 152, 190, 90);
        if (s->back && s->back != look_back) s->back(g, t);
        g_pop(g, part);
    }
    if (!life || life->act != ACT_HELD)                     /* shadow */
        g_ellipse(g, 0x40203040, 0, 99, 46, 6);

    draw_body(g, p, &o, t);
    if (o.armsBehind) draw_arms(g, p, &o);

    part = g_push(g);
    g_move(g, o.headX, o.headY - 4);
    g_rotate(g, o.tilt);
    draw_head(g, p, &o, t);
    g_pop(g, part);

    if (r > 1 && s->middle) {
        part = g_push(g);
        if (show < 1) g_clip_ellipse(g, 0, 0, r, r);
        s->middle(g, t);
        g_pop(g, part);
    }
    if (!o.armsBehind) draw_arms(g, p, &o);
    if (r > 1 && s->front) {
        part = g_push(g);
        g_clip_ellipse(g, 0, 0, r - 0.5f, r - 0.5f);
        s->front(g, t);
        g_pop(g, part);
    }
    if (life && show < 0.5f) life_extras(g, life);
    g_pop(g, all);
}

/* A pet in a scene, as on the break screen. */
static void draw_scene(G *g, const Pet *p, const Scene *s, float t,
                       float cx, float cy, float radius)
{
    draw_all(g, p, s, t, NULL, 1, cx, cy, radius);
}

/* Just the head, filling a square of the given size: the tray icon. */
static void draw_icon(G *g, const Pet *p, float size)
{
    Pose o = {0};
    UINT s = g_push(g);
    g_move(g, size / 2, size / 2);
    g_scale(g, size / 112 * p->iconScale, size / 112 * p->iconScale);
    g_move(g, 0, p->iconY);
    draw_head(g, p, &o, 1);
    g_pop(g, s);
}

#endif
