#pragma once
/*
 * LgeSmb5Charger.h
 * Shared IOCTL & telemetry definitions for LG G8 ThinQ (alphaplus / SM8150)
 * Qualcomm PM8150B (SMB5) Windows ARM64 Charging + OTG Role Switch Driver.
 */

#ifdef _KERNEL_MODE
typedef unsigned char      UINT8;
typedef unsigned short     UINT16;
typedef unsigned int       UINT32;
typedef unsigned long long UINT64;
#else
#include <stdint.h>
typedef uint8_t  UINT8;
typedef uint16_t UINT16;
typedef uint32_t UINT32;
typedef uint64_t UINT64;
#endif

#define LGE_SMB5_DEVICE_NAME      L"\\Device\\LgeSmb5Charger"
#define LGE_SMB5_DOS_DEVICE_NAME  L"\\DosDevices\\LgeSmb5Charger"
#define LGE_SMB5_USER_PATH        "\\\\.\\LgeSmb5Charger"

/* Custom Device Type 0x8850 (SM8150) */
#define FILE_DEVICE_LGE_SMB5      0x00008850

#ifndef CTL_CODE
#define CTL_CODE(DeviceType, Function, Method, Access) \
    (((DeviceType) << 16) | ((Access) << 14) | ((Function) << 2) | (Method))
#endif
#ifndef METHOD_BUFFERED
#define METHOD_BUFFERED   0
#define FILE_ANY_ACCESS   0
#endif

#define IOCTL_LGE_SMB5_GET_STATUS      CTL_CODE(FILE_DEVICE_LGE_SMB5, 0x800, METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_LGE_SMB5_SET_MODE        CTL_CODE(FILE_DEVICE_LGE_SMB5, 0x801, METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_LGE_SMB5_READ_REG        CTL_CODE(FILE_DEVICE_LGE_SMB5, 0x802, METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_LGE_SMB5_WRITE_REG       CTL_CODE(FILE_DEVICE_LGE_SMB5, 0x803, METHOD_BUFFERED, FILE_ANY_ACCESS)

/* Operating modes */
#define LGE_USB_MODE_PASSIVE           0   /* Stop driver override */
#define LGE_USB_MODE_CHARGE            1   /* USB-C Sink: Charge battery via PM8150B SMB5 */
#define LGE_USB_MODE_OTG_HOST          2   /* USB-C Source: 5V VBUS OTG Boost out for USB hub/dongle */

/* PM8150B Slave ID on SM8150 SPMI bus (from sm8150_common-pm.dtsi: qcom,pm8150b@2) */
#define PM8150B_SID                    2

/* SMB5 Peripheral Bases on PM8150B (from drivers/power/supply/qcom/smb5-reg.h) */
#define SMB5_CHGR_BASE                 0x1000
#define SMB5_DCDC_BASE                 0x1100
#define SMB5_BATIF_BASE                0x1200
#define SMB5_USBIN_BASE                0x1300
#define SMB5_DCIN_BASE                 0x1400
#define SMB5_TYPEC_BASE                0x1500
#define SMB5_MISC_BASE                 0x1600

/* Key SMB5 Registers */
#define REG_BATTERY_CHARGER_STATUS_1   0x1006  /* [2:0]: 0=Inhibit,1=Trickle,2=Pre,3=FullOn,4=Taper,5=Term,6=Pause,7=Disable */
#define REG_BATTERY_CHARGER_STATUS_2   0x1007  /* BIT(1)=BAT_OV */
#define REG_BATTERY_CHARGER_STATUS_7   0x100D  /* BIT(3)=TOO_HOT, BIT(2)=TOO_COLD, BIT(1:0)=AFP */
#define REG_CHARGING_ENABLE_CMD        0x1042  /* BIT(0)=CHARGING_ENABLE */
#define REG_CHARGING_PAUSE_CMD         0x1043  /* BIT(0)=CHARGING_PAUSE */
#define REG_CHGR_CFG2                  0x1051  /* BIT(0)=CHARGER_INHIBIT */
#define REG_FAST_CHARGE_CURRENT_CFG    0x1061  /* 50mA/step: 2000mA = 0x28 */
#define REG_FLOAT_VOLTAGE_CFG          0x1070  /* 3600mV + 10mV/step: 4380mV = 0x4E */

#define REG_ICL_MAX_STATUS             0x1106  /* 50mA/step */
#define REG_ICL_STATUS                 0x1107  /* 50mA/step */
#define REG_POWER_PATH_STATUS          0x110B  /* BIT(6)=USBIN_SUSPEND, BIT(4)=USE_USBIN, BIT(0)=VALID_INPUT */
#define REG_DCDC_CMD_OTG               0x1140  /* BIT(0)=OTG_EN */
#define REG_DCDC_OTG_CURRENT_LIMIT_CFG 0x1152  /* 500mA + 500mA/step: 1500mA = 0x02 */
#define REG_DCDC_OTG_CFG               0x1153  /* BIT(1)=OTG_EN_SRC_CFG (0=SW register control) */

#define REG_APSD_STATUS                0x1307  /* BIT(0)=APSD_DONE */
#define REG_APSD_RESULT_STATUS         0x1308  /* BIT(6)=QC3, BIT(5)=QC2, BIT(3)=DCP, BIT(2)=CDP, BIT(0)=SDP */
#define REG_USBIN_INT_RT_STS           0x1310  /* BIT(4)=USBIN_PLUGIN_RT_STS */
#define REG_USBIN_CMD_IL               0x1340  /* BIT(0)=USBIN_SUSPEND */
#define REG_CMD_APSD                   0x1341  /* BIT(0)=APSD_RERUN */
#define REG_CMD_ICL_OVERRIDE           0x1342  /* BIT(0)=ICL_OVERRIDE */
#define REG_USBIN_OPTIONS_1_CFG        0x1362  /* BIT(3)=BC1P2_SRC_DETECT */
#define REG_USBIN_LOAD_CFG             0x1365  /* BIT(4)=ICL_OVERRIDE_AFTER_APSD */
#define REG_USBIN_ICL_OPTIONS          0x1366  /* BIT(2)=USB3P0, BIT(1)=USB51_MODE, BIT(0)=USBIN_MODE_CHG */
#define REG_USBIN_CURRENT_LIMIT_CFG    0x1370  /* 50mA/step: 1800mA = 0x24 */
#define REG_USBIN_AICL_OPTIONS_CFG     0x1380  /* BIT(2)=USBIN_AICL_EN */

#define REG_TYPE_C_SNK_STATUS          0x1506
#define REG_TYPE_C_MISC_STATUS         0x150B  /* BIT(6)=SNK_SRC_MODE(1=SRC,0=SNK), BIT(5)=VBUS, BIT(0)=CC_ATTACHED */
#define REG_TYPE_C_MODE_CFG            0x1544  /* BIT(4)=EN_TRY_SNK, BIT(2)=EN_SRC_ONLY, BIT(1)=EN_SNK_ONLY */

#define REG_TEMP_RANGE_STATUS          0x1606
#define REG_BARK_BITE_WDOG_PET         0x1643  /* BIT(0)=WDOG_PET */
#define REG_AICL_CMD                   0x1644  /* BIT(1)=RESTART_AICL, BIT(0)=RERUN_AICL */
#define REG_WD_CFG                     0x1651
#define REG_SNARL_BARK_BITE_WD_CFG     0x1653  /* BIT(7)=BITE_WDOG_DISABLE_CHARGING_CFG */

#define REG_SEC_ACCESS_OFFSET          0x00D0
#define SEC_ACCESS_UNLOCK_VAL          0xA5

#pragma pack(push, 1)
typedef struct _LGE_SMB5_SET_MODE_REQ {
    UINT32 Mode;               /* LGE_USB_MODE_* */
    UINT32 FastChargeMa;       /* Default 2000 mA (clamped 500..2600 mA for LGE_BLT41) */
    UINT32 UsbInputLimitMa;    /* Default 1800 mA (clamped 500..2000 mA) */
    UINT32 FloatVoltageMv;     /* Default 4380 mV (clamped 4100..4400 mV) */
} LGE_SMB5_SET_MODE_REQ;

typedef struct _LGE_SMB5_STATUS {
    UINT32 ArbiterVersion;     /* Expected 0x50010000+ on SM8150 */
    UINT32 ActiveMode;         /* Current driver mode */
    UINT32 MappedPeripherals;  /* Bitmask of mapped SID=2 PIDs 0x10..0x16 */
    UINT32 LastSpmiStatus;     /* 0 = OK */
    UINT8  ChgrStatus1;        /* 0x1006 */
    UINT8  ChgrStatus2;        /* 0x1007 */
    UINT8  ChgrStatus7;        /* 0x100D (JEITA thermal) */
    UINT8  ChargingEnableCmd;  /* 0x1042 */
    UINT8  FastChargeCfg;      /* 0x1061 (*50 = mA) */
    UINT8  FloatVoltageCfg;    /* 0x1070 (*10 + 3600 = mV) */
    UINT8  IclStatus;          /* 0x1107 (*50 = mA) */
    UINT8  PowerPathStatus;    /* 0x110B */
    UINT8  OtgCmd;             /* 0x1140 */
    UINT8  ApsdResult;         /* 0x1308 */
    UINT8  UsbinRtSts;         /* 0x1310 */
    UINT8  UsbinCmdIl;         /* 0x1340 */
    UINT8  UsbinLimitCfg;      /* 0x1370 (*50 = mA) */
    UINT8  TypecMiscStatus;    /* 0x150B */
    UINT8  TypecModeCfg;       /* 0x1544 */
    UINT8  ThermalFaultPaused; /* 1 if watchdog paused charging due to temp/OV */
    UINT32 WatchdogTicks;      /* Incremented every 4s by kernel keepalive timer */
} LGE_SMB5_STATUS;

typedef struct _LGE_SMB5_REG_IO {
    UINT8  Sid;
    UINT8  Value;
    UINT16 Address;
} LGE_SMB5_REG_IO;
#pragma pack(pop)
