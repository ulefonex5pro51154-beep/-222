// main.cpp — internal cs2 cheat (ImGui menu + ESP + rage/legit)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <cmath>
#include "imgui/imgui.h"
#include "imgui/backends/imgui_impl_dx11.h"
#include "imgui/backends/imgui_impl_win32.h"
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")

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

uintptr_t g_client = 0;

// ================= MENU STATE =================
bool  g_rage = false;
bool  g_legit = true;
bool  g_esp = true;
bool  g_bhop = true;
bool  g_menuOpen = true;
float g_smooth = 10.f;
int   g_fov = 90;

// ================= HOOKS =================
typedef HRESULT(__stdcall* PresentFn)(IDXGISwapChain*, UINT, UINT);
PresentFn oPresent = nullptr;
ID3D11Device* g_dev = nullptr;
ID3D11DeviceContext* g_ctx = nullptr;
ID3D11RenderTargetView* g_rtv = nullptr;
WNDPROC oWndProc = nullptr;
HWND g_hwnd = nullptr;
int g_W = 1920, g_H = 1080;

LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l){
    if(m == WM_KEYDOWN && w == VK_DELETE) g_menuOpen = !g_menuOpen;
    if(g_menuOpen){
        ImGui_ImplWin32_WndProcHandler(h, m, w, l);
        if(m == WM_MOUSEMOVE || m == WM_LBUTTONDOWN || m == WM_LBUTTONUP)
            return true;
    }
    return CallWindowProc(oWndProc, h, m, w, l);
}

// ================= AIM / ESP =================
void DrawEsp(){
    if(!g_esp) return;
    Matrix vm = *(Matrix*)(g_client + off::ViewMatrix);
    uintptr_t list = *(uintptr_t*)(g_client + off::EntityList);
    if(!list) return;

    auto dl = ImGui::GetBackgroundDrawList();
    for(int i = 1; i < 65; i++){
        uintptr_t e = *(uintptr_t*)(list + i*8);
        if(!e) continue;
        if(*(bool*)(e + off::Dormant)) continue;
        int hp = *(int*)(e + off::Health);
        if(hp <= 0 || hp > 100) continue;
        Vec3 p = *(Vec3*)(e + off::Origin);

        float cw = vm.m[3][0]*p.x + vm.m[3][1]*p.y + vm.m[3][2]*p.z + vm.m[3][3];
        if(cw < 0.01f) continue;
        float cx = vm.m[0][0]*p.x + vm.m[0][1]*p.y + vm.m[0][2]*p.z + vm.m[0][3];
        float cy = vm.m[1][0]*p.x + vm.m[1][1]*p.y + vm.m[1][2]*p.z + vm.m[1][3];
        float sx = (g_W*0.5f)*(1.f + cx/cw);
        float sy = (g_H*0.5f)*(1.f - cy/cw);
        float h = 140.f / cw * 100.f;
        float w = h / 2.5f;

        dl->AddRect({sx-w*0.5f, sy-h}, {sx+w*0.5f, sy}, IM_COL32(255,60,60,255), 0, 0, 1.5f);
        float f = (float)hp/100.f;
        dl->AddRectFilled({sx-w*0.5f-6, sy-h}, {sx-w*0.5f-3, sy-h+h*(1.f-f)}, IM_COL32(0,255,0,255));
    }
}

void AimTick(){
    if(!(g_rage || (g_legit && (GetAsyncKeyState(VK_SHIFT) & 0x8000)))) return;
    uintptr_t local = *(uintptr_t*)(g_client + off::LocalPlayer);
    if(!local) return;
    int myTeam = *(int*)(local + off::Team);
    Vec3 myPos = *(Vec3*)(local + off::Origin);
    uintptr_t list = *(uintptr_t*)(g_client + off::EntityList);
    if(!list) return;

    float bestD = 1e9f; Vec3 best{}; bool found = false;
    for(int i = 1; i < 65; i++){
        uintptr_t e = *(uintptr_t*)(list + i*8);
        if(!e) continue;
        if(*(bool*)(e + off::Dormant)) continue;
        int hp = *(int*)(e + off::Health);
        if(hp <= 0 || hp > 100) continue;
        if(*(int*)(e + off::Team) == myTeam) continue;
        Vec3 ep = *(Vec3*)(e + off::Origin);
        float dx=ep.x-myPos.x, dy=ep.y-myPos.y, dz=ep.z-myPos.z;
        float d = sqrtf(dx*dx+dy*dy+dz*dz);
        if(d < bestD){ bestD = d; best = ep; found = true; }
    }
    if(!found) return;

    float dx=best.x-myPos.x, dy=best.y-myPos.y, dz=best.z+64.f-myPos.z;
    float yaw = atan2f(dy,dx)*57.2958f;
    float pitch = -atan2f(dz, sqrtf(dx*dx+dy*dy))*57.2958f;

    Vec3 ang = *(Vec3*)(g_client + off::ViewAngles);
    Vec3 punch = *(Vec3*)(g_client + off::AimPunch);
    float sx = g_smooth <= 1.f ? 1.f : g_smooth;
    ang.x += ((pitch - punch.x*2.f) - ang.x) / sx;
    ang.y += ((yaw   - punch.y*2.f) - ang.y) / sx;
    ang.z = 0.f;
    *(Vec3*)(g_client + off::ViewAngles) = ang;

    if(g_rage){
        mouse_event(MOUSEEVENTF_LEFTDOWN,0,0,0,0);
        Sleep(8);
        mouse_event(MOUSEEVENTF_LEFTUP,0,0,0,0);
    }
}

void BhopTick(){
    if(!g_bhop) return;
    uintptr_t local = *(uintptr_t*)(g_client + off::LocalPlayer);
    if(!local) return;
    int flags = *(int*)(local + off::Flags);
    if(flags & 1){
        keybd_event(VK_SPACE,0,0,0);
        keybd_event(VK_SPACE,0,KEYEVENTF_KEYUP,0);
    }
}

// ================= PRESENT =================
HRESULT __stdcall hkPresent(IDXGISwapChain* sc, UINT sync, UINT flags){
    if(!g_rtv){
        ID3D11Texture2D* bb = nullptr;
        sc->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&bb);
        g_dev->CreateRenderTargetView(bb, nullptr, &g_rtv);
        bb->Release();
        DXGI_SWAP_CHAIN_DESC sd; sc->GetDesc(&sd);
        g_hwnd = sd.OutputWindow;
        g_W = sd.BufferDesc.Width; g_H = sd.BufferDesc.Height;
        oWndProc = (WNDPROC)SetWindowLongPtr(g_hwnd, GWLP_WNDPROC, (LONG_PTR)WndProc);

        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        ImGui::StyleColorsDark();
        ImGui_ImplWin32_Init(g_hwnd);
        ImGui_ImplDX11_Init(g_dev, g_ctx);
    }

    g_ctx->OMSetRenderTargets(1, &g_rtv, nullptr);
    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();

    if(g_client){
        DrawEsp();
        AimTick();
        BhopTick();
    }

    if(g_menuOpen){
        ImGui::SetNextWindowSize({320, 280}, ImGuiCond_FirstUseEver);
        ImGui::Begin("cs2cheat", &g_menuOpen);
        ImGui::Checkbox("Rage aimbot", &g_rage);
        ImGui::Checkbox("Legit aimbot (Shift)", &g_legit);
        ImGui::Checkbox("ESP / WH", &g_esp);
        ImGui::Checkbox("Bhop", &g_bhop);
        ImGui::SliderFloat("Smooth", &g_smooth, 1.f, 30.f);
        ImGui::SliderInt("FOV", &g_fov, 1, 180);
        ImGui::Text("client.dll: %p", (void*)g_client);
        ImGui::End();
    }

    ImGui::Render();
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    return oPresent(sc, sync, flags);
}

// ================= INIT =================
DWORD WINAPI MainThread(LPVOID){
    while(!g_client) g_client = (uintptr_t)GetModuleHandleA("client.dll");
    Sleep(500);

    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 1;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = GetDesktopWindow();
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    ID3D11Device* d = nullptr;
    ID3D11DeviceContext* c = nullptr;
    D3D_FEATURE_LEVEL fl;
    D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
        nullptr, 0, D3D11_SDK_VERSION, &d, &fl, &c);

    IDXGIDevice* dxgiDev = nullptr;
    d->QueryInterface(__uuidof(IDXGIDevice), (void**)&dxgiDev);
    IDXGIAdapter* adapter = nullptr;
    dxgiDev->GetAdapter(&adapter);
    IDXGIFactory* factory = nullptr;
    adapter->GetParent(__uuidof(IDXGIFactory), (void**)&factory);
    IDXGISwapChain* s = nullptr;
    factory->CreateSwapChain(d, &sd, &s);
    factory->Release(); adapter->Release(); dxgiDev->Release();

    g_dev = d; g_ctx = c;
    auto vt = *(void***)s;
    oPresent = (PresentFn)vt[8];
    DWORD oldProt;
    VirtualProtect(&vt[8], sizeof(void*), PAGE_EXECUTE_READWRITE, &oldProt);
    vt[8] = (void*)hkPresent;
    VirtualProtect(&vt[8], sizeof(void*), oldProt, &oldProt);
    s->Release(); d->Release(); c->Release();
    return 0;
}

BOOL APIENTRY DllMain(HMODULE h, DWORD reason, LPVOID){
    if(reason == DLL_PROCESS_ATTACH){
        DisableThreadLibraryCalls(h);
        CreateThread(nullptr, 0, MainThread, nullptr, 0, nullptr);
    }
    return TRUE;
}
