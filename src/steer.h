/* MouseDrive - the steering feel. No game code in here, so it can be simulated.
 *
 * The mouse turns a virtual wheel. The wheel stands for a front wheel ANGLE, not for the game's
 * steering input. For this the plugin puts the player's car into the game's own direct steering
 * mode while we steer (its normal one squares small inputs and lets them change only slowly);
 * what is left is a cut of the angle with speed, which is measured and divided out here.
 */
#ifndef STEER_H
#define STEER_H
#include <math.h>

typedef struct {
    float sensitivity; /* 1 = default */
    float calm;        /* 0..2, how much gentler at speed. 1 = default */
    int   smooth_keys; /* also ease A and D */
} SteerSettings;

typedef struct {
    float dt;          /* s */
    float counts;      /* mouse movement since the last step, right positive */
    int   mouse;       /* the steering key is held */
    int   keys;        /* easing A/D is allowed now */
    float game_turn;   /* what the game wanted, -1..1 */
    float speed;       /* m/s */
    int   car;         /* the fields below are valid (four wheels) */
    float lock;        /* deg, the car's full lock */
    float angle;       /* deg, commanded by the game now, right positive */
} SteerIn;

typedef struct {
    float wheel, smooth;  /* virtual wheel, raw and smoothed. 1 = the normal range at this speed */
    float key;            /* eased A/D, same unit */
    float speed, gain, analog, last, angle;
    float target;         /* deg, for the log */
    int   on;             /* we are writing */
} Steer;

#define COUNTS_PER_WHEEL 650.0f

static float st_clamp(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static float st_pow(float v, float e) { return v < 0 ? -powf(-v, e) : powf(v, e); }

/* Front wheel angle for one full movement. Follows grip: at speed a car can only use a few degrees. */
static float steer_range(float speed, float lock, float calm)
{
    float v0 = 13.0f, k = speed / v0;
    float r = lock / (1.0f + calm * k * k);
    float floor_ = 3.5f < lock ? 3.5f : lock;
    return r < floor_ ? floor_ : r;
}

static void steer_reset(Steer *s)
{
    s->wheel = s->smooth = s->key = s->target = s->last = 0;
    s->on = 0;
}

/* Returns 1 and the input to send, or 0 to leave the game alone. */
static int steer_step(Steer *s, const SteerIn *in, const SteerSettings *set, float *out)
{
    float dt = st_clamp(in->dt, 0.0005f, 0.1f);
    float lock = in->car ? in->lock : 35.0f;
    float range, max, want, p;
    int digital = in->game_turn == 0.0f || fabsf(in->game_turn) > 0.999f;

    if (s->gain <= 0) s->gain = 1.0f;
    s->speed += (in->speed - s->speed) * (1 - expf(-dt / 0.25f));
    s->analog = digital ? s->analog - dt : 2.0f; /* a controller was used: hands off */
    if (s->analog < 0) s->analog = 0;

    range = steer_range(s->speed, lock, set->calm);
    max = st_clamp(lock / range, 1.0f, 2.2f); /* room beyond the normal range, to catch a slide */

    /* mouse: stays where the hand leaves it */
    if (in->mouse) {
        s->wheel = st_clamp(s->wheel + in->counts * set->sensitivity / COUNTS_PER_WHEEL, -max, max);
        s->smooth += (s->wheel - s->smooth) * (1 - expf(-dt / 0.035f));
    } else {
        s->wheel = 0;
        s->smooth += (0 - s->smooth) * (1 - expf(-dt / 0.09f));
        if (fabsf(s->smooth) < 0.004f) s->smooth = 0;
    }

    /* A and D: a tap nudges, holding turns further */
    want = 0;
    if ((set->smooth_keys || in->mouse) && in->keys && s->analog <= 0 && in->game_turn != 0)
        want = in->game_turn > 0 ? st_clamp(max, 1.0f, 1.5f) : -st_clamp(max, 1.0f, 1.5f);
    {
        float d = want - s->key;
        float back = want == 0 || want * s->key < 0;
        float rate = back ? 7.0f : 1.6f + 2.2f * fabsf(s->key); /* wheels per second */
        s->key += st_clamp(d, -rate * dt, rate * dt);
    }

    /* start from where the wheels are, not from straight ahead */
    if (in->mouse && !s->on && in->car) s->smooth = st_clamp(in->angle / range, -max, max) - s->key;

    p = st_clamp(s->smooth + s->key, -max, max);
    if (!in->mouse && s->smooth == 0) {
        int mine = set->smooth_keys && in->keys && s->analog <= 0;
        if (!mine || (s->key == 0 && in->game_turn == 0)) {
            if (!mine) s->key = 0;
            s->on = 0; s->target = 0; s->last = 0; s->angle = in->angle;
            return 0;
        }
    }
    s->on = 1;

    if (!in->car) { /* bikes lean; no trustworthy angle, so send the input itself */
        float full = 1.0f + 0.35f * set->calm * s->speed / 20.0f;
        s->target = p;
        *out = s->last = st_clamp(st_pow(st_clamp(p / full, -1, 1), 1 / 1.4f), -1, 1);
        return 1;
    }

    {
        /* How much of the lock the game grants at this speed. Only read while the wheels are not
         * being turned quickly, or the delay of a frame would look like a smaller lock. */
        float rate = fabsf(in->angle - s->angle) / dt, x = fabsf(s->last);
        if (x > 0.01f && rate < 25.0f && in->angle * s->last > 0) {
            float seen = st_clamp(fabsf(in->angle) / (lock * x), 0.1f, 1.2f);
            s->gain += (seen - s->gain) * (1 - expf(-dt / 0.25f));
        }
        s->angle = in->angle;
        s->target = st_clamp(p * range, -lock, lock);
        *out = s->last = st_clamp(s->target / (lock * s->gain), -1, 1);
    }
    return 1;
}
#endif
