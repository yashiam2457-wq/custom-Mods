# TEKKEN 7 Modding Guide — Movesets, Bones, Photo Mode & Packaging

## 1. Hotkeys & Camera Controls
| Key | Action |
| :--- | :--- |
| **`F1`** | Open / close the `T7Hook` in-game overlay |
| **`F3`** | Toggle **Tekken 8–style Photo Mode** (Pause + FreeCam + Hide HUD) |
| **`F4`** | Master **Enable / Disable `T7Hook`** toggle (passes 100% of input to Tekken 7 when disabled) |
| **`F5`** | **Replay** last played or imported winpose / custom animation in Practice Mode |
| **`F6`** | **Unfreeze & Reset** Practice Mode (restores HUD, `1.0x` speed, and original movesets) |
| **Mouse** | Look around in FreeCam (`F3` or FreeCam ON; hold **Right Mouse Button** if `F1` menu is open), and **click bone dots** when `Show Bones` is ON to inspect live coordinates |
| **`W` / `A` / `S` / `D`** | Move FreeCam forward / left / backward / right |
| **`Space` / `Shift`** | Move FreeCam **Up** / **Down** |

---

## 2. Extracting Movesets (`F1` → `Extractor`)
1. Launch Tekken 7 and enter **Practice Mode**.
2. Press **`F1`** and open the **`Extractor`** tab.
3. Confirm **P1** and **P2** show your recognized characters (e.g., `Jin`, `Kazuya`, `Paul`).
4. Click **Extract P1 Moveset (.json)** (or **P2**) to save the full movelist to:
   `<TEKKEN 7 Install Dir>\TekkenGame\Binaries\Win64\T7Hook_Movesets\extracted_<Character>.json`

For full binary moveset extraction (including raw animations, hit conditions, and cancels), run from `GameModWorkbench`:
```powershell
.\.venv\Scripts\python.exe adapters\tekken7\moveset_tool.py extractor
```

---

## 3. Customizing & Creating Moves (`F1` → `Customizer (Drag&Drop)`)

### A. Visual Bone Overlay & Direct Mouse Hold-and-Drag Controls
1. Check **Show Bones** (and **Bone Names** if desired) to display P1 (cyan) and P2 (orange) skeletal joints on screen.
2. **Direct Mouse Hold & Drag on Bones** (with `F1` menu open, cursor outside the menu window):
   - **Left-Click + Hold & Drag** any bone dot on the character to **move** it in 3D space (live yellow line & coordinates shown).
   - **Right-Click + Hold & Drag** any bone dot on the character to **rotate** it (Pitch / Yaw).
   - Click **Save Bone Pose (.json)** to export your dragged bone pose to `T7Hook_Movesets/<name>_pose.json`, or **Reset All Bone Overrides** to clear.
3. Check **Pause Game & Animations** and use **Step 1 Frame** to inspect poses frame-by-frame.
4. For **per-frame custom bone rotations & animations**, launch the included Animation Editor:
   ```powershell
   .\.venv\Scripts\python.exe adapters\tekken7\moveset_tool.py animator
   ```

### B. Optional Existing Moves & Custom Combo Chains
1. Search the **Move Palette** on the left and **drag & drop** (or **double-click**) moves into **Slot 1..6** on the right.
2. Click any slot to customize:
   - **Startup** / **Recovery** / **Anim Len**
   - **Damage** / **Hit Level** (`Low`, `Mid`, `High`)
   - **Chain Transition ID** (or click **Link → Next Slot**)
   - **Input Dir** + **Input Btn** → **Bind Input to Move Cancel[0]**
3. Click **Apply Chain Live to Game** or **Test Run (Preview Chain)** (with optional **Loop**) to preview the sequence in-game.
4. Enter a preset name and click **Save Custom Moveset** (`T7Hook_Movesets/<name>.json`).

---

## 4. Inserting & Swapping Movesets (`F1` → `Inserter / Swapper`)
- **Swap P1 ↔ P2 Movesets**: Instantly swaps P1 and P2 movesets in memory (**Restore Originals** reverts).
- **Roster-to-Roster Swapper**: Pick **Roster Char A** and **Roster Char B** from the full Tekken 7 roster (`extracted_<Name>.json`), swap or apply them to P1/P2, or generate a swapped winpose/moveset preset.
- **Insert Preset**: Select any `.json` file in `T7Hook_Movesets/` and click **Insert into P1** or **Insert into P2**.

---

## 5. Blender-Like Scene & Winpose Studio (`F1` → `Scene & Winpose`)
- **Scene Staging (Practice Mode)**: **Pause Scene (Safe 0.01x Freeze)** (keeps mesh skinning & textures intact), **Step 1 Frame**, **Unfreeze (1.0x)**, **Slow-Mo**, **Hide HUD**, **FreeCam** (`Mouse + WASD + Space/Shift`), **FOV / Cam Roll**, **Show Bones** (`Left-Drag = Move`, `Right-Drag = Rotate`), and **Save / Load Scene (.json)**.
- **Winpose & Intro Editor / Swapper**:
  - Uses Tekken 7's exact convention: **`[char]_w0x`** (`[WIN]`) for the winner and **`[char]_w0x_y`** (`[OPP _y]`) for the paired 2nd-character/opponent animation.
  - Select any winpose, click **Play / Resume Winpose**, **Play Scene (Winner + _y)** (automatically pairs `[char]_w0x` with `[char]_w0x_y` on the opponent when present, hides HUD, and freezes cleanly at the end), **Pause Winpose**, **Reset Practice Mode**, **Extract Winpose (.json)**, or **Export Anim (.t7a)** / **Import & Play** onto another character.

---

## 6. Finalizing & Packaging as a Mod
Once your custom moveset `<name>.json` is saved, package it into `GameModWorkbench/output/tekken7/mod_<name>/`:
```powershell
.\.venv\Scripts\python.exe adapters\tekken7\moveset_tool.py package-mod <name>
```


.\.venv\Scripts\python.exe adapters\tekken7\moveset_tool.py toggle --disable

---

## 7. Keyboard Button Mapping & Move Abbreviation Guide

### Keyboard → Tekken 7 Notation
| Keyboard | Tekken Button | Meaning |
| :--- | :--- | :--- |
| **`u`** | `1` | Left Punch (LP) |
| **`i`** | `2` | Right Punch (RP) |
| **`j`** | `3` | Left Kick (LK) |
| **`k`** | `4` | Right Kick (RK) |
| **`u + j`** | `1 + 3` | Left Throw / Grab |
| **`i + k`** | `2 + 4` | Right Throw / Grab |
| **`u + i`** | `1 + 2` | Both Punches |
| **`j + k`** | `3 + 4` | Both Kicks |
| **`u + k`** | `1 + 4` | LP + RK |
| **`f`** | `f` | Forward |
| **`BT` / behind** | `BT` | Back-Turned (behind opponent) |

### Your Custom Grab Moves (Keyboard Layout)
| Character | Your Keyboard Input | Tekken Notation | Move Type |
| :--- | :--- | :--- | :--- |
| **Eliza** | `f + u + i` | `f+1+2` | Command Grab |
| **Kunimitsu** | `f + u + k` | `f+1+4` | Command Grab |
| **Zafina** | `f + u + j` | `f+1+3` | Command Grab |
| **Julia** | `f + u + j` | `f+1+3` | Command Grab |
| **Julia** | `f + i + k` | `f+2+4` | Command Grab |
| **Julia** | `behind + u + j` | `BT 1+3` | Back Throw |
| **Anna** | `f + u + j` | `f+1+3` | Command Grab |
| **Anna** | `f + i + k` | `f+2+4` | Command Grab |
| **Kuma** | `i + k` | `2+4` | Standard Throw |
| **Kuma** | `u + j` | `1+3` | Standard Throw |
| **Josie** | `u + j` / `i + k` | `1+3` / `2+4` | Standard Throws |

### Internal Moveset Name Abbreviations (Your Extracted Files)
| Code | Meaning |
| :--- | :--- |
| **`ak`** | Armor King (`ak_w00_y`) |
| **`bx`** | Bryan (`bx_w01_y`) |
| **`dj`** | Devil Jin (`dj_w01_y`) |
| **`vp`** | Eliza / Vampire (`vp_w01`) |
| **`nc`** | Fahkumram (`nc_w01_y`) |
| **`he`** | Heihachi (`he_w02_y`) |
| **`hw`** | Hwoarang (`hw_w01_y`) |
| **`kz`** | Kazuya (`kz_w01_y`) |
| **`km`** | Kuma (`km_w03`, `km_w03_y`) |
| **`ni`** | Nina (`ni_w02_y`) |
| **`fu`** | Xiaoyu (`fu_w01_y`) |
| **`qt`** | Zafina (`qt_w01_y`) |
| **`_w00`..`_w03`** | Winpose #0–#3 (winner animation, play/loop with **`F5`**) |
| **`_y`** | Paired **2nd-character / opponent** animation (e.g., `kz_w01_y`) |
| **`(DVD)`** | Base-game animation tag |
| **`Co_`** | Common / combat move (e.g., `Co_btp_xRRxn` = fight move, **not** a winpose) |
| **`btp` / `xRRxn`** | Back-turn / paired combat move suffix |

### Winpose Hotkey Reminder
- **`F5`**: **Play / Loop** the selected or imported winpose (with smooth slow-mo).
- **`F6`**: **Stop Loop & Reset** back to default Practice Mode (restores HUD, `1.0x` speed, and original movesets).