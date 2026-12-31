/* life.h - what the pet on your desktop is doing at this moment. */
#ifndef LIFE_H
#define LIFE_H

enum {
    ACT_NONE,           /* sitting still: nothing is redrawn          */
    ACT_BLINK, ACT_YAWN,                    /* waking and dozing off   */
    ACT_GREET,                              /* the mouse arrived       */
    ACT_LOVE, ACT_GIGGLE, ACT_CHEER,        /* you clicked or stroked  */
    ACT_HELD                                /* you are carrying it     */
};

typedef struct {
    int   act;
    float t;            /* seconds since this act began               */
    float lookX, lookY; /* where the mouse is, -1 to 1                */
    float hover;        /* 0 = mouse is elsewhere ... 1 = on the pet  */
    float sleep;        /* 0 = awake ... 1 = asleep                   */
} Life;

/* How long each act takes, in seconds. ACT_HELD lasts until you let go. */
static const float ACT_SECONDS[] = { 0, 0.32f, 2.8f, 1.8f, 2.4f, 2.0f, 2.2f, 1e9f };

#endif
