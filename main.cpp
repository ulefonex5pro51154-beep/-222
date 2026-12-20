// main.cpp — external cs2 cheat: GDI overlay + WinAPI menu (Delete)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <commctrl.h>
#include <cmath>
#include <cstdio>
#pragma comment(lib, "comctl32.lib")

// ================= OFFSETS =================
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

struct Vec3 { float x, y, z; };
struct Matrix { float m[4][4]; };

// ================= STATE =================
HANDLE  g_proc = nullptr;
DWORD   g_pid  = 0;
uintptr_t g_client = 0;

bool  g_rage = false;
bool  g_legit = true;
bool  g_esp = true;
bool  g_bhop = true;
bool  g_showMenu = false;
bool  g_running = true;

float g_smooth = 10.f;
float g_fov = 90.f;

HWND g_menu = nullptr;
HWND g_overlay = nullptr;

HWND hRage, hLegit, hEsp, hBhop, hSmooth, hFov, hStatus;

// ================= MEMORY =================
template<class T> T RPM(uintptr_t a){ T v{}; ReadProcessMemory(g_proc,(LPCVOID)a,&v,sizeof(T),nullptr); return v; }
template<class T> bool WPM(uintptr_t a, T v){ return WriteProcessMemory(g_proc,(LPVOID)a,&v,sizeof(T),nullptr) != 0; }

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

uintptr_t FindModBase(DWORD pid, const wchar_t* name){
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE|TH32CS_SNAPMODULE32, pid);
    if(s == INVALID_HANDLE_VALUE) return 0;
    MODULEENTRY32W me{sizeof(me)};
    uintptr_t base = 0;
    if(Module32FirstW(s,&me)) do {
        if(!_wcsicmp(me.szModule, name)){ base = (uintptr_t)me.modBaseAddr; break; }
    } while(Module32NextW(s,&me));
    CloseHandle(s);
    return base;
}

// ================= W2S / ESP =================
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
    if(!g_esp) return;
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
        float sx, sy;
        if(!WorldToScreen(p, vm, W, H, sx, sy)) continue;

        float cw = vm.m[3][0]*p.x + vm.m[3][1]*p.y + vm.m[3][2]*p.z + vm.m[3][3];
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
    float sx = g_smooth <= 1.f ? 1.f : g_smooth;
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
    if(m == WM_DESTROY){ return 0; }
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
        if(g_proc && g_client) DrawEsp(dc,W,H);
        ReleaseDC(g_overlay,dc);
        Sleep(16);
    }
    DestroyWindow(g_overlay);
    return 0;
}

// ================= MENU =================
void ReadMenuState(){
    g_rage  = SendMessageW(hRage,  BM_GETCHECK, 0, 0) == BST_CHECKED;
    g_legit = SendMessageW(hLegit, BM_GETCHECK, 0, 0) == BST_CHECKED;
    g_esp   = SendMessageW(hEsp,   BM_GETCHECK, 0, 0) == BST_CHECKED;
    g_bhop  = SendMessageW(hBhop,  BM_GETCHECK, 0, 0) == BST_CHECKED;

    wchar_t buf[32];
    GetWindowTextW(hSmooth, buf, 32);
    g_smooth = (float)_wtof(buf);
    if(g_smooth < 1.f) g_smooth = 1.f;

    GetWindowTextW(hFov, buf, 32);
    g_fov = (float)_wtof(buf);
}

LRESULT CALLBACK MenuProc(HWND h, UINT m, WPARAM w, LPARAM l){
    if(m == WM_COMMAND){
        ReadMenuState();
        return 0;
    }
    if(m == WM_CLOSE){
        ShowWindow(h, SW_HIDE);
        g_showMenu = false;
        return 0;
    }
    return DefWindowProcW(h,m,w,l);
}

DWORD WINAPI MenuThread(LPVOID){
    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = MenuProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"Cs2Menu";
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW+1);
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    RegisterClassExW(&wc);

    g_menu = CreateWindowExW(0, L"Cs2Menu", L"cs2cheat menu",
        WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_VISIBLE,
        100, 100, 300, 320, nullptr, nullptr, wc.hInstance, nullptr);

    int y = 10;
    auto makeCheck = [&](const wchar_t* text, bool state, HWND& out){
        out = CreateWindowW(L"BUTTON", text,
            WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,
            15, y, 250, 24, g_menu, nullptr, wc.hInstance, nullptr);
        SendMessageW(out, BM_SETCHECK, state ? BST_CHECKED : BST_UNCHECKED, 0);
        y += 28;
    };
    makeCheck(L"Rage aimbot (снап + авто-выстрел)", g_rage,  hRage);
    makeCheck(L"Legit aimbot (Shift)",              g_legit, hLegit);
    makeCheck(L"ESP / WH (боксы + HP)",             g_esp,   hEsp);
    makeCheck(L"Bhop",                              g_bhop,  hBhop);

    y += 8;
    CreateWindowW(L"STATIC", L"Smooth (1 = снап):", WS_CHILD|WS_VISIBLE,
        15, y, 150, 20, g_menu, nullptr, wc.hInstance, nullptr);
    hSmooth = CreateWindowW(L"EDIT", L"10", WS_CHILD|WS_VISIBLE|WS_BORDER,
        170, y, 70, 22, g_menu, nullptr, wc.hInstance, nullptr);
    y += 30;

    CreateWindowW(L"STATIC", L"FOV:", WS_CHILD|WS_VISIBLE,
        15, y, 150, 20, g_menu, nullptr, wc.hInstance, nullptr);
    hFov = CreateWindowW(L"EDIT", L"90", WS_CHILD|WS_VISIBLE|WS_BORDER,
        170, y, 70, 22, g_menu, nullptr, wc.hInstance, nullptr);
    y += 40;

    hStatus = CreateWindowW(L"STATIC", L"CS2: searching...", WS_CHILD|WS_VISIBLE,
        15, y, 250, 20, g_menu, nullptr, wc.hInstance, nullptr);

    ShowWindow(g_menu, SW_HIDE);

    MSG msg;
    while(g_running){
        while(PeekMessageW(&msg,g_menu,0,0,PM_REMOVE)){
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if(GetAsyncKeyState(VK_DELETE) & 1){
            g_showMenu = !g_showMenu;
            ShowWindow(g_menu, g_showMenu ? SW_SHOW : SW_HIDE);
        }
        if(hStatus){
            wchar_t st[64];
            swprintf(st, 64, L"CS2 PID: %lu  base: %llX", g_pid, (unsigned long long)g_client);
            SetWindowTextW(hStatus, st);
        }
        Sleep(50);
    }
    return 0;
}

// ================= CHEAT THREAD =================
DWORD WINAPI CheatThread(LPVOID){
    while(g_running){
        if(!g_proc || !g_client){
            g_pid = FindCs2();
            if(g_pid){
                g_proc = OpenProcess(PROCESS_ALL_ACCESS, FALSE, g_pid);
                g_client = FindModBase(g_pid, L"client.dll");
            }
            Sleep(1000);
            continue;
        }
        if(g_rage || g_legit) AimTick();
        BhopTick();
        Sleep(5);
    }
    return 0;
}

// ================= WINMAIN =================
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int){
    g_pid = FindCs2();
    if(!g_pid){
        MessageBoxW(0, L"Запусти CS2 перед читом!", L"cs2cheat", 0);
        return 1;
    }
    g_proc = OpenProcess(PROCESS_ALL_ACCESS, FALSE, g_pid);
    g_client = FindModBase(g_pid, L"client.dll");

    CreateThread(nullptr,0,OverlayThread,nullptr,0,nullptr);
    CreateThread(nullptr,0,MenuThread,nullptr,0,nullptr);
    CreateThread(nullptr,0,CheatThread,nullptr,0,nullptr);

    while(g_running){
        if(GetAsyncKeyState(VK_F2) & 1) g_running = false;
        Sleep(50);
    }
    if(g_proc) CloseHandle(g_proc);
    return 0;
}
