// loader.cpp — launches cs2cheat.exe with admin rights
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <cstdio>

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int){
    char path[MAX_PATH];
    GetModuleFileNameA(nullptr, path, MAX_PATH);
    char* p = strrchr(path, '\\');
    if(p) *(p+1) = 0;
    strcat_s(path, MAX_PATH, "cs2cheat.exe");

    SHELLEXECUTEINFOA sei{ sizeof(sei) };
    sei.lpVerb  = "runas";       // запрос прав администратора
    sei.lpFile  = path;
    sei.nShow   = SW_SHOWNORMAL;
    sei.fMask   = SEE_MASK_NOCLOSEPROCESS;

    if(!ShellExecuteExA(&sei)){
        MessageBoxW(0, L"Не удалось запустить cs2cheat.exe. Убедись, что файл лежит рядом с loader.exe.", L"loader", MB_ICONERROR);
        return 1;
    }
    return 0;
}
