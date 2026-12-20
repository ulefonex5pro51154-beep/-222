// main.cpp — internal DLL, no ImGui, GDI menu + external overlay
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <cmath>
#include <cstdio>

struct Vec3 { float x, y, z; };
struct Matrix { float m[4][4]; };

uintptr_t g_client = 0;
bool g_rage = false;
bool g_legit = true;
bool g_esp = true;
bool g_bhop = true;
bool g_running = true;

// offsets (заглушки)
namespace off {
    constexpr uintptr_t EntityList   = 0x1A2C9E0;
    constexpr uintptr_t LocalPlayer  = 0x1A37C40;
    constexpr uintptr_t ViewMatrix   = 0x1A6F2B0;
    constexpr uintptr_t ViewAngles   = 0x1A37C68;
    constexpr uintptr_t AimPunch     = 0x1A37C80;
    constexpr uintptr_t Health       = 0x344;
    constexpr uintptr_t Team         = 0x3E4;
    constexpr uintptr_t Origin       = 0x3D8;
    constexpr uintptr_t Flags        = 0x3F8;
    constexpr uintptr_t Dormant      = 0xED;
}

template<class T> T RPM(uintptr_t a){ T v{}; ReadProcessMemory(g_proc,(LPCVOID)a,&v,sizeof(T),nullptr); return v; }
template<class T> void WPM(uintptr_t a, T v){ WriteProcessMemory(g_proc,(LPVOID)a,&v,sizeof(T),nullptr); }

// поскольку это внутренняя DLL, можно читать напрямую, но оставим универсально
HANDLE g_proc = nullptr;

// GDI overlay и меню
HWND g_overlay = nullptr;
HWND g_menu = nullptr;
HWND hRage, hLegit, hEsp, hBhop, hSmooth;

// ================= ESP =================
void DrawEsp(HDC dc, int W, int H){
    if(!g_esp || !g_client) return;
    Matrix vm = RPM<Matrix>(g_client + off::ViewMatrix);
    uintptr_t list = RPM<uintptr_t>(g_client + off::EntityList);
    if(!list) return;

    HPEN boxPen = CreatePen(PS_SOLID, 2, RGB(255,60,60));
    HPEN hpPen  = CreatePen(PS_SOLID, 2, RGB(0,255,0));
    HBRUSH nullBr = (HBRUSH)GetStockObject(NULL_BRUSH);
    SelectObject(dc, nullBr);

    for(int i = 1; i < 65; i++){
        uintptr_t e = RPM<uintptr_t>(list + i*8);
        if(!e) continue;
        if(RPM<bool>(e + off::Dormant)) continue;
        int hp = RPM<int>(e + off::Health);
        if(hp <= 0 || hp > 100) continue;
        Vec3 p = RPM<Vec3>(e + off::Origin);
        float cw = vm.m[3][0]*p.x + vm.m[3][1]*p.y + vm.m[3][2]*p.z + vm.m[3][3];
        if(cw < 0.01f) continue;
        float cx = vm.m[0][0]*p.x + vm.m[0][1]*p.y + vm.m[0][2]*p.z + vm.m[0][3];
        float cy = vm.m[1][0]*p.x + vm.m[1][1]*p.y + vm.m[1][2]*p.z + vm.m[1][3];
        float sx = (W*0.5f)*(1.f + cx/cw);
        float sy = (H*0.5f)*(1.f - cy/cw);
        float h = 140.f / cw * 100.f;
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

// ================= AIM =================
void AimTick(){
    if(!(g_rage || g_legit)) return;
    uintptr_t local = RPM<uintptr_t>(g_client + off::LocalPlayer);
    if(!local) return;
    int myTeam = RPM<int>(local + off::Team);
    Vec3 myPos = RPM<Vec3>(local + off::Origin);
    uintptr_t list = RPM<uintptr_t>(g_client + off::EntityList);
    if(!list) return;

    float bestD = 1e9f; Vec3 best{}; bool found = false;
    for(int i = 1; i < 65; i++){
        uintptr_t e = RPM<uintptr_t>(list + i*8);
        if(!e) continue;
        if(RPM<bool>(e + off::Dormant)) continue;
        int hp = RPM<int>(e + off::Health);
        if(hp <= 0 || hp > 100) continue;
        if(RPM<int>(e + off::Team) == myTeam) continue;
        Vec3 ep = RPM<Vec3>(e + off::Origin);
        float dx=ep.x-myPos.x, dy=ep.y-myPos.y, dz=ep.z-myPos.z;
        float d = sqrtf(dx*dx+dy*dy+dz*dz);
        if(d < bestD){ bestD = d; best = ep; found = true; }
    }
    if(!found) return;

    float dx=best.x-myPos.x, dy=best.y-myPos.y, dz=best.z+64.f-myPos.z;
    float yaw = atan2f(dy,dx)*57.2958f;
    float pitch = -atan2f(dz, sqrtf(dx*dx+dy*dy))*57.2958f;

    Vec3 ang = RPM<Vec3>(g_client + off::ViewAngles);
    Vec3 punch = RPM<Vec3>(g_client + off::AimPunch);
    float sx = 10.f;
    ang.x += ((pitch - punch.x*2.f) - ang.x) / sx;
    ang.y += ((yaw   - punch.y*2.f) - ang.y) / sx;
    ang.z = 0.f;
    WPM<Vec3>(g_client + off::ViewAngles, ang);

    if(g_rage){
        mouse_event(MOUSEEVENTF_LEFTDOWN,0,0,0,0);
        Sleep(8);
        mouse_event(MOUSEEVENTF_LEFTUP,0,0,0,0);
    }
}

void BhopTick(){
    if(!g_bhop) return;
    uintptr_t local = RPM<uintptr_t>(g_client + off::LocalPlayer);
    if(!local) return;
    int flags = RPM<int>(local + off::Flags);
    if(flags & 1){
        keybd_event(VK_SPACE,0,0,0);
        keybd_event(VK_SPACE,0,KEYEVENTF_KEYUP,0);
    }
}

// ================= OVERLAY =================
LRESULT CALLBACK OvProc(HWND h, UINT m, WPARAM w, LPARAM l){
    if(m == WM_DESTROY) return 0;
    return DefWindowProcW(h,m,w,l);
}

DWORD WINAPI OverlayThread(LPVOID){
    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = OvProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"Cs2Ov";
    RegisterClassExW(&wc);

    int W = GetSystemMetrics(SM_CXSCREEN);
    int H = GetSystemMetrics(SM_CYSCREEN);
    g_overlay = CreateWindowExW(WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_TOPMOST|WS_EX_TOOLWINDOW,
        L"Cs2Ov", L"", WS_POPUP, 0,0,W,H, nullptr, nullptr, wc.hInstance, nullptr);
    SetLayeredWindowAttributes(g_overlay, RGB(0,0,0), 0, LWA_COLORKEY);
    ShowWindow(g_overlay, SW_SHOW);

    MSG msg;
    while(g_running){
        while(PeekMessageW(&msg,g_overlay,0,0,PM_REMOVE)){
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        HDC dc = GetDC(g_overlay);
        RECT rc{0,0,W,H};
        HBRUSH black = CreateSolidBrush(RGB(0,0,0));
        FillRect(dc,&rc,black);
        DeleteObject(black);
        DrawEsp(dc, W, H);
        ReleaseDC(g_overlay, dc);
        Sleep(16);
    }
    DestroyWindow(g_overlay);
    return 0;
}

// ================= INIT =================
DWORD WINAPI MainThread(LPVOID){
    while(!g_client) g_client = (uintptr_t)GetModuleHandleA("client.dll");
    g_proc = GetCurrentProcess();

    CreateThread(nullptr,0,OverlayThread,nullptr,0,nullptr);

    while(g_running){
        if(GetAsyncKeyState(VK_F1) & 1) g_rage = !g_rage;
        if(GetAsyncKeyState(VK_F2) & 1) g_legit = !g_legit;
        AimTick();
        BhopTick();
        Sleep(5);
    }
    return 0;
}

BOOL APIENTRY DllMain(HMODULE h, DWORD reason, LPVOID){
    if(reason == DLL_PROCESS_ATTACH){
        DisableThreadLibraryCalls(h);
        CreateThread(nullptr,0,MainThread,nullptr,0,nullptr);
    }
    return TRUE;
}
