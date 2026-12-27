/* MouseDrive - look-steering: the car goes where the camera looks.
 *
 * Steering follows pure pursuit (Coulter 1992): the front wheels are set to the arc that leads
 * from the car to a point in the wanted direction, further ahead the faster the car goes. It works
 * from where the car is about to point, so it comes out of a turn in time instead of weaving.
 * Angles are degrees, right positive. Nothing in here knows about the game. */
#ifndef LOOK_H
#define LOOK_H
#include <math.h>
#include <string.h>

#define DEG 57.29578f
#define AHEAD_TIME 0.30f  /* s: the point is this far ahead... */
#define AHEAD_MIN 2.5f    /* m: ...but at least this far */
#define PREDICT 0.18f     /* s: where the car will point */

static float lk_clamp(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static float lk_wrap(float a) { a = fmodf(a, 360); return a > 180 ? a - 360 : a < -180 ? a + 360 : a; }

/* Front wheel angle to go from heading `car` to `look`. sensitivity 0..1: the game's own slider. */
static float look_steer(float look, float car, float yaw_rate, float speed, float wheelbase, float sensitivity)
{
    float error = lk_wrap(look - car), a = lk_wrap(error - yaw_rate * PREDICT);
    float ahead = speed * AHEAD_TIME, bend;
    if (fabsf(error) > 90) a = error; /* turning around: keep the direction */
    if (ahead < AHEAD_MIN) ahead = AHEAD_MIN;
    bend = 2 * (fabsf(a) >= 90 ? (a > 0 ? 1.0f : -1.0f) : sinf(a / DEG)) / ahead;
    return atanf(wheelbase * bend * sensitivity) * DEG;
}

/* The game's own cut of the steering with speed (its turn update at 0x61F538). */
typedef struct { float from, mid, top, at_mid, at_top; } Limits;
static float lk_lerp(float a, float b, float v, float lo, float hi) { return v <= lo ? a : v >= hi ? b : a + (b - a) * (v - lo) / (hi - lo); }
static float look_limit(const Limits *l, float speed)
{
    if (l->mid == 0) return lk_lerp(1, l->at_top, speed, l->from, l->top);
    return speed <= l->mid ? lk_lerp(1, l->at_mid, speed, l->from, l->mid) : lk_lerp(l->at_mid, l->at_top, speed, l->mid, l->top);
}

/* How the camera behaves, measured while driving:
 *     camera turn = per_count * mouse input + ride * car turn
 * A camera that rides along (ride 1) would run away from the car for ever. */
typedef struct {
    double ii, ic, cc, ib, cb;          /* sums, slowly forgotten */
    float t, in, cam, car;              /* the window being filled */
    float per_count, ride; int known;
} Camera;

static void camera_learn(Camera *c, float dt, float input, float cam_turn, float car_turn)
{
    if (fabsf(cam_turn) > 25 || fabsf(car_turn) > 25) { c->t = c->in = c->cam = c->car = 0; return; } /* a cut */
    c->t += dt; c->in += input; c->cam += cam_turn; c->car += car_turn;
    if (c->t < 0.25f) return;
    {
        double keep = 0.997, d;
        c->ii = c->ii * keep + (double)c->in * c->in; c->ic = c->ic * keep + (double)c->in * c->car; c->cc = c->cc * keep + (double)c->car * c->car;
        c->ib = c->ib * keep + (double)c->in * c->cam; c->cb = c->cb * keep + (double)c->car * c->cam;
        c->t = c->in = c->cam = c->car = 0;
        d = c->ii * c->cc - c->ic * c->ic;
        if (c->ii <= 0 || c->cc < 400 || d < 0.05 * c->ii * c->cc) return;
        {
            float g = (float)((c->ib * c->cc - c->cb * c->ic) / d), r = (float)((c->cb * c->ii - c->ib * c->ic) / d);
            if (g * g * c->ii < 400 || g == 0) return; /* not looked around enough yet */
            c->per_count = g; c->ride = lk_clamp(r, 0, 1); c->known = 1;
        }
    }
}

/* Input to add so that the view stays put while the car turns under it. */
static float camera_hold(const Camera *c, float car_turn) { return c->known ? -c->ride * car_turn / c->per_count : 0; }
#endif
