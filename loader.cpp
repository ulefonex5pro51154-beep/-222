// loader.cpp — manual map injector for cs2
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <cstdio>
#include <cstring>

DWORD GetPid(const wchar_t* name){
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W pe{ sizeof(pe) };
    while(Process32NextW(s, &pe))
        if(!wcscmp(pe.szExeFile, name)){ CloseHandle(s); return pe.th32ProcessID; }
    CloseHandle(s); return 0;
}

bool ManualMap(HANDLE hProc, const char* dllPath){
    HANDLE hFile = CreateFileA(dllPath, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if(hFile == INVALID_HANDLE_VALUE) return false;
    DWORD size = GetFileSize(hFile, nullptr);
    BYTE* buf = (BYTE*)VirtualAlloc(nullptr, size, MEM_COMMIT|MEM_RESERVE, PAGE_READWRITE);
    DWORD read = 0;
    ReadFile(hFile, buf, size, &read, nullptr);
    CloseHandle(hFile);

    auto* dos = (IMAGE_DOS_HEADER*)buf;
    auto* nt  = (IMAGE_NT_HEADERS*)(buf + dos->e_lfanew);
    DWORD imgSize = nt->OptionalHeader.SizeOfImage;

    LPVOID remote = VirtualAllocEx(hProc, nullptr, imgSize, MEM_COMMIT|MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if(!remote){ VirtualFree(buf,0,MEM_RELEASE); return false; }

    WriteProcessMemory(hProc, remote, buf, nt->OptionalHeader.SizeOfHeaders, nullptr);

    auto* sec = IMAGE_FIRST_SECTION(nt);
    for(int i = 0; i < nt->FileHeader.NumberOfSections; i++, sec++){
        if(sec->SizeOfRawData)
            WriteProcessMemory(hProc,
                (BYTE*)remote + sec->VirtualAddress,
                buf + sec->PointerToRawData,
                sec->SizeOfRawData, nullptr);
    }

    auto& impDir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if(impDir.VirtualAddress){
        auto* imp = (IMAGE_IMPORT_DESCRIPTOR*)(buf + impDir.VirtualAddress);
        for(; imp->Name; imp++){
            const char* modName = (const char*)(buf + imp->Name);
            HMODULE hMod = LoadLibraryA(modName);
            if(!hMod) continue;
            auto* thunk = (IMAGE_THUNK_DATA*)(buf + imp->FirstThunk);
            auto* orig  = (IMAGE_THUNK_DATA*)(buf + imp->OriginalFirstThunk);
            for(; thunk->u1.AddressOfData; thunk++, orig++){
                const char* fn = nullptr;
                if(orig->u1.AddressOfData & IMAGE_ORDINAL_FLAG64)
                    fn = (const char*)IMAGE_ORDINAL(orig->u1.AddressOfData);
                else
                    fn = ((IMAGE_IMPORT_BY_NAME*)(buf + orig->u1.AddressOfData))->Name;
                FARPROC addr = GetProcAddress(hMod, fn);
                if(addr)
                    WriteProcessMemory(hProc, (BYTE*)remote + ((BYTE*)thunk - buf),
                                       &addr, sizeof(addr), nullptr);
            }
        }
    }

    auto& relDir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];
    if(relDir.VirtualAddress){
        uintptr_t delta = (uintptr_t)remote - nt->OptionalHeader.ImageBase;
        if(delta){
            auto* rel = (IMAGE_BASE_RELOCATION*)(buf + relDir.VirtualAddress);
            while(rel->SizeOfBlock){
                DWORD cnt = (rel->SizeOfBlock - sizeof(IMAGE_BASE_RELOCATION)) / 2;
                WORD* items = (WORD*)(rel + 1);
                for(DWORD i = 0; i < cnt; i++){
                    if((items[i] >> 12) == IMAGE_REL_BASED_DIR64){
                        uintptr_t addr = (uintptr_t)remote + rel->VirtualAddress + (items[i] & 0xFFF);
                        uintptr_t val = 0;
                        ReadProcessMemory(hProc, (LPVOID)addr, &val, sizeof(val), nullptr);
                        val += delta;
                        WriteProcessMemory(hProc, (LPVOID)addr, &val, sizeof(val), nullptr);
                    }
                }
                rel = (IMAGE_BASE_RELOCATION*)((BYTE*)rel + rel->SizeOfBlock);
            }
        }
    }

    auto& tlsDir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_TLS];
    if(tlsDir.VirtualAddress){
        auto* tls = (IMAGE_TLS_DIRECTORY*)(buf + tlsDir.VirtualAddress);
        auto* cb  = (PIMAGE_TLS_CALLBACK*)tls->AddressOfCallBacks;
        if(cb){
            while(*cb){
                DWORD64 fn = (DWORD64)((BYTE*)remote + ((BYTE*)*cb - buf));
                CreateRemoteThread(hProc, nullptr, 0,
                    (LPTHREAD_START_ROUTINE)fn, (LPVOID)remote, 0, nullptr);
                cb++;
            }
        }
    }

    DWORD64 entry = (DWORD64)((BYTE*)remote + nt->OptionalHeader.AddressOfEntryPoint);
    HANDLE hThread = CreateRemoteThread(hProc, nullptr, 0,
        (LPTHREAD_START_ROUTINE)entry, (LPVOID)remote, 0, nullptr);
    if(!hThread){ VirtualFree(buf,0,MEM_RELEASE); return false; }
    WaitForSingleObject(hThread, 3000);
    CloseHandle(hThread);
    VirtualFree(buf, 0, MEM_RELEASE);
    return true;
}

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int){
    DWORD pid = GetPid(L"cs2.exe");
    if(!pid){ MessageBoxW(0, L"cs2.exe не найден", L"loader", 0); return 1; }

    HANDLE hProc = OpenProcess(PROCESS_ALL_ACCESS, FALSE, pid);
    if(!hProc){ MessageBoxW(0, L"OpenProcess failed", L"loader", 0); return 1; }

    char path[MAX_PATH];
    GetModuleFileNameA(nullptr, path, MAX_PATH);
    char* p = strrchr(path, '\\');
    if(p) *(p+1) = 0;
    strcat_s(path, MAX_PATH, "cheat.dll");

    if(!ManualMap(hProc, path)){
        MessageBoxW(0, L"ManualMap failed", L"loader", 0);
        CloseHandle(hProc);
        return 1;
    }
    CloseHandle(hProc);
    MessageBoxW(0, L"cheat.dll injected", L"loader", 0);
    return 0;
}
