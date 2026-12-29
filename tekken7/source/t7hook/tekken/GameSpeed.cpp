#include "GameSpeed.h"
#include "..\plugin\Menu.h"
#include "..\tekken\MovesetStudio.h"
#include "..\utils\addr.h"

void SetGameSpeed(int value)
{
	int* pGameSpeed = reinterpret_cast<int*>(_addr(0x1434DBF1C));
	if (!TheMenu->m_bT7HookEnabled)
	{
		*pGameSpeed = value;
		return;
	}

	// Only apply slow-mo & end-frame freeze during F5 / Winpose sequences (never during fight-move Test Runs!)
	if (TheMovesetStudio->winpose_locked_until_f6)
	{
		*pGameSpeed = 1; // Safe freeze on last frame until F6 / Reset
		return;
	}
	if (TheMovesetStudio->winpose_preview_active && TheMovesetStudio->winpose_use_slowmo)
	{
		int sp = TheMovesetStudio->winpose_slowmo_speed;
		if (sp < 15) sp = 15;
		if (sp > 100) sp = 100;
		*pGameSpeed = sp;
		return;
	}

	*pGameSpeed = value;
}
