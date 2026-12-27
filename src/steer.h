/* MouseDrive - the steering.
 *
 * The mouse moves a virtual stick: full stick is what a controller's full stick gives, with the
 * game's own limits for the car and its speed. Nothing is eased, filtered or made gentler here.
 * The only conversion undoes the game's response curve, which squares the input, so that half
 * the hand movement is half the steering. */
#ifndef STEER_H
#define STEER_H
#include <math.h>

#define COUNTS_PER_STICK 400.0f /* mouse counts from straight to full, at steering sensitivity 100 */

typedef struct {
    float stick;  /* -1..1, right positive */
    float sent;   /* the input of the last step */
    float shape;  /* 1 when the game's curve is exactly a square */
} Steer;

static float st_clamp(float v, float a, float b) { return v < a ? a : v > b ? b : v; }

/* sensitivity: 0..1. squares: the game squares this car's input. got: what the game made of `sent`. */
static float steer_step(Steer *s, float counts, float sensitivity, int squares, float got)
{
    float a;
    s->stick = st_clamp(s->stick + counts * sensitivity / COUNTS_PER_STICK, -1, 1);
    if (!squares) return s->sent = s->stick;
    if (s->shape <= 0) s->shape = 1;
    if (fabsf(got) > 0.01f && fabsf(s->sent) > 0.01f && got * s->sent > 0)
        s->shape = st_clamp(fabsf(s->sent) / sqrtf(fabsf(got)), 0.5f, 2.0f);
    a = st_clamp(sqrtf(fabsf(s->stick)) * s->shape, 0, 1);
    return s->sent = s->stick < 0 ? -a : a;
}
#endif
