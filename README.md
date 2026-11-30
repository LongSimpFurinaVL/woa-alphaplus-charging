# LG G8 ThinQ (`alphaplus` / SM8150) — Windows 11 ARM64 USB Charging Driver & OTG Switcher

Open-source Windows 11 ARM64 kernel-mode charging driver (`LgeSmb5Charger.sys`), ACPI `DSDT` battery-ID fix, and 1-tap **Charge <-> USB OTG Host** switcher (`WOA_Charge_OTG_Switch.exe`) for the **LG G8 ThinQ (`alphaplus`)** running Windows on ARM (`n00b69/woa-alphaplus`).

---

## Root Cause Analysis: Why Charging Did Not Work on `woa-alphaplus`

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

## Architecture of This Solution

1. **`LgeSmb5Charger.sys` (Native ARM64 Windows WDM Kernel Driver)**
   - Maps the SM8150 **SPMI PMIC Arbiter v5** MMIO regions (`core = 0x0C440000`, `cnfg = 0x0C40A000`, `obsrvr = 0x0E600000`, and `chnls = 0x0C600000 + 0x10000 * apid` for `EE = 0`, `SID = 2`, `PID = 0x10..0x16`).
   - Implements atomic spinlock-serialized SPMI reads/writes with automatic `SEC_ACCESS` (`base + 0xD0 = 0xA5`) unlock for protected SMB5 configuration registers.
   - **Charge Mode (`IOCTL_LGE_SMB5_SET_MODE -> LGE_USB_MODE_CHARGE`)**:
     - Disables 5V OTG reverse boost (`0x1140 = 0`), sets Type-C `EN_TRY_SNK` (`0x1544`), configures safe LG G8 `LGE_BLT41` limits (`FV = 4380 mV`, `FCC = 2000 mA`, `USB ICL = 1800 mA`), enables AICL (`0x1380`), unsuspends `USBIN` (`0x1340`), and enables `CHARGING_ENABLE_CMD` (`0x1042 = 1`).
     - Runs a **4-second kernel DPC safety watchdog** that pets `BARK_BITE_WDOG_PET` (`0x1643`), monitors `BATTERY_CHARGER_STATUS_2` (`BAT_OV`) & `BATTERY_CHARGER_STATUS_7` (`JEITA` hard hot/cold/AFP limits) to pause charging on any thermal/OV fault, and re-asserts charging if `qcbattmngr8150.sys` attempts to inhibit it.
   - **OTG Host Mode (`IOCTL_LGE_SMB5_SET_MODE -> LGE_USB_MODE_OTG_HOST`)**:
     - Cleanly disables battery charging (`0x1042 = 0`), suspends `USBIN` (`0x1340 = 1`), sets Type-C `EN_SRC_ONLY` (`0x1544 = 0x04`), and enables PM8150B 5V / 1.5A OTG boost (`0x1152 = 0x02`, `0x1140 = 0x01`) for USB-C hubs, flash drives, mice, and keyboards.

2. **`WOA_Charge_OTG_Switch.exe` (Native ARM64 Win32 GUI + CLI Switcher)**
   - Synchronizes Qualcomm `URS` USB Role Switching (`HKLM\SYSTEM\CurrentControlSet\Enum\ACPI\QCOM0597\0\Device Parameters\RoleSwitchMode` `2 <-> 1` + `pnputil /restart-device`) together with `LgeSmb5Charger.sys` IOCTLs in **one click**.
   - Displays live PM8150B hardware telemetry (charge stage, VBUS presence, FCC/ICL/FV, OTG boost state, watchdog counter, and Windows battery %).
   - Supports headless CLI flags (`--charge`, `--otg`, `--bright25`) for instant Desktop shortcuts.

3. **`src/patch_dsdt.py` + `bin/dsdt_lge_charging.aml`**
   - Updates `RID2 = 4000 Ω`, `RID3 = 9000 Ω` (moving `DebugBattID` away from LG's `91 kΩ` `LGE_BLT41` thermistor/ID), `FCC1 = 2000 mA`, and `CCC1 = 1500 mA`, loaded safely via Windows `acpi.sys` registry DSDT override (`TestSigning` on) or repacked into UEFI.

---

## Quick Installation (On LG G8 Running Windows 11 ARM64)

1. Copy the `LGE-G8-WOA-Charging-Driver` folder onto your LG G8's Windows partition (either from Android via **WOA Helper -> Mount Windows** into `/sdcard/Windows/LGE-G8-WOA-Charging-Driver`, or via USB).
2. Boot into Windows 11 on the LG G8 and run **`Install-Charging-Driver.bat`** (auto-elevates as Administrator).
3. Use the new Desktop buttons anytime:
   - **`WOA Chuyen Sac - OTG`** — Live status & control panel
   - **`Bat SAC PIN (USB Charge)`** — 1-tap switch to USB-C Battery Charging
   - **`Bat CONG CHUYEN DL (OTG)`** — 1-tap switch to 5V USB OTG Data Adapter / Hub mode

## Reproducible Build From Source

Requires LLVM/Clang 18+ (`clang`, `lld-link`, `llvm-dlltool`, `llvm-rc`) targeting `aarch64-pc-windows-msvc` (no 15 GB WDK install required):
```sh
sh src/build.sh
python3 src/patch_dsdt.py alpha_DSDT.aml bin/dsdt_lge_charging.aml
```
