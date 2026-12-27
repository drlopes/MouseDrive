// MouseDrive 1.0 - RED4ext plugin for Cyberpunk 2077 2.5 (3.0.88.46235)
//
// The player's vehicle goes where the camera looks: all the time except while a key is held (free look),
// or only while a key is held. The scripts say which, and when that is allowed (MouseDrive_Feed, every frame); if they stop saying so, everything goes
// back to normal by itself within a quarter of a second.
//
// Hook and memory layout: facts documented by Dryverpunk (Adam Huganir, MIT), Direct Wheel
// (Grant Perdue, SERG, DesignWithTommy, MIT) and Let There Be Flight (Jack Humbert, MIT).
#include <RED4ext/Api/ApiVersion.hpp>
#include <RED4ext/Api/v1/EMainReason.hpp>
#include <RED4ext/Api/v1/PluginInfo.hpp>
#include <RED4ext/Api/v1/Runtime.hpp>
#include <RED4ext/Api/v1/Sdk.hpp>
#include <RED4ext/Api/v1/Version.hpp>
#include <RED4ext/CNamePool.hpp>
#include <RED4ext/RTTISystem.hpp>
#include <RED4ext/Scripting/CProperty.hpp>
#include <RED4ext/Scripting/Functions.hpp>
#include <RED4ext/Scripting/Stack.hpp>
#include <RED4ext/Scripting/Utils.hpp>
#include <atomic>
#include <cstdio>
#include "look.h"

namespace {
constexpr uint32_t kUpdateInput = 501486464u; // vehicle::BaseObject::UpdateVehicleCameraInput
constexpr uint32_t kThirdPerson = 2468354322u; // the third-person camera adds its input to its angles (0x5282b0)
constexpr uint32_t kFirstPerson = 2531201123u; // game::FPPCameraComponent::Rotate
constexpr size_t kThirdYawInput = 0x350;       // degrees, this update
namespace veh  { constexpr size_t accel = 0x264, decel = 0x268, forward = 0x270, turn = 0x278, physics = 0x2D0, state = 0x5F0; }
namespace phys { constexpr size_t ownerA = 0x60, ownerB = 0x108, wheelbase = 0xE4, angle = 0xF4, eased = 0xF8, wheels = 0x5D0, lock = 0xC50, addRate = 0xC54, subRate = 0xC58, squared = 0xC5C, bikeLean = 0xE28, bikePid = 0xE04, bikeTilt = 0xE58; }

enum : int { kMouse = 1, kAlways = 2 };

struct Feed { std::atomic<void*> vehicle{}; std::atomic<int> flags{}, key{1}, view{}; std::atomic<float> speed{}, sens{1}, aim{1}, look{}, heading{}; std::atomic<uint64_t> at{}; std::atomic<unsigned> count{}; } feed;
std::atomic<int> status{0};
FILE* logFile;
bool recording; // drives are recorded only if there is a record.txt next to the plugin
wchar_t folder[1024];

void Log(const char* fmt, ...)
{
    if (!logFile) return;
    SYSTEMTIME t; GetLocalTime(&t);
    fprintf(logFile, "%02d:%02d:%02d ", t.wHour, t.wMinute, t.wSecond);
    va_list a; va_start(a, fmt); vfprintf(logFile, fmt, a); va_end(a);
    fputc('\n', logFile); fflush(logFile);
}

template<class T> T Get(const void* p, size_t o) { T v; memcpy(&v, (const char*)p + o, sizeof v); return v; }
template<class T> void Set(void* p, size_t o, T v) { memcpy((char*)p + o, &v, sizeof v); }
bool Read(const void* p, void* to, size_t n) { SIZE_T got = 0; return (uintptr_t)p > 0x10000 && ReadProcessMemory(GetCurrentProcess(), p, to, n, &got) && got == n; }
bool Plausible(float v, float lo, float hi) { return (v == 0 || std::isnormal(v)) && v >= lo - 0.01f && v <= hi + 0.01f; }

// ----------------------------------------------------------------- the car's steering, undelayed
//
// The game lets steering input build up slowly (it was made for keys and thumbs). While the mouse
// steers, the two rates that slow it down are raised on the player's car, so the wheels follow at
// once. Everything else stays the game's: the car's lock and how it shrinks with speed.

constexpr float kRate = 1000000.0f, kBikeRate = 1000.0f; // deg/s; a bike's front wheel still swings, just quickly
struct Car { void* vehicle; char* physics; bool four, bike, patched; float add, sub, base, rate; } car{};
View view[2]{}; // first person, third person
Engage taking{};
Limits limits{};
Slip slip{};
Bike bike{};
float sent, shape = 1;

bool Owned(void* vehicle, char*& p)
{
    char head[0x110];
    p = Get<char*>(vehicle, veh::physics);
    return Read(p, head, sizeof head) && Get<void*>(head, phys::ownerA) == vehicle && Get<void*>(head, phys::ownerB) == vehicle;
}

void Restore(void* vehicle)
{
    if (!car.patched) return;
    char* p;
    if (vehicle == car.vehicle && Owned(vehicle, p) && p == car.physics) { // only our own values, only on the same car
        if (Get<float>(p, phys::addRate) == car.rate) Set(p, phys::addRate, car.add);
        if (Get<float>(p, phys::subRate) == car.rate) Set(p, phys::subRate, car.sub);
    }
    car.patched = false;
}

void Look(void* vehicle)
{
    char* p; char b[0x40]; uint32_t wheels = 0;
    car = {}; car.vehicle = vehicle;
    sent = 0; shape = 1; limits = {}; slip = {}; bike = {};
    if (!Owned(vehicle, p) || !Read(p + phys::wheels, &wheels, 4) || !Read(p + phys::lock, b, sizeof b)) {
        Log("vehicle %p: physics not recognized, sending plain input", vehicle);
        return;
    }
    auto f = [&](size_t at) { return Get<float>(b, at - phys::lock); };
    float lock = f(phys::lock), add = f(phys::addRate), sub = f(phys::subRate);
    car.physics = p;
    float base = Get<float>(p, phys::wheelbase);
    limits = {f(0xC60), f(0xC64), f(0xC68), f(0xC70), f(0xC78)};
    car.base = base >= 1.5f && base <= 8 ? base : 2.7f;
    bool sane = lock >= 5 && lock <= 120 && add > 0 && add < 100000 && sub > 0 && sub < 100000 && Get<uint8_t>(b, phys::squared - phys::lock) <= 1;
    car.four = sane && wheels == 4; car.bike = sane && wheels == 2;
    car.rate = car.four ? kRate : kBikeRate;
    Log("vehicle %p: %u wheels, lock %.1f deg, turn rates %.0f/%.0f, squared %d, curves %d, wheelbase %.2f%s", vehicle, wheels, lock, add, sub, Get<uint8_t>(b, phys::squared - phys::lock), Get<uint8_t>(vehicle, 0xA41), base, car.four ? "" : car.bike ? " -> motorcycle" : " -> plain input");
    Log("  the game's own limits: from %.1f m/s, x%.2f at %.1f m/s, x%.2f at %.1f m/s", f(0xC60), f(0xC70), f(0xC64), f(0xC78), f(0xC68));
    float t[7], pid[3];
    if (car.bike && Read(p + phys::bikePid, pid, sizeof pid) && Read(p + phys::bikeTilt, t, sizeof t)) Log("  lean: control %.3f/%.3f/%.3f, speeds %.1f/%.1f/%.1f, at most %.1f deg", pid[0], pid[1], pid[2], t[0], t[1], t[2], t[3]);
}

void Undelay()
{
    if (!(car.four || car.bike) || car.patched) return;
    car.add = Get<float>(car.physics, phys::addRate); car.sub = Get<float>(car.physics, phys::subRate);
    if (car.bike && (car.add >= car.rate || car.sub >= car.rate)) return; // already quicker
    Set(car.physics, phys::addRate, car.rate); Set(car.physics, phys::subRate, car.rate);
    car.patched = true;
}

// ------------------------------------------------------------------------------ each vehicle tick

int KeyCode(int k) // EInputKey -> Windows
{
    switch (k) { case 3: return VK_MBUTTON; case 193: return VK_XBUTTON1; case 194: return VK_XBUTTON2; default: return k > 0 && k < 256 ? k : 0; }
}
bool Focused() { DWORD pid = 0; GetWindowThreadProcessId(GetForegroundWindow(), &pid); return pid == GetCurrentProcessId(); }

using Update_t = void (*)(void*);
Update_t original;
uint64_t freq, lastTick; bool held, wasDown; unsigned rows;
float lastLook, lastCar, yawRate, sinceSample; bool haveLast; unsigned lastCount;
float side = 1, agree; bool sideKnown; // does a heading grow to the right? Checked against the front wheels

// What a controller would have to send for a front wheel angle, in the game's own response.
float InputFor(float degrees, float speed)
{
    bool squares = Get<uint8_t>(car.physics, phys::squared) == 1;
    float full = Get<float>(car.physics, phys::lock) * (squares ? look_limit(&limits, fabsf(speed)) : 1);
    float want = lk_clamp(degrees / (full > 1 ? full : 1), -1, 1);
    if (!squares) return want;
    float got = -Get<float>(car.physics, phys::eased); // the game counts left as positive
    if (car.patched && fabsf(got) > 0.01f && fabsf(sent) > 0.01f && got * sent > 0) shape = lk_clamp(fabsf(sent) / sqrtf(fabsf(got)), 0.5f, 2.0f);
    float a = lk_clamp(sqrtf(fabsf(want)) * shape, 0, 1);
    return want < 0 ? -a : a;
}

void SaveViews()
{
    wchar_t f[1200]; _snwprintf(f, 1199, L"%ls\\view.txt", folder);
    if (FILE* o = _wfopen(f, L"w")) { for (auto& w : view) fprintf(o, "%d %.4f\n", w.known, w.gain); fclose(o); }
}
void LoadViews()
{
    wchar_t f[1200]; _snwprintf(f, 1199, L"%ls\\view.txt", folder);
    if (FILE* o = _wfopen(f, L"r")) { for (auto& w : view) { int k; float g; if (fscanf(o, "%d %f", &k, &g) == 2 && k == 1 && fabsf(g) > 0.3f && fabsf(g) < 3) { w.known = 1; w.gain = g; } } fclose(o); }
}

// ------------------------------------------------------------------------------------- the view
//
// Both cameras are asked to turn through their own input, so the game's limits and smoothing apply.
// They may update on another thread than the vehicle.

struct Back { std::atomic<bool> on{}; std::atomic<int> which{}; std::atomic<float> offset{}; std::atomic<uint64_t> at{}; } back;
std::atomic<float> yawInput[2]{};
using Third_t = void (*)(void*, float);
using First_t = char (*)(void*, float, float, float, float, float, char);
Third_t originalThird; First_t originalFirst;

float Bring(int which, float dt)
{
    if (!back.on || back.which != which || GetTickCount64() - back.at > 100 || !(dt > 0 && dt < 0.5f)) return 0;
    float offset = back.offset, ask = view_return(&view[which], dt, offset);
    back.offset = offset + ask * view[which].gain; // until the scripts say where it really is
    return ask;
}
void OnThird(void* c, float dt)
{
    float in = Get<float>(c, kThirdYawInput);
    if (!std::isfinite(in)) return originalThird(c, dt);
    float add = Bring(1, dt);
    yawInput[1] = yawInput[1] + in + add;
    if (add == 0) return originalThird(c, dt);
    Set(c, kThirdYawInput, in + add); originalThird(c, dt); Set(c, kThirdYawInput, in);
}
char OnFirst(void* c, float dt, float yaw, float pitch, float yawOutside, float pitchOutside, char last)
{
    if (std::isfinite(yaw)) { yaw += Bring(0, dt); yawInput[0] = yawInput[0] + yaw; }
    return originalFirst(c, dt, yaw, pitch, yawOutside, pitchOutside, last);
}

void Tick(void* v)
{
    LARGE_INTEGER q; QueryPerformanceCounter(&q);
    float dt = lastTick ? lk_clamp(float(double(q.QuadPart - lastTick) / freq), 0.0005f, 0.1f) : 0.016f;
    lastTick = q.QuadPart;
    if (v != car.vehicle) { Look(v); haveLast = false; }

    float turn = Get<float>(v, veh::turn);
    if (!Plausible(turn, -1, 1) || !Plausible(Get<float>(v, veh::accel), 0, 1) || !Plausible(Get<float>(v, veh::decel), 0, 1)) return;

    bool fresh = GetTickCount64() - feed.at.load() < 250;
    int flags = fresh ? feed.flags.load() : 0;
    int vk = KeyCode(feed.key.load());
    bool down = vk && (GetAsyncKeyState(vk) & 0x8000) && Focused();
    bool always = flags & kAlways;
    if (down && !wasDown && (flags & kMouse) && !always) held = true; // has to be pressed while driving
    if (!down || !(flags & kMouse) || always) held = false;
    wasDown = down;

    char* p;
    if ((car.four || car.bike) && (!Owned(v, p) || p != car.physics)) { car.patched = false; Look(v); }

    float look = side * feed.look.load(), heading = side * feed.heading.load(), speed = feed.speed.load(), carTurn = 0, lookTurn = 0;
    if (!fresh) haveLast = false;
    // The scripts' news may come less often than this runs, so turns are taken between two of them.
    unsigned count = feed.count.load(); bool news = count != lastCount; lastCount = count; sinceSample += dt;
    if (haveLast && news) { carTurn = lk_wrap(heading - lastCar); lookTurn = lk_wrap(look - lastLook); }
    bool cut = fabsf(lookTurn) > 25 || fabsf(carTurn) > 25;
    if (!haveLast || cut) yawRate = 0;
    else if (news) yawRate += (carTurn / sinceSample - yawRate) * (1 - expf(-sinceSample / 0.03f));
    float sampleTime = sinceSample;
    if (news) { lastLook = look; lastCar = heading; sinceSample = 0; haveLast = fresh; }

    int which = feed.view.load() ? 1 : 0;
    float input = 0;
    if (news) { input = yawInput[which].exchange(0); yawInput[!which] = 0; }

    // A sign of life every 10 s, so a log always shows which part is missing.
    static float quiet, seen; static unsigned ticks, news0, lines; static bool pressed;
    quiet += dt; ticks++; seen += fabsf(input); pressed |= down;
    if (quiet > 10 && lines < 6) { Log("%.0f updates/s from the scripts, %.0f/s from the game; speed %.1f m/s, may steer %d, always %d, button %s, looked around %.0f deg, slip %.1f deg/g, bike %.2f, aim %.2f, view %d %s", (count - news0) / quiet, ticks / quiet, speed, flags & kMouse, always, pressed ? "used" : "not used", seen, slip.slip, bike.strength, feed.aim.load(), which, view[which].known ? "measured" : "not measured"); quiet = seen = 0; ticks = 0; news0 = count; pressed = false; lines++; }

    if (car.four && !sideKnown && speed > 4 && !cut) {
        float wheels = -Get<float>(car.physics, phys::angle);
        if (fabsf(wheels) > 1.5f) agree += wheels > 0 ? carTurn : -carTurn;
        if (fabsf(agree) > 25) { sideKnown = true; Log("directions %s", agree > 0 ? "agree with the wheels" : "are mirrored, corrected"); if (agree < 0) { side = -side; haveLast = false; view[0] = view[1] = {}; } }
    }

    if (car.four && news && haveLast && !cut) slip_learn(&slip, sampleTime, -Get<float>(car.physics, phys::angle), yawRate, speed, car.base);
    if (car.bike && news && haveLast && !cut) bike_learn(&bike, sampleTime, turn != 0 ? turn : sent, yawRate, speed);

    if (fresh && news && !cut) {
        bool was = view[which].known;
        view_learn(&view[which], sampleTime, input, lookTurn, carTurn, which ? 0.f : 1.f);
        if (view[which].known && !was) { Log("view %d measured: turns %.2f degrees per degree asked", which, view[which].gain); SaveViews(); }
    }

    // A and D always win, and backing up is theirs too.
    bool keys = turn != 0 || speed < -0.5f, steer = held && !keys;
    float aside = lk_wrap(look - heading);
    if (always) {
        steer = engage(&taking, dt, (flags & kMouse) && !down && !keys && speed > 1, down, aside, which ? 2.f : 0.5f);
        if (taking.back && !back.on) Log("view %d is %.0f deg aside, bringing it back", which, aside);
        if (!taking.back && back.on && steer) Log("back ahead after %.2f s", taking.t);
        bool bring = taking.back && taking.t < 1.5f && haveLast; // after that the player does it
        if (bring) { back.which = which; if (news || !back.on) back.offset = aside; back.at = GetTickCount64(); }
        back.on = bring;
    } else { taking = {}; back.on = false; }
    status = steer ? 1 : 0;
    if (!steer) { Restore(v); sent = 0; return; }

    float angle = 0, out;
    if (car.four) { angle = look_steer(look, heading, yawRate, speed, car.base, slip.slip > 0 ? slip.slip : 10, feed.sens.load(), feed.aim.load()); out = InputFor(angle, speed); }
    else out = bike_steer(look, heading, yawRate, speed, bike.strength, feed.sens.load(), feed.aim.load());
    Undelay();
    Set(v, veh::turn, sent = out);

    // A record of real driving, to compare the feel with.
    static float since; static FILE* csv; since += dt;
    if (recording && since > 0.05f && rows < 40000) {
        since = 0;
        if (!csv) { wchar_t f[1200]; _snwprintf(f, 1199, L"%ls\\drive-log.csv", folder); csv = _wfopen(f, L"w"); if (csv) fputs("ms,view,speed,view_input,look,heading,yaw_rate,wanted_deg,angle_deg,sent,always,slip,bike,lean_deg,aim\n", csv); }
        if (csv) { fprintf(csv, "%llu,%d,%.1f,%.3f,%.2f,%.2f,%.1f,%.2f,%.2f,%.3f,%d,%.1f,%.2f,%.1f,%.2f\n", (unsigned long long)GetTickCount64(), feed.view.load(), speed, input, look, heading, yawRate, angle, car.four || car.bike ? -Get<float>(car.physics, phys::angle) : 0.f, out, always, slip.slip, bike.strength, car.bike ? Get<float>(car.physics, phys::bikeLean) * DEG : 0.f, feed.aim.load()); if (++rows % 40 == 0) fflush(csv); }
    }
}

void OnUpdate(void* v)
{
    original(v);
    if (!v) return;
    if (v == feed.vehicle.load()) Tick(v);
    else if (v == car.vehicle) { held = false; status = 0; Restore(v); car = {}; haveLast = false; taking = {}; back.on = false; if (view[0].known || view[1].known) SaveViews(); }
}

// ----------------------------------------------------------------------------------- the scripts

void FeedNative(RED4ext::IScriptable*, RED4ext::CStackFrame* f, int32_t* out, const RED4ext::rtti::IType*)
{
    RED4ext::WeakHandle<RED4ext::IScriptable> vehicle; int32_t flags = 0, key = 0, view = 0; float speed = 0, sens = 1, aim = 1, lx = 0, ly = 1, cx = 0, cy = 1;
    RED4ext::GetParameter(f, &vehicle); RED4ext::GetParameter(f, &flags); RED4ext::GetParameter(f, &speed);
    RED4ext::GetParameter(f, &key); RED4ext::GetParameter(f, &sens); RED4ext::GetParameter(f, &aim); RED4ext::GetParameter(f, &view);
    RED4ext::GetParameter(f, &lx); RED4ext::GetParameter(f, &ly); RED4ext::GetParameter(f, &cx); RED4ext::GetParameter(f, &cy);
    f->code++;
    feed.vehicle = vehicle.instance; feed.flags = flags; feed.speed = speed; feed.key = key; feed.view = view;
    feed.sens = lk_clamp(sens, 0.01f, 1); feed.aim = std::isfinite(aim) ? lk_clamp(aim, 0.05f, 3) : 1;
    feed.look = atan2f(lx, ly) * DEG; feed.heading = atan2f(cx, cy) * DEG; // from north, right positive
    feed.at = GetTickCount64(); feed.count++;
    if (!vehicle.instance) status = 0;
    if (out) *out = status.load();
}

void RegisterTypes() {}
void PostRegisterTypes()
{
    auto* rtti = RED4ext::CRTTISystem::Get();
    auto* fn = RED4ext::CGlobalFunction::Create<int32_t*>("MouseDrive_Feed", "MouseDrive_Feed", &FeedNative);
    if (!fn) { Log("could not create the script function"); return; }
    bool ok = fn->SetReturnType("Int32");
    const char* params[][2] = {{"whandle:vehicleBaseObject", "vehicle"}, {"Int32", "flags"}, {"Float", "speed"}, {"Int32", "key"}, {"Float", "sensitivity"}, {"Float", "aim"}, {"Int32", "view"}, {"Float", "lookX"}, {"Float", "lookY"}, {"Float", "carX"}, {"Float", "carY"}};
    for (auto& p : params) ok = fn->AddParam(p[0], p[1]) && ok;
    rtti->RegisterFunction(fn);
    Log("script function registered%s", ok ? "" : " WITH PROBLEMS");
}
} // namespace

RED4EXT_C_EXPORT bool RED4EXT_CALL Main(RED4ext::v1::PluginHandle handle, RED4ext::v1::EMainReason reason, const RED4ext::v1::Sdk* sdk)
{
    if (reason != RED4ext::v1::EMainReason::Load) return true;
    LARGE_INTEGER q; QueryPerformanceFrequency(&q); freq = q.QuadPart;
    GetModuleFileNameW((HMODULE)handle, folder, 1023); if (wchar_t* s = wcsrchr(folder, L'\\')) *s = 0;
    wchar_t f[1200]; _snwprintf(f, 1199, L"%ls\\MouseDrive.log", folder); logFile = _wfopen(f, L"w");
    Log("MouseDrive 1.0");

    _snwprintf(f, 1199, L"%ls\\record.txt", folder);
    recording = GetFileAttributesW(f) != INVALID_FILE_ATTRIBUTES;
    if (recording) Log("recording drives to drive-log.csv");
    LoadViews();
    auto* rtti = RED4ext::CRTTISystem::Get();
    rtti->AddRegisterCallback(RegisterTypes);
    rtti->AddPostRegisterCallback(PostRegisterTypes);

    void* target = (void*)RED4ext::UniversalRelocBase::Resolve(kUpdateInput);
    bool a = sdk->hooking->Attach(handle, target, (void*)&OnUpdate, (void**)&original);
    bool t = sdk->hooking->Attach(handle, (void*)RED4ext::UniversalRelocBase::Resolve(kThirdPerson), (void*)&OnThird, (void**)&originalThird);
    bool o = sdk->hooking->Attach(handle, (void*)RED4ext::UniversalRelocBase::Resolve(kFirstPerson), (void*)&OnFirst, (void**)&originalFirst);
    Log("steering hook %s, third-person view %s, first-person view %s", a ? "ok" : "FAILED", t ? "ok" : "FAILED", o ? "ok" : "FAILED");
    return true;
}

RED4EXT_C_EXPORT void RED4EXT_CALL Query(RED4ext::v1::PluginInfo* info)
{
    info->name = L"MouseDrive"; info->author = L"Daniel";
    info->version = RED4EXT_V1_SEMVER(1, 0, 0);
    info->runtime = RED4EXT_V1_FILEVER(3, 0, 88, 46235); // the memory layout is known for this one only
    info->sdk = RED4EXT_V1_SDK_VERSION_CURRENT;
}
RED4EXT_C_EXPORT uint32_t RED4EXT_CALL Supports() { return RED4EXT_API_VERSION_1; }
