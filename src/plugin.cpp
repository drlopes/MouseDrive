// MouseDrive 0.1 - RED4ext plugin for Cyberpunk 2077 2.5 (3.0.88.46235)
//
// Steers the player's vehicle with the mouse while a key is held. The scripts say when that is
// allowed (MouseDrive_Feed, about 20 times a second); if they stop saying so, everything goes
// back to normal by itself within half a second.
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
#include "steer.h"

namespace {
constexpr uint32_t kUpdateInput = 501486464u; // vehicle::BaseObject::UpdateVehicleCameraInput
namespace veh  { constexpr size_t accel = 0x264, decel = 0x268, forward = 0x270, turn = 0x278, physics = 0x2D0; }
namespace phys { constexpr size_t ownerA = 0x60, ownerB = 0x108, angle = 0xF4, eased = 0xF8, wheels = 0x5D0, lock = 0xC50, addRate = 0xC54, subRate = 0xC58, squared = 0xC5C; }

enum : int { kMouse = 1, kKeys = 2, kSmoothKeys = 4 };

struct Feed { std::atomic<void*> vehicle{}; std::atomic<int> flags{}, key{1}; std::atomic<float> speed{}, sens{1}, calm{1}; std::atomic<uint64_t> at{}; } feed;
std::atomic<int> counts{0};          // mouse movement not used yet
std::atomic<bool> grab{false};       // the mouse belongs to the wheel
std::atomic<int> status{0};
std::atomic<unsigned> rawEvents{0};
uintptr_t exeLo, exeHi;
FILE* logFile;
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

// ------------------------------------------------------------------ the car's direct steering mode

constexpr float kRate = 2000.0f; // deg/s: the easing is done in steer.h
struct Car { void* vehicle; char* physics; bool four, patched; float add, sub; uint8_t squared; } car{};
Steer steer{};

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
    // Only the values we wrote ourselves are put back, and only on the same car.
    if (vehicle == car.vehicle && Owned(vehicle, p) && p == car.physics) {
        if (Get<float>(p, phys::addRate) == kRate) Set(p, phys::addRate, car.add);
        if (Get<float>(p, phys::subRate) == kRate) Set(p, phys::subRate, car.sub);
        // The normal mode carries on from its own eased input, which stood still meanwhile.
        float now = Get<float>(p, phys::angle) / Get<float>(p, phys::lock);
        if (std::isfinite(now)) Set(p, phys::eased, st_clamp(now, -1, 1));
        if (Get<uint8_t>(p, phys::squared) == 0) Set(p, phys::squared, car.squared);
    }
    car.patched = false;
}

void Look(void* vehicle)
{
    char* p; char body[0x20]; uint32_t wheels = 0;
    car = {}; car.vehicle = vehicle;
    steer = {};
    if (!Owned(vehicle, p) || !Read(p + phys::wheels, &wheels, 4) || !Read(p + phys::lock, body, sizeof body)) {
        Log("vehicle %p: physics not recognized, using simple steering", vehicle);
        return;
    }
    float lock = Get<float>(body, 0), add = Get<float>(body, 4), sub = Get<float>(body, 8);
    uint8_t sq = Get<uint8_t>(body, 0xC);
    bool ok = lock >= 5 && lock <= 120 && add > 0 && add < 100000 && sub > 0 && sub < 100000 && sq <= 1;
    car.physics = p; car.add = add; car.sub = sub; car.squared = sq;
    car.four = ok && wheels == 4;
    Log("vehicle %p: %u wheels, lock %.1f, turn rates %.0f/%.0f, squared %d%s", vehicle, wheels, lock, add, sub, sq, car.four ? "" : " -> simple steering");
}

void Direct()
{
    if (!car.four || car.patched) return;
    car.add = Get<float>(car.physics, phys::addRate); car.sub = Get<float>(car.physics, phys::subRate); car.squared = Get<uint8_t>(car.physics, phys::squared);
    Set(car.physics, phys::addRate, kRate); Set(car.physics, phys::subRate, kRate); Set<uint8_t>(car.physics, phys::squared, 0);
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

void Tick(void* v)
{
    LARGE_INTEGER q; QueryPerformanceCounter(&q);
    float dt = lastTick ? float(double(q.QuadPart - lastTick) / freq) : 0.016f;
    lastTick = q.QuadPart;
    if (v != car.vehicle) Look(v);

    float turn = Get<float>(v, veh::turn);
    if (!Plausible(turn, -1, 1) || !Plausible(Get<float>(v, veh::accel), 0, 1) || !Plausible(Get<float>(v, veh::decel), 0, 1)) return;

    bool fresh = GetTickCount64() - feed.at.load() < 500;
    int flags = fresh ? feed.flags.load() : 0;
    int vk = KeyCode(feed.key.load());
    bool down = vk && (GetAsyncKeyState(vk) & 0x8000) && Focused();
    if (down && !wasDown && (flags & kMouse)) { held = true; counts = 0; } // has to be pressed while driving
    if (!down || !(flags & kMouse)) held = false;
    wasDown = down;
    grab = held;

    char* p; bool four = car.four;
    if (four && (!Owned(v, p) || p != car.physics)) { car.patched = false; Look(v); four = car.four; }

    SteerIn in{};
    in.dt = dt; in.counts = float(counts.exchange(0)); in.mouse = held; in.keys = (flags & kKeys) != 0;
    in.game_turn = turn; in.speed = fabsf(feed.speed.load()); in.car = four;
    if (four) { in.lock = Get<float>(car.physics, phys::lock); in.angle = -Get<float>(car.physics, phys::angle); /* the game counts left as positive */ if (!std::isfinite(in.angle) || in.lock < 5) in.car = 0; }
    SteerSettings set{feed.sens.load(), feed.calm.load(), (flags & kSmoothKeys) != 0};
    float out;
    if (steer_step(&steer, &in, &set, &out)) { Direct(); Set(v, veh::turn, out); }
    else Restore(v);
    status = (held ? 1 : 0) | (four ? 2 : 0);

    // A short record of real driving, to tune the feel with.
    static float since; static FILE* csv; since += dt;
    if (steer.on && since > 0.05f && rows < 40000) {
        since = 0;
        if (!csv) { wchar_t f[1200]; _snwprintf(f, 1199, L"%ls\\drive-log.csv", folder); csv = _wfopen(f, L"w"); if (csv) fputs("ms,mouse,counts,game_turn,speed,wheel,key,target_deg,angle_deg,gain,sent\n", csv); }
        if (csv) { fprintf(csv, "%llu,%d,%.0f,%.2f,%.1f,%.3f,%.3f,%.2f,%.2f,%.2f,%.3f\n", (unsigned long long)GetTickCount64(), held, in.counts, turn, in.speed, steer.smooth, steer.key, steer.target, in.angle, steer.gain, out); if (++rows % 40 == 0) fflush(csv); }
    }
}

void OnUpdate(void* v)
{
    original(v);
    if (!v) return;
    if (v == feed.vehicle.load()) Tick(v);
    else if (v == car.vehicle) { grab = held = false; status = 0; Restore(v); car = {}; steer = {}; }
}

// ------------------------------------------------------------------------------------- the mouse

using Raw_t = UINT(WINAPI*)(HRAWINPUT, UINT, LPVOID, PUINT, UINT);
using RawBuf_t = UINT(WINAPI*)(PRAWINPUT, PUINT, UINT);
Raw_t rawOriginal; RawBuf_t rawBufOriginal;

void Take(RAWINPUT* r)
{
    if (r->header.dwType != RIM_TYPEMOUSE || (r->data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE)) return;
    if (r->data.mouse.lLastX || r->data.mouse.lLastY) rawEvents++;
    if (!grab) return;
    counts += r->data.mouse.lLastX;
    r->data.mouse.lLastX = r->data.mouse.lLastY = 0; // the camera stays behind the car
}
bool FromGame(void* a) { return (uintptr_t)a >= exeLo && (uintptr_t)a < exeHi; } // overlays read the mouse too

UINT WINAPI OnRaw(HRAWINPUT h, UINT cmd, LPVOID data, PUINT size, UINT head)
{
    void* from = __builtin_return_address(0);
    UINT n = rawOriginal(h, cmd, data, size, head);
    if (data && cmd == RID_INPUT && n != (UINT)-1 && n >= sizeof(RAWINPUTHEADER) + sizeof(RAWMOUSE) && FromGame(from)) Take((RAWINPUT*)data);
    return n;
}
UINT WINAPI OnRawBuf(PRAWINPUT data, PUINT size, UINT head)
{
    void* from = __builtin_return_address(0);
    UINT n = rawBufOriginal(data, size, head);
    if (data && n != (UINT)-1 && FromGame(from)) { RAWINPUT* r = data; for (UINT i = 0; i < n; i++) { Take(r); r = (RAWINPUT*)(((uintptr_t)r + r->header.dwSize + 7) & ~(uintptr_t)7); } }
    return n;
}

// ----------------------------------------------------------------------------------- the scripts

void FeedNative(RED4ext::IScriptable*, RED4ext::CStackFrame* f, int32_t* out, const RED4ext::rtti::IType*)
{
    RED4ext::WeakHandle<RED4ext::IScriptable> vehicle; int32_t flags = 0, key = 0; float speed = 0, sens = 1, calm = 1;
    RED4ext::GetParameter(f, &vehicle); RED4ext::GetParameter(f, &flags); RED4ext::GetParameter(f, &speed);
    RED4ext::GetParameter(f, &key); RED4ext::GetParameter(f, &sens); RED4ext::GetParameter(f, &calm);
    f->code++;
    feed.vehicle = vehicle.instance; feed.flags = flags; feed.speed = speed; feed.key = key;
    feed.sens = st_clamp(sens, 0.05f, 10); feed.calm = st_clamp(calm, 0, 4); feed.at = GetTickCount64();
    if (!vehicle.instance) { grab = false; status = 0; }
    static int told; static unsigned calls;
    if (!told && vehicle.instance && ++calls > 600) { told = 1; Log("mouse movements seen by the game so far: %u", rawEvents.load()); }
    if (out) *out = status.load();
}

void RegisterTypes() {}
void PostRegisterTypes()
{
    auto* rtti = RED4ext::CRTTISystem::Get();
    auto* fn = RED4ext::CGlobalFunction::Create<int32_t*>("MouseDrive_Feed", "MouseDrive_Feed", &FeedNative);
    if (!fn) { Log("could not create the script function"); return; }
    bool ok = fn->SetReturnType("Int32");
    const char* params[][2] = {{"whandle:vehicleBaseObject", "vehicle"}, {"Int32", "flags"}, {"Float", "speed"}, {"Int32", "key"}, {"Float", "sensitivity"}, {"Float", "calm"}};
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
    Log("MouseDrive 0.1");

    auto* exe = (char*)GetModuleHandleW(nullptr); auto* nt = (IMAGE_NT_HEADERS*)(exe + ((IMAGE_DOS_HEADER*)exe)->e_lfanew);
    exeLo = (uintptr_t)exe; exeHi = exeLo + nt->OptionalHeader.SizeOfImage;

    auto* rtti = RED4ext::CRTTISystem::Get();
    rtti->AddRegisterCallback(RegisterTypes);
    rtti->AddPostRegisterCallback(PostRegisterTypes);

    void* target = (void*)RED4ext::UniversalRelocBase::Resolve(kUpdateInput);
    bool a = sdk->hooking->Attach(handle, target, (void*)&OnUpdate, (void**)&original);
    HMODULE user = GetModuleHandleW(L"user32.dll");
    bool b = sdk->hooking->Attach(handle, (void*)GetProcAddress(user, "GetRawInputData"), (void*)&OnRaw, (void**)&rawOriginal);
    bool c = sdk->hooking->Attach(handle, (void*)GetProcAddress(user, "GetRawInputBuffer"), (void*)&OnRawBuf, (void**)&rawBufOriginal);
    Log("steering hook %s, mouse hooks %s %s", a ? "ok" : "FAILED", b ? "ok" : "FAILED", c ? "ok" : "FAILED");
    return true;
}

RED4EXT_C_EXPORT void RED4EXT_CALL Query(RED4ext::v1::PluginInfo* info)
{
    info->name = L"MouseDrive"; info->author = L"Daniel";
    info->version = RED4EXT_V1_SEMVER(0, 1, 0);
    info->runtime = RED4EXT_V1_FILEVER(3, 0, 88, 46235); // the memory layout is known for this one only
    info->sdk = RED4EXT_V1_SDK_VERSION_CURRENT;
}
RED4EXT_C_EXPORT uint32_t RED4EXT_CALL Supports() { return RED4EXT_API_VERSION_1; }
