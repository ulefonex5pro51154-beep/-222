// main.cpp — external cs2 cheat with GDI overlay (WH/ESP + rage + legit)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <cmath>
#include <cstdio>

// ================= OFFSETS (обновить под патч) =================
namespace off {
    constexpr uintptr_t EntityList   = 0x1A1B8C0;
    constexpr uintptr_t LocalPlayer  = 0x1A6B4A0;
    constexpr uintptr_t ViewMatrix   = 0x1A8F1E0;
    constexpr uintptr_t ViewAngles   = 0x1A6B4C8;
    constexpr uintptr_t AimPunch     = 0x1A6B4E0;
    constexpr uintptr_t Health       = 0x344;
    constexpr uintptr_t Team         = 0x3E4;
    constexpr uintptr_t Origin       = 0x3D8;
    constexpr uintptr_t Flags        = 0x3F8;
    constexpr uintptr_t Dormant      = 0xED;
}

struct Vec3 { float x, y, z; };
struct Matrix { float m[4][4]; };

HANDLE  g_proc = nullptr;
DWORD   g_pid  = 0;
uintptr_t g_base = 0;
bool g_rage = true;
bool g_legit = false;
bool g_bhop = true;
bool g_esp = true;
bool g_running = true;

template<class T> T RPM(uintptr_t a){ T v{}; ReadProcessMemory(g_proc,(LPCVOID)a,&v,sizeof(T),nullptr); return v; }
template<class T> void WPM(uintptr_t a, T v){ WriteProcessMemory(g_proc,(LPVOID)a,&v,sizeof(T),nullptr); }

DWORD FindCs2(){
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
    if(s == INVALID_HANDLE_VALUE) return 0;
    PROCESSENTRY32W pe{sizeof(pe)};
    DWORD pid = 0;
    if(Process32FirstW(s,&pe)) do {
        if(!wcscmp(pe.szExeFile, L"cs2.exe")){ pid = pe.th32ProcessID; break; }
    } while(Process32NextW(s,&pe));
    CloseHandle(s);
    return pid;
}

uintptr_t FindClientBase(DWORD pid){
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE|TH32CS_SNAPMODULE32, pid);
    if(s == INVALID_HANDLE_VALUE) return 0;
    MODULEENTRY32W me{sizeof(me)};
    uintptr_t base = 0;
    if(Module32FirstW(s,&me)) do {
        if(!_wcsicmp(me.szModule, L"client.dll")){ base = (uintptr_t)me.modBaseAddr; break; }
    } while(Module32NextW(s,&me));
    CloseHandle(s);
    return base;
}

bool WorldToScreen(const Vec3& p, const Matrix& m, int W, int H, float& sx, float& sy){
    float cw = m.m[3][0]*p.x + m.m[3][1]*p.y + m.m[3][2]*p.z + m.m[3][3];
    if(cw < 0.01f) return false;
    float cx = m.m[0][0]*p.x + m.m[0][1]*p.y + m.m[0][2]*p.z + m.m[0][3];
    float cy = m.m[1][0]*p.x + m.m[1][1]*p.y + m.m[1][2]*p.z + m.m[1][3];
    sx = (W*0.5f)*(1.f + cx/cw);
    sy = (H*0.5f)*(1.f - cy/cw);
    return true;
}

void DrawEsp(HDC dc, int W, int H){
    Matrix vm = RPM<Matrix>(g_base + off::ViewMatrix);
    uintptr_t list = RPM<uintptr_t>(g_base + off::EntityList);
    if(!list) return;

    HPEN boxPen = CreatePen(PS_SOLID, 2, RGB(255,60,60));
    HPEN hpPen  = CreatePen(PS_SOLID, 2, RGB(0,255,0));
    HBRUSH nullBr = (HBRUSH)GetStockObject(NULL_BRUSH);
    SelectObject(dc, nullBr);

    for(int i = 1; i < 65; i++){
        uintptr_t e = RPM<uintptr_t>(list + i*8);
        if(!e) continue;
        bool dormant = RPM<bool>(e + off::Dormant);
        if(dormant) continue;
        int hp = RPM<int>(e + off::Health);
        if(hp <= 0 || hp > 100) continue;
        Vec3 p = RPM<Vec3>(e + off::Origin);
        float sx, sy;
        if(!WorldToScreen(p, vm, W, H, sx, sy)) continue;

        float h = 140.f / (vm.m[3][0]*p.x + vm.m[3][1]*p.y + vm.m[3][2]*p.z + vm.m[3][3]) * 100.f;
        float w = h / 2.5f;

        SelectObject(dc, boxPen);
        Rectangle(dc, (int)(sx-w*0.5f), (int)(sy-h), (int)(sx+w*0.5f), (int)sy);

        float f = (float)hp/100.f;
        SelectObject(dc, hpPen);
        Rectangle(dc, (int)(sx-w*0.5f-6), (int)(sy-h), (int)(sx-w*0.5f-3), (int)(sy-h+h*(1.f-f)));
    }

    DeleteObject(boxPen);
    DeleteObject(hpPen);
}

struct Target { Vec3 pos; float dist; bool found; };

Vec3 GetBonePos(uintptr_t e, int bone){
    Vec3 o = RPM<Vec3>(e + off::Origin);
    if(bone == 0) o.z += 64.f;
    else if(bone == 1) o.z += 40.f;
    return o;
}

Target FindTarget(int hitbox){
    Target best{{}, 1e9f, false};
    uintptr_t local = RPM<uintptr_t>(g_base + off::LocalPlayer);
    if(!local) return best;
    int myTeam = RPM<int>(local + off::Team);
    Vec3 myPos = RPM<Vec3>(local + off::Origin);
    uintptr_t list = RPM<uintptr_t>(g_base + off::EntityList);
    if(!list) return best;

    for(int i = 1; i < 65; i++){
        uintptr_t e = RPM<uintptr_t>(list + i*8);
        if(!e) continue;
        if(RPM<bool>(e + off::Dormant)) continue;
        int hp = RPM<int>(e + off::Health);
        if(hp <= 0 || hp > 100) continue;
        if(RPM<int>(e + off::Team) == myTeam) continue;
        Vec3 ep = GetBonePos(e, hitbox);
        float dx=ep.x-myPos.x, dy=ep.y-myPos.y, dz=ep.z-myPos.z;
        float d = sqrtf(dx*dx+dy*dy+dz*dz);
        if(d < best.dist) best = {ep, d, true};
    }
    return best;
}

void AimAt(const Target& t, float smooth, float rcs){
    uintptr_t local = RPM<uintptr_t>(g_base + off::LocalPlayer);
    if(!local) return;
    Vec3 myPos = RPM<Vec3>(local + off::Origin);
    float dx=t.pos.x-myPos.x, dy=t.pos.y-myPos.y, dz=t.pos.z-myPos.z;
    float yaw = atan2f(dy,dx)*57.2958f;
    float pitch = -atan2f(dz, sqrtf(dx*dx+dy*dy))*57.2958f;
    Vec3 ang = RPM<Vec3>(g_base + off::ViewAngles);
    if(rcs > 0.f){
        Vec3 punch = RPM<Vec3>(g_base + off::AimPunch);
        ang.x -= punch.x*rcs*2.f;
        ang.y -= punch.y*rcs*2.f;
    }
    if(smooth <= 1.f){ ang.x=pitch; ang.y=yaw; }
    else { ang.x += (pitch-ang.x)/smooth; ang.y += (yaw-ang.y)/smooth; }
    ang.z = 0.f;
    WPM<Vec3>(g_base + off::ViewAngles, ang);
}

void RageTick(){
    if(!g_rage) return;
    Target t = FindTarget(0);
    if(!t.found) return;
    AimAt(t, 1.0f, 1.0f);
    mouse_event(MOUSEEVENTF_LEFTDOWN,0,0,0,0);
    Sleep(8);
    mouse_event(MOUSEEVENTF_LEFTUP,0,0,0,0);
}

void LegitTick(){
    if(!g_legit) return;
    if(!(GetAsyncKeyState(VK_SHIFT) & 0x8000)) return;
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
        keybd_event(VK_SPACE,0,0,0);
        keybd_event(VK_SPACE,0,KEYEVENTF_KEYUP,0);
    }
}

// ================= OVERLAY WINDOW =================
HWND g_overlay = nullptr;

LRESULT CALLBACK OvWndProc(HWND h, UINT m, WPARAM w, LPARAM l){
    if(m == WM_DESTROY){ PostQuitMessage(0); return 0; }
    return DefWindowProcW(h,m,w,l);
}

DWORD WINAPI OverlayThread(LPVOID){
    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = OvWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"Cs2Ov";
    wc.hCursor = nullptr;
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    RegisterClassExW(&wc);

    int W = GetSystemMetrics(SM_CXSCREEN);
    int H = GetSystemMetrics(SM_CYSCREEN);

    g_overlay = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        L"Cs2Ov", L"", WS_POPUP, 0, 0, W, H,
        nullptr, nullptr, wc.hInstance, nullptr);

    SetLayeredWindowAttributes(g_overlay, RGB(0,0,0), 0, LWA_COLORKEY);
    ShowWindow(g_overlay, SW_SHOW);

    MSG msg;
    while(g_running){
        while(PeekMessageW(&msg, g_overlay, 0, 0, PM_REMOVE)){
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        HDC dc = GetDC(g_overlay);
        RECT rc{0,0,W,H};
        HBRUSH black = CreateSolidBrush(RGB(0,0,0));
        FillRect(dc, &rc, black);
        DeleteObject(black);

        if(g_esp && g_proc && g_base) DrawEsp(dc, W, H);
        ReleaseDC(g_overlay, dc);
        Sleep(16);
    }
    DestroyWindow(g_overlay);
    return 0;
}

// ================= CHEAT THREAD =================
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
        if(GetAsyncKeyState(VK_F1) & 1){ g_rage = !g_rage; g_legit = !g_legit; }
        RageTick();
        LegitTick();
        BhopTick();
        Sleep(5);
    }
    return 0;
}

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int){
    g_pid = FindCs2();
    if(!g_pid){
        MessageBoxW(0, L"Запусти CS2!", L"cs2cheat", 0);
        return 1;
    }
    g_proc = OpenProcess(PROCESS_ALL_ACCESS, FALSE, g_pid);
    g_base = FindClientBase(g_pid);

    CreateThread(nullptr, 0, OverlayThread, nullptr, 0, nullptr);
    CreateThread(nullptr, 0, CheatThread, nullptr, 0, nullptr);

    while(g_running){
        if(GetAsyncKeyState(VK_F2) & 1) g_running = false;
        Sleep(50);
    }
    if(g_proc) CloseHandle(g_proc);
    return 0;
}
