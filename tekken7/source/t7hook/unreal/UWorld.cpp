#include "UWorld.h"
#include "..\utils\addr.h"
#include <Windows.h>

static bool IsReadablePtr(uintptr_t addr, size_t sz)
{
    if (addr < 0x10000) return false;
    MEMORY_BASIC_INFORMATION mbi{};
    if (!VirtualQuery(reinterpret_cast<LPCVOID>(addr), &mbi, sizeof(mbi))) return false;
    if (mbi.State != MEM_COMMIT || (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return false;
    return (addr + sz) <= (reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize);
}

UWorld* GetWorld()
{
    static const int64 candidates[] = { 0x1437962A8, 0x143797BF8, 0x1437A8548, 0x14379C7A0, 0x1437991A0, 0x143795BA0 };
    for (int64 cand : candidates)
    {
        uintptr_t ptrAddr = static_cast<uintptr_t>(_addr(cand));
        if (!IsReadablePtr(ptrAddr, sizeof(uintptr_t))) continue;
        UWorld* world = *reinterpret_cast<UWorld**>(ptrAddr);
        if (!world || !IsReadablePtr(reinterpret_cast<uintptr_t>(world) + 0x30, sizeof(uintptr_t))) continue;
        ULevel* lvl = world->PersistentLevel;
        if (!lvl || !IsReadablePtr(reinterpret_cast<uintptr_t>(lvl) + 0xA0, 16)) continue;
        if (lvl->ActorsForGC.Count > 0 && lvl->ActorsForGC.Count < 200000)
            return world;
    }
    return nullptr;
}
