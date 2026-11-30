#!/usr/bin/env python3
"""
patch_dsdt.py
Patches the LG G8 (alphaplus / SM8150) UEFI ACPI DSDT.aml so Qualcomm's
qcbattmngr8150.sys no longer mistakes LG's LGE_BLT41 (91 kOhm Batt_ID) battery
for a lab Debug/Dummy power supply (RID2=15kOhm .. RID3=140kOhm).

Root cause verified against:
  - Platforms/SurfaceDuo1Pkg/Device/lg-alpha/ACPI/DSDT.aml (PMBT / CTMC)
  - arch/arm64/boot/dts/lge/sm8150-alpha/sm8150-alpha_common/sm8150-alpha_common-pm.dtsi
    (default-battery-name = "LGE_BLT41_Tocad_3500mAh", default-battery-kohm = <91>)
"""
import struct
import sys

def patch_dsdt(in_path: str, out_path: str) -> None:
    aml = bytearray(open(in_path, "rb").read())
    if aml[:4] != b"DSDT":
        raise ValueError("Input is not a valid DSDT AML binary")

    patches = [
        (b"\x08FCC1\x0b\x4c\x04", b"\x08FCC1\x0b\xd0\x07", "FCC1: 1100 mA -> 2000 mA"),
        (b"\x08CCC1\x0b\xe8\x03", b"\x08CCC1\x0b\xdc\x05", "CCC1: 1000 mA -> 1500 mA"),
        (b"\x08RID2\x0b\x98\x3a", b"\x08RID2\x0b\xa0\x0f", "RID2 (DebugBattIDMin): 15 kOhm -> 4 kOhm"),
        (b"\x08RID3\x0c\xe0\x22\x02\x00", b"\x08RID3\x0c\x28\x23\x00\x00", "RID3 (DebugBattIDMax): 140 kOhm -> 9 kOhm"),
    ]

    for old, new, desc in patches:
        cnt = aml.count(old)
        if cnt != 1:
            raise RuntimeError(f"Expected 1 occurrence for {desc}, found {cnt}")
        off = aml.index(old)
        aml[off : off + len(old)] = new
        print(f"[+] Patched {desc} at 0x{off:x}")

    # Bump OEMRevision (offset 24) from 3 -> 4 for Windows acpi.sys registry table override
    old_rev = struct.unpack_from("<I", aml, 24)[0]
    struct.pack_into("<I", aml, 24, old_rev + 1)

    # Recompute 8-bit ACPI table checksum (offset 9)
    aml[9] = 0
    aml[9] = (-sum(aml)) & 0xFF
    assert sum(aml) % 256 == 0
    open(out_path, "wb").write(aml)
    print(f"[+] Wrote {out_path} ({len(aml)} bytes, OEMRev={old_rev + 1}, Checksum=0x{aml[9]:02x})")

if __name__ == "__main__":
    src = sys.argv[1] if len(sys.argv) > 1 else r"H:\woa-alphaplus\charger_dev\alpha_DSDT.aml"
    dst = sys.argv[2] if len(sys.argv) > 2 else r"H:\woa-alphaplus\LGE-G8-WOA-Charging-Driver\bin\dsdt_lge_charging.aml"
    patch_dsdt(src, dst)
