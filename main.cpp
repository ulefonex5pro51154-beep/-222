// main.cpp — external cs2 cheat (rage + legit + bhop + skins)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <cmath>
#include <cstdio>

// ================= OFFSETS =================
namespace off {
    constexpr uintptr_t EntityList   = 0x1A1B8C0;
    constexpr uintptr_t LocalPlayer  = 0x1A6B4A0;
    constexpr uintptr_t ViewAngles   = 0x1A6B4C8;
    constexpr uintptr_t AimPunch     = 0x1A6B4E0;
    constexpr uintptr_t Health       = 0x344;
    constexpr uintptr_t Team         = 0x3E4;
    constexpr uintptr_t Origin       = 0x3D8;
    constexpr uintptr_t Flags        = 0x3F8;
    constexpr uintptr_t Velocity     = 0x3F0;
    constexpr uintptr_t ItemDefIdx   = 0x1BA;
    constexpr uintptr_t PaintKit     = 0x318;
    constexpr uintptr_t Seed         = 0x31C;
    constexpr uintptr_t Wear         = 0x320;
    constexpr uintptr_t Quality      = 0x1B4;
    constexpr uintptr_t ItemIDHigh   = 0x2C8;
    constexpr uintptr_t AccountID    = 0x2E0;
    constexpr uintptr_t CustomName   = 0x328;
}

struct Vec3 { float x, y, z; };

// ================= GLOBALS =================
HANDLE  g_proc = nullptr;
DWORD   g_pid  = 0;
uintptr_t g_base = 0;
bool g_rage = true;
bool g_legit = false;
bool g_bhop = true;
bool g_skins = false;
bool g_running = true;

// ================= MEMORY =================
template<class T>
T RPM(uintptr_t addr){
    T v{};
    ReadProcessMemory(g_proc, (LPCVOID)addr, &v, sizeof(T), nullptr);
    return v;
}

template<class T>
void WPM(uintptr_t addr, T v){
    WriteProcessMemory(g_proc, (LPVOID)addr, &v, sizeof(T), nullptr);
}

// ================= PROCESS =================
DWORD FindCs2(){
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if(snap == INVALID_HANDLE_VALUE) return 0;
    PROCESSENTRY32W pe{ sizeof(pe) };
    DWORD pid = 0;
    if(Process32FirstW(snap, &pe)){
        do {
            if(!wcscmp(pe.szExeFile, L"cs2.exe")){ pid = pe.th32ProcessID; break; }
        } while(Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return pid;
}

uintptr_t FindClientBase(DWORD pid){
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
    if(snap == INVALID_HANDLE_VALUE) return 0;
    MODULEENTRY32W me{ sizeof(me) };
    uintptr_t base = 0;
    if(Module32FirstW(snap, &me)){
        do {
            if(!_wcsicmp(me.szModule, L"client.dll")){ base = (uintptr_t)me.modBaseAddr; break; }
        } while(Module32NextW(snap, &me));
    }
    CloseHandle(snap);
    return base;
}

// ================= AIM =================
struct Target { Vec3 pos; float dist; bool found; };

Vec3 GetBonePos(uintptr_t e, int bone){
    Vec3 o = RPM<Vec3>(e + off::Origin);
    if(bone == 0) o.z += 64.f;
    else if(bone == 1) o.z += 40.f;
    return o;
}

Target FindTarget(int hitbox){
    Target best{ {}, 1e9f, false };
    uintptr_t local = RPM<uintptr_t>(g_base + off::LocalPlayer);
    if(!local) return best;

    int myTeam = RPM<int>(local + off::Team);
    Vec3 myPos = RPM<Vec3>(local + off::Origin);
    uintptr_t list = RPM<uintptr_t>(g_base + off::EntityList);
    if(!list) return best;

    for(int i = 1; i < 65; i++){
        uintptr_t e = RPM<uintptr_t>(list + i * 8);
        if(!e) continue;
        int hp = RPM<int>(e + off::Health);
        if(hp <= 0 || hp > 100) continue;
        if(RPM<int>(e + off::Team) == myTeam) continue;

        Vec3 ep = GetBonePos(e, hitbox);
        float dx = ep.x - myPos.x;
        float dy = ep.y - myPos.y;
        float dz = ep.z - myPos.z;
        float d = sqrtf(dx*dx + dy*dy + dz*dz);
        if(d < best.dist){ best = { ep, d, true }; }
    }
    return best;
}

void AimAt(const Target& t, float smooth, float rcs){
    uintptr_t local = RPM<uintptr_t>(g_base + off::LocalPlayer);
    if(!local) return;
    Vec3 myPos = RPM<Vec3>(local + off::Origin);

    float dx = t.pos.x - myPos.x;
    float dy = t.pos.y - myPos.y;
    float dz = t.pos.z - myPos.z;
    float yaw = atan2f(dy, dx) * 57.2958f;
    float pitch = -atan2f(dz, sqrtf(dx*dx + dy*dy)) * 57.2958f;

    Vec3 ang = RPM<Vec3>(g_base + off::ViewAngles);
    if(rcs > 0.f){
        Vec3 punch = RPM<Vec3>(g_base + off::AimPunch);
        ang.x -= punch.x * rcs * 2.f;
        ang.y -= punch.y * rcs * 2.f;
    }
    if(smooth <= 1.f){ ang.x = pitch; ang.y = yaw; }
    else { ang.x += (pitch - ang.x) / smooth; ang.y += (yaw - ang.y) / smooth; }
    ang.z = 0.f;
    WPM<Vec3>(g_base + off::ViewAngles, ang);
}

void RageTick(){
    if(!g_rage) return;
    Target t = FindTarget(0);
    if(!t.found) return;
    AimAt(t, 1.0f, 1.0f);
    mouse_event(MOUSEEVENTF_LEFTDOWN, 0, 0, 0, 0);
    Sleep(8);
    mouse_event(MOUSEEVENTF_LEFTUP, 0, 0, 0, 0);
}

void LegitTick(){
    if(!g_legit) return;
    if(!(GetAsyncKeyState(VK_XBUTTON2) & 0x8000)) return;
    Target t = FindTarget(1);
    if(!t.found) return;
    AimAt(t, 12.0f, 0.5f);
}

void BhopTick(){
    if(!g_bhop) return;
    uintptr_t local = RPM<uintptr_t>(g_base + off::LocalPlayer);
    if(!local) return;
    int flags = RPM<int>(local + off::Flags);
    if(flags & 1){
        keybd_event(VK_SPACE, 0, 0, 0);
        keybd_event(VK_SPACE, 0, KEYEVENTF_KEYUP, 0);
    }
}

void SkinTick(){
    if(!g_skins) return;
    uintptr_t list = RPM<uintptr_t>(g_base + off::EntityList);
    if(!list) return;
    for(int i = 1; i < 1024; i++){
        uintptr_t e = RPM<uintptr_t>(list + i * 8);
        if(!e) continue;
        int idx = RPM<int>(e + off::ItemDefIdx);
        if(idx <= 0 || idx > 1000) continue;
        WPM<int>(e + off::Quality, 4);
        WPM<int>(e + off::PaintKit, 180);
        WPM<int>(e + off::Seed, 1001);
        WPM<float>(e + off::Wear, 0.01f);
        WPM<int>(e + off::AccountID, 12345);
        WPM<int>(e + off::ItemIDHigh, -1);
    }
}

// ================= THREAD =================
DWORD WINAPI CheatThread(LPVOID){
    while(g_running){
        if(!g_proc || !g_base){
            g_pid = FindCs2();
            if(g_pid){
                g_proc = OpenProcess(PROCESS_ALL_ACCESS, FALSE, g_pid);
                g_base = FindClientBase(g_pid);
            }
            Sleep(1000);
            continue;
        }

        if(GetAsyncKeyState(VK_INSERT) & 1){
            g_rage = !g_rage;
            g_legit = !g_legit;
        }

        RageTick();
        LegitTick();
        BhopTick();
        SkinTick();
        Sleep(5);
    }
    return 0;
}

// ================= WINMAIN =================
int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int){
    g_pid = FindCs2();
    if(!g_pid){
        MessageBoxW(0, L"Запусти CS2 перед читом!", L"cs2cheat", 0);
        return 1;
    }

    g_proc = OpenProcess(PROCESS_ALL_ACCESS, FALSE, g_pid);
    g_base = FindClientBase(g_pid);

    CreateThread(nullptr, 0, CheatThread, nullptr, 0, nullptr);

    while(g_running){
        if(GetAsyncKeyState(VK_END) & 1) g_running = false;
        Sleep(50);
    }

    if(g_proc) CloseHandle(g_proc);
    return 0;
}
