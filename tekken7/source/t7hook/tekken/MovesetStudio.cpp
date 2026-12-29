#include "MovesetStudio.h"
#include "CharacterInfo.h"
#include "ACharacterManager.h"
#include "..\plugin\Menu.h"
#include "..\plugin\APlayerCameraManagerHooked.h"
#include "..\tekken\GameSpeed.h"
#include "..\unreal\UWorld.h"
#include "..\unreal\FMatrix.h"
#include "..\gui\imgui\imgui.h"
#include "..\gui\notifications.h"
#include "..\gui\log.h"
#include <cmath>
#include <Windows.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>

MovesetStudio* TheMovesetStudio = new MovesetStudio();

namespace {
constexpr size_t kMoveSize = 0xB0;
constexpr uintptr_t kHeaderCharName = 0x08;
constexpr uintptr_t kHeaderMovelistPtr = 0x210;
constexpr uintptr_t kHeaderMovelistCount = 0x218;

constexpr uintptr_t kMoveNamePtr = 0x00;
constexpr uintptr_t kMoveAnimNamePtr = 0x08;
constexpr uintptr_t kMoveVuln = 0x18;
constexpr uintptr_t kMoveHitLevel = 0x1C;
constexpr uintptr_t kMoveTransition = 0x54;
constexpr uintptr_t kMoveHitCondPtr = 0x60;
constexpr uintptr_t kMoveAnimMaxLen = 0x68;
constexpr uintptr_t kMoveHitboxLoc = 0x9C;
constexpr uintptr_t kMoveStartup = 0xA0;
constexpr uintptr_t kMoveRecovery = 0xA4;
constexpr uintptr_t kHitCondDamage = 0x08;

const char* LookupT7CharacterName(int id) {
    switch (id) {
        case 0: return "Paul"; case 1: return "Law"; case 2: return "King";
        case 3: return "Yoshimitsu"; case 4: return "Hwoarang"; case 5: return "Xiaoyu";
        case 6: return "Jin"; case 7: return "Bryan"; case 8: return "Heihachi";
        case 9: return "Kazuya"; case 10: return "Steve"; case 11: return "Jack-7";
        case 12: return "Asuka"; case 13: return "Devil Jin"; case 14: return "Feng";
        case 15: return "Lili"; case 16: return "Dragunov"; case 17: return "Leo";
        case 18: return "Lars"; case 19: return "Alisa"; case 20: return "Claudio";
        case 21: return "Katarina"; case 22: return "Lucky Chloe"; case 23: return "Shaheen";
        case 24: return "Josie"; case 25: return "Gigas"; case 26: return "Kazumi";
        case 27: return "Devil Kazumi"; case 28: return "Nina"; case 29: return "Master Raven";
        case 30: return "Lee"; case 31: return "Bob"; case 32: return "Akuma";
        case 33: return "Kuma"; case 34: return "Panda"; case 35: return "Eddy";
        case 36: return "Eliza"; case 37: return "Miguel"; case 38: return "Tekken Force";
        case 39: return "Young Kazuya"; case 40: return "Jack-4"; case 41: return "Young Heihachi";
        case 42: return "Dummy"; case 43: return "Geese"; case 44: return "Noctis";
        case 45: return "Anna"; case 46: return "Lei"; case 47: return "Marduk";
        case 48: return "Armor King"; case 49: return "Julia"; case 50: return "Negan";
        case 51: return "Zafina"; case 52: return "Ganryu"; case 53: return "Leroy";
        case 54: return "Fahkumram"; case 55: return "Kunimitsu"; case 56: return "Lidia";
        default: return "Unknown";
    }
}

bool CaseInsensitiveContains(const char* haystack, const char* needle) {
    if (!needle || !needle[0]) return true;
    if (!haystack || !haystack[0]) return false;
    std::string h(haystack), n(needle);
    std::transform(h.begin(), h.end(), h.begin(), ::tolower);
    std::transform(n.begin(), n.end(), n.begin(), ::tolower);
    return h.find(n) != std::string::npos;
}
} // namespace

bool MovesetStudio::IsReadable(uintptr_t addr, size_t size) const {
    if (addr < 0x10000) return false;
    MEMORY_BASIC_INFORMATION mbi{};
    if (!VirtualQuery(reinterpret_cast<LPCVOID>(addr), &mbi, sizeof(mbi)))
        return false;
    if (mbi.State != MEM_COMMIT) return false;
    if (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) return false;
    uintptr_t regionEnd = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
    return (addr + size) <= regionEnd;
}

bool MovesetStudio::IsWritable(uintptr_t addr, size_t size) const {
    if (!IsReadable(addr, size)) return false;
    MEMORY_BASIC_INFORMATION mbi{};
    VirtualQuery(reinterpret_cast<LPCVOID>(addr), &mbi, sizeof(mbi));
    const DWORD writable = PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    return (mbi.Protect & writable) != 0;
}

bool MovesetStudio::LooksLikeMoveset(uintptr_t ms) const {
    if (!IsReadable(ms + kHeaderMovelistPtr, 16)) return false;
    uintptr_t head = *reinterpret_cast<const uintptr_t*>(ms + kHeaderMovelistPtr);
    uint64_t count = *reinterpret_cast<const uint64_t*>(ms + kHeaderMovelistCount);
    if (count < 50 || count > 6000) return false;
    if (!IsReadable(head, kMoveSize)) return false;
    uintptr_t namePtr = *reinterpret_cast<const uintptr_t*>(head + kMoveNamePtr);
    if (!IsReadable(namePtr, 2)) return false;
    char c = *reinterpret_cast<const char*>(namePtr);
    return std::isprint(static_cast<unsigned char>(c)) != 0;
}

void MovesetStudio::RefreshPlayers() {
    CharacterInfo* c0 = GetCharacterInfo(0);
    CharacterInfo* c1 = GetCharacterInfo(1);
    uintptr_t newP1 = reinterpret_cast<uintptr_t>(c0);
    uintptr_t newP2 = reinterpret_cast<uintptr_t>(c1);

    if (IsReadable(newP1 + 0xDC, sizeof(int32_t))) {
        if (newP1 != p1_base) {
            p1_base = newP1;
            p1_orig_moveset = 0;
            offsets_probed = false;
        }
    } else {
        p1_base = 0;
    }

    if (IsReadable(newP2 + 0xDC, sizeof(int32_t))) {
        if (newP2 != p2_base) {
            p2_base = newP2;
            p2_orig_moveset = 0;
        }
    } else {
        p2_base = 0;
    }

    if (p1_base && !offsets_probed) {
        // Probe common Tekken 7 motbin pointer offsets (0x1500..0x15C0)
        for (uintptr_t off = 0x1500; off <= 0x15C0; off += 4) {
            if (IsReadable(p1_base + off, sizeof(uintptr_t))) {
                uintptr_t cand = *reinterpret_cast<const uintptr_t*>(p1_base + off);
                if (LooksLikeMoveset(cand)) {
                    motbin_offset = off;
                    offsets_probed = true;
                    break;
                }
            }
        }
    }

    if (p1_base && !p1_orig_moveset) p1_orig_moveset = ReadMovesetPtr(0);
    if (p2_base && !p2_orig_moveset) p2_orig_moveset = ReadMovesetPtr(1);
}

uintptr_t MovesetStudio::GetPlayerBase(int player) const {
    return (player == 0) ? p1_base : p2_base;
}

int32_t MovesetStudio::ReadCharaId(int player) const {
    uintptr_t base = GetPlayerBase(player);
    if (IsReadable(base + 0xDC, sizeof(int32_t))) {
        int32_t id = *reinterpret_cast<const int32_t*>(base + 0xDC);
        if (id >= 0 && id <= 60) return id;
    }
    return (player == 0) ? g_DetectedP1CharId : g_DetectedP2CharId;
}

const char* MovesetStudio::GetCharacterName(int player) const {
    int id = ReadCharaId(player);
    if (id < 0) return "Not in Match";
    return LookupT7CharacterName(id);
}

int32_t MovesetStudio::ReadCurrentMoveId(int player) const {
    uintptr_t base = GetPlayerBase(player);
    if (!IsReadable(base + move_id_offset, sizeof(int32_t))) return -1;
    return *reinterpret_cast<const int32_t*>(base + move_id_offset);
}

uintptr_t MovesetStudio::ReadMovesetPtr(int player) const {
    uintptr_t base = GetPlayerBase(player);
    if (!IsReadable(base + motbin_offset, sizeof(uintptr_t))) return 0;
    return *reinterpret_cast<const uintptr_t*>(base + motbin_offset);
}

uintptr_t MovesetStudio::ReadMovelistHead(uintptr_t moveset, uint64_t* outCount) const {
    if (!IsReadable(moveset + kHeaderMovelistPtr, 16)) {
        if (outCount) *outCount = 0;
        return 0;
    }
    uintptr_t head = *reinterpret_cast<const uintptr_t*>(moveset + kHeaderMovelistPtr);
    uint64_t count = *reinterpret_cast<const uint64_t*>(moveset + kHeaderMovelistCount);
    if (count > 8192) count = 0;
    if (outCount) *outCount = count;
    return head;
}

const char* MovesetStudio::ReadSafeCStr(uintptr_t ptr, char* buf, size_t bufLen) const {
    buf[0] = '\0';
    if (!IsReadable(ptr, 1)) return buf;
    const char* src = reinterpret_cast<const char*>(ptr);
    size_t i = 0;
    for (; i + 1 < bufLen && IsReadable(ptr + i, 1); ++i) {
        char c = src[i];
        buf[i] = c;
        if (c == '\0') break;
    }
    buf[i] = '\0';
    return buf;
}

bool MovesetStudio::SwapP1P2Movesets() {
    RefreshPlayers();
    uintptr_t p1 = GetPlayerBase(0);
    uintptr_t p2 = GetPlayerBase(1);
    if (!IsWritable(p1 + motbin_offset, sizeof(uintptr_t)) ||
        !IsWritable(p2 + motbin_offset, sizeof(uintptr_t))) {
        snprintf(status_msg, sizeof(status_msg), "Cannot swap: enter a match first.");
        return false;
    }
    uintptr_t m1 = *reinterpret_cast<uintptr_t*>(p1 + motbin_offset);
    uintptr_t m2 = *reinterpret_cast<uintptr_t*>(p2 + motbin_offset);
    if (!m1 || !m2) {
        snprintf(status_msg, sizeof(status_msg), "Cannot swap: moveset pointer not found (offset 0x%llX).",
                 (unsigned long long)motbin_offset);
        return false;
    }
    if (!p1_orig_moveset) p1_orig_moveset = m1;
    if (!p2_orig_moveset) p2_orig_moveset = m2;
    *reinterpret_cast<uintptr_t*>(p1 + motbin_offset) = m2;
    *reinterpret_cast<uintptr_t*>(p2 + motbin_offset) = m1;
    snprintf(status_msg, sizeof(status_msg), "Swapped %s (P1) <-> %s (P2) movesets!",
             GetCharacterName(0), GetCharacterName(1));
    Notifications->SetNotificationTime(2500);
    Notifications->PushNotification(status_msg);
    return true;
}

bool MovesetStudio::RestoreOriginalMovesets() {
    uintptr_t p1 = GetPlayerBase(0);
    uintptr_t p2 = GetPlayerBase(1);
    if (!p1_orig_moveset || !p2_orig_moveset) {
        snprintf(status_msg, sizeof(status_msg), "Original movesets not recorded yet.");
        return false;
    }
    if (IsWritable(p1 + motbin_offset, sizeof(uintptr_t)))
        *reinterpret_cast<uintptr_t*>(p1 + motbin_offset) = p1_orig_moveset;
    if (IsWritable(p2 + motbin_offset, sizeof(uintptr_t)))
        *reinterpret_cast<uintptr_t*>(p2 + motbin_offset) = p2_orig_moveset;
    for (uintptr_t off : { 0x1528ULL, 0x1530ULL, 0x1538ULL, 0x1540ULL }) {
        if (IsWritable(p1 + off, sizeof(uintptr_t)))
            *reinterpret_cast<uintptr_t*>(p1 + off) = p1_orig_moveset;
        if (IsWritable(p2 + off, sizeof(uintptr_t)))
            *reinterpret_cast<uintptr_t*>(p2 + off) = p2_orig_moveset;
    }
    snprintf(status_msg, sizeof(status_msg), "Restored original P1 & P2 movesets.");
    return true;
}

bool MovesetStudio::LoadMoveIntoSlot(int player, int moveIdx, int slotIdx) {
    if (slotIdx < 0 || slotIdx >= kChainSlots) return false;
    uintptr_t ms = ReadMovesetPtr(player);
    uint64_t count = 0;
    uintptr_t head = ReadMovelistHead(ms, &count);
    if (!head || moveIdx < 0 || static_cast<uint64_t>(moveIdx) >= count) return false;

    uintptr_t mv = head + static_cast<uintptr_t>(moveIdx) * kMoveSize;
    if (!IsReadable(mv, kMoveSize)) return false;

    CustomMovePatch& slot = chain_slots[slotIdx];
    slot.move_index = moveIdx;
    slot.assigned = true;
    ReadSafeCStr(*reinterpret_cast<const uintptr_t*>(mv + kMoveNamePtr), slot.name, sizeof(slot.name));
    ReadSafeCStr(*reinterpret_cast<const uintptr_t*>(mv + kMoveAnimNamePtr), slot.anim_name, sizeof(slot.anim_name));
    slot.vuln = *reinterpret_cast<const uint32_t*>(mv + kMoveVuln);
    slot.hitlevel = *reinterpret_cast<const uint32_t*>(mv + kMoveHitLevel);
    slot.transition = *reinterpret_cast<const uint16_t*>(mv + kMoveTransition);
    slot.anim_max_len = *reinterpret_cast<const uint32_t*>(mv + kMoveAnimMaxLen);
    slot.hitbox_location = *reinterpret_cast<const uint32_t*>(mv + kMoveHitboxLoc);
    slot.startup = *reinterpret_cast<const uint32_t*>(mv + kMoveStartup);
    slot.recovery = *reinterpret_cast<const uint32_t*>(mv + kMoveRecovery);
    slot.damage = 0;

    uintptr_t hc = *reinterpret_cast<const uintptr_t*>(mv + kMoveHitCondPtr);
    if (IsReadable(hc + kHitCondDamage, sizeof(uint32_t)))
        slot.damage = *reinterpret_cast<const uint32_t*>(hc + kHitCondDamage);

    selected_slot = slotIdx;
    snprintf(status_msg, sizeof(status_msg), "Assigned #%d (%s) to Combo Slot %d.", moveIdx, slot.name, slotIdx + 1);
    return true;
}

bool MovesetStudio::ApplySlotToMemory(int player, int slotIdx) {
    if (slotIdx < 0 || slotIdx >= kChainSlots || !chain_slots[slotIdx].assigned) return false;
    const CustomMovePatch& slot = chain_slots[slotIdx];
    uintptr_t ms = ReadMovesetPtr(player);
    uint64_t count = 0;
    uintptr_t head = ReadMovelistHead(ms, &count);
    if (!head || slot.move_index < 0 || static_cast<uint64_t>(slot.move_index) >= count) return false;

    uintptr_t mv = head + static_cast<uintptr_t>(slot.move_index) * kMoveSize;
    if (!IsWritable(mv, kMoveSize)) {
        snprintf(status_msg, sizeof(status_msg), "Move #%d is not writable.", slot.move_index);
        return false;
    }

    *reinterpret_cast<uint32_t*>(mv + kMoveVuln) = slot.vuln;
    *reinterpret_cast<uint32_t*>(mv + kMoveHitLevel) = slot.hitlevel;
    *reinterpret_cast<uint16_t*>(mv + kMoveTransition) = slot.transition;
    *reinterpret_cast<uint32_t*>(mv + kMoveAnimMaxLen) = slot.anim_max_len;
    *reinterpret_cast<uint32_t*>(mv + kMoveHitboxLoc) = slot.hitbox_location;
    *reinterpret_cast<uint32_t*>(mv + kMoveStartup) = slot.startup;
    *reinterpret_cast<uint32_t*>(mv + kMoveRecovery) = slot.recovery;

    uintptr_t hc = *reinterpret_cast<const uintptr_t*>(mv + kMoveHitCondPtr);
    if (IsWritable(hc + kHitCondDamage, sizeof(uint32_t)))
        *reinterpret_cast<uint32_t*>(hc + kHitCondDamage) = slot.damage;

    return true;
}

bool MovesetStudio::ApplyAllChainSlots(int player) {
    int applied = 0;
    for (int i = 0; i < kChainSlots; ++i) {
        if (chain_slots[i].assigned && ApplySlotToMemory(player, i))
            ++applied;
    }
    snprintf(status_msg, sizeof(status_msg), "Applied %d designed move(s) live to %s!",
             applied, GetCharacterName(player));
    Notifications->SetNotificationTime(2000);
    Notifications->PushNotification(status_msg);
    return applied > 0;
}

bool MovesetStudio::TriggerMoveInGame(int player, int moveIdx) {
    RefreshPlayers();
    uintptr_t playerAddr = GetPlayerBase(player);
    uintptr_t ms = ReadMovesetPtr(player);
    uint64_t count = 0;
    uintptr_t head = ReadMovelistHead(ms, &count);
    if (!playerAddr || !ms || !head || moveIdx < 0 || static_cast<uint64_t>(moveIdx) >= count) {
        snprintf(status_msg, sizeof(status_msg), "Move #%d not loaded (enter Practice Mode first).", moveIdx);
        return false;
    }

    uintptr_t moveAddr = head + static_cast<uintptr_t>(moveIdx) * kMoveSize;
    if (!IsReadable(moveAddr, kMoveSize) ||
        !IsWritable(playerAddr + 0x1D4, sizeof(uint32_t)) ||
        !IsWritable(playerAddr + 0xDA0, sizeof(uintptr_t)) ||
        !IsWritable(playerAddr + 0x350, sizeof(uint32_t))) {
        snprintf(status_msg, sizeof(status_msg), "Player struct memory not writable for move #%d.", moveIdx);
        return false;
    }

    // Exact Tekken 7 play-move sequence (verified from GUI_TekkenMovesetEditor.py):
    // 1. Force current frame timer to end (0x1D4)
    // 2. Write 8-byte Move* pointer to next_move_offset (0xDA0)
    // 3. Write 4-byte moveId to player_curr_move_offset (0x350)
    *reinterpret_cast<uint32_t*>(playerAddr + 0x1D4) = 99999;
    *reinterpret_cast<uintptr_t*>(playerAddr + 0xDA0) = moveAddr;
    *reinterpret_cast<uint32_t*>(playerAddr + 0x350) = static_cast<uint32_t>(moveIdx);

    if (TheMenu->m_bDebugMode) {
        char mvName[64] = {};
        ReadSafeCStr(*reinterpret_cast<const uintptr_t*>(moveAddr + kMoveNamePtr), mvName, sizeof(mvName));
        eLog::Message("MovesetStudio", "PLAY player=%d addr=0x%llX move=#%d (%s) moveAddr=0x%llX ms=0x%llX",
                      player, (unsigned long long)playerAddr, moveIdx, mvName,
                      (unsigned long long)moveAddr, (unsigned long long)ms);
    }
    snprintf(status_msg, sizeof(status_msg), "Playing move #%d on %s!", moveIdx, GetCharacterName(player));
    return true;
}

void MovesetStudio::StartTestRun() {
    ApplyAllChainSlots(target_player);
    TheMenu->m_bStudioFreeze = false;
    TheMenu->m_bPhotoMode = false;
    SetGameSpeed(100);
    test_run_slot = 0;
    test_run_next_ms = 0;
    test_run_active = true;
    snprintf(status_msg, sizeof(status_msg), "Test Run started on %s...", GetCharacterName(target_player));
}

void MovesetStudio::StopTestRun() {
    test_run_active = false;
    snprintf(status_msg, sizeof(status_msg), "Test Run stopped.");
}

void MovesetStudio::StartWinposePreview(int player, int moveIdx, uint32_t animLen, bool hideHud, bool autoFreezeEnd) {
    winpose_locked_until_f6 = false;
    winpose_preview_active = false;
    TheMenu->m_bSlowMotion = false;
    TheMenu->m_bStudioFreeze = false;
    TheMenu->m_bPhotoMode = false;
    if (hideHud) TheMenu->m_bDisableHUD = true;
    last_winpose_player = player;
    last_winpose_move = moveIdx;
    if (TriggerMoveInGame(player, moveIdx)) {
        uint32_t frames = (animLen > 10 && animLen < 1200) ? animLen : 240;
        // Scale duration when smooth winpose slow-mo is active
        float scale = winpose_use_slowmo ? (100.0f / static_cast<float>(std::max(15, winpose_slowmo_speed))) : 1.0f;
        winpose_loop_duration_ms = static_cast<uint64_t>(frames * 16.67f * scale);
        winpose_freeze_at_ms = GetTickCount64() + winpose_loop_duration_ms;
        winpose_preview_active = true;
    }
    (void)autoFreezeEnd;
}

void MovesetStudio::ResetToDefaultPracticeMode() {
    winpose_preview_active = false;
    winpose_locked_until_f6 = false;
    RestoreTempSingleMoveSwap();
    StopTestRun();
    TheMenu->m_bStudioFreeze = false;
    TheMenu->m_bPhotoMode = false;
    TheMenu->m_bSlowMotion = false;
    TheMenu->m_bDisableHUD = false;
    TheMenu->m_bFreeCam = false;
    SetGameSpeed(100);
    RestoreOriginalMovesets();
    // Return P1 and P2 to move #0 (safe neutral/idle if available)
    snprintf(status_msg, sizeof(status_msg), "Reset to default Practice Mode (HUD restored, 1.0x speed).");
    Notifications->SetNotificationTime(2000);
    Notifications->PushNotification("Reset to default Practice Mode");
}

void MovesetStudio::UpdateTestRun() {
    if (winpose_preview_active && GetTickCount64() >= winpose_freeze_at_ms) {
        // Loop winpose continuously until F6 / Reset Practice Mode is pressed
        TriggerLastWinpose();
        winpose_freeze_at_ms = GetTickCount64() + winpose_loop_duration_ms;
        snprintf(status_msg, sizeof(status_msg), "Looping winpose — press F6 to stop & reset Practice Mode.");
    }
    if (!test_run_active) return;
    uint64_t now = GetTickCount64();
    if (now < test_run_next_ms) return;

    while (test_run_slot < kChainSlots && !chain_slots[test_run_slot].assigned) {
        ++test_run_slot;
    }
    if (test_run_slot >= kChainSlots) {
        if (test_run_loop) {
            test_run_slot = 0;
            while (test_run_slot < kChainSlots && !chain_slots[test_run_slot].assigned)
                ++test_run_slot;
            if (test_run_slot >= kChainSlots) {
                StopTestRun();
                return;
            }
        } else {
            StopTestRun();
            snprintf(status_msg, sizeof(status_msg), "Test Run preview complete!");
            return;
        }
    }

    const CustomMovePatch& slot = chain_slots[test_run_slot];
    TriggerMoveInGame(target_player, slot.move_index);
    uint32_t frames = slot.anim_max_len > 0 ? slot.anim_max_len : (slot.startup + slot.recovery);
    if (frames < 10) frames = 25;
    test_run_next_ms = now + static_cast<uint64_t>(frames) * 17ULL;
    ++test_run_slot;
}

bool MovesetStudio::ExportBinaryMove(int player, int moveIdx) {
    RefreshPlayers();
    uintptr_t ms = ReadMovesetPtr(player);
    uint64_t count = 0;
    uintptr_t head = ReadMovelistHead(ms, &count);
    if (!head || moveIdx < 0 || static_cast<uint64_t>(moveIdx) >= count) {
        snprintf(status_msg, sizeof(status_msg), "Export failed: invalid move #%d.", moveIdx);
        return false;
    }
    uintptr_t mv = head + static_cast<uintptr_t>(moveIdx) * kMoveSize;
    if (!IsReadable(mv, kMoveSize)) {
        snprintf(status_msg, sizeof(status_msg), "Export failed: move #%d not readable.", moveIdx);
        return false;
    }
    uintptr_t animAddr = *reinterpret_cast<const uintptr_t*>(mv + 0x10);
    if (!animAddr || !IsReadable(animAddr, 16)) {
        snprintf(status_msg, sizeof(status_msg), "Export failed: move #%d has no readable animation.", moveIdx);
        return false;
    }

    // Read contiguous readable animation bytes (capped safely at 256 KB)
    size_t animSize = 0;
    const size_t kMaxAnim = 256 * 1024;
    while (animSize + 16 <= kMaxAnim && IsReadable(animAddr + animSize, 16)) {
        animSize += 16;
    }
    if (animSize == 0) {
        snprintf(status_msg, sizeof(status_msg), "Export failed: empty animation buffer.");
        return false;
    }

    char mvName[32] = {};
    ReadSafeCStr(*reinterpret_cast<const uintptr_t*>(mv + kMoveNamePtr), mvName, sizeof(mvName));
    for (char& c : mvName) {
        if (c == '\0') break;
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_') c = '_';
    }

    std::filesystem::create_directories("T7Hook_Movesets");
    std::string fname = std::string("anim_") + GetCharacterName(player) + "_" +
                        std::to_string(moveIdx) + (mvName[0] ? (std::string("_") + mvName) : "") + ".t7a";
    std::string outPath = "T7Hook_Movesets/" + fname;
    std::ofstream out(outPath, std::ios::binary);
    if (!out.is_open()) {
        snprintf(status_msg, sizeof(status_msg), "Failed to write %s", outPath.c_str());
        return false;
    }

    const char magic[4] = {'T', '7', 'A', '1'};
    uint32_t mvSize = static_cast<uint32_t>(kMoveSize);
    uint32_t anSize = static_cast<uint32_t>(animSize);
    char chName[32] = {};
    snprintf(chName, sizeof(chName), "%s", GetCharacterName(player));

    out.write(magic, 4);
    out.write(reinterpret_cast<const char*>(&mvSize), 4);
    out.write(reinterpret_cast<const char*>(&anSize), 4);
    out.write(chName, 32);
    out.write(mvName, 32);
    out.write(reinterpret_cast<const char*>(mv), kMoveSize);
    out.write(reinterpret_cast<const char*>(animAddr), animSize);
    out.close();

    RefreshAnimList();
    snprintf(status_msg, sizeof(status_msg), "Exported binary animation %s (%u bytes)!", fname.c_str(), anSize);
    Notifications->SetNotificationTime(2500);
    Notifications->PushNotification("Exported .t7a animation!");
    return true;
}

void MovesetStudio::RefreshAnimList() {
    available_anims.clear();
    if (!std::filesystem::exists("T7Hook_Movesets")) return;
    for (const auto& entry : std::filesystem::directory_iterator("T7Hook_Movesets")) {
        if (entry.is_regular_file() && entry.path().extension() == ".t7a") {
            available_anims.push_back(entry.path().filename().string());
        }
    }
    std::sort(available_anims.begin(), available_anims.end());
}

bool MovesetStudio::ImportAndPlayBinaryMove(const std::string& filename, int targetPlayer) {
    RefreshPlayers();
    uintptr_t playerAddr = GetPlayerBase(targetPlayer);
    if (!playerAddr || !IsWritable(playerAddr + 0xDA0, sizeof(uintptr_t))) {
        snprintf(status_msg, sizeof(status_msg), "Enter Practice Mode first to play imported animation.");
        return false;
    }

    std::string path = "T7Hook_Movesets/" + filename;
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        snprintf(status_msg, sizeof(status_msg), "Could not open %s", path.c_str());
        return false;
    }

    char magic[4] = {};
    uint32_t mvSize = 0, anSize = 0;
    char chName[32] = {}, mvName[32] = {};
    in.read(magic, 4);
    in.read(reinterpret_cast<char*>(&mvSize), 4);
    in.read(reinterpret_cast<char*>(&anSize), 4);
    in.read(chName, 32);
    in.read(mvName, 32);
    if (std::memcmp(magic, "T7A1", 4) != 0 || mvSize != kMoveSize || anSize == 0 || anSize > 512 * 1024) {
        snprintf(status_msg, sizeof(status_msg), "Invalid .t7a file: %s", filename.c_str());
        return false;
    }

    if (imported_move_mem) {
        VirtualFree(reinterpret_cast<LPVOID>(imported_move_mem), 0, MEM_RELEASE);
        imported_move_mem = 0;
    }

    uint8_t* block = reinterpret_cast<uint8_t*>(
        VirtualAlloc(nullptr, kMoveSize + anSize, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!block) {
        snprintf(status_msg, sizeof(status_msg), "VirtualAlloc failed for imported animation.");
        return false;
    }
    imported_move_mem = reinterpret_cast<uintptr_t>(block);

    in.read(reinterpret_cast<char*>(block), kMoveSize);
    in.read(reinterpret_cast<char*>(block + kMoveSize), anSize);
    in.close();

    // Repoint anim_addr to our allocated buffer and point cancel/hit/voice/extra to safe dst/dummy entries (never NULL!)
    uintptr_t dstMs = ReadMovesetPtr(targetPlayer);
    uint64_t dstCnt = 0;
    uintptr_t dstHead = ReadMovelistHead(dstMs, &dstCnt);
    uintptr_t safeCancel = (dstHead && IsReadable(dstHead + 0x20, 8)) ? *reinterpret_cast<const uintptr_t*>(dstHead + 0x20) : 0;
    uintptr_t safeHitCond = (dstHead && IsReadable(dstHead + 0x60, 8)) ? *reinterpret_cast<const uintptr_t*>(dstHead + 0x60) : 0;
    uintptr_t safeVoice = (dstHead && IsReadable(dstHead + 0x78, 8)) ? *reinterpret_cast<const uintptr_t*>(dstHead + 0x78) : 0;
    uintptr_t safeExtra = (dstHead && IsReadable(dstHead + 0x80, 8)) ? *reinterpret_cast<const uintptr_t*>(dstHead + 0x80) : 0;

    *reinterpret_cast<uintptr_t*>(block + 0x10) = reinterpret_cast<uintptr_t>(block + kMoveSize);
    *reinterpret_cast<uintptr_t*>(block + 0x20) = safeCancel;
    *reinterpret_cast<uintptr_t*>(block + 0x60) = safeHitCond;
    *reinterpret_cast<uintptr_t*>(block + 0x78) = safeVoice;
    *reinterpret_cast<uintptr_t*>(block + 0x80) = safeExtra;

    TheMenu->m_bStudioFreeze = false;
    TheMenu->m_bPhotoMode = false;
    SetGameSpeed(100);

    *reinterpret_cast<uint32_t*>(playerAddr + 0x1D4) = 99999;
    *reinterpret_cast<uintptr_t*>(playerAddr + 0xDA0) = reinterpret_cast<uintptr_t>(block);
    *reinterpret_cast<uint32_t*>(playerAddr + 0x350) = 1;

    last_winpose_player = targetPlayer;
    last_winpose_move = -2; // sentinel for imported_move_mem
    snprintf(status_msg, sizeof(status_msg), "Playing %s's '%s' on %s!", chName, mvName, GetCharacterName(targetPlayer));
    if (TheMenu->m_bDebugMode) {
        eLog::Message("MovesetStudio", "IMPORT_PLAY file=%s src=%s dst=%s block=0x%llX",
                      filename.c_str(), chName, GetCharacterName(targetPlayer), (unsigned long long)block);
    }
    return true;
}

bool MovesetStudio::PlayOtherPlayerMoveOnTarget(int srcPlayer, int srcMoveIdx, int dstPlayer) {
    RefreshPlayers();
    uintptr_t srcMs = ReadMovesetPtr(srcPlayer);
    uint64_t srcCnt = 0;
    uintptr_t srcHead = ReadMovelistHead(srcMs, &srcCnt);
    uintptr_t dstMs = ReadMovesetPtr(dstPlayer);
    uint64_t dstCnt = 0;
    uintptr_t dstHead = ReadMovelistHead(dstMs, &dstCnt);
    uintptr_t dstAddr = GetPlayerBase(dstPlayer);
    if (!srcHead || !dstHead || !dstAddr || srcMoveIdx < 0 || static_cast<uint64_t>(srcMoveIdx) >= srcCnt) {
        snprintf(status_msg, sizeof(status_msg), "Cannot copy live move: check both characters are in match.");
        return false;
    }
    uintptr_t srcMv = srcHead + static_cast<uintptr_t>(srcMoveIdx) * kMoveSize;
    if (!IsReadable(srcMv, kMoveSize) || !IsWritable(dstAddr + 0xDA0, sizeof(uintptr_t))) return false;

    if (!imported_move_mem) {
        imported_move_mem = reinterpret_cast<uintptr_t>(
            VirtualAlloc(nullptr, kMoveSize, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    }
    if (!imported_move_mem) return false;
    uint8_t* copy = reinterpret_cast<uint8_t*>(imported_move_mem);
    std::memcpy(copy, reinterpret_cast<const void*>(srcMv), kMoveSize);

    // Keep srcMv's live pointers intact when both characters are loaded (grabs & _y rely on extra_properties_ptr and cancel_addr!)
    if (!*reinterpret_cast<const uintptr_t*>(copy + 0x20))
        *reinterpret_cast<uintptr_t*>(copy + 0x20) = *reinterpret_cast<const uintptr_t*>(dstHead + 0x20);
    if (!*reinterpret_cast<const uintptr_t*>(copy + 0x60))
        *reinterpret_cast<uintptr_t*>(copy + 0x60) = *reinterpret_cast<const uintptr_t*>(dstHead + 0x60);
    if (!*reinterpret_cast<const uintptr_t*>(copy + 0x78))
        *reinterpret_cast<uintptr_t*>(copy + 0x78) = *reinterpret_cast<const uintptr_t*>(dstHead + 0x78);
    if (!*reinterpret_cast<const uintptr_t*>(copy + 0x80))
        *reinterpret_cast<uintptr_t*>(copy + 0x80) = *reinterpret_cast<const uintptr_t*>(dstHead + 0x80);

    // Also update dstPlayer's active moveset pointers (0x1528..0x1540) to srcMs so Tekken 7 evaluates the move cleanly
    for (uintptr_t off : { 0x1528ULL, 0x1530ULL, 0x1538ULL, 0x1540ULL }) {
        if (IsWritable(dstAddr + off, sizeof(uintptr_t)))
            *reinterpret_cast<uintptr_t*>(dstAddr + off) = srcMs;
    }

    TheMenu->m_bStudioFreeze = false;
    TheMenu->m_bPhotoMode = false;
    *reinterpret_cast<uint32_t*>(dstAddr + 0x1D4) = 99999;
    *reinterpret_cast<uintptr_t*>(dstAddr + 0xDA0) = reinterpret_cast<uintptr_t>(copy);
    *reinterpret_cast<uint32_t*>(dstAddr + 0x350) = static_cast<uint32_t>(srcMoveIdx);
    last_winpose_player = dstPlayer;
    last_winpose_move = -2;
    if (TheMenu->m_bDebugMode) {
        char mvName[64] = {};
        ReadSafeCStr(*reinterpret_cast<const uintptr_t*>(srcMv + kMoveNamePtr), mvName, sizeof(mvName));
        eLog::Message("MovesetStudio", "PLAY_OTHER src=%d dst=%d addr=0x%llX move=#%d (%s) copy=0x%llX",
                      srcPlayer, dstPlayer, (unsigned long long)dstAddr, srcMoveIdx, mvName, (unsigned long long)copy);
    }
    snprintf(status_msg, sizeof(status_msg), "Playing %s's move #%d on %s!",
             GetCharacterName(srcPlayer), srcMoveIdx, GetCharacterName(dstPlayer));
    return true;
}

void MovesetStudio::TriggerLastWinpose() {
    if (last_winpose_move == -2 && imported_move_mem) {
        uintptr_t dstAddr = GetPlayerBase(last_winpose_player);
        if (IsWritable(dstAddr + 0xDA0, sizeof(uintptr_t))) {
            TheMenu->m_bStudioFreeze = false;
            TheMenu->m_bPhotoMode = false;
            SetGameSpeed(100);
            *reinterpret_cast<uint32_t*>(dstAddr + 0x1D4) = 99999;
            *reinterpret_cast<uintptr_t*>(dstAddr + 0xDA0) = imported_move_mem;
            *reinterpret_cast<uint32_t*>(dstAddr + 0x350) = 1;
        }
    } else if (last_winpose_move >= 0) {
        TriggerMoveInGame(last_winpose_player, last_winpose_move);
    }
}

bool MovesetStudio::ExtractMoveset(int player) {
    RefreshPlayers();
    uintptr_t ms = ReadMovesetPtr(player);
    uint64_t count = 0;
    uintptr_t head = ReadMovelistHead(ms, &count);
    if (!ms || !head || count == 0) {
        snprintf(status_msg, sizeof(status_msg), "Extract failed: enter Practice Mode / Match first.");
        return false;
    }

    const char* charName = GetCharacterName(player);
    std::filesystem::create_directories("T7Hook_Movesets");
    std::string outPath = std::string("T7Hook_Movesets/extracted_") + charName + ".json";
    std::ofstream out(outPath);
    if (!out.is_open()) {
        snprintf(status_msg, sizeof(status_msg), "Failed to write %s", outPath.c_str());
        return false;
    }

    out << "{\n  \"character\": \"" << charName << "\",\n"
        << "  \"character_id\": " << ReadCharaId(player) << ",\n"
        << "  \"move_count\": " << count << ",\n  \"patches\": [\n";
    char mvName[64], animName[64];
    for (uint64_t i = 0; i < count; ++i) {
        uintptr_t mv = head + i * kMoveSize;
        if (!IsReadable(mv, kMoveSize)) continue;
        ReadSafeCStr(*reinterpret_cast<const uintptr_t*>(mv + kMoveNamePtr), mvName, sizeof(mvName));
        ReadSafeCStr(*reinterpret_cast<const uintptr_t*>(mv + kMoveAnimNamePtr), animName, sizeof(animName));
        uint32_t vuln = *reinterpret_cast<const uint32_t*>(mv + kMoveVuln);
        uint32_t hl = *reinterpret_cast<const uint32_t*>(mv + kMoveHitLevel);
        uint16_t tr = *reinterpret_cast<const uint16_t*>(mv + kMoveTransition);
        uint32_t len = *reinterpret_cast<const uint32_t*>(mv + kMoveAnimMaxLen);
        uint32_t hb = *reinterpret_cast<const uint32_t*>(mv + kMoveHitboxLoc);
        uint32_t st = *reinterpret_cast<const uint32_t*>(mv + kMoveStartup);
        uint32_t rec = *reinterpret_cast<const uint32_t*>(mv + kMoveRecovery);
        uint32_t dmg = 0;
        uintptr_t hc = *reinterpret_cast<const uintptr_t*>(mv + kMoveHitCondPtr);
        if (IsReadable(hc + kHitCondDamage, sizeof(uint32_t)))
            dmg = *reinterpret_cast<const uint32_t*>(hc + kHitCondDamage);

        out << "    {\"move_index\": " << i
            << ", \"name\": \"" << mvName << "\""
            << ", \"anim_name\": \"" << animName << "\""
            << ", \"vuln\": " << vuln
            << ", \"hitlevel\": " << hl
            << ", \"transition\": " << tr
            << ", \"anim_max_len\": " << len
            << ", \"hitbox_location\": " << hb
            << ", \"startup\": " << st
            << ", \"recovery\": " << rec
            << ", \"damage\": " << dmg << "}";
        if (i + 1 < count) out << ",";
        out << "\n";
    }
    out << "  ]\n}\n";
    RefreshPresetList();
    snprintf(status_msg, sizeof(status_msg), "Extracted %s (%llu moves) to %s",
             charName, (unsigned long long)count, outPath.c_str());
    Notifications->SetNotificationTime(2500);
    Notifications->PushNotification(status_msg);
    return true;
}

bool MovesetStudio::SaveCustomMoveset() {
    std::filesystem::create_directories("T7Hook_Movesets");
    std::string path = std::string("T7Hook_Movesets/") + mod_name + ".json";
    std::ofstream out(path);
    if (!out.is_open()) {
        snprintf(status_msg, sizeof(status_msg), "Failed to write %s", path.c_str());
        return false;
    }
    out << "{\n  \"mod_name\": \"" << mod_name << "\",\n  \"patches\": [\n";
    bool first = true;
    int savedCount = 0;
    for (int i = 0; i < kChainSlots; ++i) {
        if (!chain_slots[i].assigned) continue;
        const auto& m = chain_slots[i];
        if (!first) out << ",\n";
        first = false;
        ++savedCount;
        out << "    {\"move_index\": " << m.move_index
            << ", \"name\": \"" << m.name << "\""
            << ", \"anim_name\": \"" << m.anim_name << "\""
            << ", \"vuln\": " << m.vuln
            << ", \"hitlevel\": " << m.hitlevel
            << ", \"transition\": " << m.transition
            << ", \"anim_max_len\": " << m.anim_max_len
            << ", \"hitbox_location\": " << m.hitbox_location
            << ", \"startup\": " << m.startup
            << ", \"recovery\": " << m.recovery
            << ", \"damage\": " << m.damage << "}";
    }
    out << "\n  ]\n}\n";
    RefreshPresetList();
    snprintf(status_msg, sizeof(status_msg), "Saved custom moveset '%s' (%d moves)!", mod_name, savedCount);
    Notifications->SetNotificationTime(2500);
    Notifications->PushNotification(status_msg);
    return true;
}

void MovesetStudio::RefreshPresetList() {
    available_presets.clear();
    if (!std::filesystem::exists("T7Hook_Movesets")) return;
    for (const auto& entry : std::filesystem::directory_iterator("T7Hook_Movesets")) {
        if (entry.is_regular_file() && entry.path().extension() == ".json") {
            available_presets.push_back(entry.path().filename().string());
        }
    }
    std::sort(available_presets.begin(), available_presets.end());
}

bool MovesetStudio::InsertPresetToPlayer(const std::string& filename, int player) {
    RefreshPlayers();
    std::string path = "T7Hook_Movesets/" + filename;
    std::ifstream in(path);
    if (!in.is_open()) {
        snprintf(status_msg, sizeof(status_msg), "Could not open %s", path.c_str());
        return false;
    }
    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    size_t pos = 0;
    int applied = 0;
    int slotCursor = 0;
    while ((pos = content.find("{\"move_index\":", pos)) != std::string::npos) {
        CustomMovePatch m;
        m.assigned = true;
        int parsed = sscanf(
            content.c_str() + pos,
            "{\"move_index\": %d, \"name\": \"%63[^\"]\", \"anim_name\": \"%63[^\"]\", \"vuln\": %u, \"hitlevel\": %u, \"transition\": %hu, \"anim_max_len\": %u, \"hitbox_location\": %u, \"startup\": %u, \"recovery\": %u, \"damage\": %u}",
            &m.move_index, m.name, m.anim_name, &m.vuln, &m.hitlevel, &m.transition,
            &m.anim_max_len, &m.hitbox_location, &m.startup, &m.recovery, &m.damage);
        if (parsed >= 10) {
            if (slotCursor < kChainSlots) chain_slots[slotCursor++] = m;
            uintptr_t ms = ReadMovesetPtr(player);
            uint64_t count = 0;
            uintptr_t head = ReadMovelistHead(ms, &count);
            if (head && m.move_index >= 0 && static_cast<uint64_t>(m.move_index) < count) {
                uintptr_t mv = head + static_cast<uintptr_t>(m.move_index) * kMoveSize;
                if (IsWritable(mv, kMoveSize)) {
                    *reinterpret_cast<uint32_t*>(mv + kMoveVuln) = m.vuln;
                    *reinterpret_cast<uint32_t*>(mv + kMoveHitLevel) = m.hitlevel;
                    *reinterpret_cast<uint16_t*>(mv + kMoveTransition) = m.transition;
                    *reinterpret_cast<uint32_t*>(mv + kMoveAnimMaxLen) = m.anim_max_len;
                    *reinterpret_cast<uint32_t*>(mv + kMoveHitboxLoc) = m.hitbox_location;
                    *reinterpret_cast<uint32_t*>(mv + kMoveStartup) = m.startup;
                    *reinterpret_cast<uint32_t*>(mv + kMoveRecovery) = m.recovery;
                    uintptr_t hc = *reinterpret_cast<const uintptr_t*>(mv + kMoveHitCondPtr);
                    if (IsWritable(hc + kHitCondDamage, sizeof(uint32_t)))
                        *reinterpret_cast<uint32_t*>(hc + kHitCondDamage) = m.damage;
                    ++applied;
                }
            }
        }
        pos += 14;
    }
    snprintf(status_msg, sizeof(status_msg), "Inserted %d moves from %s onto %s!",
             applied, filename.c_str(), GetCharacterName(player));
    Notifications->SetNotificationTime(2500);
    Notifications->PushNotification(status_msg);
    return applied > 0;
}

void MovesetStudio::DrawExtractorTab() {
    RefreshPlayers();
    ImGui::TextWrapped("%s", status_msg);
    ImGui::Separator();

    uint64_t p1Count = 0, p2Count = 0;
    uintptr_t p1Ms = ReadMovesetPtr(0);
    uintptr_t p2Ms = ReadMovesetPtr(1);
    ReadMovelistHead(p1Ms, &p1Count);
    ReadMovelistHead(p2Ms, &p2Count);

    ImGui::Text("Detected Offset: motbin=0x%llX (%s)",
                (unsigned long long)motbin_offset, offsets_probed ? "verified" : "probing");
    ImGui::Text("P1: %s (ID %d) | Move %d | Moves: %llu",
                GetCharacterName(0), ReadCharaId(0), ReadCurrentMoveId(0), (unsigned long long)p1Count);
    ImGui::Text("P2: %s (ID %d) | Move %d | Moves: %llu",
                GetCharacterName(1), ReadCharaId(1), ReadCurrentMoveId(1), (unsigned long long)p2Count);

    ImGui::Separator();
    if (ImGui::Button("Extract P1 Moveset (.json)")) ExtractMoveset(0);
    ImGui::SameLine();
    if (ImGui::Button("Extract P2 Moveset (.json)")) ExtractMoveset(1);

    ImGui::TextDisabled("Extracted files are saved in TekkenGame\\Binaries\\Win64\\T7Hook_Movesets\\");
}

void MovesetStudio::RebuildPaletteCache(int player) {
    uintptr_t ms = ReadMovesetPtr(player);
    if (ms == cached_palette_ms && !cached_palette.empty()) return;
    cached_palette.clear();
    cached_palette_ms = ms;
    uint64_t moveCount = 0;
    uintptr_t head = ReadMovelistHead(ms, &moveCount);
    if (!head || moveCount == 0) return;

    cached_palette.reserve(static_cast<size_t>(moveCount));
    for (uint64_t i = 0; i < moveCount; ++i) {
        uintptr_t mv = head + i * kMoveSize;
        if (!IsReadable(mv, kMoveSize)) break;
        MovePaletteEntry entry{};
        entry.index = static_cast<int>(i);
        ReadSafeCStr(*reinterpret_cast<const uintptr_t*>(mv + kMoveNamePtr), entry.name, sizeof(entry.name));
        if (!entry.name[0]) snprintf(entry.name, sizeof(entry.name), "<unnamed>");
        cached_palette.push_back(entry);
    }
}

void MovesetStudio::DrawCustomizerTab() {
    RefreshPlayers();
    ImGui::TextWrapped("%s", status_msg);
    ImGui::RadioButton("P1", &target_player, 0);
    ImGui::SameLine();
    ImGui::RadioButton("P2", &target_player, 1);
    ImGui::SameLine();
    ImGui::Text("(%s)", GetCharacterName(target_player));
    ImGui::SameLine();
    if (ImGui::Button("Test Selected Slot In-Game") && chain_slots[selected_slot].assigned) {
        TriggerMoveInGame(target_player, chain_slots[selected_slot].move_index);
    }
    if (ImGui::Checkbox("Pause Game & Animations", &TheMenu->m_bStudioFreeze)) {
        if (!TheMenu->m_bStudioFreeze) SetGameSpeed(60);
    }
    if (TheMenu->m_bStudioFreeze) {
        ImGui::SameLine();
        if (ImGui::Button("Step 1 Frame")) TheMenu->m_bPhotoStepFrame = true;
    }
    ImGui::SameLine();
    ImGui::Checkbox("Show Bones", &show_bones);
    if (show_bones) {
        ImGui::SameLine();
        ImGui::Checkbox("Bone Names", &show_bone_names);
    }
    ImGui::Separator();

    ImGui::Text("Direct Bone Control: Left-Drag bone dot = Move | Right-Drag = Rotate");
    if (picked_bone_side >= 0 && picked_bone_index >= 0 && picked_bone_index < 512) {
        const BoneOverride& ov = bone_overrides[picked_bone_side][picked_bone_index];
        ImGui::Text("Selected: %s | Pos (%.1f, %.1f, %.1f) | Delta (%.1f, %.1f, %.1f) | Rot (%.1f, %.1f, %.1f)",
                    picked_bone_name,
                    picked_bone_coords[0], picked_bone_coords[1], picked_bone_coords[2],
                    ov.pos[0], ov.pos[1], ov.pos[2],
                    ov.rot[0], ov.rot[1], ov.rot[2]);
    } else {
        ImGui::TextDisabled("Enable 'Show Bones' and hold-drag any bone dot directly on the character.");
    }
    if (ImGui::Button("Reset All Bone Overrides")) {
        std::memset(bone_overrides, 0, sizeof(bone_overrides));
        snprintf(status_msg, sizeof(status_msg), "Reset all bone move/rotate overrides.");
    }
    ImGui::SameLine();
    if (ImGui::Button("Save Bone Pose (.json)")) {
        std::filesystem::create_directories("T7Hook_Movesets");
        std::string ppath = std::string("T7Hook_Movesets/") + mod_name + "_pose.json";
        std::ofstream pout(ppath);
        if (pout.is_open()) {
            pout << "{\n  \"pose_name\": \"" << mod_name << "\",\n  \"bones\": [\n";
            bool first = true;
            for (int side = 0; side < 2; ++side) {
                for (int b = 0; b < 512; ++b) {
                    const auto& ov = bone_overrides[side][b];
                    if (ov.pos[0] == 0 && ov.pos[1] == 0 && ov.pos[2] == 0 &&
                        ov.rot[0] == 0 && ov.rot[1] == 0 && ov.rot[2] == 0) continue;
                    if (!first) pout << ",\n";
                    first = false;
                    pout << "    {\"player\": " << side << ", \"bone_index\": " << b
                         << ", \"pos\": [" << ov.pos[0] << ", " << ov.pos[1] << ", " << ov.pos[2] << "]"
                         << ", \"rot\": [" << ov.rot[0] << ", " << ov.rot[1] << ", " << ov.rot[2] << "]}";
                }
            }
            pout << "\n  ]\n}\n";
            snprintf(status_msg, sizeof(status_msg), "Saved bone pose to %s", ppath.c_str());
        }
    }
    ImGui::Separator();

    RebuildPaletteCache(target_player);

    // Left column: Drag-source Move Palette (cached + clipped for 60 FPS)
    ImGui::BeginChild("##Palette", ImVec2(240, 320), true);
    ImGui::Text("Move Palette (Drag or DblClick)");
    ImGui::InputText("##Filter", move_filter, sizeof(move_filter));

    static std::vector<int> filteredIndices;
    filteredIndices.clear();
    for (int i = 0; i < static_cast<int>(cached_palette.size()); ++i) {
        if (CaseInsensitiveContains(cached_palette[i].name, move_filter))
            filteredIndices.push_back(i);
    }

    if (!filteredIndices.empty()) {
        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(filteredIndices.size()));
        while (clipper.Step()) {
            for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                const MovePaletteEntry& entry = cached_palette[filteredIndices[row]];
                char label[96];
                snprintf(label, sizeof(label), "[%d] %s", entry.index, entry.name);
                ImGui::Selectable(label, false, ImGuiSelectableFlags_AllowDoubleClick);
                if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) {
                    int targetSlot = selected_slot;
                    for (int s = 0; s < kChainSlots; ++s) {
                        if (!chain_slots[s].assigned) { targetSlot = s; break; }
                    }
                    LoadMoveIntoSlot(target_player, entry.index, targetSlot);
                }
                if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_None)) {
                    DragMovePayload payload{target_player, entry.index, -1};
                    ImGui::SetDragDropPayload("T7_MOVE", &payload, sizeof(payload));
                    ImGui::Text("Move #%d: %s", entry.index, entry.name);
                    ImGui::EndDragDropSource();
                }
            }
        }
    } else {
        ImGui::TextDisabled("Enter Practice Mode to load moves.");
    }
    ImGui::EndChild();

    ImGui::SameLine();

    // Right column: Drag-and-Drop Combo / Move Designer
    ImGui::BeginChild("##Designer", ImVec2(0, 320), true);
    ImGui::Text("Drag & Drop Move / Combo Chain");
    for (int s = 0; s < kChainSlots; ++s) {
        CustomMovePatch& slot = chain_slots[s];
        char slotLabel[128];
        if (slot.assigned)
            snprintf(slotLabel, sizeof(slotLabel), "Slot %d: #%d %s (St:%u Rec:%u Dmg:%u)",
                     s + 1, slot.move_index, slot.name, slot.startup, slot.recovery, slot.damage);
        else
            snprintf(slotLabel, sizeof(slotLabel), "Slot %d: [Drop Move Here]", s + 1);

        if (ImGui::Selectable(slotLabel, selected_slot == s, 0, ImVec2(0, 22))) {
            selected_slot = s;
        }
        if (slot.assigned && ImGui::BeginDragDropSource(ImGuiDragDropFlags_None)) {
            DragMovePayload payload{target_player, slot.move_index, s};
            ImGui::SetDragDropPayload("T7_MOVE", &payload, sizeof(payload));
            ImGui::Text("Reorder Slot %d (#%d)", s + 1, slot.move_index);
            ImGui::EndDragDropSource();
        }
        if (ImGui::BeginDragDropTarget()) {
            if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("T7_MOVE")) {
                const DragMovePayload* data = static_cast<const DragMovePayload*>(p->Data);
                if (data->source_slot >= 0 && data->source_slot < kChainSlots && data->source_slot != s) {
                    std::swap(chain_slots[s], chain_slots[data->source_slot]);
                    selected_slot = s;
                } else {
                    LoadMoveIntoSlot(data->source_player, data->move_index, s);
                }
            }
            ImGui::EndDragDropTarget();
        }
    }

    ImGui::Separator();
    CustomMovePatch& cur = chain_slots[selected_slot];
    if (cur.assigned) {
        ImGui::Text("Editing Slot %d (#%d %s | Anim: %s)", selected_slot + 1, cur.move_index, cur.name, cur.anim_name);
        // Visual Frame Timeline Bar
        float total = static_cast<float>(std::max<uint32_t>(1, cur.anim_max_len));
        ImGui::ProgressBar(static_cast<float>(cur.startup) / total, ImVec2(-1, 14), "Startup");
        int st = (int)cur.startup, rec = (int)cur.recovery, len = (int)cur.anim_max_len;
        int dmg = (int)cur.damage, hl = (int)cur.hitlevel, tr = (int)cur.transition;
        if (ImGui::SliderInt("Startup", &st, 1, 60)) cur.startup = (uint32_t)st;
        if (ImGui::SliderInt("Recovery", &rec, 1, 90)) cur.recovery = (uint32_t)rec;
        if (ImGui::SliderInt("Anim Len", &len, 5, 180)) cur.anim_max_len = (uint32_t)len;
        if (ImGui::SliderInt("Damage", &dmg, 0, 200)) cur.damage = (uint32_t)dmg;
        if (ImGui::Combo("Hit Level", &hl, "None\0Low\0Mid\0High\0")) cur.hitlevel = (uint32_t)hl;
        if (ImGui::SliderInt("Chain Transition ID", &tr, 0, 3000)) cur.transition = (uint16_t)tr;
        if (selected_slot + 1 < kChainSlots && chain_slots[selected_slot + 1].assigned) {
            if (ImGui::Button("Link -> Next Slot")) {
                cur.transition = static_cast<uint16_t>(chain_slots[selected_slot + 1].move_index);
            }
        }
        // Quick Button/Direction Input Binding on Cancel[0]
        static int bindDir = 0, bindBtn = 0;
        const char* dirs[] = { "Neutral", "Forward (f)", "Back (b)", "Down (d)", "Up (u)", "d/f", "d/b", "u/f", "u/b" };
        const char* btns[] = { "1 (LP)", "2 (RP)", "3 (LK)", "4 (RK)", "1+2", "3+4", "1+3", "2+4", "1+4", "2+3", "1+2+3+4" };
        const uint64_t dirBits[] = { 0x00, 0x40, 0x10, 0x04, 0x100, 0x44, 0x14, 0x140, 0x110 };
        const uint64_t btnBits[] = { 0x2000, 0x4000, 0x8000, 0x10000, 0x6000, 0x18000, 0xA000, 0x14000, 0x12000, 0xC000, 0x1E000 };
        ImGui::Combo("Input Dir", &bindDir, dirs, 9);
        ImGui::Combo("Input Btn", &bindBtn, btns, 11);
        if (ImGui::Button("Bind Input to Move Cancel[0]")) {
            uintptr_t msCur = ReadMovesetPtr(target_player);
            uint64_t cntCur = 0;
            uintptr_t headCur = ReadMovelistHead(msCur, &cntCur);
            uintptr_t mv = headCur + static_cast<uintptr_t>(cur.move_index) * kMoveSize;
            if (headCur && IsReadable(mv + 0x20, sizeof(uintptr_t))) {
                uintptr_t cancelPtr = *reinterpret_cast<const uintptr_t*>(mv + 0x20);
                if (IsWritable(cancelPtr, 0x28)) {
                    *reinterpret_cast<uint64_t*>(cancelPtr + 0x00) = dirBits[bindDir] | btnBits[bindBtn];
                    *reinterpret_cast<uint16_t*>(cancelPtr + 0x24) = static_cast<uint16_t>(cur.transition ? cur.transition : cur.move_index);
                    snprintf(status_msg, sizeof(status_msg), "Bound %s + %s on move #%d Cancel[0]!", dirs[bindDir], btns[bindBtn], cur.move_index);
                }
            }
        }
    } else {
        ImGui::TextDisabled("Drag a move from the left palette into any Slot above.");
    }
    ImGui::EndChild();

    if (ImGui::Button("Apply Chain Live to Game")) ApplyAllChainSlots(target_player);
    ImGui::SameLine();
    if (!test_run_active) {
        if (ImGui::Button("Test Run (Preview Chain)")) StartTestRun();
    } else {
        if (ImGui::Button("Stop Test Run")) StopTestRun();
    }
    ImGui::SameLine();
    ImGui::Checkbox("Loop", &test_run_loop);
    ImGui::InputText("##ModName", mod_name, sizeof(mod_name));
    ImGui::SameLine();
    if (ImGui::Button("Save Custom Moveset")) SaveCustomMoveset();
}

void MovesetStudio::DrawInserterTab() {
    RefreshPlayers();
    if (available_presets.empty()) RefreshPresetList();

    ImGui::TextWrapped("%s", status_msg);
    ImGui::Separator();
    ImGui::Text("P1: %s | P2: %s", GetCharacterName(0), GetCharacterName(1));

    if (ImGui::Button("Swap P1 <-> P2 Movesets")) SwapP1P2Movesets();
    ImGui::SameLine();
    if (ImGui::Button("Restore Originals")) RestoreOriginalMovesets();
    ImGui::SameLine();
    if (ImGui::Button("Refresh Presets")) RefreshPresetList();

    ImGui::Separator();
    ImGui::Text("Available Extracted / Custom Movesets (T7Hook_Movesets):");
    ImGui::BeginChild("##PresetList", ImVec2(0, 150), true);
    for (int i = 0; i < static_cast<int>(available_presets.size()); ++i) {
        if (ImGui::Selectable(available_presets[i].c_str(), selected_preset_idx == i)) {
            selected_preset_idx = i;
        }
    }
    ImGui::EndChild();

    if (selected_preset_idx >= 0 && selected_preset_idx < static_cast<int>(available_presets.size())) {
        const std::string& file = available_presets[selected_preset_idx];
        if (ImGui::Button("Insert into P1")) InsertPresetToPlayer(file, 0);
        ImGui::SameLine();
        if (ImGui::Button("Insert into P2")) InsertPresetToPlayer(file, 1);
    }

    ImGui::Separator();
    ImGui::Text("Roster-to-Roster Moveset & Winpose Swapper");
    static int rosterA = 6; // Jin
    static int rosterB = 9; // Kazuya
    const char* rosterNames[57];
    for (int i = 0; i < 57; ++i) rosterNames[i] = LookupT7CharacterName(i);
    ImGui::Combo("Roster Char A", &rosterA, rosterNames, 57);
    ImGui::Combo("Roster Char B", &rosterB, rosterNames, 57);

    std::string fileA = std::string("extracted_") + rosterNames[rosterA] + ".json";
    std::string fileB = std::string("extracted_") + rosterNames[rosterB] + ".json";
    bool hasA = std::filesystem::exists("T7Hook_Movesets/" + fileA);
    bool hasB = std::filesystem::exists("T7Hook_Movesets/" + fileB);
    ImGui::Text("Extracted status: %s [%s] | %s [%s]",
                rosterNames[rosterA], hasA ? "READY" : "Extract first",
                rosterNames[rosterB], hasB ? "READY" : "Extract first");

    if (ImGui::Button("Apply Roster A -> P1 & Roster B -> P2")) {
        if (hasA) InsertPresetToPlayer(fileA, 0);
        if (hasB) InsertPresetToPlayer(fileB, 1);
    }
    ImGui::SameLine();
    if (ImGui::Button("Swap Roster A <-> B (Apply P1/P2)")) {
        if (hasB) InsertPresetToPlayer(fileB, 0);
        if (hasA) InsertPresetToPlayer(fileA, 1);
    }
    if (ImGui::Button("Swap Winposes Between Roster A & B (.json)")) {
        if (hasA && hasB) {
            std::filesystem::copy_file("T7Hook_Movesets/" + fileB,
                                       std::string("T7Hook_Movesets/swapped_") + rosterNames[rosterA] + "_with_" + rosterNames[rosterB] + ".json",
                                       std::filesystem::copy_options::overwrite_existing);
            RefreshPresetList();
            snprintf(status_msg, sizeof(status_msg), "Created swapped preset: swapped_%s_with_%s.json",
                     rosterNames[rosterA], rosterNames[rosterB]);
        } else {
            snprintf(status_msg, sizeof(status_msg), "Extract both %s and %s in Extractor first.",
                     rosterNames[rosterA], rosterNames[rosterB]);
        }
    }
}

void MovesetStudio::DrawSceneAndWinposeTab() {
    RefreshPlayers();
    ImGui::TextWrapped("%s", status_msg);
    ImGui::Separator();

    // 1. Blender-like Scene & Playback Controls
    ImGui::Text("Practice Scene & Camera Studio");
    if (ImGui::Checkbox("Pause Scene (Safe 0.01x Freeze)", &TheMenu->m_bStudioFreeze)) {
        if (!TheMenu->m_bStudioFreeze) {
            TheMenu->m_bPhotoMode = false;
            TheMenu->m_bSlowMotion = false;
            SetGameSpeed(100);
        } else {
            SetGameSpeed(1);
        }
    }
    if (TheMenu->m_bStudioFreeze) {
        ImGui::SameLine();
        if (ImGui::Button("Step 1 Frame")) TheMenu->m_bPhotoStepFrame = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Unfreeze (1.0x)")) {
        TheMenu->m_bStudioFreeze = false;
        TheMenu->m_bPhotoMode = false;
        TheMenu->m_bSlowMotion = false;
        SetGameSpeed(100);
    }
    ImGui::SameLine();
    ImGui::Checkbox("Hide HUD", &TheMenu->m_bDisableHUD);

    if (ImGui::Checkbox("Slow-Mo", &TheMenu->m_bSlowMotion)) {
        if (!TheMenu->m_bSlowMotion) SetGameSpeed(100);
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(160.0f);
    ImGui::SliderFloat("Speed", &TheMenu->m_fSlowMotionSpeed, 0.05f, 2.0f, "%.2fx");

    ImGui::Checkbox("FreeCam (Mouse + WASD + Space/Shift)", &TheMenu->m_bFreeCam);
    ImGui::SameLine();
    ImGui::Checkbox("Custom FOV", &TheMenu->m_bCustomCameraFOV);
    ImGui::SliderFloat("FOV", &TheMenu->camFOV, 20.0f, 120.0f, "%.1f");
    ImGui::SliderFloat("Cam Roll", &TheMenu->camRot.Roll, -45.0f, 45.0f, "%.1f");

    ImGui::Checkbox("Show Bones (Drag LMB=Move / RMB=Rotate)", &show_bones);
    if (show_bones) {
        ImGui::SameLine();
        ImGui::Checkbox("Bone Names", &show_bone_names);
    }

    static char sceneName[64] = "my_scene";
    ImGui::InputText("Scene Name", sceneName, sizeof(sceneName));
    if (ImGui::Button("Save Scene (.json)")) {
        std::filesystem::create_directories("T7Hook_Movesets");
        std::string spath = std::string("T7Hook_Movesets/") + sceneName + "_scene.json";
        std::ofstream sout(spath);
        if (sout.is_open()) {
            sout << "{\n"
                 << "  \"camPos\": [" << TheMenu->camPos.X << ", " << TheMenu->camPos.Y << ", " << TheMenu->camPos.Z << "],\n"
                 << "  \"camRot\": [" << TheMenu->camRot.Pitch << ", " << TheMenu->camRot.Yaw << ", " << TheMenu->camRot.Roll << "],\n"
                 << "  \"camFOV\": " << TheMenu->camFOV << ",\n"
                 << "  \"hideHUD\": " << (TheMenu->m_bDisableHUD ? "true" : "false") << "\n"
                 << "}\n";
            snprintf(status_msg, sizeof(status_msg), "Saved scene to %s", spath.c_str());
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Load Scene (.json)")) {
        std::string spath = std::string("T7Hook_Movesets/") + sceneName + "_scene.json";
        std::ifstream sin(spath);
        if (sin.is_open()) {
            std::string sc((std::istreambuf_iterator<char>(sin)), std::istreambuf_iterator<char>());
            float px = 0, py = 0, pz = 0, rp = 0, ry = 0, rr = 0, fov = 70;
            if (sscanf(sc.c_str(),
                       "{\n  \"camPos\": [%f, %f, %f],\n  \"camRot\": [%f, %f, %f],\n  \"camFOV\": %f",
                       &px, &py, &pz, &rp, &ry, &rr, &fov) == 7) {
                TheMenu->camPos = { px, py, pz };
                TheMenu->camRot.Pitch = rp;
                TheMenu->camRot.Yaw = ry;
                TheMenu->camRot.Roll = rr;
                TheMenu->camFOV = fov;
                TheMenu->m_bFreeCam = true;
                TheMenu->m_bCustomCameraFOV = true;
                snprintf(status_msg, sizeof(status_msg), "Loaded scene %s!", spath.c_str());
            }
        } else {
            snprintf(status_msg, sizeof(status_msg), "Scene file not found: %s", spath.c_str());
        }
    }

    ImGui::Separator();

    // 2. Winpose / Intro Editor & Swapper
    ImGui::Text("Winpose & Intro Editor (Practice Mode)");
    ImGui::RadioButton("Winpose P1", &target_player, 0);
    ImGui::SameLine();
    ImGui::RadioButton("Winpose P2", &target_player, 1);
    ImGui::SameLine();
    ImGui::Text("(%s)", GetCharacterName(target_player));

    RebuildPaletteCache(target_player);
    static int winposeFilterMode = 0;
    static char winposeSearch[64] = "";
    ImGui::RadioButton("Strict Winposes", &winposeFilterMode, 0);
    ImGui::SameLine();
    ImGui::RadioButton("Grabs / Paired _y", &winposeFilterMode, 1);
    ImGui::SameLine();
    ImGui::RadioButton("Intros / Demos", &winposeFilterMode, 2);
    ImGui::SameLine();
    ImGui::RadioButton("All Moves", &winposeFilterMode, 3);
    ImGui::InputText("Search Move / ID", winposeSearch, sizeof(winposeSearch));

    auto isRealWinpose = [&](const char* name) -> bool {
        if (!name || !name[0]) return false;
        std::string n(name);
        std::transform(n.begin(), n.end(), n.begin(), ::tolower);
        // Primary Tekken 7 convention: [char]_w0x (winner) and [char]_w0x_y (opponent)
        for (size_t pos = 0; (pos = n.find("_w", pos)) != std::string::npos; pos += 2) {
            if (pos + 2 < n.size() && std::isdigit(static_cast<unsigned char>(n[pos + 2])))
                return true;
        }
        if (n.find("wing") != std::string::npos ||
            n.find("swing") != std::string::npos ||
            n.find("twin") != std::string::npos ||
            n.find("wind") != std::string::npos ||
            n.find("rewind") != std::string::npos ||
            n.find("wall") != std::string::npos ||
            n.find("hit") != std::string::npos ||
            n.find("dmg") != std::string::npos ||
            n.find("damage") != std::string::npos ||
            n.find("guard") != std::string::npos ||
            n.find("block") != std::string::npos ||
            n.find("throw") != std::string::npos)
            return false;
        return (n.find("win_") != std::string::npos ||
                n.find("_win") != std::string::npos ||
                n.find("winpose") != std::string::npos ||
                n.find("outro") != std::string::npos ||
                n.find("victory") != std::string::npos ||
                n.find("winner") != std::string::npos);
    };

    auto isOpponentWinposeY = [&](const char* name) -> bool {
        if (!name || !name[0]) return false;
        std::string n(name);
        std::transform(n.begin(), n.end(), n.begin(), ::tolower);
        return (n.find("_y") != std::string::npos);
    };

    auto findPairedOpponentY = [&](const char* winnerName) -> int {
        if (!winnerName || !winnerName[0]) return -1;
        std::string base(winnerName);
        std::transform(base.begin(), base.end(), base.begin(), ::tolower);
        if (base.find("_y") != std::string::npos) return -1;
        std::string target = base + "_y";
        for (const auto& entry : cached_palette) {
            std::string en(entry.name);
            std::transform(en.begin(), en.end(), en.begin(), ::tolower);
            if (en == target || en.rfind(target + "_", 0) == 0)
                return entry.index;
        }
        return -1;
    };

    auto isIntroOrDemo = [&](const char* name) -> bool {
        if (!name || !name[0]) return false;
        std::string n(name);
        std::transform(n.begin(), n.end(), n.begin(), ::tolower);
        return (n.find("intro") != std::string::npos ||
                n.find("appear") != std::string::npos ||
                n.find("demo") != std::string::npos ||
                n.find("cut_") != std::string::npos ||
                n.find("outro") != std::string::npos ||
                isRealWinpose(name));
    };

    static int selectedWinMove = -1;
    static int swapTargetWinMove = -1;
    if (ImGui::BeginChild("##WinposeList", ImVec2(0, 140), true)) {
        int shown = 0;
        for (const auto& entry : cached_palette) {
            if (winposeFilterMode == 0 && !isRealWinpose(entry.name)) continue;
            if (winposeFilterMode == 1) {
                std::string en(entry.name);
                std::transform(en.begin(), en.end(), en.begin(), ::tolower);
                bool isGrabOrY = (en.find("_y") != std::string::npos ||
                                  en.find("nage") != std::string::npos ||
                                  en.find("throw") != std::string::npos ||
                                  en.find("grab") != std::string::npos);
                if (!isGrabOrY) continue;
            }
            if (winposeFilterMode == 2 && !isIntroOrDemo(entry.name)) continue;
            if (winposeSearch[0]) {
                char idxBuf[16];
                snprintf(idxBuf, sizeof(idxBuf), "%d", entry.index);
                if (!CaseInsensitiveContains(entry.name, winposeSearch) &&
                    std::strstr(idxBuf, winposeSearch) == nullptr) {
                    continue;
                }
            }
            char wlbl[112];
            const char* tag = isOpponentWinposeY(entry.name) ? "[OPP _y] " : (isRealWinpose(entry.name) ? "[WIN] " : "");
            snprintf(wlbl, sizeof(wlbl), "%s[%d] %s", tag, entry.index, entry.name);
            if (ImGui::Selectable(wlbl, selectedWinMove == entry.index)) {
                selectedWinMove = entry.index;
                LoadMoveIntoSlot(target_player, entry.index, 0);
            }
            ++shown;
        }
        if (shown == 0 && winposeFilterMode == 0) {
            ImGui::TextDisabled("No strict winpose name matched—try 'Intros / Demos' or 'All Moves'.");
        }
        ImGui::EndChild();
    }

    if (selectedWinMove >= 0) {
        CustomMovePatch& wslot = chain_slots[0];
        ImGui::Text("Selected Winpose #%d: %s (Anim: %s)", wslot.move_index, wslot.name, wslot.anim_name);
        int wlen = (int)wslot.anim_max_len, wtr = (int)wslot.transition, wvuln = (int)wslot.vuln;
        if (ImGui::SliderInt("Winpose Length", &wlen, 10, 600)) wslot.anim_max_len = (uint32_t)wlen;
        if (ImGui::SliderInt("Next Transition ID", &wtr, 0, 3000)) wslot.transition = (uint16_t)wtr;
        if (ImGui::SliderInt("Winpose Flags", &wvuln, 0, 65535)) wslot.vuln = (uint32_t)wvuln;

        if (ImGui::Button("Apply Winpose Edits Live")) {
            ApplySlotToMemory(target_player, 0);
        }
        ImGui::SameLine();
        static bool autoAlignPaired = true;
        static float alignOffset[3] = { 0.0f, 0.0f, 0.0f };
        static float savedP1Pos[3] = { 0.0f, 0.0f, 0.0f };
        static float savedP2Pos[3] = { 0.0f, 0.0f, 0.0f };
        static bool hasSavedPos = false;

        auto alignOtherToTarget = [&](int srcP, int dstP) {
            uintptr_t srcBase = GetPlayerBase(srcP);
            uintptr_t dstBase = GetPlayerBase(dstP);
            if (IsReadable(srcBase + 0xE0, sizeof(float) * 3) && IsWritable(dstBase + 0xE0, sizeof(float) * 3)) {
                float* sp = reinterpret_cast<float*>(srcBase + 0xE0);
                float* dp = reinterpret_cast<float*>(dstBase + 0xE0);
                if (!hasSavedPos) {
                    savedP1Pos[0] = sp[0]; savedP1Pos[1] = sp[1]; savedP1Pos[2] = sp[2];
                    savedP2Pos[0] = dp[0]; savedP2Pos[1] = dp[1]; savedP2Pos[2] = dp[2];
                    hasSavedPos = true;
                }
                dp[0] = sp[0] + alignOffset[0];
                dp[1] = sp[1] + alignOffset[1];
                dp[2] = sp[2] + alignOffset[2];
                // Also match facing/orientation block when available (CharacterInfo + 0xEC)
                if (IsReadable(srcBase + 0xEC, 8) && IsWritable(dstBase + 0xEC, 8)) {
                    std::memcpy(reinterpret_cast<void*>(dstBase + 0xEC),
                                reinterpret_cast<const void*>(srcBase + 0xEC), 8);
                }
            }
        };

        ImGui::Checkbox("Auto-Align Opponent to Origin on Paired Scene", &autoAlignPaired);
        ImGui::SliderFloat3("Paired Offset (X/Y/Z)", alignOffset, -200.0f, 200.0f, "%.1f");
        if (ImGui::Button("Align Now")) {
            int other = (target_player == 0) ? 1 : 0;
            alignOtherToTarget(target_player, other);
            snprintf(status_msg, sizeof(status_msg), "Aligned opponent to %s origin (offset %.1f, %.1f, %.1f).",
                     GetCharacterName(target_player), alignOffset[0], alignOffset[1], alignOffset[2]);
        }
        ImGui::SameLine();
        if (ImGui::Button("Swap P1/P2 Pos")) {
            uintptr_t b0 = GetPlayerBase(0), b1 = GetPlayerBase(1);
            if (IsWritable(b0 + 0xE0, 12) && IsWritable(b1 + 0xE0, 12)) {
                float tmp[3];
                std::memcpy(tmp, reinterpret_cast<const void*>(b0 + 0xE0), 12);
                std::memcpy(reinterpret_cast<void*>(b0 + 0xE0), reinterpret_cast<const void*>(b1 + 0xE0), 12);
                std::memcpy(reinterpret_cast<void*>(b1 + 0xE0), tmp, 12);
                snprintf(status_msg, sizeof(status_msg), "Swapped P1 and P2 positions.");
            }
        }
        if (hasSavedPos) {
            ImGui::SameLine();
            if (ImGui::Button("Restore Pos")) {
                uintptr_t b0 = GetPlayerBase(0), b1 = GetPlayerBase(1);
                if (IsWritable(b0 + 0xE0, 12)) std::memcpy(reinterpret_cast<void*>(b0 + 0xE0), savedP1Pos, 12);
                if (IsWritable(b1 + 0xE0, 12)) std::memcpy(reinterpret_cast<void*>(b1 + 0xE0), savedP2Pos, 12);
                hasSavedPos = false;
            }
        }

        if (ImGui::Button("Play / Resume Winpose")) {
            StartWinposePreview(target_player, wslot.move_index, wslot.anim_max_len, true, true);
        }
        ImGui::SameLine();
        int pairedYIdx = findPairedOpponentY(wslot.name);
        if (ImGui::Button(pairedYIdx >= 0 ? "Play Scene (Winner + _y)" : "Play Both (P1 & P2)")) {
            int other = (target_player == 0) ? 1 : 0;
            if (autoAlignPaired) alignOtherToTarget(target_player, other);
            StartWinposePreview(target_player, wslot.move_index, wslot.anim_max_len, true, true);
            if (pairedYIdx >= 0) {
                PlayOtherPlayerMoveOnTarget(target_player, pairedYIdx, other);
                snprintf(status_msg, sizeof(status_msg), "Playing paired scene: %s (#%d) + opponent _y (#%d) — press F6 when frozen!",
                         wslot.name, wslot.move_index, pairedYIdx);
            } else {
                StartWinposePreview(other, wslot.move_index, wslot.anim_max_len, true, true);
            }
        }
        if (pairedYIdx >= 0) {
            ImGui::SameLine();
            if (ImGui::Button("Play _y on Opponent")) {
                int other = (target_player == 0) ? 1 : 0;
                if (autoAlignPaired) alignOtherToTarget(target_player, other);
                PlayOtherPlayerMoveOnTarget(target_player, pairedYIdx, other);
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Reset Practice (F6)")) {
            ResetToDefaultPracticeMode();
        }
        if (ImGui::Button("Play On Other Player")) {
            int other = (target_player == 0) ? 1 : 0;
            PlayOtherPlayerMoveOnTarget(target_player, wslot.move_index, other);
        }
        ImGui::SameLine();
        if (ImGui::Button("Export Anim (.t7a)")) {
            ExportBinaryMove(target_player, wslot.move_index);
        }
        ImGui::SameLine();
        if (ImGui::Button("Pause Winpose")) {
            TheMenu->m_bStudioFreeze = true;
            SetGameSpeed(1);
        }
        if (ImGui::Button("Extract Winpose (.json)")) {
            std::filesystem::create_directories("T7Hook_Movesets");
            std::string wpath = std::string("T7Hook_Movesets/winpose_") + GetCharacterName(target_player) + "_" + std::to_string(wslot.move_index) + ".json";
            std::ofstream wout(wpath);
            if (wout.is_open()) {
                wout << "{\n  \"character\": \"" << GetCharacterName(target_player) << "\",\n  \"patches\": [\n"
                     << "    {\"move_index\": " << wslot.move_index
                     << ", \"name\": \"" << wslot.name << "\""
                     << ", \"anim_name\": \"" << wslot.anim_name << "\""
                     << ", \"vuln\": " << wslot.vuln
                     << ", \"hitlevel\": " << wslot.hitlevel
                     << ", \"transition\": " << wslot.transition
                     << ", \"anim_max_len\": " << wslot.anim_max_len
                     << ", \"hitbox_location\": " << wslot.hitbox_location
                     << ", \"startup\": " << wslot.startup
                     << ", \"recovery\": " << wslot.recovery
                     << ", \"damage\": " << wslot.damage << "}\n  ]\n}\n";
                RefreshPresetList();
                snprintf(status_msg, sizeof(status_msg), "Extracted winpose #%d to %s", wslot.move_index, wpath.c_str());
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Set as Swap Source")) {
            swapTargetWinMove = selectedWinMove;
            snprintf(status_msg, sizeof(status_msg), "Winpose #%d marked as swap source. Pick another and click Swap.", swapTargetWinMove);
        }
        if (swapTargetWinMove >= 0 && swapTargetWinMove != selectedWinMove) {
            ImGui::SameLine();
            if (ImGui::Button("Swap With Selected")) {
                uintptr_t ms = ReadMovesetPtr(target_player);
                uint64_t cnt = 0;
                uintptr_t head = ReadMovelistHead(ms, &cnt);
                if (head && static_cast<uint64_t>(swapTargetWinMove) < cnt && static_cast<uint64_t>(selectedWinMove) < cnt) {
                    uintptr_t a = head + static_cast<uintptr_t>(swapTargetWinMove) * kMoveSize;
                    uintptr_t b = head + static_cast<uintptr_t>(selectedWinMove) * kMoveSize;
                    if (IsWritable(a, kMoveSize) && IsWritable(b, kMoveSize)) {
                        uint8_t tmp[kMoveSize];
                        std::memcpy(tmp, reinterpret_cast<const void*>(a), kMoveSize);
                        std::memcpy(reinterpret_cast<void*>(a), reinterpret_cast<const void*>(b), kMoveSize);
                        std::memcpy(reinterpret_cast<void*>(b), tmp, kMoveSize);
                        snprintf(status_msg, sizeof(status_msg), "Swapped Winpose #%d <-> #%d live!", swapTargetWinMove, selectedWinMove);
                        Notifications->SetNotificationTime(2000);
                        Notifications->PushNotification(status_msg);
                    }
                }
            }
        }
    }
    ImGui::Separator();
    ImGui::Text("Import Another Character's Winpose/Move (.t7a) — F5 to Replay");
    if (available_anims.empty()) RefreshAnimList();
    if (ImGui::Button("Refresh .t7a List")) RefreshAnimList();
    if (ImGui::BeginChild("##AnimList", ImVec2(0, 100), true)) {
        for (int i = 0; i < static_cast<int>(available_anims.size()); ++i) {
            if (ImGui::Selectable(available_anims[i].c_str(), selected_anim_idx == i)) {
                selected_anim_idx = i;
            }
        }
        ImGui::EndChild();
    }
    if (selected_anim_idx >= 0 && selected_anim_idx < static_cast<int>(available_anims.size())) {
        const std::string& af = available_anims[selected_anim_idx];
        if (ImGui::Button("Import & Play on P1")) ImportAndPlayBinaryMove(af, 0);
        ImGui::SameLine();
        if (ImGui::Button("Import & Play on P2")) ImportAndPlayBinaryMove(af, 1);
    }
}

bool MovesetStudio::SaveCustomLibrary() {
    std::filesystem::create_directories("T7Hook_Movesets");
    std::string path = std::string("T7Hook_Movesets/list_") + custom_list_name + ".json";
    std::ofstream out(path);
    if (!out.is_open()) {
        snprintf(status_msg, sizeof(status_msg), "Failed to save list: %s", path.c_str());
        return false;
    }
    out << "{\n  \"list_name\": \"" << custom_list_name << "\",\n  \"entries\": [\n";
    for (size_t i = 0; i < custom_library.size(); ++i) {
        const auto& e = custom_library[i];
        out << "    {\"player\": " << e.player
            << ", \"move_index\": " << e.move_index
            << ", \"category\": \"" << e.category << "\""
            << ", \"character\": \"" << e.character << "\""
            << ", \"name\": \"" << e.name << "\""
            << ", \"anim_len\": " << e.anim_len << "}";
        if (i + 1 < custom_library.size()) out << ",";
        out << "\n";
    }
    out << "  ]\n}\n";
    snprintf(status_msg, sizeof(status_msg), "Saved custom list '%s' (%zu items) to %s",
             custom_list_name, custom_library.size(), path.c_str());
    return true;
}

bool MovesetStudio::LoadCustomLibrary() {
    std::string path = std::string("T7Hook_Movesets/list_") + custom_list_name + ".json";
    std::ifstream in(path);
    if (!in.is_open()) {
        snprintf(status_msg, sizeof(status_msg), "List file not found: %s", path.c_str());
        return false;
    }
    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    custom_library.clear();
    size_t pos = 0;
    while ((pos = content.find("{\"player\":", pos)) != std::string::npos) {
        SavedLibraryEntry e{};
        int parsed = sscanf(
            content.c_str() + pos,
            "{\"player\": %d, \"move_index\": %d, \"category\": \"%23[^\"]\", \"character\": \"%31[^\"]\", \"name\": \"%63[^\"]\", \"anim_len\": %u}",
            &e.player, &e.move_index, e.category, e.character, e.name, &e.anim_len);
        if (parsed == 6) custom_library.push_back(e);
        pos += 10;
    }
    snprintf(status_msg, sizeof(status_msg), "Loaded %zu items from %s", custom_library.size(), path.c_str());
    return true;
}

bool MovesetStudio::ApplyTempSingleMoveSwap(int player, int srcMoveIdx, int dstMoveIdx) {
    RefreshPlayers();
    uintptr_t ms = ReadMovesetPtr(player);
    uint64_t cnt = 0;
    uintptr_t head = ReadMovelistHead(ms, &cnt);
    if (!head || srcMoveIdx < 0 || dstMoveIdx < 0 ||
        static_cast<uint64_t>(srcMoveIdx) >= cnt || static_cast<uint64_t>(dstMoveIdx) >= cnt) {
        snprintf(status_msg, sizeof(status_msg), "Temp swap failed: move index out of range.");
        return false;
    }
    uintptr_t src = head + static_cast<uintptr_t>(srcMoveIdx) * kMoveSize;
    uintptr_t dst = head + static_cast<uintptr_t>(dstMoveIdx) * kMoveSize;
    if (!IsReadable(src, kMoveSize) || !IsWritable(dst, kMoveSize)) {
        snprintf(status_msg, sizeof(status_msg), "Temp swap failed: memory not accessible.");
        return false;
    }
    // Restore previous temp swap first so only one single move is swapped at a time
    RestoreTempSingleMoveSwap();
    std::memcpy(temp_swap_orig_bytes, reinterpret_cast<const void*>(dst), kMoveSize);
    temp_swap_orig_addr = dst;
    has_temp_swap_backup = true;

    // Copy full 0xB0 move (preserves damage/hit_condition_addr, grab extra_properties_ptr, and cancel_addr!)
    std::memcpy(reinterpret_cast<void*>(dst), reinterpret_cast<const void*>(src), kMoveSize);
    snprintf(status_msg, sizeof(status_msg), "Temp swapped move #%d -> slot #%d on %s (current fight only; F6 restores).",
             srcMoveIdx, dstMoveIdx, GetCharacterName(player));
    Notifications->SetNotificationTime(2500);
    Notifications->PushNotification(status_msg);
    return true;
}

void MovesetStudio::RestoreTempSingleMoveSwap() {
    if (has_temp_swap_backup && temp_swap_orig_addr && IsWritable(temp_swap_orig_addr, kMoveSize)) {
        std::memcpy(reinterpret_cast<void*>(temp_swap_orig_addr), temp_swap_orig_bytes, kMoveSize);
    }
    has_temp_swap_backup = false;
    temp_swap_orig_addr = 0;
}

void MovesetStudio::DrawCustomLibraryTab() {
    RefreshPlayers();
    static bool autoLoaded = false;
    if (!autoLoaded) {
        autoLoaded = true;
        snprintf(custom_list_name, sizeof(custom_list_name), "winposes");
        LoadCustomLibrary();
    }
    ImGui::TextWrapped("%s", status_msg);
    ImGui::Separator();

    ImGui::Text("Quick Playlists (Separated: Winposes vs Fight Moves)");
    // Live Current Move Identifier (press u+j / i+k in Practice Mode to see exact move ID & name)
    int liveId = ReadCurrentMoveId(target_player);
    char liveName[64] = "";
    if (liveId >= 0) {
        uintptr_t lms = ReadMovesetPtr(target_player);
        uint64_t lcnt = 0;
        uintptr_t lhead = ReadMovelistHead(lms, &lcnt);
        if (lhead && static_cast<uint64_t>(liveId) < lcnt) {
            uintptr_t lmv = lhead + static_cast<uintptr_t>(liveId) * kMoveSize;
            ReadSafeCStr(*reinterpret_cast<const uintptr_t*>(lmv + kMoveNamePtr), liveName, sizeof(liveName));
        }
    }
    ImGui::TextColored(ImVec4(0.3f, 1.0f, 0.5f, 1.0f), "LIVE %s Move: #%d (%s)",
                       GetCharacterName(target_player), liveId, liveName[0] ? liveName : "-");

    static std::vector<std::pair<std::string, int>> throwMatches;
    if (ImGui::Button("Identify u+j (1+3) & i+k (2+4) Grabs")) {
        throwMatches.clear();
        uintptr_t ms = ReadMovesetPtr(target_player);
        uint64_t mvCnt = 0;
        uintptr_t head = ReadMovelistHead(ms, &mvCnt);
        if (ms && IsReadable(ms + 0x1B0, 16)) {
            uintptr_t cancelHead = *reinterpret_cast<const uintptr_t*>(ms + 0x1B0);
            uint64_t cancelCnt = *reinterpret_cast<const uint64_t*>(ms + 0x1B8);
            if (cancelCnt > 20000) cancelCnt = 20000;
            for (uint64_t c = 0; c < cancelCnt && IsReadable(cancelHead + c * 0x28, 0x28); ++c) {
                uintptr_t ce = cancelHead + c * 0x28;
                uint64_t cmd = *reinterpret_cast<const uint64_t*>(ce + 0x00);
                uint16_t mid = *reinterpret_cast<const uint16_t*>(ce + 0x24);
                const char* tag = nullptr;
                if ((cmd & 0xA000ULL) == 0xA000ULL) tag = "u+j (1+3)";
                else if ((cmd & 0x14000ULL) == 0x14000ULL) tag = "i+k (2+4)";
                if (!tag || mid >= mvCnt) continue;
                bool dup = false;
                for (const auto& existing : throwMatches) {
                    if (existing.second == mid) { dup = true; break; }
                }
                if (dup) continue;
                char nm[64] = "";
                if (head && IsReadable(head + mid * kMoveSize, kMoveSize)) {
                    ReadSafeCStr(*reinterpret_cast<const uintptr_t*>(head + mid * kMoveSize + kMoveNamePtr), nm, sizeof(nm));
                }
                char label[128];
                snprintf(label, sizeof(label), "[%s] #%u %s", tag, mid, nm[0] ? nm : "<unnamed>");
                throwMatches.emplace_back(label, static_cast<int>(mid));
                if (throwMatches.size() >= 60) break;
            }
        }
        snprintf(status_msg, sizeof(status_msg), "Found %zu u+j (1+3) / i+k (2+4) grab candidates on %s.",
                 throwMatches.size(), GetCharacterName(target_player));
    }
    if (!throwMatches.empty()) {
        if (ImGui::BeginChild("##ThrowMatches", ImVec2(0, 95), true)) {
            for (int ti = 0; ti < static_cast<int>(throwMatches.size()); ++ti) {
                ImGui::PushID(10000 + ti);
                ImGui::Text("%s", throwMatches[ti].first.c_str());
                ImGui::SameLine();
                if (ImGui::SmallButton("Play")) {
                    TriggerMoveInGame(target_player, throwMatches[ti].second);
                }
                ImGui::SameLine();
                if (ImGui::SmallButton("+List")) {
                    SavedLibraryEntry item{};
                    item.player = target_player;
                    item.move_index = throwMatches[ti].second;
                    snprintf(item.category, sizeof(item.category), "Grab");
                    snprintf(item.character, sizeof(item.character), "%s", GetCharacterName(target_player));
                    snprintf(item.name, sizeof(item.name), "%s", throwMatches[ti].first.c_str());
                    item.anim_len = 90;
                    custom_library.push_back(item);
                    snprintf(status_msg, sizeof(status_msg), "Added %s to My Custom List.", item.name);
                }
                ImGui::PopID();
            }
            ImGui::EndChild();
        }
    }
    if (ImGui::Button("Load Winposes Playlist")) {
        snprintf(custom_list_name, sizeof(custom_list_name), "winposes");
        LoadCustomLibrary();
    }
    ImGui::SameLine();
    if (ImGui::Button("Load My Custom Moves")) {
        snprintf(custom_list_name, sizeof(custom_list_name), "my_custom_moves");
        LoadCustomLibrary();
    }
    ImGui::Checkbox("F5 Winpose Slow-Mo", &winpose_use_slowmo);
    if (winpose_use_slowmo) {
        ImGui::SameLine();
        ImGui::SetNextItemWidth(140.0f);
        ImGui::SliderInt("Winpose Speed %", &winpose_slowmo_speed, 15, 100, "%d%%");
    }
    ImGui::InputInt("Temp Swap Target Slot ID (1 move)", &temp_swap_dst_idx);
    if (has_temp_swap_backup) {
        ImGui::SameLine();
        if (ImGui::Button("Revert Temp Swap")) RestoreTempSingleMoveSwap();
    }
    ImGui::Separator();

    ImGui::RadioButton("Source P1", &target_player, 0);
    ImGui::SameLine();
    ImGui::RadioButton("Source P2", &target_player, 1);
    ImGui::SameLine();
    ImGui::Text("(%s)", GetCharacterName(target_player));
    if (winpose_locked_until_f6) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(1, 0.8f, 0, 1), "[LOCKED - Press F6 to Reset]");
    }

    static int catIdx = 2; // Pose
    const char* categories[] = { "Move", "Action", "Pose", "Winpose", "Grab" };
    ImGui::Combo("Category Tag", &catIdx, categories, 5);
    ImGui::SameLine();
    if (ImGui::Button("Capture Current Move ID")) {
        int curId = ReadCurrentMoveId(target_player);
        if (curId >= 0) {
            uintptr_t ms = ReadMovesetPtr(target_player);
            uint64_t cnt = 0;
            uintptr_t head = ReadMovelistHead(ms, &cnt);
            SavedLibraryEntry item{};
            item.player = target_player;
            item.move_index = curId;
            snprintf(item.category, sizeof(item.category), "%s", categories[catIdx]);
            snprintf(item.character, sizeof(item.character), "%s", GetCharacterName(target_player));
            if (head && static_cast<uint64_t>(curId) < cnt) {
                uintptr_t mv = head + static_cast<uintptr_t>(curId) * kMoveSize;
                ReadSafeCStr(*reinterpret_cast<const uintptr_t*>(mv + kMoveNamePtr), item.name, sizeof(item.name));
                if (IsReadable(mv + kMoveAnimMaxLen, 4))
                    item.anim_len = *reinterpret_cast<const uint32_t*>(mv + kMoveAnimMaxLen);
            }
            if (!item.name[0]) snprintf(item.name, sizeof(item.name), "move_%d", curId);
            custom_library.push_back(item);
            snprintf(status_msg, sizeof(status_msg), "Captured [%s] %s #%d (%s) into list!",
                     item.category, item.character, item.move_index, item.name);
        }
    }
    ImGui::InputText("Search Move / Pose / ID", custom_list_search, sizeof(custom_list_search));

    RebuildPaletteCache(target_player);
    static int pickedLibMove = -1;
    static char pickedLibName[64] = "";
    if (ImGui::BeginChild("##LibSourceList", ImVec2(0, 140), true)) {
        for (const auto& entry : cached_palette) {
            if (custom_list_search[0]) {
                char idxBuf[16];
                snprintf(idxBuf, sizeof(idxBuf), "%d", entry.index);
                if (!CaseInsensitiveContains(entry.name, custom_list_search) &&
                    std::strstr(idxBuf, custom_list_search) == nullptr) {
                    continue;
                }
            }
            char lbl[96];
            snprintf(lbl, sizeof(lbl), "[%d] %s", entry.index, entry.name);
            if (ImGui::Selectable(lbl, pickedLibMove == entry.index)) {
                pickedLibMove = entry.index;
                snprintf(pickedLibName, sizeof(pickedLibName), "%s", entry.name);
            }
        }
        ImGui::EndChild();
    }

    if (pickedLibMove >= 0 && ImGui::Button("+ Add to My Custom List")) {
        SavedLibraryEntry item{};
        item.player = target_player;
        item.move_index = pickedLibMove;
        snprintf(item.category, sizeof(item.category), "%s", categories[catIdx]);
        snprintf(item.character, sizeof(item.character), "%s", GetCharacterName(target_player));
        snprintf(item.name, sizeof(item.name), "%s", pickedLibName);
        uintptr_t ms = ReadMovesetPtr(target_player);
        uint64_t cnt = 0;
        uintptr_t head = ReadMovelistHead(ms, &cnt);
        if (head && static_cast<uint64_t>(pickedLibMove) < cnt) {
            uintptr_t mv = head + static_cast<uintptr_t>(pickedLibMove) * kMoveSize;
            if (IsReadable(mv + kMoveAnimMaxLen, 4))
                item.anim_len = *reinterpret_cast<const uint32_t*>(mv + kMoveAnimMaxLen);
        }
        custom_library.push_back(item);
        snprintf(status_msg, sizeof(status_msg), "Added [%s] #%d %s to My Custom List.",
                 item.category, item.move_index, item.name);
    }

    ImGui::Separator();
    ImGui::InputText("List File Name", custom_list_name, sizeof(custom_list_name));
    if (ImGui::Button("Save List (.json)")) SaveCustomLibrary();
    ImGui::SameLine();
    if (ImGui::Button("Load List (.json)")) LoadCustomLibrary();
    ImGui::SameLine();
    if (ImGui::Button("Reset Practice (F6)")) ResetToDefaultPracticeMode();

    ImGui::Separator();
    ImGui::Text("My Saved List (%zu items):", custom_library.size());
    if (ImGui::BeginChild("##MySavedList", ImVec2(0, 170), true)) {
        int removeIdx = -1;
        for (int i = 0; i < static_cast<int>(custom_library.size()); ++i) {
            const auto& e = custom_library[i];
            ImGui::PushID(i);
            ImGui::Text("[%s] %s #%d %s", e.category, e.character, e.move_index, e.name);
            if (e.move_index < 0) {
                ImGui::SameLine();
                if (ImGui::SmallButton("Bind Current Move")) {
                    int curId = ReadCurrentMoveId(target_player);
                    if (curId >= 0) {
                        custom_library[i].move_index = curId;
                        custom_library[i].player = target_player;
                        uintptr_t ms = ReadMovesetPtr(target_player);
                        uint64_t cnt = 0;
                        uintptr_t head = ReadMovelistHead(ms, &cnt);
                        if (head && static_cast<uint64_t>(curId) < cnt) {
                            uintptr_t mv = head + static_cast<uintptr_t>(curId) * kMoveSize;
                            if (IsReadable(mv + kMoveAnimMaxLen, 4))
                                custom_library[i].anim_len = *reinterpret_cast<const uint32_t*>(mv + kMoveAnimMaxLen);
                        }
                        SaveCustomLibrary();
                        snprintf(status_msg, sizeof(status_msg), "Bound %s '%s' to live move #%d!",
                                 custom_library[i].character, custom_library[i].name, curId);
                    }
                }
            } else {
                ImGui::SameLine();
                if (ImGui::SmallButton("Play P1")) {
                    bool isWin = (std::strcmp(e.category, "Winpose") == 0 || std::strcmp(e.category, "Winpose_Y") == 0 || std::strcmp(e.category, "Pose") == 0);
                    StartWinposePreview(0, e.move_index, e.anim_len, isWin, isWin);
                }
                ImGui::SameLine();
                if (ImGui::SmallButton("Play P2")) {
                    bool isWin = (std::strcmp(e.category, "Winpose") == 0 || std::strcmp(e.category, "Winpose_Y") == 0 || std::strcmp(e.category, "Pose") == 0);
                    StartWinposePreview(1, e.move_index, e.anim_len, isWin, isWin);
                }
                if (std::strcmp(e.category, "Move") == 0 || std::strcmp(e.category, "Grab") == 0) {
                    ImGui::SameLine();
                    if (ImGui::SmallButton("Swap->Target")) {
                        ApplyTempSingleMoveSwap(target_player, e.move_index, temp_swap_dst_idx);
                    }
                }
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("X")) removeIdx = i;
            ImGui::PopID();
        }
        if (removeIdx >= 0) custom_library.erase(custom_library.begin() + removeIdx);
        ImGui::EndChild();
    }
}

void MovesetStudio::DrawBoneOverlay() {
    if (!show_bones) return;
    if (!APlayerCameraManager_Static) return;
    if (!GetWorld() || !GetWorld()->PersistentLevel || !(GetWorld()->StreamingLevels.Count > 0)) return;

    ACharacterManager* cm = GetCharacterManager();
    if (!cm || !IsReadable(reinterpret_cast<uintptr_t>(cm), 64)) return;
    ACharacterLoadHelper* clh = cm->GetLoadHelper();
    if (!clh || !clh->GetInfoOffset() || clh->GetNumCharacters() < 2) return;

    const FMinimalViewInfo& pov = APlayerCameraManager_Static->CameraCache.POV;
    FQuat q;
    pov.Rotation.Quaternion(&q);
    FMatrix camMat;
    camMat.FromQuat(&q);
    FVector fwd, right, up;
    camMat.GetForward(&fwd);
    camMat.GetRight(&right);
    camMat.GetUp(&up);

    ImVec2 disp = ImGui::GetIO().DisplaySize;
    if (disp.x <= 0 || disp.y <= 0) return;
    float fovRad = (pov.FOV > 1.0f ? pov.FOV : 90.0f) * 3.14159265f / 180.0f;
    float halfW = disp.x * 0.5f;
    float halfH = disp.y * 0.5f;
    float projScale = halfW / std::tan(fovRad * 0.5f);

    auto worldToScreen = [&](const FVector& w, ImVec2& out) -> bool {
        FVector delta = w - pov.Location;
        float z = delta.X * fwd.X + delta.Y * fwd.Y + delta.Z * fwd.Z;
        if (z <= 1.0f) return false;
        float x = delta.X * right.X + delta.Y * right.Y + delta.Z * right.Z;
        float y = delta.X * up.X + delta.Y * up.Y + delta.Z * up.Z;
        out.x = halfW + (x / z) * projScale;
        out.y = halfH - (y / z) * projScale;
        return (out.x >= -50 && out.x <= disp.x + 50 && out.y >= -50 && out.y <= disp.y + 50);
    };

    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const EMeshComponentType meshTypes[] = { MCT_UpperMesh, MCT_LowerMesh, MCT_FaceMesh };
    const ImU32 colors[] = { IM_COL32(0, 255, 255, 220), IM_COL32(255, 165, 0, 220) };
    const ImVec2 mousePos = ImGui::GetIO().MousePos;
    const bool overImGui = ImGui::GetIO().WantCaptureMouse;
    const bool lmbDown = ImGui::IsMouseDown(0);
    const bool rmbDown = ImGui::IsMouseDown(1);
    const bool lmbClicked = TheMenu->m_bIsActive && !overImGui && ImGui::IsMouseClicked(0);
    const bool rmbClicked = TheMenu->m_bIsActive && !overImGui && ImGui::IsMouseClicked(1);

    if (!lmbDown && !rmbDown) {
        dragging_mode = 0;
    }

    if (dragging_mode != 0 && picked_bone_side >= 0 && picked_bone_index >= 0 && picked_bone_index < 512) {
        float mdx = mousePos.x - drag_last_mouse[0];
        float mdy = mousePos.y - drag_last_mouse[1];
        BoneOverride& ov = bone_overrides[picked_bone_side][picked_bone_index];
        if (dragging_mode == 1) {
            // Move along camera Right / Up
            ov.pos[0] += (right.X * mdx - up.X * mdy) * 0.35f;
            ov.pos[1] += (right.Y * mdx - up.Y * mdy) * 0.35f;
            ov.pos[2] += (right.Z * mdx - up.Z * mdy) * 0.35f;
        } else if (dragging_mode == 2) {
            // Rotate Pitch / Yaw
            ov.rot[1] += mdx * 0.5f;
            ov.rot[0] -= mdy * 0.5f;
        }
    }
    drag_last_mouse[0] = mousePos.x;
    drag_last_mouse[1] = mousePos.y;

    for (int side = 0; side < 2; ++side) {
        auto* info = clh->GetLoadInfo(side == 0 ? SIDE_LEFT : SIDE_RIGHT);
        if (!info || !info->pTekkenPlayer) continue;
        for (EMeshComponentType mt : meshTypes) {
            USkeletalMeshComponent* mesh = info->pTekkenPlayer->GetMeshComponent(mt);
            if (!mesh || !IsReadable(reinterpret_cast<uintptr_t>(mesh) + 0x6C8, sizeof(uintptr_t))) continue;
            if (!mesh->SkeletalMesh || !IsReadable(reinterpret_cast<uintptr_t>(mesh->SkeletalMesh) + 0x120, sizeof(int))) continue;
            int numBones = mesh->SkeletalMesh->GetNumBones();
            if (numBones <= 0 || numBones > 512) continue;
            for (int b = 0; b < numBones; ++b) {
                FVector bpos;
                mesh->GetBoneLocation(&bpos, b);
                const BoneOverride& ov = bone_overrides[side][b];
                FVector dispPos = bpos;
                dispPos.X += ov.pos[0];
                dispPos.Y += ov.pos[1];
                dispPos.Z += ov.pos[2];

                ImVec2 s, sOrig;
                bool vis = worldToScreen(dispPos, s);
                if (!vis) continue;

                float dx = mousePos.x - s.x;
                float dy = mousePos.y - s.y;
                bool hovered = (dx * dx + dy * dy) <= 144.0f;
                bool isPicked = (picked_bone_side == side && picked_bone_index == b);
                if (hovered && (lmbClicked || rmbClicked)) {
                    picked_bone_side = side;
                    picked_bone_index = b;
                    dragging_mode = lmbClicked ? 1 : 2;
                    FName fname;
                    mesh->GetBoneName(&fname, b);
                    if (fname.Index > 0) {
                        static FString fstr;
                        fname.ToString(&fstr);
                        snprintf(picked_bone_name, sizeof(picked_bone_name), "%ls", fstr.GetStr());
                    } else {
                        snprintf(picked_bone_name, sizeof(picked_bone_name), "Bone_%d", b);
                    }
                }
                if (isPicked) {
                    picked_bone_coords[0] = dispPos.X;
                    picked_bone_coords[1] = dispPos.Y;
                    picked_bone_coords[2] = dispPos.Z;
                    if (worldToScreen(bpos, sOrig) && (ov.pos[0] != 0 || ov.pos[1] != 0 || ov.pos[2] != 0)) {
                        dl->AddLine(sOrig, s, IM_COL32(255, 255, 0, 200), 2.0f);
                    }
                }
                ImU32 col = isPicked ? IM_COL32(255, 255, 0, 255) : (hovered ? IM_COL32(255, 255, 255, 255) : colors[side]);
                dl->AddCircleFilled(s, isPicked ? 6.5f : (hovered ? 5.5f : 3.0f), col);
                if ((show_bone_names && (b % 2 == 0)) || isPicked || hovered) {
                    FName fname;
                    mesh->GetBoneName(&fname, b);
                    if (fname.Index > 0) {
                        static FString fstr;
                        fname.ToString(&fstr);
                        char nbuf[128];
                        if (isPicked)
                            snprintf(nbuf, sizeof(nbuf), "%ls | Pos(%.1f,%.1f,%.1f) Rot(%.1f,%.1f)",
                                     fstr.GetStr(), dispPos.X, dispPos.Y, dispPos.Z, ov.rot[0], ov.rot[1]);
                        else
                            snprintf(nbuf, sizeof(nbuf), "%ls", fstr.GetStr());
                        dl->AddText(ImVec2(s.x + 7, s.y - 6), col, nbuf);
                    }
                }
            }
        }
    }
}
