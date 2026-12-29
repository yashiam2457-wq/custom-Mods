#include "APlayerCameraManager.h"
#include "..\utils\addr.h"
#include "..\utils\Patterns.h"
#include <Windows.h>
#include <cstdint>

APlayerCameraManager* APlayerCameraManager_Static = nullptr;

static void* ResolveUpdateViewTarget()
{
	static void* fn = nullptr;
	if (!fn)
	{
		uint8_t* base = hook::txn::get_pattern<uint8_t>("4C 8B DC 55 49 8D AB 68 FC FF FF");
		for (int i = 0; i < 0x400; ++i)
		{
			if (base[i] == 0xE8)
			{
				int32_t rel = *reinterpret_cast<int32_t*>(base + i + 1);
				uintptr_t target = reinterpret_cast<uintptr_t>(base + i + 5 + rel);
				uintptr_t modBase = reinterpret_cast<uintptr_t>(GetModuleHandle(nullptr));
				uintptr_t rva = target - modBase;
				if (rva >= 0x1600000 && rva <= 0x1800000)
				{
					fn = reinterpret_cast<void*>(target);
					break;
				}
			}
		}
		if (!fn)
			fn = reinterpret_cast<void*>(_addr(0x1416A0C70));
	}
	return fn;
}

void APlayerCameraManager::UpdateViewTarget(FTViewTarget* OutVT)
{
	((void(__thiscall*)(APlayerCameraManager*, FTViewTarget*))ResolveUpdateViewTarget())(this, OutVT);
}

void APlayerCameraManager::DoUpdateCamera(float DeltaTime, bool unkBool)
{
	static void* pat = hook::txn::get_pattern("4C 8B DC 55 49 8D AB 68 FC FF FF");
	APlayerCameraManager_Static = this;
	((void(__thiscall*)(APlayerCameraManager*, float, bool))pat)(this, DeltaTime, unkBool);
}
