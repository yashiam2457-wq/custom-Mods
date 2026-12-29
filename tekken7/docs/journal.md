# Engineering Journal — TEKKEN 7 (`tekken7`)

- Engine: `unreal` (UE4, DX11)
- Install Dir: `<TEKKEN 7 Install Dir>`
- Executable: `<TEKKEN 7 Install Dir>\TekkenGame\Binaries\Win64\TekkenGame-Win64-Shipping.exe`

## Verified Discoveries

### Initial Onboarding & Tool Inspection
- Game directory contains `TekkenGame\Binaries\Win64\TekkenGame-Win64-Shipping.exe` and `TekkenGame\Content\Paks\~mods`.
- Extracted user-provided tools to `assets/tekken7/tools/`:
  - `T7Hook-master`: C++ VS solution (`T7Hook.sln`) with DX11 ImGui overlay, MinHook, UE4 wrappers, Free Camera, Game Speed control, HUD Toggle, Character Swap, Player Scale.
  - `TekkenMovesetExtractor-master` & `TekkenMovesetExtractor-archiving`: Python GUI/CLI moveset & animation extractor/editor using `pywin32` + `Addresses.py` memory offsets.

### Binary RVA & Pattern Analysis (`2021-10-19`, `SizeOfImage=0x3E22000`)
- `T7Hook.asi` from `T7Hook.zip` failed on this binary because `ValidateGameVersion()` checked hardcoded RVA `0x142782218` (`L"Tekken 7"`), which is at `0x2780208` (`-0x2010` shifted) in this executable.
- Verified RVAs in `TekkenGame-Win64-Shipping.exe`:
  - `SetGameSpeed`: `0x6FDBE0` -> `GameSpeed` var `0x34DBF1C`
  - `SetP1`: `0x3CBE60`, `SetP2`: `0x3CBE70`, `SetID`: `0x75A940`
  - `DoUpdateCamera`: `0x16A56C0` (vtable refs at `0x278D4A0`, `0x2CF0E88`), `UpdateViewTarget`: `0x16A0C70`
  - `HUD1`: `0x2DA8E0`, `GWorld` candidate: `0x37A8548`
- Ported `T7Hook-master` to CMake + MinGW-w64 (`adapters/tekken7/t7hook/`), replaced hardcoded Steam/version checks with dynamic pattern + `.rdata` vtable scanning, added **Tekken 8–style Photo Mode** (`F2`) and **Moveset Studio** ImGui tab, built `T7Hook.asi`, and deployed alongside `dinput8.dll` + `T7Hook.ini` to `TekkenGame\Binaries\Win64\`.
- Verified live player structs (`P1=0x7FF66A0D71D0`, `P2=0x7FF66A0DA840`, stride `0x3670`) and play-move sequence (`+0x1D4 = 99999`, `+0xDA0 = (uintptr_t)Move*`, `+0x350 = moveId`).
- Verified Tekken 7 winpose naming convention: `[char]_w0x` (winner) and `[char]_w0x_y` (paired 2nd-character/opponent animation). Excluded false-positives (`Kz_Wing*`, `DM_Wall*`).
