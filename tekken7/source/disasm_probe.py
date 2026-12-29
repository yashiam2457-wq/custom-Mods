"""Reverse-engineer exact Tekken 7 globals and offsets using Capstone."""

from __future__ import annotations

import os
import struct
from pathlib import Path

from capstone import CS_ARCH_X86, CS_MODE_64, Cs

from adapters.tekken7.inspect_binary import load_sections, off_to_rva

EXE_PATH = Path(os.environ.get("TEKKEN7_EXE", r"C:\Path\To\TEKKEN 7\TekkenGame\Binaries\Win64\TekkenGame-Win64-Shipping.exe"))


def rva_to_off(rva: int, sections: list[tuple[str, int, int, int, int]]) -> int | None:
    for _, va, vs, rp, rs in sections:
        if va <= rva < va + max(vs, rs):
            return rp + (rva - va)
    return None


def disasm_at(data: bytes, sections: list[tuple[str, int, int, int, int]], rva: int, count: int = 25) -> None:
    off = rva_to_off(rva, sections)
    if off is None:
        print(f"0x{rva:X}: out of range")
        return
    md = Cs(CS_ARCH_X86, CS_MODE_64)
    md.detail = False
    print(f"--- Disassembly @ RVA 0x{rva:X} ---")
    for i, insn in enumerate(md.disasm(data[off : off + 0x120], 0x140000000 + rva)):
        if i >= count:
            break
        print(f"  0x{insn.address:X}: {insn.mnemonic:8s} {insn.op_str}")


def find_rip_refs_to(data: bytes, sections: list[tuple[str, int, int, int, int]], target_rva: int, limit: int = 8) -> list[int]:
    _, text_va, _, text_raw, text_rs = sections[0]
    text = data[text_raw : text_raw + text_rs]
    hits: list[int] = []
    # Scan for LEA / MOV reg, [rip + disp32] (48 8D / 4C 8D / 48 8B / 4C 8B)
    for i in range(len(text) - 7):
        b0, b1, b2 = text[i], text[i + 1], text[i + 2]
        if b0 in (0x48, 0x4C) and b1 in (0x8D, 0x8B) and (b2 & 0xC7) == 0x05:
            disp = struct.unpack_from("<i", text, i + 3)[0]
            instr_rva = text_va + i
            if instr_rva + 7 + disp == target_rva:
                hits.append(instr_rva)
                if len(hits) >= limit:
                    break
    return hits


def main() -> None:
    data = EXE_PATH.read_bytes()
    _, _, _, sections = load_sections(data)

    # 1. Check SetGameSpeed @ 0x6FDBE0 and 0x6FDC00
    disasm_at(data, sections, 0x6FDBE0, 15)

    # 2. Check VTable2_Slot @ 0x2CF0E50 and VTable1_SetFOV @ 0x278D468
    for label, rva in [("VTable1_SetFOV", 0x278D468), ("VTable2_Slot", 0x2CF0E50)]:
        off = rva_to_off(rva, sections)
        if off is not None:
            fn = struct.unpack_from("<Q", data, off)[0]
            print(f"{label} @ 0x{rva:X} -> fn 0x{fn:X}")
            if 0x140001000 <= fn < 0x142755000:
                disasm_at(data, sections, fn - 0x140000000, 12)

    # 3. Find references to L"BP_CharacterManager_C" or L"TekkenGFxHUD"
    for label, s in [("BP_CharacterManager_C", "BP_CharacterManager_C\x00"), ("TekkenGFxHUD", "TekkenGFxHUD\x00")]:
        idx = data.find(s.encode("utf-16le"))
        if idx != -1:
            srva = off_to_rva(idx, sections)
            refs = find_rip_refs_to(data, sections, srva, 5)
            print(f"String {label} @ RVA 0x{srva:X}, code refs: {[hex(r) for r in refs]}")

    # 4. Find code refs to 0x34DC030 (t7_p1_addr) and 0x34DC020
    for cand in (0x34DC030, 0x34DC020):
        refs = find_rip_refs_to(data, sections, cand, 4)
        print(f"Refs to 0x{cand:X}: {[hex(r) for r in refs]}")
        for r in refs[:2]:
            disasm_at(data, sections, r, 10)


if __name__ == "__main__":
    main()
