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
