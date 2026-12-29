#pragma once
#include <cstdint>
#include <string>
#include <vector>

struct CustomMovePatch {
    int move_index = 0;
    char name[64] = "";
    char anim_name[64] = "";
    uint32_t vuln = 0;
    uint32_t hitlevel = 0;
    uint16_t transition = 0;
    uint32_t anim_max_len = 0;
    uint32_t hitbox_location = 0;
    uint32_t startup = 0;
    uint32_t recovery = 0;
    uint32_t damage = 0;
    bool assigned = false;
};

struct DragMovePayload {
    int source_player;
    int move_index;
    int source_slot; // -1 if from move palette, >=0 if reordering chain slot
};

struct MovePaletteEntry {
    int index;
    char name[64];
};

struct BoneOverride {
    float pos[3] = { 0.0f, 0.0f, 0.0f };
    float rot[3] = { 0.0f, 0.0f, 0.0f };
};

struct SavedLibraryEntry {
    int player = 0;
    int move_index = 0;
    char category[24] = "Pose";
    char character[32] = "";
    char name[64] = "";
    uint32_t anim_len = 0;
};

class MovesetStudio {
public:
    static constexpr int kChainSlots = 6;

    uintptr_t p1_base = 0;
    uintptr_t p2_base = 0;
    uintptr_t p1_orig_moveset = 0;
    uintptr_t p2_orig_moveset = 0;

    // Auto-probed offsets inside CharacterInfo*
    uintptr_t motbin_offset = 0x1520;
    uintptr_t move_id_offset = 0x350;
    bool offsets_probed = false;

    char move_filter[64] = "";
    char mod_name[64] = "my_custom_moveset";
    char status_msg[256] = "Enter Practice Mode or a Match — characters auto-detect automatically.";

    int target_player = 0; // 0 = P1, 1 = P2
    int selected_slot = 0;
    bool show_bones = false;
    bool show_bone_names = false;
    int picked_bone_side = -1;
    int picked_bone_index = -1;
    int dragging_mode = 0; // 0=none, 1=move (LMB), 2=rotate (RMB)
    float drag_last_mouse[2] = { 0.0f, 0.0f };
    char picked_bone_name[64] = "None";
    float picked_bone_coords[3] = { 0.0f, 0.0f, 0.0f };
    BoneOverride bone_overrides[2][512];
    bool test_run_active = false;
    bool test_run_loop = false;
    int test_run_slot = 0;
    uint64_t test_run_next_ms = 0;
    CustomMovePatch chain_slots[kChainSlots];

    uintptr_t cached_palette_ms = 0;
    std::vector<MovePaletteEntry> cached_palette;

    std::vector<std::string> available_presets;
    std::vector<std::string> available_anims;
    int selected_preset_idx = -1;
    int selected_anim_idx = -1;
    int last_winpose_player = 0;
    int last_winpose_move = -1;
    bool winpose_preview_active = false;
    bool winpose_locked_until_f6 = false;
    bool winpose_use_slowmo = true;
    int winpose_slowmo_speed = 50; // 50% (0.5x) smooth winpose playback
    uint64_t winpose_freeze_at_ms = 0;
    uint64_t winpose_loop_duration_ms = 4000;
    uintptr_t imported_move_mem = 0;

    int temp_swap_player = 0;
    int temp_swap_dst_idx = 0;
    bool has_temp_swap_backup = false;
    uint8_t temp_swap_orig_bytes[0xB0] = {};
    uintptr_t temp_swap_orig_addr = 0;

    char custom_list_name[64] = "my_favorites";
    char custom_list_search[64] = "";
    std::vector<SavedLibraryEntry> custom_library;

    bool IsReadable(uintptr_t addr, size_t size) const;
    bool IsWritable(uintptr_t addr, size_t size) const;

    void RefreshPlayers();
    bool LooksLikeMoveset(uintptr_t ms) const;

    uintptr_t GetPlayerBase(int player) const;
    int32_t ReadCharaId(int player) const;
    const char* GetCharacterName(int player) const;
    int32_t ReadCurrentMoveId(int player) const;
    uintptr_t ReadMovesetPtr(int player) const;
    uintptr_t ReadMovelistHead(uintptr_t moveset, uint64_t* outCount = nullptr) const;
    const char* ReadSafeCStr(uintptr_t ptr, char* buf, size_t bufLen) const;

    bool SwapP1P2Movesets();
    bool RestoreOriginalMovesets();

    bool LoadMoveIntoSlot(int player, int moveIdx, int slotIdx);
    bool ApplySlotToMemory(int player, int slotIdx);
    bool ApplyAllChainSlots(int player);
    bool TriggerMoveInGame(int player, int moveIdx);
    void StartTestRun();
    void StopTestRun();
    void UpdateTestRun();

    bool ExtractMoveset(int player);
    bool ExportBinaryMove(int player, int moveIdx);
    bool ImportAndPlayBinaryMove(const std::string& filename, int targetPlayer);
    bool PlayOtherPlayerMoveOnTarget(int srcPlayer, int srcMoveIdx, int dstPlayer);
    void TriggerLastWinpose();
    void StartWinposePreview(int player, int moveIdx, uint32_t animLen, bool hideHud, bool autoFreezeEnd);
    void ResetToDefaultPracticeMode();
    void RefreshAnimList();
    void RebuildPaletteCache(int player);
    bool SaveCustomMoveset();
    void RefreshPresetList();
    bool InsertPresetToPlayer(const std::string& filename, int player);

    void DrawExtractorTab();
    void DrawCustomizerTab();
    void DrawInserterTab();
    void DrawSceneAndWinposeTab();
    void DrawCustomLibraryTab();
    bool SaveCustomLibrary();
    bool LoadCustomLibrary();
    bool ApplyTempSingleMoveSwap(int player, int srcMoveIdx, int dstMoveIdx);
    void RestoreTempSingleMoveSwap();
    void DrawBoneOverlay();
};

extern MovesetStudio* TheMovesetStudio;
