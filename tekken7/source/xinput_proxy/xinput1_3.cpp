#include <Windows.h>

typedef void (*InitASIFn)();

static HMODULE g_realXInput = nullptr;
static FARPROC g_procs[8] = {};

static void EnsureRealXInput() {
    if (g_realXInput) return;
    wchar_t sysPath[MAX_PATH];
    GetSystemDirectoryW(sysPath, MAX_PATH);
    lstrcatW(sysPath, L"\\xinput1_3.dll");
    g_realXInput = LoadLibraryW(sysPath);
    if (g_realXInput) {
        g_procs[0] = GetProcAddress(g_realXInput, "XInputEnable");
        g_procs[1] = GetProcAddress(g_realXInput, "XInputGetBatteryInformation");
        g_procs[2] = GetProcAddress(g_realXInput, "XInputGetCapabilities");
        g_procs[3] = GetProcAddress(g_realXInput, "XInputGetDSoundAudioDeviceGuids");
        g_procs[4] = GetProcAddress(g_realXInput, "XInputGetKeystroke");
        g_procs[5] = GetProcAddress(g_realXInput, "XInputGetState");
        g_procs[6] = GetProcAddress(g_realXInput, "XInputSetState");
    }
}

static DWORD WINAPI LoadT7HookThread(LPVOID) {
    HMODULE hMod = LoadLibraryW(L"T7Hook.asi");
    if (hMod) {
        InitASIFn init = reinterpret_cast<InitASIFn>(GetProcAddress(hMod, "InitializeASI"));
        if (init) init();
    }
    return 0;
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hModule);
        EnsureRealXInput();
        HANDLE h = CreateThread(nullptr, 0, LoadT7HookThread, nullptr, 0, nullptr);
        if (h) CloseHandle(h);
    }
    return TRUE;
}

extern "C" {
void WINAPI Proxy_XInputEnable(BOOL enable) {
    EnsureRealXInput();
    if (g_procs[0]) reinterpret_cast<void(WINAPI*)(BOOL)>(g_procs[0])(enable);
}
DWORD WINAPI Proxy_XInputGetBatteryInformation(DWORD dwUserIndex, BYTE devType, void* pBatteryInformation) {
    EnsureRealXInput();
    return g_procs[1] ? reinterpret_cast<DWORD(WINAPI*)(DWORD, BYTE, void*)>(g_procs[1])(dwUserIndex, devType, pBatteryInformation) : 1167;
}
DWORD WINAPI Proxy_XInputGetCapabilities(DWORD dwUserIndex, DWORD dwFlags, void* pCapabilities) {
    EnsureRealXInput();
    return g_procs[2] ? reinterpret_cast<DWORD(WINAPI*)(DWORD, DWORD, void*)>(g_procs[2])(dwUserIndex, dwFlags, pCapabilities) : 1167;
}
DWORD WINAPI Proxy_XInputGetDSoundAudioDeviceGuids(DWORD dwUserIndex, void* pDSoundRenderGuid, void* pDSoundCaptureGuid) {
    EnsureRealXInput();
    return g_procs[3] ? reinterpret_cast<DWORD(WINAPI*)(DWORD, void*, void*)>(g_procs[3])(dwUserIndex, pDSoundRenderGuid, pDSoundCaptureGuid) : 1167;
}
DWORD WINAPI Proxy_XInputGetKeystroke(DWORD dwUserIndex, DWORD dwReserved, void* pKeystroke) {
    EnsureRealXInput();
    return g_procs[4] ? reinterpret_cast<DWORD(WINAPI*)(DWORD, DWORD, void*)>(g_procs[4])(dwUserIndex, dwReserved, pKeystroke) : 1167;
}
DWORD WINAPI Proxy_XInputGetState(DWORD dwUserIndex, void* pState) {
    EnsureRealXInput();
    return g_procs[5] ? reinterpret_cast<DWORD(WINAPI*)(DWORD, void*)>(g_procs[5])(dwUserIndex, pState) : 1167;
}
DWORD WINAPI Proxy_XInputSetState(DWORD dwUserIndex, void* pVibration) {
    EnsureRealXInput();
    return g_procs[6] ? reinterpret_cast<DWORD(WINAPI*)(DWORD, void*)>(g_procs[6])(dwUserIndex, pVibration) : 1167;
}
}
