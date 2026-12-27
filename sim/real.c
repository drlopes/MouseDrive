/* Look-steering on the response measured in the real game (drive of 27 Dec: 0.1 s lag, ~12 deg of wheel per g at speed, no grip limit up to 2 g). */
#include <stdio.h>
#include <stdlib.h>
#ifdef T
#define TURN_TIME T
#define PREDICT P
#endif
#include "../src/look.h"
#ifdef OLD /* 0.3.1 */
static float old(float look, float psi, float r, float v, float L) { float a = look - psi - r * .18f, h = v * .3f < 2.5f ? 2.5f : v * .3f; return atanf(L * 2 * (fabsf(a) >= 90 ? (a > 0 ? 1 : -1) : sinf(a / DEG)) / h) * DEG; }
#define STEER old(A[a], psi, r, V[v], C[c].base)
#else
#define STEER look_steer(A[a], psi, r, V[v], C[c].base, guess, 1, 1)
#endif
typedef struct { float slip, lag, base, lock, gmax; const char *n; } Car;
static const Car C[] = { {12,.10f,2.69f,50,3,"your car"}, {6,.10f,2.6f,45,3,"sharper car"}, {15,.18f,3.6f,40,1.6f,"heavy, slow"}, {8,.05f,2.6f,45,3,"nimble"}, {12,.10f,2.69f,50,1.0f,"your car, low grip"} };
int main(void) { Limits L = {10,0,25,.5f,.5f}; float V[] = {5,12,20,32,42}, F[] = {40,95}, A[] = {4,20,60}; int bad = 0; float worst = 0;
    for (int c = 0; c < 5; c++) for (int v = 0; v < 5; v++) { if (!c) printf("%-19s %3.0f km/h:", C[c].n, V[v] * 3.6f); for (int a = 0; a < 3; a++) for (int f = 0; f < 2; f++) for (int g = 0; g < 3; g++) { /* the mod's idea of slip: right, too small, too big */
        float guess = C[c].slip * (float[]){1,.6f,1.5f}[g], dt = 1 / F[f], psi = 0, r = 0, w[3] = {0}, t9 = -1, over = 0, late = 0; guess = lk_clamp(guess, 2, 16);
        for (int i = 0; i < 5 * F[f]; i++) { float max = C[c].lock * look_limit(&L, V[v]), want = lk_clamp(STEER, -max, max); w[2] = w[1]; w[1] = w[0]; w[0] = want; /* two frames late */
            { float vv = V[v], gg = w[2] / (C[c].slip + C[c].base * 9.8f * DEG / (vv * vv)); gg = lk_clamp(gg, -C[c].gmax, C[c].gmax); r += (gg * 9.8f / vv * DEG - r) * (1 - expf(-dt / C[c].lag)); }
            psi += r * dt; if (t9 < 0 && psi > .9f * A[a]) t9 = i * dt; if (psi - A[a] > over) over = psi - A[a]; if (i > 3.5f * F[f]) late = fmaxf(late, fabsf(r)); }
        int b = over > 1.5f + .12f * A[a] || late > .5f; bad += b; if (over > worst) worst = over; if (!c && f == 1 && g == 0) printf("  %2.0f deg %.2fs over %.1f", A[a], t9, over); if (b && !getenv("Q")) printf("  [%s %.0f/%.0f %.0ffps x%d over %.1f late %.1f]", C[c].n, V[v] * 3.6f, A[a], F[f], g, over, late); } if (!c || !getenv("Q")) puts(""); }
    printf("flagged %d of 450, worst overshoot %.1f\n", bad, worst); return 0; }
