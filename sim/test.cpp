// Drives the real plugin code with a made-up car and camera.
#include <cstdint>
#include <windows.h>
static bool T_down; static uint64_t T_ms = 1000000; static int64_t T_q = 1;
#define GetAsyncKeyState(k) (T_down ? (SHORT)0x8000 : 0)
#define GetForegroundWindow() T_win()
static HWND T_win() { return 0; }
#define GetWindowThreadProcessId(a, p) (*(p) = GetCurrentProcessId())
#define GetTickCount64() T_ms
#define QueryPerformanceCounter(q) ((q)->QuadPart = T_q)
#include "../src/plugin.cpp"
static int fails; static void ok(bool b, const char* n) { printf("%s  %s\n", b ? "pass" : "FAIL", n); fails += !b; }
static float keys, hand, T_side = 1; // A/D; mouse input this frame
static void Orig(void* v) { Set(v, veh::turn, keys); }
static char cam[0x600]; static float asked, gain[2] = {-1, -1}; // the game's two cameras: degrees turned per degree asked
static void Third(void* c, float) { asked += Get<float>(c, kThirdYawInput) * gain[1]; }
static char First(void*, float, float yaw, float, float, float, char) { asked += yaw * gain[0]; return 0; }
struct Fake { alignas(16) char v[0xD00]{}, p[0x1000]{}, st[0x200]{}; float speed = 20, psi = 0, rate = 0, look = 0, lag = 0, base = 2.7f, loses = 12; int view = 1, flags = 1, mode = 0, every = 1, nth = 0; bool bikeLike = false; float aim = 1, strong = 1, held_rate = 0;
    Fake(uint32_t w = 4, uint8_t sq = 1) { Set(v, veh::physics, (void*)p); Set(v, veh::state, (void*)st); Set(p, phys::ownerA, (void*)v); Set(p, phys::ownerB, (void*)v); Set(p, phys::wheels, w); Set(p, phys::lock, 50.f); Set(p, phys::addRate, 100.f); Set(p, phys::subRate, 140.f); Set(p, phys::squared, sq); Set(p, phys::wheelbase, base);
        float l[] = {9.36f, 14.4f, 38.9f, .59f, 3, .35f}; size_t at[] = {0xC60, 0xC64, 0xC68, 0xC70, 0xC6C, 0xC78}; for (int i = 0; i < 6; i++) Set(p, at[i], l[i]); }
    float ang() { return -Get<float>(p, phys::angle); } bool stock() { return Get<float>(p, phys::addRate) == 100 && Get<float>(p, phys::subRate) == 140; }
    void frame(float dt = 1 / 60.f, bool fed = true) { T_ms += (uint64_t)(dt * 1000); T_q += (int64_t)(dt * 1e7);
        Set(st, 0xC8, speed); if (fed && nth++ % every == 0) { feed.vehicle = v; feed.flags = flags + mode; feed.key = 1; feed.view = view; feed.speed = speed; feed.sens = 1; feed.aim = view ? 1 : aim; feed.look = lk_wrap(look * T_side); feed.heading = lk_wrap(psi * T_side); feed.at = T_ms; feed.count++; }
        OnUpdate(v);
        // the game: turn update at 0x61F538, a car that takes 0.12 s to follow its wheels, a camera
        float n = -Get<float>(v, veh::turn), add = Get<float>(p, phys::addRate), sub = Get<float>(p, phys::subRate), lim = look_limit(&limitsOf, fabsf(speed));
        if (Get<uint8_t>(p, phys::squared)) { float u = Get<float>(p, phys::eased), want = n * fabsf(n), d = want - u; bool back = want * u < 0 || fabsf(want) < fabsf(u); float r = (back ? sub : add) / 50 * (0.1f + 0.9f * powf(fminf(fabsf(d), 1), .8f)) * dt; u += lk_clamp(d, -r, r); Set(p, phys::eased, u); Set(p, phys::angle, u * lim * 50); }
        else if (bikeLike) { float w = Get<float>(p, phys::angle), d = n * 50 - w, m = (d * w < 0 || fabsf(n * 50) < fabsf(w) ? sub : add) * dt; Set(p, phys::angle, w + lk_clamp(d, -m, m)); }
        else Set(p, phys::angle, n * 50 * .8f);
        float vv = fmaxf(fabsf(speed), 2), g = lk_clamp(ang() / (loses + base * 9.8f * DEG / (vv * vv)), -3, 3) * (speed < 0 ? -1 : 1); rate += (g * 9.8f / vv * DEG - rate) * (1 - expf(-dt / .10f)); if (bikeLike) { rate = held_rate + (ang() / 50 * bike_rate(speed) * strong - held_rate) * (1 - expf(-dt / .10f)); held_rate = rate; } psi += rate * dt;
        if (view) { Set(cam, kThirdYawInput, hand); OnThird(cam, dt); seenInput = Get<float>(cam, kThirdYawInput); } else OnFirst(cam, dt, hand, 0, 0, 0, 0);
        lag += asked; asked = 0; float go = lag * .6f; lag -= go; look += go + (view ? 0 : rate * dt); } // first person rides along
    float seenInput = 0;
    Limits limitsOf{9.36f, 14.4f, 38.9f, .59f, .35f};
    void run(float s) { for (int i = 0; i < s * 60; i++) frame(); }
    void turnView(float deg) { for (int i = 0; i < 12; i++) { hand = deg / gain[view ? 1 : 0] / 12; frame(); } hand = 0; }
};
static void learn(Fake& f) { for (int i = 0; i < 60 * 25; i++) { float t = i / 60.f; hand = fmodf(t, 4) < 1 ? 1.5f * sinf(6.283f * fmodf(t, 4)) : 0; keys = fmodf(t, 9) > 7 ? 1 : fmodf(t, 9) > 5 ? -1 : 0; f.frame(); } hand = keys = 0; f.run(2); f.look = f.psi; }
int main()
{
    freq = 10000000; original = Orig; originalThird = Third; originalFirst = First; GetTempPathW(1000, folder); DeleteFileW((std::wstring(folder) + L"\\view.txt").c_str());
    Fake a; a.run(1); ok(a.stock() && Get<float>(a.v, veh::turn) == 0, "idle: nothing is touched");
    learn(a); ok(sideKnown && side == 1, "directions agree"); ok(view[1].known && fabsf(view[1].gain + 1) < .15f, "learns how the view answers"); ok(a.stock(), "still stock while learning");
    printf("      slip measured: %.1f (real %.0f)\n", slip.slip, a.loses); ok(fabsf(slip.slip - a.loses) < 1.5f, "learns how much the car loses");
    float speeds[] = {4, 12, 25, 40}; bool good = true, still = true; for (float s : speeds) { a.speed = s; a.look = a.psi; a.run(.5f); T_down = true; a.frame(); float before = a.look; a.turnView(20); float view = a.look; a.run(4); float e = lk_wrap(a.look - a.psi), drift = a.look - view; printf("      %3.0f km/h, look 20 right: car ends %.1f from the view, view moved %.1f by itself\n", s * 3.6f, e, drift); good &= fabsf(e) < 1; still &= fabsf(drift) < 3; T_down = false; a.run(1); } ok(good, "the car ends up facing where you look"); ok(still, "the view stays put while the car turns under it");
    for (float sp : {12.f, 20.f, 32.f}) { a.speed = sp; T_down = false; a.run(1); a.look = a.psi; a.run(1); float from = a.psi; T_down = true; a.frame(); a.turnView(20); float t = .2f, most = 0; while (a.psi - from < 18 && t < 6) { a.frame(); t += 1 / 60.f; } for (int i = 0; i < 180; i++) { a.frame(); most = fmaxf(most, a.psi - from); } printf("      %3.0f km/h: 20 deg in %.2f s from the first mouse movement, overshoot %.1f\n", sp * 3.6f, t, most - 20); ok(t < 1 && most < 22.5f, "sharp and settled"); T_down = false; a.run(1); }
    a.speed = 25; a.look = a.psi; T_down = true; a.frame(); float s0 = a.psi; a.turnView(10); a.run(.8f); a.turnView(-10); a.run(2); ok(fabsf(a.psi - s0) < 4 && fabsf(a.rate) < .5f, "lane change: out and straight again without undoing it"); 
    a.speed = 8; a.look = a.psi; a.turnView(170); a.run(8); ok(fabsf(lk_wrap(a.look - a.psi)) < 2, "look behind: turns around");
    a.speed = 20; a.run(1); keys = -1; a.frame(); ok(Get<float>(a.v, veh::turn) == -1 && a.stock(), "A or D pressed: the key wins, vanilla"); keys = 0; a.run(1);
    a.speed = -5; a.frame(); ok(Get<float>(a.v, veh::turn) == 0 && a.stock(), "backing up: left to A and D"); a.speed = 20; a.run(1);
    a.turnView(30); T_down = false; a.frame(); ok(a.stock() && Get<float>(a.v, veh::turn) == 0, "released: vanilla at once"); a.run(.5f); hand = 7; float l0 = a.look; a.frame(); hand = 0; a.run(.3f); ok(fabsf(a.seenInput) < .01f && fabsf(fabsf(a.look - l0) - 7) < .2f, "released: the camera's input is untouched"); a.look = a.psi;
    a.flags = 0; T_down = true; a.run(1); ok(a.stock(), "weapon out or list open: the button does nothing"); a.flags = 1; a.run(1); ok(!held, "list closed with the button still down: doesn't grab"); T_down = false; a.run(.1f); T_down = true; a.run(.1f); ok(held, "pressed again: grabs"); a.turnView(20); a.flags = 0; a.frame(); ok(a.stock(), "weapon drawn while steering: lets go"); a.flags = 1; T_down = false; a.run(.1f); T_down = true; a.turnView(20); for (int i = 0; i < 30; i++) a.frame(1 / 60.f, false); ok(a.stock(), "scripts fall silent: lets go");
    T_down = false; a.run(.1f); T_down = true; a.turnView(20); Fake b; b.look = b.psi = 0; feed.vehicle = b.v; OnUpdate(a.v); ok(a.stock(), "changed car while steering: old car back to stock"); T_down = false; b.run(.2f); T_down = true; b.frame(); b.turnView(20); b.run(4); ok(fabsf(lk_wrap(b.look - b.psi)) < 1, "next car works right away"); T_down = false; b.run(1);
    Fake slow; slow.every = 3; slow.run(.5f); T_down = true; slow.frame(); slow.turnView(20); slow.run(4); ok(fabsf(lk_wrap(slow.look - slow.psi)) < 1.5f && fabsf(slow.rate) < 1, "scripts only answer every third frame: still settles"); T_down = false; slow.run(1);
    Fake once; once.run(.05f); T_down = true; for (int i = 0; i < 60; i++) once.frame(1 / 60.f, false); ok(once.stock() && Get<float>(once.v, veh::turn) == 0, "scripts answer once and stop (the 0.3 bug): nothing happens, nothing breaks"); T_down = false; once.run(1);
    Fake lin(4, 0); lin.run(.2f); T_down = true; lin.frame(); lin.turnView(20); lin.run(4); ok(fabsf(lk_wrap(lin.look - lin.psi)) < 1, "car with linear steering"); T_down = false; lin.run(1); ok(lin.stock(), "back to stock");
    for (float strong : {1.f, .7f, 1.5f}) { Fake m(2, 0); m.bikeLike = true; m.strong = strong; m.run(.2f); ok(car.bike && !car.four, "motorcycle recognized"); learn(m);
        printf("      this bike %.2f, learned %.2f\n", strong, bike.strength); ok(fabsf(bike.strength / strong - 1) < .2f, "learns how this bike answers");
        for (float sp : {10.f, 20.f, 32.f}) { m.speed = sp; T_down = false; m.run(1); m.look = m.psi; m.run(1); float from = m.psi; T_down = true; m.frame(); m.turnView(20); float t = .2f, most = 0; while (m.psi - from < 18 && t < 6) { m.frame(); t += 1 / 60.f; } for (int i = 0; i < 180; i++) { m.frame(); most = fmaxf(most, m.psi - from); } printf("      %3.0f km/h: 20 deg in %.2f s, overshoot %.1f\n", sp * 3.6f, t, most - 20); ok(t < 1.3f && most < 22 && fabsf(m.rate) < .5f, "motorcycle: sharp and settled"); }
        ok(!m.stock(), "motorcycle: quicker front wheel while steering"); keys = 1; m.frame(); ok(m.stock() && Get<float>(m.v, veh::turn) == 1, "motorcycle: A or D wins, vanilla"); keys = 0; T_down = false; m.run(1); ok(m.stock(), "motorcycle: vanilla again"); feed.vehicle = nullptr; OnUpdate(m.v); ok(car.vehicle == nullptr, "got off"); }
    view[0] = {}; { Fake fpp; fpp.view = 0; fpp.run(.2f); learn(fpp); ok(view[0].known && fabsf(view[0].gain + 1) < .2f, "first person: learns how the view answers, though it rides along"); feed.vehicle = nullptr; OnUpdate(fpp.v); }
    T_down = false;
    for (int two = 0; two < 2; two++) { // in first person the view rides along: looking aside is a turn that lasts
        float got[4]; int n = 0; bool stable = true, straight = true; Fake f(two ? 2 : 4, two ? 0 : 1); f.bikeLike = two; f.view = 0; f.run(.2f);
        for (float aim : {.25f, .5f, 1.f, 2.f}) { f.aim = aim; f.look = f.psi; T_down = false; f.run(1); T_down = true; f.frame(); f.turnView(1.5f); f.run(2); float a1 = f.rate; f.run(.5f); stable &= fabsf(f.rate - a1) < .3f; got[n++] = f.rate; f.turnView(-1.5f); f.run(1.5f); straight &= fabsf(f.rate) < .5f; T_down = false; f.run(.5f); }
        printf("      %s, first person, looking 1.5 aside turns %.1f / %.1f / %.1f / %.1f deg/s at 25/50/100/200%%\n", two ? "motorcycle" : "car", got[0], got[1], got[2], got[3]);
        ok(got[0] > 0 && fabsf(got[1] / got[0] - 2) < .4f && fabsf(got[2] / got[1] - 2) < .4f && fabsf(got[3] / got[2] - 2) < .4f, "first-person setting: twice the number, twice the turn"); ok(stable, "first person: steady"); ok(straight, "first person: looking ahead again drives straight");
        feed.vehicle = nullptr; OnUpdate(f.v); }
    // ---- always on
    for (int two = 0; two < 2; two++) for (int third = 0; third < 2; third++) {
        const char* who = two ? (third ? "motorcycle, third person" : "motorcycle, first person") : third ? "car, third person" : "car, first person"; char n[200]; auto say = [&](const char* x) { snprintf(n, 200, "always on, %s: %s", who, x); return n; };
        Fake f(two ? 2 : 4, two ? 0 : 1); f.bikeLike = two; f.view = third; f.mode = 2; f.aim = third ? 1 : .6f; T_down = false; f.run(.5f);
        float from = f.psi; f.turnView(third ? 10 : 2); f.run(1.5f); ok(third ? fabsf(f.psi - from - 10) < 1 : f.rate > 2, say("steers without holding anything")); if (!third) { f.turnView(-2); f.run(1); }
        // free look: 100 degrees to the left, and let go
        T_down = true; f.frame(); from = f.psi; f.turnView(-100); f.run(1); ok(f.stock() && fabsf(f.psi - from) < 2, say("free look doesn't steer")); ok(fabsf(lk_wrap(f.look - f.psi)) > 90, say("free look looks around"));
        T_down = false; float worst = 0, t = 0, took = 0; for (int i = 0; i < 150; i++) { f.frame(); t += 1 / 60.f; worst = fmaxf(worst, fabsf(f.psi - from)); if (!took && fabsf(lk_wrap(f.look - f.psi)) < 2) took = t; }
        printf("      %s: view back in %.2f s, vehicle moved %.1f deg meanwhile\n", who, took, worst); ok(took > 0 && took < .8f, say("let go: the view returns")); ok(worst < 4 && fabsf(f.rate) < 2, say("let go: no swerve"));
        from = f.psi; f.turnView(third ? 10 : 2); f.run(1.5f); ok(third ? fabsf(f.psi - from - 10) < 1 : f.rate > 2, say("steers again after")); if (!third) { f.turnView(-2); f.run(1); }
        // a tap on D
        keys = 1; f.run(.3f); ok(f.stock() && Get<float>(f.v, veh::turn) == 1, say("A or D wins, vanilla")); keys = 0; f.run(2); ok(fabsf(f.rate) < 3, say("settles after A or D"));
        // a menu, with the view far aside after it
        f.look = f.psi; f.flags = 0; f.turnView(60); f.run(.5f); from = f.psi; f.flags = 1; worst = 0; for (int i = 0; i < 120; i++) { f.frame(); worst = fmaxf(worst, fabsf(f.psi - from)); } ok(worst < 4, say("after a weapon or a menu: no swerve"));
        // standing still and looking around, then driving off
        f.speed = 0; f.rate = 0; f.held_rate = 0; f.run(.5f); f.turnView(-70); f.run(.5f); ok(f.stock(), say("standing still: just looking")); from = f.psi; f.speed = 8; worst = 0; for (int i = 0; i < 120; i++) { f.frame(); worst = fmaxf(worst, fabsf(f.psi - from)); } ok(worst < 5, say("driving off: no swerve"));
        f.speed = -4; f.run(.5f); ok(f.stock(), say("backing up: vanilla")); f.speed = 20; f.run(1);
        f.look = f.psi; f.mode = 0; f.run(.2f); f.turnView(5); f.run(.5f); ok(f.stock(), say("switched to hold: needs the key")); feed.vehicle = nullptr; OnUpdate(f.v); }
    { view[1] = {}; Fake f; f.mode = 2; f.run(.5f); f.look = f.psi; T_down = true; f.frame(); f.look -= 80; T_down = false; float from = f.psi; f.run(1); ok(fabsf(f.psi - from) < 2, "view not measured yet: waits instead of swerving"); f.look = f.psi; f.run(.2f); f.turnView(10); f.run(1.5f); ok(fabsf(f.psi - from - 10) < 1.5f, "view not measured yet: takes over once the player looks ahead"); feed.vehicle = nullptr; OnUpdate(f.v); }
    for (float g : {1.f, -2.f}) { gain[1] = g; view[1] = {}; Fake f; f.mode = 2; learn(f); T_down = true; f.frame(); f.turnView(-90); T_down = false; float from = f.psi; f.run(1.5f); ok(fabsf(lk_wrap(f.look - f.psi)) < 2 && fabsf(f.psi - from) < 4, "a view that answers the other way or twice as fast: still returns"); feed.vehicle = nullptr; OnUpdate(f.v); } gain[1] = -1; view[1] = {};
    view[1] = {}; T_side = -1; side = 1; agree = 0; sideKnown = false; Fake mir; mir.run(.2f); learn(mir); T_down = true; mir.frame(); mir.turnView(20); mir.run(4); ok(side == -1 && fabsf(lk_wrap(mir.look - mir.psi)) < 1, "mirrored directions: noticed and corrected"); T_down = false; mir.run(1); T_side = side = 1;
    feed.vehicle = nullptr; OnUpdate(mir.v); ok(car.vehicle == nullptr, "left the car");
    View was = view[1]; SaveViews(); view[0] = view[1] = {}; LoadViews(); ok(was.known && view[1].known && fabsf(view[1].gain / was.gain - 1) < .01f, "measurements are remembered");
    printf("%d failed\n", fails); return fails;
}
