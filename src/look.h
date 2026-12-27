/* MouseDrive - look-steering: the car goes where the camera looks.
 *
 * The car is asked to turn at a rate that closes the gap in TURN_TIME, and the front wheels are set
 * to what that takes: the angle for the curve itself plus what the car loses to the sideways force
 * (the understeer formula, wheel = base / radius + slip * g). Cars in this game lose a lot, so `slip`
 * is measured while driving. It works from where the car is about to point, so it comes out of a turn
 * in time instead of weaving.
 * Angles are degrees, right positive. Nothing in here knows about the game. */
#ifndef LOOK_H
#define LOOK_H
#include <math.h>
#include <string.h>

#define DEG 57.29578f
#ifndef TURN_TIME
#define TURN_TIME 0.12f /* s */
#define PREDICT 0.10f   /* s: where the car will point */
#endif

static float lk_clamp(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static float lk_wrap(float a) { a = fmodf(a, 360); return a > 180 ? a - 360 : a < -180 ? a + 360 : a; }

/* In first person the view turns along with the vehicle, so where you look is not a place to arrive
 * at but a stick: the further to the side, the harder it turns, for as long as you look there.
 * `aim` (the mod's own setting) scales that distance only, so it can't make the steering shake. */

/* Front wheel angle to go from heading `car` to `look`. sensitivity 0..1: the game's own slider. */
static float look_steer(float look, float car, float yaw_rate, float speed, float wheelbase, float slip, float sensitivity, float aim)
{
    float error = lk_wrap(look - car) * aim, a = error - yaw_rate * PREDICT, v = speed < 2 ? 2 : speed, rate;
    if (fabsf(error) > 90) a = error; /* turning around: keep the direction */
    rate = a / TURN_TIME * sensitivity / DEG;
    return atanf(wheelbase * rate / v) * DEG + slip * rate * v / 9.8f;
}

/* Degrees of front wheel a car loses per g of sideways force. */
typedef struct { double aa, ad; float wheel, slip; } Slip;
static void slip_learn(Slip *s, float dt, float wheel, float yaw_rate, float speed, float wheelbase)
{
    float r = yaw_rate / DEG, g = r * speed / 9.8f, lost;
    if (s->slip <= 0) { s->slip = 10; s->aa = 2; s->ad = 20; }
    s->wheel += (wheel - s->wheel) * (1 - expf(-dt / 0.1f)); /* the car follows its wheels this much later */
    if (speed < 8 || fabsf(g) < 0.15f || fabsf(g) > 1.6f || g * s->wheel <= 0) return; /* steady cornering only, no slides or hits */
    lost = s->wheel - atanf(wheelbase * r / speed) * DEG;
    if (lost * g < 0) return; /* sliding */
    s->aa = s->aa * (1 - dt / 20) + fabsf(g) * dt; s->ad = s->ad * (1 - dt / 20) + fabsf(lost) * dt;
    s->slip = lk_clamp((float)(s->ad / s->aa), 2, 16);
}

/* Motorcycles. The game leans them by itself, from the same steering input, and that input answers
 * almost in proportion: so many degrees per second at full steering. `strength` is how this bike
 * compares with the measured one (1 = the same), learned while riding. */
#ifndef BIKE_TIME
#define BIKE_TIME 0.15f    /* s */
#define BIKE_PREDICT 0.12f /* s */
#endif
typedef struct { double uu, ur; float input, strength; } Bike;
static float bike_rate(float speed) /* deg/s at full steering, measured in the game */
{
    static const float at[] = {5, 12, 20, 28, 38, 50}, rate[] = {50, 40, 47, 45, 32, 26};
    int i;
    if (speed <= at[0]) return rate[0];
    for (i = 1; i < 6; i++) if (speed < at[i]) return rate[i - 1] + (rate[i] - rate[i - 1]) * (speed - at[i - 1]) / (at[i] - at[i - 1]);
    return rate[5];
}
static float bike_steer(float look, float heading, float yaw_rate, float speed, float strength, float sensitivity, float aim)
{
    float error = lk_wrap(look - heading) * aim, a = error - yaw_rate * BIKE_PREDICT;
    if (fabsf(error) > 90) a = error;
    return lk_clamp(a / BIKE_TIME * sensitivity / (bike_rate(speed) * (strength > 0 ? strength : 1)), -1, 1);
}
static void bike_learn(Bike *b, float dt, float input, float yaw_rate, float speed)
{
    float full = bike_rate(speed);
    if (b->strength <= 0) { b->strength = 1; b->uu = b->ur = 0.5; }
    b->input += (input - b->input) * (1 - expf(-dt / 0.12f)); /* the bike follows this much later */
    if (speed < 8 || fabsf(b->input) < 0.08f || fabsf(yaw_rate) > 2.5f * full * fabsf(b->input) + 5 || b->input * yaw_rate <= 0) return; /* no slides or hits */
    b->uu = b->uu * (1 - dt / 20) + fabsf(b->input) * dt; b->ur = b->ur * (1 - dt / 20) + fabsf(yaw_rate) / full * dt;
    b->strength = lk_clamp((float)(b->ur / b->uu), 0.6f, 1.8f);
}

/* The game's own cut of the steering with speed (its turn update at 0x61F538). */
typedef struct { float from, mid, top, at_mid, at_top; } Limits;
static float lk_lerp(float a, float b, float v, float lo, float hi) { return v <= lo ? a : v >= hi ? b : a + (b - a) * (v - lo) / (hi - lo); }
static float look_limit(const Limits *l, float speed)
{
    if (l->mid == 0) return lk_lerp(1, l->at_top, speed, l->from, l->top);
    return speed <= l->mid ? lk_lerp(1, l->at_mid, speed, l->from, l->mid) : lk_lerp(l->at_mid, l->at_top, speed, l->mid, l->top);
}

/* How the view answers its yaw input: degrees turned per degree asked, sign included. Learned from the
 * player's own looking around. In first person the view also turns along with the vehicle (ride 1). */
typedef struct { double xx, xy; float t, in, out; float gain; int known; } View;
static void view_learn(View *w, float dt, float input, float look_turn, float car_turn, float ride)
{
    if (fabsf(look_turn) > 25 || fabsf(car_turn) > 25) { w->t = w->in = w->out = 0; return; } /* a cut */
    w->t += dt; w->in += input; w->out += look_turn - ride * car_turn;
    if (w->t < 0.25f) return;
    w->xx = w->xx * 0.99 + (double)w->in * w->in; w->xy = w->xy * 0.99 + (double)w->in * w->out;
    w->t = w->in = w->out = 0;
    if (w->xx > 100) { float g = (float)(w->xy / w->xx); if (fabsf(g) > 0.3f && fabsf(g) < 3) { w->gain = g; w->known = 1; } }
}
/* Input that brings the view `offset` degrees back, quickly at first and settling softly. */
static float view_return(const View *w, float dt, float offset)
{
    float step = lk_clamp(-offset * (1 - expf(-dt / 0.10f)), -500 * dt, 500 * dt);
    return w->known ? step / w->gain : 0;
}

/* When the mouse steers all the time: whether it may take over yet. After free look the view has to be
 * back ahead first, or the vehicle would swerve to wherever the player was looking. After anything else
 * (A or D, a menu, standing still) it takes over at once unless the view is far off to the side. */
typedef struct { int on, looked, back; float t, last; } Engage;
static int engage(Engage *e, float dt, int want, int looking, float offset, float close)
{
    float limit;
    if (!want) { e->on = e->back = 0; e->t = 0; e->looked |= looking; return 0; }
    if (e->on) return 1;
    if (!e->back) { if (!e->looked && fabsf(offset) < 20) return e->on = 1; e->back = 1; e->last = offset; }
    e->t += dt; limit = e->t > 0.6f ? 10 : close;
    if (fabsf(offset) < limit || (e->last * offset < 0 && fabsf(e->last - offset) < 30)) { e->on = 1; e->back = e->looked = 0; }
    e->last = offset;
    return e->on;
}
#endif
