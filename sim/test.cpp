// Drives the real plugin code with a made-up car.
#include <cstdint>
#include <windows.h>
static bool T_down; static uint64_t T_ms = 1000000;
#define GetAsyncKeyState(k) (T_down ? (SHORT)0x8000 : 0)
#define GetForegroundWindow() T_win()
static HWND T_win() { return 0; }
#define GetWindowThreadProcessId(a, p) (*(p) = GetCurrentProcessId())
#define GetTickCount64() T_ms
#include "../src/plugin.cpp"
static float T_sens = 1; static int fails; static void ok(bool b, const char* n) { printf("%s  %s\n", b ? "pass" : "FAIL", n); fails += !b; }
static float gameTurn; static void Orig(void* v) { Set(v, veh::turn, gameTurn); }
struct Fake { alignas(16) char v[0xD00]{}, p[0x1000]{}; float lock, c0;
    Fake(float l, float c, uint32_t w) : lock(l), c0(c) { Set(v, veh::physics, (void*)p); Set(p, phys::ownerA, (void*)v); Set(p, phys::ownerB, (void*)v); Set(p, phys::wheels, w); Set(p, phys::lock, l); Set(p, phys::addRate, 100.f); Set(p, phys::subRate, 145.f); Set<uint8_t>(p, phys::squared, 1); }
    // as in the game's turn update at 0x61F538: mirrored input; normal mode eases it in +0xF8 and squares it, direct mode doesn't touch +0xF8
    float power = 2; // the game's response curve
    // the game's turn update at 0x61F538, normal mode and direct mode
    void physicsStep(float dt) { float n = -Get<float>(v, veh::turn), add = Get<float>(p, phys::addRate), sub = Get<float>(p, phys::subRate);
        if (Get<uint8_t>(p, phys::squared)) { float u = Get<float>(p, phys::eased), want = (n < 0 ? -1 : 1) * powf(fabsf(n), power), d = want - u; bool back = want * u < 0 || fabsf(want) < fabsf(u);
            float rate = (back ? sub : add) / lock * (0.1f + 0.9f * powf(fminf(fabsf(d), 1), .8f)) * dt; u += st_clamp(d, -rate, rate); Set(p, phys::eased, u); Set(p, phys::angle, u * c0 * lock); }
        else { float t = lock * c0 * n, a = Get<float>(p, phys::angle), r = add * dt; Set(p, phys::angle, a + st_clamp(t - a, -r, r)); } }
    float ang() { return -Get<float>(p, phys::angle); } bool stock() { return Get<float>(p, phys::addRate) == 100 && Get<float>(p, phys::subRate) == 145 && Get<uint8_t>(p, phys::squared) == 1; } };
static void give(Fake* f, int fl, float sp = 20) { feed.vehicle = f ? f->v : nullptr; feed.flags = fl; feed.speed = sp; feed.sens = T_sens; feed.key = 1; feed.at = T_ms; }
static UINT WINAPI FakeRaw(HRAWINPUT, UINT, LPVOID d, PUINT, UINT) { RAWINPUT* r = (RAWINPUT*)d; r->header.dwType = RIM_TYPEMOUSE; r->data.mouse.usFlags = 0; return sizeof(RAWINPUT); }
static int mouse(int dx) { RAWINPUT r{}; r.data.mouse.lLastX = dx; r.data.mouse.lLastY = 7; UINT n = sizeof r; volatile UINT k = OnRaw(0, RID_INPUT, &r, &n, sizeof(RAWINPUTHEADER)); (void)k; return r.data.mouse.lLastX; }
static void run(Fake& f, int frames, int dx = 0, bool fed = true, int fl = 1) { for (int i = 0; i < frames; i++) { T_ms += 16; if (fed) give(&f, fl); mouse(dx); lastTick = 0; OnUpdate(f.v); f.physicsStep(0.016f); } }
int main()
{
    freq = 10000000; original = Orig; rawOriginal = FakeRaw; auto* exe = (char*)GetModuleHandleW(nullptr); auto* nt = (IMAGE_NT_HEADERS*)(exe + ((IMAGE_DOS_HEADER*)exe)->e_lfanew); exeLo = (uintptr_t)exe; exeHi = exeLo + nt->OptionalHeader.SizeOfImage; GetTempPathW(1000, folder);
    Fake a(35, .7f, 4), b(45, .8f, 4), bike(64, 1, 2), odd(35, 1, 4), lin(50, .6f, 4), curvy(50, .5f, 4); Set(odd.p, phys::ownerB, (void*)0); Set<uint8_t>(lin.p, phys::squared, 0); curvy.power = 1.6f;
    run(a, 30); ok(a.stock() && Get<float>(a.v, veh::turn) == 0 && mouse(50) == 50, "idle: nothing is touched, the camera gets the mouse");
    // vanilla reference: a controller held fully right
    Fake pad(35, .7f, 4); gameTurn = 1; run(pad, 200); float full = pad.ang(); gameTurn = 0; ok(pad.stock(), "controller: vanilla, untouched"); run(pad, 200);
    T_down = true; run(a, 1); run(a, 1, 200); run(a, 2); printf("      controller full %.1f deg; mouse half %.1f deg, 2 frames later\n", full, a.ang()); ok(fabsf(a.ang() - full / 2) < .3f, "200 counts: half of a controller's full, within 2 frames");
    run(a, 1, 200); run(a, 2); ok(fabsf(a.ang() - full) < .1f, "400 counts: the same as a controller's full"); run(a, 5, 100); run(a, 1, -200); run(a, 2); ok(fabsf(a.ang() - full / 2) < .3f, "too far, then back: answers at once"); float h = a.ang(); run(a, 120); ok(fabsf(a.ang() - h) < .02f, "hand still for 2 s: stays"); ok(mouse(9) == 0, "the camera doesn't get the mouse"); counts = 0;
    float worst = 0; for (int i = -20; i <= 20; i++) { run(a, 1, 0); steer.stick = i / 20.f; run(a, 4); worst = fmaxf(worst, fabsf(a.ang() - full * i / 20.f)); } ok(worst < .1f, "even all the way from left to right"); printf("      largest deviation %.3f deg\n", worst);
    steer.stick = .5f; run(a, 5); T_down = false; run(a, 1); ok(a.stock() && Get<float>(a.v, veh::turn) == 0 && mouse(9) == 9, "released: vanilla at once"); float r0 = a.ang(); run(a, 10); printf("      wheels straighten by themselves: %.1f, %.1f deg 0.16 s later\n", r0, a.ang()); run(a, 200); ok(fabsf(a.ang()) < .05f, "and end straight");
    T_sens = .5f; T_down = true; run(a, 2); run(a, 1, 200); run(a, 3); ok(fabsf(a.ang() - full / 4) < .3f, "vanilla sensitivity at 50: half as much"); T_sens = 1; T_down = false; run(a, 200);
    T_down = true; run(curvy, 1); run(curvy, 1, 200); run(curvy, 6); printf("      car with another curve: %.1f of %.1f deg\n", curvy.ang(), 50 * .5f); ok(fabsf(curvy.ang() - 12.5f) < .3f, "car with another response curve: still half"); T_down = false; run(curvy, 100);
    T_down = true; run(lin, 1); run(lin, 1, 200); run(lin, 3); ok(fabsf(lin.ang() - 15) < .2f, "car without a curve: half"); T_down = false; run(lin, 3); ok(Get<float>(lin.p, phys::addRate) == 100, "back to stock");
    T_down = true; run(a, 30, 10, true, 0); ok(a.stock() && mouse(9) == 9, "weapon out or list open: the button does nothing"); run(a, 10, 10); ok(mouse(9) == 9, "list closed with the button still down: doesn't grab"); T_down = false; run(a, 2); T_down = true; run(a, 20, 10); ok(mouse(9) == 0, "pressed again: grabs"); run(a, 2, 0, true, 0); ok(a.stock() && mouse(9) == 9, "weapon drawn while steering: lets go");
    T_down = false; run(a, 2); T_down = true; run(a, 20, 10); run(a, 90, 0, false); ok(a.stock() && mouse(9) == 9, "scripts fall silent: lets go");
    T_down = false; run(a, 2); T_down = true; run(a, 20, 10); give(&b, 1); OnUpdate(a.v); ok(a.stock(), "changed car while steering: old car back to stock"); T_down = false; run(b, 5);
    gameTurn = 1; run(b, 60); T_down = true; run(b, 3); ok(fabsf(b.ang()) < .1f, "grab while holding D: the mouse wins"); gameTurn = 0; T_down = false; run(b, 1); ok(fabsf(b.ang()) < .1f && b.stock(), "let go: no pull");
    T_down = true; run(bike, 1); run(bike, 1, 200); run(bike, 2); ok(Get<float>(bike.v, veh::turn) > .5f && bike.stock(), "motorcycle: steers, physics untouched"); T_down = false; run(bike, 2); T_down = true; run(odd, 1); run(odd, 1, 200); ok(Get<float>(odd.v, veh::turn) > .5f && odd.stock(), "unknown physics: steers, physics untouched");
    give(nullptr, 0); OnUpdate(odd.v); ok(true, "left the car");
    printf("%d failed\n", fails); return fails;
}
