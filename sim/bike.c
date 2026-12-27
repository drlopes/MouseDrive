/* A bike that answers like the recorded one, to tune the steering with.
 * gcc -O2 -o bike sim/bike.c -lm     (-DOLD: 0.4; -DBIKE_TIME=..f -DBIKE_PREDICT=..f to try others) */
#include <stdio.h>
#include <stdlib.h>
#include "../src/look.h"
#ifdef OLD
#define STEER lk_clamp((look - psi - seen * .3f) / 25, -1, 1)
#define EASE 135.f
#else
#define STEER bike_steer(look, psi, seen, v, b.strength, 1, 1)
#define EASE 1000.f
#endif
typedef struct { float t90, over, wobble; } Res;
static Res turn(float look, float v, float lag, float real, float guess, int fps, int limited)
{
    float dt = 1.f / fps, psi = 0, r = 0, x = 0, seen = 0, t = 0, vary = 0, last = 0, lastpsi = 0, late[3] = {0}; Res o = {-1, 0, 0}; Bike b = {0}; b.strength = guess;
    for (; t < 9; t += dt) {
        late[2] = late[1]; late[1] = late[0]; late[0] = STEER; /* two frames late */
        float u = late[2], s = EASE / 54 * dt * (limited ? .5f : 1), d = u - x;
        x += lk_clamp(d, -s, s);
        r += (x * real * bike_rate(v) - r) * (1 - expf(-dt / lag)); lastpsi = psi; psi += r * dt;
        seen += ((psi - lastpsi) / dt - seen) * (1 - expf(-dt / .03f));
        if (o.t90 < 0 && fabsf(psi) >= .9f * fabsf(look)) o.t90 = t;
        if (psi - look > o.over) o.over = psi - look;
        if (t > 7) vary += fabsf(u - last); last = u;
    }
    o.wobble = vary / 2; return o;
}
int main(void)
{
    float V[] = {8, 15, 22, 32, 45}, A[] = {4, 20, 60}, L[] = {.06f, .1f, .16f, .22f}, G[] = {.6f, 1, 1.6f}, worst = 0, shake = 0; int F[] = {40, 60, 95}, i, j, k, g, f, h, bad = 0, n = 0;
    for (i = 0; i < 5; i++) { printf("%4.0f km/h:", V[i] * 3.6f); for (j = 0; j < 3; j++) { Res o = turn(A[j], V[i], .1f, 1, 1, 95, 0); printf("  %2.0f deg %.2fs over %.1f", A[j], o.t90, o.over); } puts(""); }
    for (i = 0; i < 5; i++) for (j = 0; j < 3; j++) for (k = 0; k < 4; k++) for (g = 0; g < 3; g++) for (f = 0; f < 3; f++) for (h = 0; h < 2; h++) {
        Res o = turn(A[j], V[i], L[k], G[g], 1, F[f], h); n++; if (o.over > worst) worst = o.over; if (o.wobble > shake) shake = o.wobble; bad += o.over > 2.5f || o.wobble > .05f || o.t90 < 0; }
    printf("%d of %d bad, worst overshoot %.1f deg, worst shaking %.2f\n", bad, n, worst, shake); return 0;
}
