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
static int fails; static void ok(bool b, const char* n) { printf("%s  %s\n", b ? "pass" : "FAIL", n); fails += !b; }
static float gameTurn; static void Orig(void* v) { Set(v, veh::turn, gameTurn); }
struct Fake { alignas(16) char v[0xD00]{}, p[0x1000]{}; float lock, c0;
    Fake(float l, float c, uint32_t w) : lock(l), c0(c) { Set(v, veh::physics, (void*)p); Set(p, phys::ownerA, (void*)v); Set(p, phys::ownerB, (void*)v); Set(p, phys::wheels, w); Set(p, phys::lock, l); Set(p, phys::addRate, 100.f); Set(p, phys::subRate, 145.f); Set<uint8_t>(p, phys::squared, 1); }
    // as in the game's turn update at 0x61F538: mirrored input; normal mode eases it in +0xF8 and squares it, direct mode doesn't touch +0xF8
    void physicsStep(float dt) { float n = -Get<float>(v, veh::turn);
        if (Get<uint8_t>(p, phys::squared)) { float u = Get<float>(p, phys::eased), d = n * fabsf(n) - u; u += st_clamp(d, -2 * dt, 2 * dt); Set(p, phys::eased, u); Set(p, phys::angle, u * c0 * lock); }
        else { float t = lock * c0 * n, a = Get<float>(p, phys::angle), r = Get<float>(p, phys::addRate) * dt; Set(p, phys::angle, a + st_clamp(t - a, -r, r)); } }
    float ang() { return -Get<float>(p, phys::angle); } bool stock() { return Get<float>(p, phys::addRate) == 100 && Get<float>(p, phys::subRate) == 145 && Get<uint8_t>(p, phys::squared) == 1; } };
static void give(Fake* f, int fl, float sp = 20) { feed.vehicle = f ? f->v : nullptr; feed.flags = fl; feed.speed = sp; feed.key = 1; feed.at = T_ms; }
static UINT WINAPI FakeRaw(HRAWINPUT, UINT, LPVOID d, PUINT, UINT) { RAWINPUT* r = (RAWINPUT*)d; r->header.dwType = RIM_TYPEMOUSE; r->data.mouse.usFlags = 0; return sizeof(RAWINPUT); }
static int mouse(int dx) { RAWINPUT r{}; r.data.mouse.lLastX = dx; r.data.mouse.lLastY = 7; UINT n = sizeof r; volatile UINT k = OnRaw(0, RID_INPUT, &r, &n, sizeof(RAWINPUTHEADER)); (void)k; return r.data.mouse.lLastX; }
static void run(Fake& f, int frames, int dx = 0, bool fed = true, int fl = 7) { for (int i = 0; i < frames; i++) { T_ms += 16; if (fed) give(&f, fl); mouse(dx); lastTick = 0; OnUpdate(f.v); f.physicsStep(0.016f); } }
int main()
{
    freq = 10000000; original = Orig; rawOriginal = FakeRaw; auto* exe = (char*)GetModuleHandleW(nullptr); auto* nt = (IMAGE_NT_HEADERS*)(exe + ((IMAGE_DOS_HEADER*)exe)->e_lfanew); exeLo = (uintptr_t)exe; exeHi = exeLo + nt->OptionalHeader.SizeOfImage; GetTempPathW(1000, folder);
    Fake a(35, .7f, 4), b(45, .8f, 4), bike(64, 1, 2), odd(35, 1, 4); Set(odd.p, phys::ownerB, (void*)0);
    run(a, 30); ok(a.stock() && Get<float>(a.v, veh::turn) == 0, "idle: nothing is touched"); ok(mouse(50) == 50, "idle: the camera gets the mouse");
    T_down = true; run(a, 1); ok(mouse(50) == 0, "holding: the camera doesn't get the mouse"); counts = 0;
    run(a, 25, 8); run(a, 40); float want = steer_range(20, 35, 1) * 200 / 650; printf("      wanted %.2f deg, got %.2f\n", want, a.ang()); ok(fabsf(a.ang() - want) < .1f * want, "200 counts right: right angle"); float held1 = a.ang(); run(a, 120); ok(fabsf(a.ang() - held1) < .05f, "hand still for 2 s: the wheel stays");
    run(a, 25, -8); run(a, 40); ok(fabsf(a.ang()) < .05f, "hand back: straight again");
    run(a, 25, 20); T_down = false; run(a, 60); ok(a.stock() && fabsf(a.ang()) < .3f && Get<float>(a.v, veh::turn) == 0, "released: straight, car back to stock"); ok(mouse(9) == 9, "released: the camera has the mouse again");
    T_down = true; run(a, 30, 10, true, 6); ok(a.stock() && mouse(9) == 9, "weapon out or list open: the button does nothing"); run(a, 10, 10); ok(mouse(9) == 9, "list closed with the button still down: doesn't grab"); T_down = false; run(a, 2); T_down = true; run(a, 20, 10); ok(mouse(9) == 0, "pressed again: grabs"); 
    run(a, 60, 0, true, 6); ok(a.stock() && mouse(9) == 9, "weapon drawn while steering: lets go");
    T_down = false; run(a, 2); T_down = true; run(a, 20, 10); run(a, 90, 0, false); ok(a.stock() && mouse(9) == 9, "scripts fall silent: lets go");
    T_down = false; run(a, 2); T_down = true; run(a, 20, 10); give(&b, 7); OnUpdate(a.v); ok(a.stock(), "changed car while steering: old car back to stock"); run(b, 5); ok(true, "new car runs");
    T_down = false; run(b, 60); gameTurn = 1; run(b, 6); float tap = b.ang(); gameTurn = 0; run(b, 60); ok(tap > .1f && tap < 5 && fabsf(b.ang()) < .3f && b.stock(), "tap D: a nudge, then straight and stock"); printf("      0.1 s tap = %.1f deg\n", tap); gameTurn = 1; run(b, 90); printf("      1.5 s hold = %.1f deg of %.0f\n", b.ang(), b.lock); ok(b.ang() > tap * 3, "hold D: turns further"); gameTurn = 0; run(b, 60);
    gameTurn = .43f; run(b, 30); ok(Get<float>(b.v, veh::turn) == .43f && b.stock(), "controller stick: passed through untouched"); gameTurn = 1; run(b, 1); gameTurn = 0; run(b, 200);
    run(b, 30, 0, true, 3); gameTurn = 1; run(b, 30, 0, true, 3); ok(Get<float>(b.v, veh::turn) == 1 && b.stock(), "smooth keys off: A and D as in vanilla"); gameTurn = 0; run(b, 30);
    T_down = true; run(bike, 25, 8); ok(Get<float>(bike.v, veh::turn) > .1f && bike.stock(), "motorcycle: steers, physics untouched"); T_down = false; run(bike, 60); T_down = true; run(odd, 25, 8); ok(Get<float>(odd.v, veh::turn) > .05f && odd.stock(), "unknown physics: steers, physics untouched");
    Fake c(40, .75f, 4); T_down = false; run(c, 5, 0, true, 3); gameTurn = 1; run(c, 60, 0, true, 3); float d0 = c.ang(); T_down = true; gameTurn = 0; run(c, 1); float d1 = c.ang(); run(c, 60); T_down = false; run(c, 60, 0, true, 3); float worst = 0; for (int i = 0; i < 60; i++) { run(c, 1, 0, true, 3); worst = fmaxf(worst, fabsf(c.ang())); } printf("      D held at %.1f deg, one frame after the grab %.1f, after release at most %.2f\n", d0, d1, worst); ok(worst < .1f, "grab while holding D, let go: no pull to the right");
    give(nullptr, 0); OnUpdate(odd.v); ok(true, "left the car"); Set(a.v, veh::turn, 5.0f); 
    printf("%d failed\n", fails); return fails;
}
