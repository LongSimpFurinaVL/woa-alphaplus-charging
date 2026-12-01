# LG G8 ThinQ (`alphaplus` / SM8150) — Windows 11 ARM64 USB Charging, OTG Switcher & OLED Brightness Fix (`v1.2.0`)

Open-source Windows 11 ARM64 kernel-mode charging driver (`LgeSmb5Charger.sys`), ACPI `DSDT` battery-ID fix, 1-tap **Charge <-> USB OTG Host** switcher (`WOA_Charge_OTG_Switch.exe`), and **SW43410 OLED Brightness Flicker / Black-Screen Fix** (`G8OemPanel.sys` patch) for the **LG G8 ThinQ (`alphaplus`)** running Windows on ARM (`n00b69/woa-alphaplus`).

---

## Root Cause Analysis #1: Why USB Charging Did Not Work on `woa-alphaplus`

Cross-referencing the UEFI ACPI `DSDT.aml` (`Platforms/SurfaceDuo1Pkg/Device/lg-alpha/ACPI/DSDT.aml`) against LG's SM8150 Linux kernel sources (`arch/arm64/boot/dts/lge/sm8150-alpha/sm8150-alpha_common/sm8150-alpha_common-pm.dtsi`, `drivers/power/supply/qcom/qpnp-smb5.c`, `smb5-reg.h`, and `drivers/spmi/spmi-pmic-arb.c`) reveals **two distinct blockers**:

### 1. ACPI `DSDT` `CTMC` Debug-Battery Trap (`91 kΩ` `LGE_BLT41` Battery Rejected as Lab Bench Supply)
In `alpha_DSDT.dsl` (`\_SB.PMBT` / `ACPI\QCOM0531` consumed by `qcbattmngr8150.sys`), the table inherited Qualcomm's `8150_MTP` reference values:
- `RID2` (`DebugBattIDMin`) = `0x3A98` (**`15,000 Ω` / `15 kΩ`**)
- `RID3` (`DebugBattIDMax`) = `0x000222E0` (**`140,000 Ω` / `140 kΩ`**)

However, in LG's device tree (`sm8150-alpha_common-pm.dtsi`), the LG G8 battery (`LGE_BLT41_Tocad_3500mAh` / `LGE_BLT41_LGC_3500mAh`) uses a **`91 kΩ`** Battery ID resistor:
```dts
lge-battery-supplement {
    capacity-mah-min = <3400>;
    default-battery-name = "LGE_BLT41_Tocad_3500mAh";
    default-battery-kohm = <91>;
};
```
Because **`91 kΩ`** falls right inside `15 kΩ .. 140 kΩ`, `qcbattmngr8150.sys` classifies the battery as a **Debug / Dummy Lab Power Supply** and asserts `ChargerInhibit` / clears `CHARGING_ENABLE_CMD_REG` (`0x1042 = 0`) to prevent charging a bench supply!

### 2. USB Role Switch (`URS0` / `ACPI\QCOM0597`) & PM8150B OTG Reverse Boost Conflict
- When USB Host Mode (`RoleSwitchMode = 1`) is enabled for OTG hubs/peripherals, the PM8150B (`SPMI SID = 2`) buck-boost converter enables **5V OTG Source mode** (`DCDC_CMD_OTG_REG 0x1140 = 1`) and suspends the USBIN sink path (`USBIN_CMD_IL_REG 0x1340 |= BIT(0)`).
- Switching `RoleSwitchMode` back to `2` (Function/Device) without reprogramming the PM8150B `SMB5` charger peripherals (`0x1000..0x1600`) leaves `CHARGING_ENABLE_CMD` disabled, `USBIN_SUSPEND` set, or `USBIN_CURRENT_LIMIT_CFG` capped, and the PM8150B Bark/Bite watchdog (`0x1643` / `0x1653`) disables charging if not petted or configured.

---

## Root Cause Analysis #2: Why Adjusting Brightness Flickers Wildly & Blacks Out the OLED Screen (`G8OemPanel.sys`)

Disassembling `Drivers\Display\G8OemPanel.sys` (`ACPI\OPLG0800`, `17.34.51.105`) and comparing against LG's `sw43410.dtsi` (`SW43410 cmd mode dsc dsi panel`) exposes an **endianness swap bug** in `SetBrightnessDsi` (`0x140002150`):

- **What the SW43410 OLED controller expects (confirmed by `sw43410.dtsi` AND by `G8OemPanel.sys`'s own `GetBrightnessDsi` at `0x1400022b0` for `DCS 0x52`):**
  `MIPI_DCS_SET_DISPLAY_BRIGHTNESS (0x51)` takes a **Big-Endian** 2-byte 10-bit DBV payload (`0..0x03FF`):
  `buf[0] = 0x51`, `buf[1] = MSB ((level >> 8) & 0x03)`, `buf[2] = LSB (level & 0xFF)` (e.g. `39 01 00 00 00 00 03  51 00 03` in `sw43410.dtsi`).
- **What stock `G8OemPanel.sys` accidentally did at `0x1400021b0..0x1400021d0`:**
  ```asm
  1400021b0: ldr  w8, [sp, #0x24]   ; level (1..0x3FF)
  1400021b4: and  w8, w8, #0xff00
  1400021b8: lsr  w8, w8, #8        ; MSB
  1400021bc: uxtb w8, w8
  1400021c0: strb w8, [sp, #0x22]   ; BUG! Stored MSB in buf[2] instead of buf[1]!
  1400021c4: ldr  w8, [sp, #0x24]
  1400021c8: and  w8, w8, #0xff     ; LSB
  1400021cc: uxtb w8, w8
  1400021d0: strb w8, [sp, #0x21]   ; BUG! Stored LSB in buf[1] instead of buf[2]!
  ```
- **Why this caused BOTH wild flickering AND total black screens:**
  1. Every 1% slider movement changes `LSB`, which was sent into `buf[1]` (the panel's `MSB`), making the SW43410 upper bits `((buf[1] & 0x03) << 8)` jump wildly across `0 -> 256 -> 512 -> 768 -> 0`!
  2. Whenever `(level & 0x03) == 0` (e.g., `25%` -> `level = 256 = 0x0100` -> sends `51 00 01`, `50%` -> `512 = 0x0200` -> sends `51 00 02`, `75%` -> `768 = 0x0300` -> sends `51 00 03`), `(buf[1] & 0x03)` becomes `0` and `buf[2]` is `0..3`, dropping the OLED DBV to **`0..3 / 1023` (`~0.00 nits` = pitch-black screen!)** right in the middle of the slider!
- **What `src/patch_panel_brightness.py` fixes in `bin/G8OemPanel.sys`:**
  1. Swaps `0x1400021c0` (`[sp, #0x21]`) and `0x1400021d0` (`[sp, #0x22]`) to send true **Big-Endian `[0x51, MSB, LSB]`** — completely eliminating brightness flicker and mid-slider blackouts.
  2. Raises the minimum clamped DBV floor at `0x140002174..0x14000217c` from `1/1023` to **`12/1023` (`0x0C`)**, matching LG's `sw43410.dtsi` `lge,blmap` active minimum (`7..12`) so `0%` on Windows stays comfortably dim without turning invisible.
  3. Promotes `Millinits * 1023 / 100 / 6000` at `0x140003140..0x140003150` from 32-bit `w8/w9` to 64-bit `x8/x9` to prevent 32-bit unsigned overflow in high-nit/HDR modes.

---

## Components Included (`v1.1.0`)

1. **`LgeSmb5Charger.sys`** — Native ARM64 WDM kernel driver for SM8150 SPMI PMIC Arbiter v5 + PM8150B `SMB5` charging & 5V OTG boost management with 4-second Bark/Bite & JEITA thermal safety watchdog.
2. **`WOA_Charge_OTG_Switch.exe`** — Native ARM64 Win32 GUI + CLI (`--charge`, `--otg`, `--bright25`) 1-tap switcher synchronizing `ACPI\QCOM0597` (`URS0` `RoleSwitchMode`) with `LgeSmb5Charger.sys`.
3. **`dsdt_lge_charging.aml` (`src/patch_dsdt.py`)** — Patched ACPI `DSDT` fixing `RID2`/`RID3` (`4 kΩ..9 kΩ`) so `qcbattmngr8150.sys` accepts LG's `91 kΩ` `LGE_BLT41` battery.
4. **`G8OemPanel.sys` (`src/patch_panel_brightness.py`)** — Patched & test-signed ARM64 OLED panel driver fixing `DCS 0x51` Big-Endian byte order and safe minimum OLED luminance.
5. **`RTL9210BOT.inf` + `src/Install-RTL9210-BOT.ps1`** — Device-specific compatibility driver for Realtek RTL9210B-CG SSD enclosures (`VID_0BDA&PID_9210`). It binds Windows `USBSTOR.SYS` Bulk-Only Transport instead of `UASPStor.sys`, avoiding repeated UASP resets and Disk 7 I/O retries observed on the LG G8 Qualcomm xHCI stack.

## RTL9210B-CG external SSD fix

On affected LG G8 Windows installations, the RTL9210B-CG enclosure can enumerate during boot and then disappear after `UASPStor` resets the device. The installer now adds an exact VID/PID driver match that reuses the Windows inbox `USBSTOR.SYS` driver. Other USB storage devices keep their normal drivers.

After installation, keep the SSD connected and reboot Windows once. A working device appears as `Realtek RTL9210B-CG USB Device` under `USBSTOR`, and its volume remains readable after repeated file access. The uninstaller removes the compatibility package and lets Windows select its stock storage driver again.

---

## Quick Installation (On LG G8 Running Windows 11 ARM64)

1. Copy the `LGE-G8-WOA-Charging-Driver` folder onto your LG G8's Windows partition (either from Android via **WOA Helper -> Mount Windows** into `/sdcard/Windows/LGE-G8-WOA-Charging-Driver`, or via USB).
2. Boot into Windows 11 on the LG G8 and run **`Install-Charging-Driver.bat`** (auto-elevates as Administrator).
3. **Reboot Windows once** so both the `DSDT` Battery ID override and `G8OemPanel_Fixed.sys` load cleanly.
4. Use the Desktop buttons anytime:
   - **`WOA Chuyen Sac - OTG`** — Live PM8150B status & Charge/OTG control panel
   - **`Bat SAC PIN (USB Charge)`** — 1-tap switch to USB-C Battery Charging
   - **`Bat CONG CHUYEN DL (OTG)`** — 1-tap switch to 5V USB OTG Data Adapter / Hub mode
   - **`Do Sang 25% (Tiet Kiem Pin)`** — Instant safe 25% battery-saving brightness

## Reproducible Build From Source

```sh
sh src/build.sh
python3 src/patch_dsdt.py alpha_DSDT.aml bin/dsdt_lge_charging.aml
python3 src/patch_panel_brightness.py G8OemPanel.orig.sys bin/G8OemPanel.sys
```
