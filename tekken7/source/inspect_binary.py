"""Inspect TekkenGame-Win64-Shipping.exe for T7Hook and moveset offsets."""

from __future__ import annotations

import datetime
import os
import re
import struct
import sys
from pathlib import Path


def load_sections(data: bytes) -> tuple[int, int, int, list[tuple[str, int, int, int, int]]]:
    pe_off = struct.unpack_from("<I", data, 0x3C)[0]
    if data[pe_off : pe_off + 4] != b"PE\x00\x00":
        raise ValueError("Not a valid PE file")
    num_sec, ts = struct.unpack_from("<HI", data, pe_off + 6)
    opt_size = struct.unpack_from("<H", data, pe_off + 20)[0]
    image_base = struct.unpack_from("<Q", data, pe_off + 24 + 24)[0]
    size_of_image = struct.unpack_from("<I", data, pe_off + 24 + 56)[0]
    sec_off = pe_off + 24 + opt_size
    sections = []
    for i in range(num_sec):
        s = data[sec_off + i * 40 : sec_off + (i + 1) * 40]
        name = s[:8].rstrip(b"\x00").decode(errors="replace")
        vsize, vaddr, rsize, rptr = struct.unpack_from("<IIII", s, 8)
        sections.append((name, vaddr, vsize, rptr, rsize))
    return image_base, size_of_image, ts, sections


def off_to_rva(off: int, sections: list[tuple[str, int, int, int, int]]) -> int | None:
    for _, va, vs, rp, rs in sections:
        if rp <= off < rp + rs:
            return va + (off - rp)
    return None


def main() -> None:
    exe = Path(
        sys.argv[1]
        if len(sys.argv) > 1
        else os.environ.get("TEKKEN7_EXE", r"C:\Path\To\TEKKEN 7\TekkenGame\Binaries\Win64\TekkenGame-Win64-Shipping.exe")
    )
    data = exe.read_bytes()
    image_base, size_of_image, ts, sections = load_sections(data)
    ts_str = datetime.datetime.fromtimestamp(ts, datetime.timezone.utc).isoformat()
    print(f"Binary: {exe}")
    print(f"ImageBase=0x{image_base:X} SizeOfImage=0x{size_of_image:X} Timestamp={ts_str}")

    t7_str = "Tekken 7\x00".encode("utf-16le")
    idx = data.find(t7_str)
    if idx != -1:
        rva = off_to_rva(idx, sections)
        print(f"L'Tekken 7' RVA: 0x{rva:X}")

    for m in re.finditer(b"\x89\x0d....\xc3\xcc+\x88\x0d", data, re.DOTALL):
        off = m.start()
        rva = off_to_rva(off, sections)
        disp = struct.unpack_from("<i", data, off + 2)[0]
        var_rva = rva + 6 + disp
        pad = m.end() - (off + 8)
        print(f"SetGameSpeed match RVA: 0x{rva:X} (pad={pad}) -> GameSpeed var RVA: 0x{var_rva:X}")

    # Check around shifted RVAs from T7Hook-master (approx -0x2010 in .rdata)
    def rva_to_off(target_rva: int) -> int | None:
        for _, va, vs, rp, rs in sections:
            if va <= target_rva < va + max(vs, rs):
                return rp + (target_rva - va)
        return None

    # APlayerCameraManager::DoUpdateCamera RVA in T7Hook-master was 0x16C33F0
    # Check vtable slots around 0x278FDB8 - 0x2010 = 0x278DDA8 and 0x2CF3458 - ...
    for label, old_rva in [
        ("VTable1_UpdateCam", 0x278FDB8),
        ("VTable1_SetFOV", 0x278FD80),
        ("VTable2_UpdateCam", 0x2CF3458),
        ("VTable2_Slot", 0x2CF3420),
    ]:
        for delta in (-0x2010, -0x2000, -0x2020, 0):
            cand = old_rva + delta
            off = rva_to_off(cand)
            if off is not None:
                val = struct.unpack_from("<Q", data, off)[0]
                if 0x140001000 <= val < 0x142755000:
                    print(f"{label} (delta={delta:#x}) @ RVA 0x{cand:X} -> ptr 0x{val:X}")

    for name, pat in {
        "SetP1": bytes.fromhex("89 51 10 89 91 A4 C0 00 00 C3"),
        "SetP2": bytes.fromhex("89 51 14 C3"),
        "SetID": bytes.fromhex("48 8B 81 60 15 00 00 89 91 DC 00 00 00"),
        "DoUpdateCamera": bytes.fromhex("4C 8B DC 55 49 8D AB 68 FC FF FF"),
        "GetFullName": bytes.fromhex("48 89 5C 24 18 55 56 41 56 48 83 EC 20 45 33 F6 48 8B F1"),
        "HUD1": bytes.fromhex("40 56 48 83 EC 30 0F B6 51 08 48 8B F1"),
    }.items():
        pos = data.find(pat)
        rva = off_to_rva(pos, sections) if pos != -1 else None
        print(f"{name}: {f'0x{rva:X}' if rva is not None else 'NOT FOUND'}")
        if name == "DoUpdateCamera" and rva is not None:
            target_ptr = struct.pack("<Q", image_base + rva)
            start = 0
            while True:
                hit = data.find(target_ptr, start)
                if hit == -1:
                    break
                hrva = off_to_rva(hit, sections)
                print(f"  -> DoUpdateCamera vtable ref at RVA 0x{hrva:X}")
                start = hit + 8
            # Also check UpdateViewTarget call inside DoUpdateCamera (within 0x300 bytes)
            # UpdateViewTarget usually has vtable slot near DoUpdateCamera or is called directly
            for i in range(pos, min(pos + 0x400, len(data) - 5)):
                if data[i] == 0xE8:
                    rel = struct.unpack_from("<i", data, i + 1)[0]
                    call_rva = off_to_rva(i, sections) + 5 + rel
                    if 0x1600000 <= call_rva <= 0x1800000:
                        print(f"  -> Call target inside DoUpdateCamera: 0x{call_rva:X}")

    # Scan .text for RIP-relative references into .data near expected GWorld (0x379C7A0 - ~0x3600 = 0x37991A0)
    _, text_va, _, text_raw, text_rs = sections[0]
    text_bytes = data[text_raw : text_raw + text_rs]
    gworld_hits: dict[int, int] = {}
    for m in re.finditer(b"\x48\x8b[\x05\x0d\x15\x1d\x25\x2d\x35\x3d]....", text_bytes, re.DOTALL):
        instr_rva = text_va + m.start()
        disp = struct.unpack_from("<i", m.group(0), 3)[0]
        target = instr_rva + 7 + disp
        if 0x3780000 <= target <= 0x37B0000:
            gworld_hits[target] = gworld_hits.get(target, 0) + 1
    top_gw = sorted(gworld_hits.items(), key=lambda kv: -kv[1])[:10]
    print("Top GWorld candidates (0x3780000..0x37B0000):", [(hex(k), v) for k, v in top_gw])

    # Check P1_addr candidate (0x34DF630 - 0x3600 = 0x34DC030) and nearby refs
    p1_hits: dict[int, int] = {}
    for m in re.finditer(b"\x48[\x8b\x8d][\x05\x0d\x15\x1d\x25\x2d\x35\x3d]....", text_bytes, re.DOTALL):
        instr_rva = text_va + m.start()
        disp = struct.unpack_from("<i", m.group(0), 3)[0]
        target = instr_rva + 7 + disp
        if 0x34DB800 <= target <= 0x34DC800:
            p1_hits[target] = p1_hits.get(target, 0) + 1
    top_p1 = sorted(p1_hits.items(), key=lambda kv: -kv[1])[:10]
    print("P1/GameSpeed region refs (0x34DB800..0x34DC800):", [(hex(k), v) for k, v in top_p1])


if __name__ == "__main__":
    main()
