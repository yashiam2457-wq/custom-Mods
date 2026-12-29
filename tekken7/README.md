# T7Hook (Version-Independent Fork) — Photo Mode & Moveset Studio for TEKKEN 7

An improved, modified fork of **T7Hook** featuring dynamic pattern and vtable scanning (no hardcoded Steam build check), a **Tekken 8–style Photo Mode**, **Moveset Studio** (extraction, live customization, swapping, and playback), **Winpose & Intro Studio**, and an **XInput proxy loader**.

> **Note:** This repository contains source code, scripts, and documentation only. **No copyrighted Tekken 7 assets or extracted `.t7a` animations are included.** Prebuilt binaries (`T7Hook.asi`, `xinput1_3.dll`, `T7Hook.ini`) should be distributed via **GitHub Releases**.

---

## Key Improvements Over Upstream T7Hook

- **Version-independent hooking**: Replaced hardcoded Steam executable/version checks with dynamic byte-pattern and `.rdata` vtable scanning.
- **Tekken 8–style Photo Mode (`F3`)**: Instant pause + free camera + HUD toggle.
- **Moveset Studio (`F1` overlay)**:
  - **Extractor**: Dump P1/P2 moveset metadata to JSON.
  - **Customizer (Drag & Drop)**: Visual bone overlay (`Left-Drag` move, `Right-Drag` rotate), pose export, frame-step inspection, and custom combo chain editing.
  - **Inserter / Swapper**: Live P1 ↔ P2 moveset swap, roster preset swapping, and JSON preset insertion.
  - **Scene & Winpose Studio**: Play/replay `[char]_w0x` and paired `[char]_w0x_y` winpose scenes in Practice Mode (`F5` replay, `F6` reset).
- **XInput proxy loader (`xinput1_3.dll`)**: Clean drop-in loading without modifying original game executables.
- **Master Toggle (`F4`)**: Instantly pass 100% of input back to Tekken 7.

---

## Quick Install (From Releases)

Download `T7Hook.asi`, `xinput1_3.dll`, and `T7Hook.ini` from the **Releases** page and place them in:
```text
<TEKKEN 7 Install Dir>\TekkenGame\Binaries\Win64\
```

To temporarily disable the mod without deleting files, rename `xinput1_3.dll` to `xinput1_3.dll.disabled`.

---

## Hotkeys

| Key | Action |
| :--- | :--- |
| **`F1`** | Open / close the `T7Hook` in-game overlay |
| **`F3`** | Toggle **Tekken 8–style Photo Mode** (Pause + FreeCam + Hide HUD) |
| **`F4`** | Master **Enable / Disable `T7Hook`** toggle |
| **`F5`** | **Replay** last played or imported winpose / custom animation |
| **`F6`** | **Unfreeze & Reset** Practice Mode |
| **`W`/`A`/`S`/`D`** | Move FreeCam forward / left / backward / right |
| **`Space` / `Shift`** | Move FreeCam Up / Down |

Full instructions: [`docs/MODDING_GUIDE.md`](docs/MODDING_GUIDE.md)

---

## Repository Structure

```text
├── T7Hook.ini              # Default configuration (bEnableConsoleWindow=False)
├── source/
│   ├── t7hook/             # C++/CMake source code for the modified T7Hook plugin
│   ├── xinput_proxy/       # Source code for xinput1_3.dll proxy loader
│   ├── extractor/          # TekkenMovesetExtractor GUI/CLI scripts (GPL-3.0)
│   ├── moveset_tool.py     # CLI launcher, toggle, and mod packager (uses TEKKEN7_DIR env var)
│   ├── disasm_probe.py     # Binary disassembly probe helper (uses TEKKEN7_EXE env var)
│   ├── inspect_binary.py   # Binary RVA/pattern inspector (pass exe path or TEKKEN7_EXE)
│   └── adapter.yaml        # Adapter metadata
└── docs/
    ├── MODDING_GUIDE.md    # Hotkeys, Moveset Studio, Scene & Winpose guide
    ├── journal.md          # Verified RVAs & engineering notes
    └── profile.yaml        # Game profile metadata
```

---

## Building from Source

### Requirements
- MinGW-w64 (`g++` with C++20 support)
- CMake ≥ 3.20

### Build `T7Hook.asi`
```powershell
cmake -S source\t7hook -B source\build_t7hook -G "MinGW Makefiles"
cmake --build source\build_t7hook -j
```
Output: `source\build_t7hook\T7Hook.asi`

### Build `xinput1_3.dll`
Compile `source\xinput_proxy\xinput1_3.cpp` with `source\xinput_proxy\xinput1_3.def` using MinGW-w64 `g++`.

### Helper Scripts Environment Variables
```powershell
$env:TEKKEN7_DIR = "C:\Path\To\TEKKEN 7"
python source\moveset_tool.py extractor
python source\inspect_binary.py "$env:TEKKEN7_DIR\TekkenGame\Binaries\Win64\TekkenGame-Win64-Shipping.exe"
```

---

## Credits & Licenses

- **T7Hook (upstream base)**: Created by [ermaccer](https://ermaccer.github.io/posts/t7hook). This repository contains a modified fork with CMake/MinGW support, dynamic signature/vtable scanning, Photo Mode, and Moveset Studio. *(No license file was included in the upstream T7Hook archive; credit retained for original work.)*
- **TekkenMovesetExtractor (`source/extractor/`)**: Included under the **GNU GPL v3.0** — see [`source/extractor/LICENSE`](source/extractor/LICENSE).
- **Dear ImGui** & **MinHook**: Vendored third-party libraries inside `source/t7hook/` under their respective licenses.

---

## Disclaimer

This mod is provided for offline, single-player, and educational/modding use only. Do not distribute extracted game files (`.t7a`, meshes, or pak data).
