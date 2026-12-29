// dllmain.cpp : Defines the entry point for the DLL application.
#include "pch.h"
#include <iostream>

#include "utils/addr.h"
#include "utils/MemoryMgr.h"
#include "utils/Trampoline.h"
#include "utils/Patterns.h"
#include "plugin/APlayerCameraManagerHooked.h"
#include "gui/dx11hook.h"
#include "gui/log.h"
#include "plugin/Settings.h"
#include "plugin/Menu.h"
#include "tekken/CharacterInfo.h"
#include "tekken/GameSpeed.h"
#include "gui/notifications.h"

using namespace Memory::VP;


void _hook_debug(const char* format, ...)
{
    printf(format);
}

void OnInitializeHook()
{
    if (SettingsMgr->bEnableConsoleWindow)
    {
        AllocConsole();
        freopen("CONIN$", "r", stdin);
        freopen("CONOUT$", "w", stdout);
        freopen("CONOUT$", "w", stderr);
    }
    Notifications->Init();

    eLog::Initialize();
    
    eLog::Message(__FUNCTION__, "INFO: T7Hook::Init()");
    

    Trampoline* tramp = Trampoline::MakeTrampoline(GetModuleHandle(nullptr));
    void* doUpdateCam = hook::txn::get_pattern("4C 8B DC 55 49 8D AB 68 FC FF FF");
    HMODULE hMod = GetModuleHandle(nullptr);
    PIMAGE_DOS_HEADER dos = (PIMAGE_DOS_HEADER)hMod;
    PIMAGE_NT_HEADERS nt = (PIMAGE_NT_HEADERS)((uintptr_t)hMod + dos->e_lfanew);
    PIMAGE_SECTION_HEADER sec = IMAGE_FIRST_SECTION(nt);
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec)
    {
        if (strncmp((const char*)sec->Name, ".rdata", 6) == 0)
        {
            uintptr_t start = (uintptr_t)hMod + sec->VirtualAddress;
            uintptr_t end = start + sec->Misc.VirtualSize - sizeof(uintptr_t);
            for (uintptr_t p = start; p <= end; p += sizeof(uintptr_t))
            {
                if (*(void**)p == doUpdateCam)
                {
                    Patch(p, &APlayerCameraManagerHooked::DoUpdateCameraHooked);
                    if (p - 0x38 >= start)
                    {
                        Patch(p - 0x38, &APlayerCameraManagerHooked::SetFOV);
                    }
                    eLog::Message(__FUNCTION__, "INFO: Patched camera vtable at 0x%llX", (unsigned long long)p);
                }
            }
        }
    }

   // InjectHook(hook::txn::get_pattern("48 89 54 24 10 4C 89 44 24 18 4C 89 4C 24 20 C3 48 8D 05"), tramp->Jump(_hook_debug), PATCH_JUMP);
    InjectHook(hook::txn::get_pattern("89 51 10 89 91 A4 C0 00 00 C3"), tramp->Jump(SetPlayer1Character), PATCH_JUMP);
    InjectHook(hook::txn::get_pattern("89 51 14 C3"), tramp->Jump(SetPlayer2Character), PATCH_JUMP);
    InjectHook(hook::txn::get_pattern("48 8B 81 60 15 00 00 89 91 DC 00 00 00"), tramp->Jump(&CharacterInfo::SetIDHooked), PATCH_JUMP);
    InjectHook(hook::txn::get_pattern("89 0D ? ? ? ? C3 CC CC CC CC CC CC CC CC CC 88 0D"), tramp->Jump(SetGameSpeed), PATCH_JUMP);

    HANDLE h = CreateThread(NULL, 0, reinterpret_cast<LPTHREAD_START_ROUTINE>(DX11Hook_Thread), 0, NULL, 0);
    if (!(h == nullptr)) CloseHandle(h);
  

    CreateThread(nullptr, 0, reinterpret_cast<LPTHREAD_START_ROUTINE>(Plugin_UpdateThread), nullptr, 0, nullptr);
}

bool ValidateGameVersion()
{
    if (!GetModuleHandleW(L"TekkenGame-Win64-Shipping.exe"))
        return false;

    auto pat = hook::pattern("4C 8B DC 55 49 8D AB 68 FC FF FF");
    if (pat.size() == 1)
        return true;

    MessageBoxA(0, "Invalid game version!\nRequired Tekken 7 patterns were not found in this executable.", "T7Hook", MB_ICONINFORMATION);
    return false;
}


extern "C"
{
    __declspec(dllexport) void InitializeASI()
    {
        if (ValidateGameVersion())
          OnInitializeHook();
    }
}
