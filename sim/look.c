/* Look-steering on simulated cars (dynamic bicycle, grip limit, yaw inertia) and cameras. */
#include <stdio.h>
#include <stdlib.h>
#include "../src/look.h"
typedef struct { float m, iz, a, b, grip, lock; Limits l; const char *n; } Car;
static const Car C[] = {
 {1500, 2600, 1.3f, 1.4f, 1.3f, 50, {9.4f,14.4f,38.9f,.59f,.35f}, "sedan"}, {1300, 1900, 1.2f, 1.3f, 1.7f, 45, {9.4f,25,45,.41f,.16f}, "sports"},
 {3200, 8500, 1.8f, 1.9f, .9f, 40, {9.4f,14.4f,38.9f,.6f,.4f}, "truck"}, {1500, 2600, 1.3f, 1.4f, .7f, 50, {9.4f,14.4f,38.9f,.59f,.35f}, "sedan, wet"} };
typedef struct { float vy, r, psi, wheel; } S;
static float tire(float slip, float load, float mu) { float x = slip * 9; return mu * load * sinf(1.4f * atanf(x)); }
static void step(const Car *c, S *s, float delta, float v, float dt) { /* delta deg */
    int n = (int)ceilf(dt / 0.002f); float h = dt / n; for (int i = 0; i < n; i++) {
        float vv = v < 1 ? 1 : v, d = delta / DEG, L = c->a + c->b, Fzf = c->m * 9.8f * c->b / L, Fzr = c->m * 9.8f * c->a / L;
        float af = d - atan2f(s->vy + c->a * s->r, vv), ar = -atan2f(s->vy - c->b * s->r, vv), Ff = tire(af, Fzf, c->grip), Fr = tire(ar, Fzr, c->grip * 1.08f);
        s->vy += h * ((Ff * cosf(d) + Fr) / c->m - vv * s->r); s->r += h * (c->a * Ff * cosf(d) - c->b * Fr) / c->iz; s->psi += h * s->r * DEG; } }
int main(void) {
    float V[] = {3, 8, 15, 25, 35, 45}, F[] = {30, 60, 144}, A[] = {5, 20, 60}; int bad = 0;
    for (int c = 0; c < 4; c++) for (int v = 0; v < 6; v++) for (int a = 0; a < 3; a++) { printf("%-10s %3.0f km/h look %2.0f deg:", C[c].n, V[v] * 3.6f, A[a]);
        for (int f = 0; f < 3; f++) { S s = {0}; float dt = 1 / F[f], prev = 0, d = 0, t90 = -1, over = 0, late = 0, camrel = A[a]; Camera cam = {0}; cam.known = 1; cam.per_count = .05f; cam.ride = 1; float last = 0;
            for (int i = 0; i < 6 * F[f]; i++) { float turn = s.psi - last; last = s.psi; camrel += camera_hold(&cam, turn) * .05f; /* the camera rides: its angle to the car changes only by input */
                float look = s.psi + camrel, rate = i ? (s.psi - prev) / dt : 0; prev = s.psi; float w = look_steer(look, s.psi, rate, V[v], C[c].a + C[c].b, 1), max = C[c].lock * look_limit(&C[c].l, V[v]);
                step(&C[c], &s, d, V[v], dt); d = lk_clamp(w, -max, max); /* one frame late */
                if (t90 < 0 && s.psi > .9f * A[a]) t90 = i * dt; if (s.psi - A[a] > over) over = s.psi - A[a]; if (i > 5 * F[f]) late = fmaxf(late, fabsf(s.r * DEG)); }
            int b = t90 < 0 && V[v] > 5 || over > 3 + .12f * A[a] || late > .5f || fabsf(s.psi - A[a]) > 2 && V[v] > 5; bad += b; printf("  %3.0f fps %.2fs over %.1f rest %.2f%s", F[f], t90, over, late, b ? "<--" : ""); }
        puts(""); }
    printf("flagged %d\n", bad);
    /* learning the camera from ordinary driving */
    for (int k = 0; k < 4; k++) { Camera m = {0}; float g = (float[]){.05f, -.022f, 3, .1f}[k], ride = (float[]){1, 1, 1, 0}[k], ms = 0, lag = 0, tk = -1; srand(k); for (int i = 0; i < 60 * 120; i++) { float t = i / 60.f, car = 25 * sinf(t * .7f) / 60 + 8 * sinf(t * 1.9f) / 60, in = fmodf(t, 5) < 1.2f ? 40 * sinf(t * 5) / 60 / fabsf(g) * 1.2f : 0; lag += (g * in + ride * car - lag) * .25f; camera_learn(&m, 1 / 60.f, in, lag + (rand() % 100 - 50) * .0004f, car); if (m.known && tk < 0) tk = t; }
        ms = m.per_count; printf("camera: real %.3f/%.0f  learned %.3f/%.2f after %.0f s\n", g, ride, ms, m.ride, tk); }
    return bad; }
