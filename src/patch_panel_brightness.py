#!/usr/bin/env python3
"""
LG G8 ThinQ (alphaplus / SW43410 OLED) - G8OemPanel.sys Brightness Fix Patcher
==============================================================================
Root causes found in stock G8OemPanel.sys (17.34.51.105, SHA256 verified):

1. Endianness Swap in MIPI_DCS_SET_DISPLAY_BRIGHTNESS (0x51) at 0x1400021b0..0x1400021d0:
   - Notice GetBrightness (0x1400022b0, DCS 0x52) correctly parses Big-Endian:
       (rx[0] << 8) | rx[1]
     and LG's Android kernel sw43410.dtsi sends Big-Endian:
       39 01 00 00 00 00 03  51 <MSB> <LSB>
   - However, SetBrightnessDsi (0x140002150) wrote Little-Endian:
       1400021c0: strb w8, [sp, #0x22]   ; wrote MSB ((level >> 8) & 0xFF) to buf[2]!
       1400021d0: strb w8, [sp, #0x21]   ; wrote LSB (level & 0xFF)        to buf[1]!
   - Effect on SW43410 10-bit DBV register ((buf[1] & 0x03) << 8 | buf[2]):
       * Wild brightness flickering on every 1% step because LSB bits [1:0]
         jump the panel's MSB [9:8] from 0 -> 1 -> 2 -> 3 -> 0!
       * Complete BLACK SCREEN (~0.00 nits, DBV = 0..3 / 1023) whenever
         (level & 0x03) == 0 (e.g., 25% -> level=256=0x0100 -> sends 51 00 01,
         50% -> level=512=0x0200 -> sends 51 00 02, 75% -> level=768=0x0300 -> sends 51 00 03)!

2. Unsafe OLED Minimum Level = 1/1023 at 0x140002174..0x14000217c:
   - Stock clamps level < 1 to 1. On LG's SW43410 OLED (see sw43410.dtsi lge,blmap),
     DBV 1..3 is sub-threshold black; LG Android maps minimum user brightness to DBV 7..12.
   - Clamping minimum level >= 12 (0x0C / 1023) keeps 0% slider ultra-dim to save battery
     while remaining clearly visible indoors.

3. 32-bit Multiplication Overflow Guard in SetBrightnessMillinits at 0x140003140..0x140003150:
   - Promotes `Millinits * 1023 / 100 / 6000` from 32-bit `w8/w9` to 64-bit `x8/x9`
     so high-nit / HDR millinit values (> 4,198,404) cannot wrap 32-bit unsigned math.
"""

import struct
import sys
from pathlib import Path


def rva_to_offset(pe: bytes, target_rva: int) -> int:
    e_lfanew = struct.unpack_from("<I", pe, 0x3C)[0]
    assert pe[e_lfanew : e_lfanew + 4] == b"PE\x00\x00", "Invalid PE signature"
    num_sections = struct.unpack_from("<H", pe, e_lfanew + 6)[0]
    size_opt_hdr = struct.unpack_from("<H", pe, e_lfanew + 20)[0]
    sec_table = e_lfanew + 24 + size_opt_hdr
    for i in range(num_sections):
        off = sec_table + i * 40
        vsize, rva, raw_size, raw_ptr = struct.unpack_from("<IIII", pe, off + 8)
        span = max(vsize, raw_size)
        if rva <= target_rva < rva + span:
            return raw_ptr + (target_rva - rva)
    raise ValueError(f"RVA 0x{target_rva:X} not found in any section")


def strip_authenticode_and_fix_checksum(pe: bytearray) -> None:
    e_lfanew = struct.unpack_from("<I", pe, 0x3C)[0]
    opt_hdr = e_lfanew + 24
    magic = struct.unpack_from("<H", pe, opt_hdr)[0]
    assert magic == 0x20B, "Expected PE32+ (ARM64)"

    # Certificate Table is DataDirectory[4] -> opt_hdr + 112 + 4*8 = opt_hdr + 144
    cert_dir_off = opt_hdr + 144
    cert_file_off, cert_size = struct.unpack_from("<II", pe, cert_dir_off)
    if cert_file_off and cert_file_off < len(pe):
        del pe[cert_file_off:]
    struct.pack_into("<II", pe, cert_dir_off, 0, 0)

    # Pad to 8-byte boundary if needed
    if len(pe) % 8 != 0:
        pe.extend(b"\x00" * (8 - (len(pe) % 8)))

    # Recompute PE CheckSum at opt_hdr + 64
    checksum_off = opt_hdr + 64
    struct.pack_into("<I", pe, checksum_off, 0)
    total = 0
    for i in range(0, len(pe), 2):
        word = pe[i] | (pe[i + 1] << 8) if i + 1 < len(pe) else pe[i]
        total += word
        total = (total & 0xFFFF) + (total >> 16)
    total = (total & 0xFFFF) + (total >> 16)
    checksum = total + len(pe)
    struct.pack_into("<I", pe, checksum_off, checksum)


def patch_g8_oem_panel(src_path: Path, dst_path: Path) -> None:
    pe = bytearray(src_path.read_bytes())
    e_lfanew = struct.unpack_from("<I", pe, 0x3C)[0]
    image_base = struct.unpack_from("<Q", pe, e_lfanew + 24 + 24)[0]
    assert image_base == 0x140000000, f"Unexpected ImageBase 0x{image_base:X}"

    patches = [
        # (VA, expected_orig_le_u32, patched_le_u32, description)
        (
            0x140002174,
            0x7100051F,  # cmp w8, #0x1
            0x7100311F,  # cmp w8, #0xc  (min safe OLED DBV = 12/1023)
            "Clamp min brightness compare: cmp w8, #1 -> cmp w8, #12",
        ),
        (
            0x14000217C,
            0x52800028,  # mov w8, #0x1
            0x52800188,  # mov w8, #0xc
            "Clamp min brightness value:   mov w8, #1 -> mov w8, #12",
        ),
        (
            0x1400021C0,
            0x39008BE8,  # strb w8, [sp, #0x22] (buggy: MSB in buf[2])
            0x390087E8,  # strb w8, [sp, #0x21] (fixed: MSB in buf[1])
            "Fix DCS 0x51 Big-Endian MSB:  strb w8, [sp, #0x22] -> [sp, #0x21]",
        ),
        (
            0x1400021D0,
            0x390087E8,  # strb w8, [sp, #0x21] (buggy: LSB in buf[1])
            0x39008BE8,  # strb w8, [sp, #0x22] (fixed: LSB in buf[2])
            "Fix DCS 0x51 Big-Endian LSB:  strb w8, [sp, #0x21] -> [sp, #0x22]",
        ),
        (
            0x140003140,
            0x1B087D29,  # mul w9, w9, w8
            0x9B087D29,  # mul x9, x9, x8
            "Promote Millinits*1023 to 64-bit: mul w9 -> mul x9",
        ),
        (
            0x140003148,
            0x1AC80929,  # udiv w9, w9, w8
            0x9AC80929,  # udiv x9, x9, x8
            "Promote /100 to 64-bit:           udiv w9 -> udiv x9",
        ),
        (
            0x140003150,
            0x1AC80928,  # udiv w8, w9, w8
            0x9AC80928,  # udiv x8, x9, x8
            "Promote /6000 to 64-bit:          udiv w8 -> udiv x8",
        ),
    ]

    for va, orig_insn, new_insn, desc in patches:
        rva = va - image_base
        foff = rva_to_offset(pe, rva)
        cur = struct.unpack_from("<I", pe, foff)[0]
        if cur != orig_insn:
            raise RuntimeError(
                f"Instruction mismatch at VA 0x{va:X} (file+0x{foff:X}): "
                f"got 0x{cur:08X}, expected 0x{orig_insn:08X}"
            )
        struct.pack_into("<I", pe, foff, new_insn)
        print(f"[OK] 0x{va:X} (raw+0x{foff:04X}): 0x{orig_insn:08X} -> 0x{new_insn:08X} | {desc}")

    strip_authenticode_and_fix_checksum(pe)
    dst_path.parent.mkdir(parents=True, exist_ok=True)
    dst_path.write_bytes(pe)
    print(f"[DONE] Wrote patched unsigned PE ({len(pe)} bytes) -> {dst_path}")


if __name__ == "__main__":
    default_src = Path(
        r"H:\woa-alphaplus\drivers\alpha\components\QC8150\Device\DEVICE.SOC_QC8150.ALPHA\Drivers\Display\G8OemPanel.sys"
    )
    default_dst = Path(r"H:\woa-alphaplus\LGE-G8-WOA-Charging-Driver\bin\G8OemPanel.sys")
    src = Path(sys.argv[1]) if len(sys.argv) > 1 else default_src
    dst = Path(sys.argv[2]) if len(sys.argv) > 2 else default_dst
    patch_g8_oem_panel(src, dst)
