/*
 * LgeSmb5Charger.c
 * Native Windows 11 ARM64 Kernel-Mode Driver for LG G8 ThinQ (alphaplus / SM8150)
 * Qualcomm PM8150B (SMB5) USB-C Battery Charging & OTG 5V Boost Controller
 *
 * Interfaces directly with SM8150 SPMI PMIC Arbiter v5:
 *   core   = 0x0C440000 (size 0x1100)
 *   cnfg   = 0x0C40A000 (size 0x26000)
 *   chnls  = 0x0C600000 + 0x10000 * apid (EE=0 RW channels)
 *   obsrvr = 0x0E600000 + 0x10000 * ee + 0x80 * apid (EE=0 Observer read channels)
 */

#define _KERNEL_MODE 1
#include "LgeSmb5Charger.h"

typedef long               NTSTATUS;
typedef unsigned long      ULONG;
typedef unsigned long long ULONG_PTR;
typedef unsigned long long SIZE_T;
typedef unsigned char      KIRQL;
typedef unsigned char      BOOLEAN;
typedef short              CSHORT;
typedef unsigned short     WCHAR;
typedef void              *PVOID;

#define STATUS_SUCCESS                ((NTSTATUS)0x00000000L)
#define STATUS_UNSUCCESSFUL           ((NTSTATUS)0xC0000001L)
#define STATUS_NOT_SUPPORTED          ((NTSTATUS)0xC00000BBL)
#define STATUS_INVALID_PARAMETER      ((NTSTATUS)0xC000000DL)
#define STATUS_BUFFER_TOO_SMALL       ((NTSTATUS)0xC0000023L)
#define STATUS_INSUFFICIENT_RESOURCES ((NTSTATUS)0xC000009AL)
#define STATUS_DEVICE_CONFIGURATION_ERROR ((NTSTATUS)0xC0000182L)
#define NT_SUCCESS(Status)            (((NTSTATUS)(Status)) >= 0)

#define IRP_MJ_CREATE                 0x00
#define IRP_MJ_CLOSE                  0x02
#define IRP_MJ_DEVICE_CONTROL         0x0E
#define IRP_MJ_MAXIMUM_FUNCTION       0x1B

#define DO_BUFFERED_IO                0x00000004UL
#define DO_DEVICE_INITIALIZING        0x00000080UL
#define FILE_DEVICE_SECURE_OPEN       0x00000100UL
#define IO_NO_INCREMENT               0
#define PAGE_READWRITE                0x04UL
#define PAGE_NOCACHE                  0x200UL
#define NotificationTimer             0

typedef struct _UNICODE_STRING {
    UINT16 Length;
    UINT16 MaximumLength;
    UINT32 Pad;
    const WCHAR *Buffer;
} UNICODE_STRING, *PUNICODE_STRING;

typedef union _LARGE_INTEGER {
    struct {
        UINT32 LowPart;
        long   HighPart;
    } u;
    long long QuadPart;
} LARGE_INTEGER, PHYSICAL_ADDRESS;

struct _DRIVER_OBJECT;
struct _DEVICE_OBJECT;
struct _IRP;
struct _KDPC;

typedef NTSTATUS (*PDRIVER_DISPATCH)(struct _DEVICE_OBJECT *DeviceObject, struct _IRP *Irp);
typedef void (*PDRIVER_UNLOAD)(struct _DRIVER_OBJECT *DriverObject);
typedef void (*PKDEFERRED_ROUTINE)(struct _KDPC *Dpc, PVOID DeferredContext, PVOID SystemArgument1, PVOID SystemArgument2);

/* Verified 64-bit Windows WDM layouts */
typedef struct _DEVICE_OBJECT {
    UINT8  Opaque0[48];
    ULONG  Flags;              /* offset 48 */
    ULONG  Pad0;
    PVOID  CharacteristicsPad;
    PVOID  DeviceExtension;    /* offset 64 */
    UINT8  Opaque1[272];
} DEVICE_OBJECT, *PDEVICE_OBJECT;

typedef struct _DRIVER_OBJECT {
    CSHORT         Type;
    CSHORT         Size;
    UINT32         Pad0;
    PDEVICE_OBJECT DeviceObject;                          /* offset 8 */
    ULONG          Flags;                                 /* offset 16 */
    UINT32         Pad1;
    UINT8          Opaque0[80];
    PDRIVER_UNLOAD DriverUnload;                          /* offset 104 */
    PDRIVER_DISPATCH MajorFunction[IRP_MJ_MAXIMUM_FUNCTION + 1]; /* offset 112 */
} DRIVER_OBJECT, *PDRIVER_OBJECT;

typedef struct _IO_STACK_LOCATION {
    UINT8  MajorFunction;      /* offset 0 */
    UINT8  MinorFunction;
    UINT8  Flags;
    UINT8  Control;
    UINT32 Pad0;
    union {
        struct {
            ULONG  OutputBufferLength;                    /* offset 8 */
            UINT32 Pad1;
            ULONG  InputBufferLength;                     /* offset 16 */
            UINT32 Pad2;
            ULONG  IoControlCode;                         /* offset 24 */
            UINT32 Pad3;
            PVOID  Type3InputBuffer;
        } DeviceIoControl;
    } Parameters;
    UINT8  OpaqueTail[32];
} IO_STACK_LOCATION, *PIO_STACK_LOCATION;

typedef struct _IRP {
    UINT8  Opaque0[24];
    PVOID  SystemBuffer;       /* offset 24: AssociatedIrp.SystemBuffer */
    UINT8  Opaque1[16];
    struct {
        union {
            NTSTATUS Status;   /* offset 48: IoStatus.Status */
            PVOID    Pointer;
        };
        ULONG_PTR Information; /* offset 56: IoStatus.Information */
    } IoStatus;
    UINT8  Opaque2[120];
    PIO_STACK_LOCATION CurrentStackLocation; /* offset 184: Tail.Overlay.CurrentStackLocation */
    UINT8  Opaque3[24];
} IRP, *PIRP;

typedef UINT64 KSPIN_LOCK, *PKSPIN_LOCK;
typedef struct _KTIMER { UINT64 Raw[8]; } KTIMER, *PKTIMER;
typedef struct _KDPC   { UINT64 Raw[8]; } KDPC, *PKDPC;

_Static_assert(__builtin_offsetof(DRIVER_OBJECT, DeviceObject) == 8, "DRIVER_OBJECT.DeviceObject");
_Static_assert(__builtin_offsetof(DRIVER_OBJECT, Flags) == 16, "DRIVER_OBJECT.Flags");
_Static_assert(__builtin_offsetof(DRIVER_OBJECT, DriverUnload) == 104, "DRIVER_OBJECT.DriverUnload");
_Static_assert(__builtin_offsetof(DRIVER_OBJECT, MajorFunction) == 112, "DRIVER_OBJECT.MajorFunction");
_Static_assert(__builtin_offsetof(DEVICE_OBJECT, Flags) == 48, "DEVICE_OBJECT.Flags");
_Static_assert(__builtin_offsetof(DEVICE_OBJECT, DeviceExtension) == 64, "DEVICE_OBJECT.DeviceExtension");
_Static_assert(__builtin_offsetof(IRP, SystemBuffer) == 24, "IRP.SystemBuffer");
_Static_assert(__builtin_offsetof(IRP, IoStatus.Status) == 48, "IRP.IoStatus.Status");
_Static_assert(__builtin_offsetof(IRP, IoStatus.Information) == 56, "IRP.IoStatus.Information");
_Static_assert(__builtin_offsetof(IRP, CurrentStackLocation) == 184, "IRP.CurrentStackLocation");
_Static_assert(__builtin_offsetof(IO_STACK_LOCATION, MajorFunction) == 0, "IO_STACK_LOCATION.MajorFunction");
_Static_assert(__builtin_offsetof(IO_STACK_LOCATION, Parameters.DeviceIoControl.OutputBufferLength) == 8, "OutputBufferLength");
_Static_assert(__builtin_offsetof(IO_STACK_LOCATION, Parameters.DeviceIoControl.InputBufferLength) == 16, "InputBufferLength");
_Static_assert(__builtin_offsetof(IO_STACK_LOCATION, Parameters.DeviceIoControl.IoControlCode) == 24, "IoControlCode");
_Static_assert(sizeof(KTIMER) == 64, "sizeof(KTIMER)");
_Static_assert(sizeof(KDPC) == 64, "sizeof(KDPC)");

/* Imports from ntoskrnl.exe */
__declspec(dllimport) void     RtlInitUnicodeString(PUNICODE_STRING DestinationString, const WCHAR *SourceString);
__declspec(dllimport) NTSTATUS IoCreateDevice(PDRIVER_OBJECT DriverObject, ULONG DeviceExtensionSize, PUNICODE_STRING DeviceName, ULONG DeviceType, ULONG DeviceCharacteristics, BOOLEAN Exclusive, PDEVICE_OBJECT *DeviceObject);
__declspec(dllimport) void     IoDeleteDevice(PDEVICE_OBJECT DeviceObject);
__declspec(dllimport) NTSTATUS IoCreateSymbolicLink(PUNICODE_STRING SymbolicLinkName, PUNICODE_STRING DeviceName);
__declspec(dllimport) NTSTATUS IoDeleteSymbolicLink(PUNICODE_STRING SymbolicLinkName);
__declspec(dllimport) void     IofCompleteRequest(PIRP Irp, char PriorityBoost);
__declspec(dllimport) PVOID    MmMapIoSpaceEx(PHYSICAL_ADDRESS PhysicalAddress, SIZE_T NumberOfBytes, ULONG Protect);
__declspec(dllimport) void     MmUnmapIoSpace(PVOID BaseAddress, SIZE_T NumberOfBytes);
__declspec(dllimport) void     KeStallExecutionProcessor(ULONG MicroSeconds);
__declspec(dllimport) void     KeInitializeSpinLock(PKSPIN_LOCK SpinLock);
__declspec(dllimport) KIRQL    KeAcquireSpinLockRaiseToDpc(PKSPIN_LOCK SpinLock);
__declspec(dllimport) void     KeReleaseSpinLock(PKSPIN_LOCK SpinLock, KIRQL NewIrql);
__declspec(dllimport) void     KeInitializeTimerEx(PKTIMER Timer, int Type);
__declspec(dllimport) void     KeInitializeDpc(PKDPC Dpc, PKDEFERRED_ROUTINE DeferredRoutine, PVOID DeferredContext);
__declspec(dllimport) BOOLEAN  KeSetTimerEx(PKTIMER Timer, LARGE_INTEGER DueTime, long Period, PKDPC Dpc);
__declspec(dllimport) BOOLEAN  KeCancelTimer(PKTIMER Timer);
__declspec(dllimport) void     KeFlushQueuedDpcs(void);

/* SM8150 SPMI PMIC Arbiter v5 Hardware Constants (from sm8150.dtsi & spmi-pmic-arb.c) */
#define SPMI_CORE_PHYS             0x0C440000ULL
#define SPMI_CORE_SIZE             0x00001100ULL
#define SPMI_CNFG_PHYS             0x0C40A000ULL
#define SPMI_CNFG_SIZE             0x00026000ULL
#define SPMI_CHNLS_PHYS            0x0C600000ULL
#define SPMI_CHNL_STRIDE           0x00010000ULL
#define SPMI_CHNL_MAP_SIZE         0x00001000ULL
#define SPMI_OBSRVR_EE0_PHYS       0x0E600000ULL
#define SPMI_OBSRVR_EE0_SIZE       0x00010000ULL

#define PMIC_ARB_VERSION_REG       0x0000
#define PMIC_ARB_CMD_OFF           0x00
#define PMIC_ARB_STATUS_OFF        0x08
#define PMIC_ARB_WDATA0_OFF        0x10
#define PMIC_ARB_RDATA0_OFF        0x18

#define PMIC_ARB_OP_EXT_WRITEL     0U
#define PMIC_ARB_OP_EXT_READL      1U

#define PMIC_ARB_STATUS_DONE       0x01U
#define PMIC_ARB_STATUS_ERR_MASK   0x0EU

#define SMB5_FIRST_PID             0x10U /* 0x10..0x16 on SID=2 */
#define SMB5_NUM_PIDS              7U

typedef struct _SMB5_PERIPH_CHAN {
    UINT16 Apid;
    UINT8  Valid;
    UINT8  WriteAllowed;
    volatile UINT8 *RwBase;    /* Mapped 4KB page at 0x0C600000 + 0x10000*Apid */
} SMB5_PERIPH_CHAN;

typedef struct _LGE_SMB5_GLOBAL {
    PDEVICE_OBJECT   DeviceObject;
    KSPIN_LOCK       HwLock;
    KTIMER           WatchdogTimer;
    KDPC             WatchdogDpc;
    BOOLEAN          TimerStarted;
    volatile UINT8  *CoreBase;
    volatile UINT8  *CnfgBase;
    volatile UINT8  *ObsrvrBase;
    SMB5_PERIPH_CHAN SmbChans[SMB5_NUM_PIDS]; /* PID 0x10..0x16 */
    UINT32           ArbiterVersion;
    UINT32           MappedMask;
    UINT32           ActiveMode;
    UINT32           TargetFccMa;
    UINT32           TargetIclMa;
    UINT32           TargetFvMv;
    UINT32           LastSpmiStatus;
    UINT32           WatchdogTicks;
    UINT8            ThermalFaultPaused;
} LGE_SMB5_GLOBAL;

static LGE_SMB5_GLOBAL g_Ctx;
const void * const g_RelocAnchor = (const void *)&g_Ctx;

static __inline UINT32 MmioRead32(const volatile UINT8 *base, UINT32 off) {
    UINT32 v = *(const volatile UINT32 *)(base + off);
    __builtin_arm_dmb(0xF);
    return v;
}

static __inline void MmioWrite32(volatile UINT8 *base, UINT32 off, UINT32 val) {
    __builtin_arm_dmb(0xF);
    *(volatile UINT32 *)(base + off) = val;
    __builtin_arm_dmb(0xF);
}

static void ZeroMem(void *ptr, SIZE_T len) {
    volatile UINT8 *p = (volatile UINT8 *)ptr;
    while (len--) *p++ = 0;
}

static int SpmiWaitDone(const volatile UINT8 *chanBase) {
    ULONG tries;
    for (tries = 0; tries < 2000; tries++) {
        UINT32 st = MmioRead32(chanBase, PMIC_ARB_STATUS_OFF);
        if (st != 0) {
            if ((st & PMIC_ARB_STATUS_DONE) && !(st & PMIC_ARB_STATUS_ERR_MASK)) {
                return 0;
            }
            g_Ctx.LastSpmiStatus = st;
            return -2;
        }
        KeStallExecutionProcessor(1);
    }
    g_Ctx.LastSpmiStatus = 0xDEAD0001U;
    return -1;
}

/* Unlocked SPMI read for SID=2, PID in 0x10..0x16 (caller holds HwLock) */
static int Smb5ReadLocked(UINT16 addr, UINT8 *outVal) {
    UINT8 pid = (UINT8)((addr >> 8) & 0xFFU);
    UINT32 idx, obsOff, cmd;
    int rc;
    if (pid < SMB5_FIRST_PID || pid >= (SMB5_FIRST_PID + SMB5_NUM_PIDS)) {
        return -3;
    }
    idx = pid - SMB5_FIRST_PID;
    if (!g_Ctx.SmbChans[idx].Valid || !g_Ctx.ObsrvrBase) {
        return -4;
    }
    obsOff = 0x80U * (UINT32)g_Ctx.SmbChans[idx].Apid;
    if (obsOff + 0x20U > SPMI_OBSRVR_EE0_SIZE) {
        return -5;
    }
    cmd = (PMIC_ARB_OP_EXT_READL << 27) | (((UINT32)addr & 0xFFU) << 4) | 0U;
    MmioWrite32(g_Ctx.ObsrvrBase + obsOff, PMIC_ARB_CMD_OFF, cmd);
    rc = SpmiWaitDone(g_Ctx.ObsrvrBase + obsOff);
    if (rc != 0) {
        return rc;
    }
    *outVal = (UINT8)(MmioRead32(g_Ctx.ObsrvrBase + obsOff, PMIC_ARB_RDATA0_OFF) & 0xFFU);
    return 0;
}

static int Smb5RawWriteSingleLocked(UINT32 idx, UINT8 regOff, UINT8 val) {
    volatile UINT8 *rw = g_Ctx.SmbChans[idx].RwBase;
    UINT32 cmd;
    if (!rw || !g_Ctx.SmbChans[idx].WriteAllowed) {
        return -6;
    }
    MmioWrite32(rw, PMIC_ARB_WDATA0_OFF, (UINT32)val);
    cmd = (PMIC_ARB_OP_EXT_WRITEL << 27) | (((UINT32)regOff) << 4) | 0U;
    MmioWrite32(rw, PMIC_ARB_CMD_OFF, cmd);
    return SpmiWaitDone(rw);
}

/* Unlocked SPMI write with automatic SEC_ACCESS (0xD0 = 0xA5) unlock for reg >= 0x50 */
static int Smb5WriteLocked(UINT16 addr, UINT8 val) {
    UINT8 pid = (UINT8)((addr >> 8) & 0xFFU);
    UINT8 regOff = (UINT8)(addr & 0xFFU);
    UINT32 idx;
    if (pid < SMB5_FIRST_PID || pid >= (SMB5_FIRST_PID + SMB5_NUM_PIDS)) {
        return -3;
    }
    idx = pid - SMB5_FIRST_PID;
    if (!g_Ctx.SmbChans[idx].Valid) {
        return -4;
    }
    if (regOff >= 0x50U && regOff != REG_SEC_ACCESS_OFFSET) {
        int rc = Smb5RawWriteSingleLocked(idx, REG_SEC_ACCESS_OFFSET, SEC_ACCESS_UNLOCK_VAL);
        if (rc != 0) {
            return rc;
        }
    }
    return Smb5RawWriteSingleLocked(idx, regOff, val);
}

static int Smb5MaskedWriteLocked(UINT16 addr, UINT8 mask, UINT8 setBits) {
    UINT8 cur = 0;
    int rc = Smb5ReadLocked(addr, &cur);
    if (rc != 0) return rc;
    cur = (UINT8)((cur & ~mask) | (setBits & mask));
    return Smb5WriteLocked(addr, cur);
}

static void ApplyChargeModeLocked(void) {
    UINT8 fccSteps = (UINT8)(g_Ctx.TargetFccMa / 50U);
    UINT8 iclSteps = (UINT8)(g_Ctx.TargetIclMa / 50U);
    UINT8 fvSteps  = (UINT8)((g_Ctx.TargetFvMv - 3600U) / 10U);

    /* 1. Turn OFF OTG 5V Reverse Boost first so VBUS is safe to sink */
    Smb5MaskedWriteLocked(REG_DCDC_CMD_OTG, 0x01U, 0x00U);

    /* 2. Set Type-C state machine to Try.SNK / Sink-preferred (clear EN_SRC_ONLY) */
    Smb5MaskedWriteLocked(REG_TYPE_C_MODE_CFG, 0x1FU, 0x10U); /* EN_TRY_SNK */

    /* 3. Pet watchdog & prevent watchdog bite from disabling charger */
    Smb5MaskedWriteLocked(REG_SNARL_BARK_BITE_WD_CFG, 0x80U, 0x00U);
    Smb5WriteLocked(REG_BARK_BITE_WDOG_PET, 0x01U);

    /* 4. Configure safe LGE_BLT41 Float Voltage, Fast Charge Current, and USB ICL */
    Smb5WriteLocked(REG_FLOAT_VOLTAGE_CFG, fvSteps);
    Smb5WriteLocked(REG_FAST_CHARGE_CURRENT_CFG, fccSteps);
    Smb5WriteLocked(REG_USBIN_CURRENT_LIMIT_CFG, iclSteps);

    /* 5. Enable high-current USBIN mode (USB51_MODE | USBIN_MODE_CHG) + ICL override + AICL */
    Smb5MaskedWriteLocked(REG_USBIN_ICL_OPTIONS, 0x07U, 0x03U);
    Smb5MaskedWriteLocked(REG_USBIN_LOAD_CFG, 0x10U, 0x10U);
    Smb5WriteLocked(REG_CMD_ICL_OVERRIDE, 0x01U);
    Smb5MaskedWriteLocked(REG_USBIN_AICL_OPTIONS_CFG, 0x04U, 0x04U);

    /* 6. Unsuspend USBIN, clear Charger Inhibit & Pause, Enable Charging */
    Smb5MaskedWriteLocked(REG_USBIN_CMD_IL, 0x01U, 0x00U);
    Smb5MaskedWriteLocked(REG_CHGR_CFG2, 0x01U, 0x00U);
    Smb5WriteLocked(REG_CHARGING_PAUSE_CMD, 0x00U);
    Smb5WriteLocked(REG_CHARGING_ENABLE_CMD, 0x01U);
    Smb5WriteLocked(REG_AICL_CMD, 0x01U);
}

static void ApplyOtgHostModeLocked(void) {
    /* 1. Stop battery charging & suspend USBIN sink path before sourcing 5V VBUS */
    Smb5WriteLocked(REG_CHARGING_ENABLE_CMD, 0x00U);
    Smb5MaskedWriteLocked(REG_USBIN_CMD_IL, 0x01U, 0x01U);

    /* 2. Force Type-C SRC mode so CC advertises Rp for OTG adapters/hubs */
    Smb5MaskedWriteLocked(REG_TYPE_C_MODE_CFG, 0x1FU, 0x04U); /* EN_SRC_ONLY_BIT */

    /* 3. Set OTG current limit to 1500mA ((1500-500)/500 = 2) & software OTG enable */
    Smb5WriteLocked(REG_DCDC_OTG_CURRENT_LIMIT_CFG, 0x02U);
    Smb5MaskedWriteLocked(REG_DCDC_OTG_CFG, 0x02U, 0x00U);
    Smb5MaskedWriteLocked(REG_DCDC_CMD_OTG, 0x01U, 0x01U);
}

static void WatchdogDpcRoutine(PKDPC Dpc, PVOID DeferredContext, PVOID Arg1, PVOID Arg2) {
    KIRQL oldIrql;
    (void)Dpc; (void)DeferredContext; (void)Arg1; (void)Arg2;

    oldIrql = KeAcquireSpinLockRaiseToDpc(&g_Ctx.HwLock);
    g_Ctx.WatchdogTicks++;

    if (g_Ctx.ActiveMode == LGE_USB_MODE_CHARGE) {
        UINT8 st2 = 0, st7 = 0, en = 0, il = 0;
        Smb5WriteLocked(REG_BARK_BITE_WDOG_PET, 0x01U);
        Smb5ReadLocked(REG_BATTERY_CHARGER_STATUS_2, &st2);
        Smb5ReadLocked(REG_BATTERY_CHARGER_STATUS_7, &st7);

        /* Pause immediately on Battery Over-Voltage or JEITA Hard Hot/Cold/AFP limit */
        if ((st2 & 0x02U) || (st7 & 0x0FU)) {
            g_Ctx.ThermalFaultPaused = 1;
            Smb5WriteLocked(REG_CHARGING_ENABLE_CMD, 0x00U);
        } else {
            g_Ctx.ThermalFaultPaused = 0;
            Smb5ReadLocked(REG_CHARGING_ENABLE_CMD, &en);
            Smb5ReadLocked(REG_USBIN_CMD_IL, &il);
            /* Re-apply if QcBattMngr inhibited charging or suspended USBIN */
            if (!(en & 0x01U) || (il & 0x01U)) {
                ApplyChargeModeLocked();
            }
        }
    }
    KeReleaseSpinLock(&g_Ctx.HwLock, oldIrql);
}

static void UnmapAllHardware(void) {
    UINT32 i;
    for (i = 0; i < SMB5_NUM_PIDS; i++) {
        if (g_Ctx.SmbChans[i].RwBase) {
            MmUnmapIoSpace((PVOID)g_Ctx.SmbChans[i].RwBase, SPMI_CHNL_MAP_SIZE);
            g_Ctx.SmbChans[i].RwBase = 0;
        }
    }
    if (g_Ctx.ObsrvrBase) {
        MmUnmapIoSpace((PVOID)g_Ctx.ObsrvrBase, SPMI_OBSRVR_EE0_SIZE);
        g_Ctx.ObsrvrBase = 0;
    }
    if (g_Ctx.CnfgBase) {
        MmUnmapIoSpace((PVOID)g_Ctx.CnfgBase, SPMI_CNFG_SIZE);
        g_Ctx.CnfgBase = 0;
    }
    if (g_Ctx.CoreBase) {
        MmUnmapIoSpace((PVOID)g_Ctx.CoreBase, SPMI_CORE_SIZE);
        g_Ctx.CoreBase = 0;
    }
}

static NTSTATUS InitSpmiHardware(void) {
    PHYSICAL_ADDRESS pa;
    ULONG protect = PAGE_READWRITE | PAGE_NOCACHE;
    UINT32 i;

    pa.QuadPart = (long long)SPMI_CORE_PHYS;
    g_Ctx.CoreBase = (volatile UINT8 *)MmMapIoSpaceEx(pa, SPMI_CORE_SIZE, protect);
    pa.QuadPart = (long long)SPMI_CNFG_PHYS;
    g_Ctx.CnfgBase = (volatile UINT8 *)MmMapIoSpaceEx(pa, SPMI_CNFG_SIZE, protect);
    pa.QuadPart = (long long)SPMI_OBSRVR_EE0_PHYS;
    g_Ctx.ObsrvrBase = (volatile UINT8 *)MmMapIoSpaceEx(pa, SPMI_OBSRVR_EE0_SIZE, protect);

    if (!g_Ctx.CoreBase || !g_Ctx.CnfgBase || !g_Ctx.ObsrvrBase) {
        UnmapAllHardware();
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    g_Ctx.ArbiterVersion = MmioRead32(g_Ctx.CoreBase, PMIC_ARB_VERSION_REG);

    /* Scan v5 APID -> PPID table at Core + 0x900 + 4*i (EE = 0 HLOS) */
    for (i = 0; (0x900U + 4U * i) < SPMI_CORE_SIZE; i++) {
        UINT32 regval = MmioRead32(g_Ctx.CoreBase, 0x900U + 4U * i);
        UINT16 ppid;
        UINT8  sid, pid, writeEe;
        if (!regval) continue;

        ppid = (UINT16)((regval >> 8) & 0xFFFU);
        sid  = (UINT8)((ppid >> 8) & 0xFU);
        pid  = (UINT8)(ppid & 0xFFU);

        if (sid != PM8150B_SID || pid < SMB5_FIRST_PID || pid >= (SMB5_FIRST_PID + SMB5_NUM_PIDS)) {
            continue;
        }

        writeEe = (UINT8)(MmioRead32(g_Ctx.CnfgBase, 0x700U + 4U * i) & 0x7U);
        {
            UINT32 idx = pid - SMB5_FIRST_PID;
            if (!g_Ctx.SmbChans[idx].Valid || writeEe == 0) {
                g_Ctx.SmbChans[idx].Apid = (UINT16)i;
                g_Ctx.SmbChans[idx].Valid = 1;
                g_Ctx.SmbChans[idx].WriteAllowed = (writeEe == 0) ? 1 : 0;
            }
        }
    }

    for (i = 0; i < SMB5_NUM_PIDS; i++) {
        if (g_Ctx.SmbChans[i].Valid) {
            pa.QuadPart = (long long)(SPMI_CHNLS_PHYS + SPMI_CHNL_STRIDE * (UINT64)g_Ctx.SmbChans[i].Apid);
            g_Ctx.SmbChans[i].RwBase = (volatile UINT8 *)MmMapIoSpaceEx(pa, SPMI_CHNL_MAP_SIZE, protect);
            if (g_Ctx.SmbChans[i].RwBase) {
                g_Ctx.MappedMask |= (1U << i);
            }
        }
    }

    return (g_Ctx.MappedMask != 0) ? STATUS_SUCCESS : STATUS_DEVICE_CONFIGURATION_ERROR;
}

static void FillStatusLocked(LGE_SMB5_STATUS *st) {
    ZeroMem(st, sizeof(*st));
    st->ArbiterVersion    = g_Ctx.ArbiterVersion;
    st->ActiveMode        = g_Ctx.ActiveMode;
    st->MappedPeripherals = g_Ctx.MappedMask;
    st->LastSpmiStatus    = g_Ctx.LastSpmiStatus;
    st->ThermalFaultPaused = g_Ctx.ThermalFaultPaused;
    st->WatchdogTicks     = g_Ctx.WatchdogTicks;

    Smb5ReadLocked(REG_BATTERY_CHARGER_STATUS_1, &st->ChgrStatus1);
    Smb5ReadLocked(REG_BATTERY_CHARGER_STATUS_2, &st->ChgrStatus2);
    Smb5ReadLocked(REG_BATTERY_CHARGER_STATUS_7, &st->ChgrStatus7);
    Smb5ReadLocked(REG_CHARGING_ENABLE_CMD,      &st->ChargingEnableCmd);
    Smb5ReadLocked(REG_FAST_CHARGE_CURRENT_CFG,  &st->FastChargeCfg);
    Smb5ReadLocked(REG_FLOAT_VOLTAGE_CFG,        &st->FloatVoltageCfg);
    Smb5ReadLocked(REG_ICL_STATUS,               &st->IclStatus);
    Smb5ReadLocked(REG_POWER_PATH_STATUS,        &st->PowerPathStatus);
    Smb5ReadLocked(REG_DCDC_CMD_OTG,             &st->OtgCmd);
    Smb5ReadLocked(REG_APSD_RESULT_STATUS,       &st->ApsdResult);
    Smb5ReadLocked(REG_USBIN_INT_RT_STS,         &st->UsbinRtSts);
    Smb5ReadLocked(REG_USBIN_CMD_IL,             &st->UsbinCmdIl);
    Smb5ReadLocked(REG_USBIN_CURRENT_LIMIT_CFG,  &st->UsbinLimitCfg);
    Smb5ReadLocked(REG_TYPE_C_MISC_STATUS,       &st->TypecMiscStatus);
    Smb5ReadLocked(REG_TYPE_C_MODE_CFG,          &st->TypecModeCfg);
}

static NTSTATUS DispatchCreateClose(PDEVICE_OBJECT DeviceObject, PIRP Irp) {
    (void)DeviceObject;
    Irp->IoStatus.Status = STATUS_SUCCESS;
    Irp->IoStatus.Information = 0;
    IofCompleteRequest(Irp, IO_NO_INCREMENT);
    return STATUS_SUCCESS;
}

static NTSTATUS DispatchDeviceControl(PDEVICE_OBJECT DeviceObject, PIRP Irp) {
    PIO_STACK_LOCATION sp = Irp->CurrentStackLocation;
    ULONG code  = sp->Parameters.DeviceIoControl.IoControlCode;
    ULONG inLen = sp->Parameters.DeviceIoControl.InputBufferLength;
    ULONG outLen = sp->Parameters.DeviceIoControl.OutputBufferLength;
    PVOID buf   = Irp->SystemBuffer;
    NTSTATUS status = STATUS_SUCCESS;
    ULONG_PTR info = 0;
    KIRQL oldIrql;
    (void)DeviceObject;

    switch (code) {
    case IOCTL_LGE_SMB5_GET_STATUS:
        if (outLen < sizeof(LGE_SMB5_STATUS) || !buf) {
            status = STATUS_BUFFER_TOO_SMALL;
            break;
        }
        oldIrql = KeAcquireSpinLockRaiseToDpc(&g_Ctx.HwLock);
        FillStatusLocked((LGE_SMB5_STATUS *)buf);
        KeReleaseSpinLock(&g_Ctx.HwLock, oldIrql);
        info = sizeof(LGE_SMB5_STATUS);
        break;

    case IOCTL_LGE_SMB5_SET_MODE:
        if (inLen < sizeof(LGE_SMB5_SET_MODE_REQ) || !buf) {
            status = STATUS_BUFFER_TOO_SMALL;
            break;
        }
        {
            const LGE_SMB5_SET_MODE_REQ *req = (const LGE_SMB5_SET_MODE_REQ *)buf;
            UINT32 fcc = req->FastChargeMa ? req->FastChargeMa : 2000U;
            UINT32 icl = req->UsbInputLimitMa ? req->UsbInputLimitMa : 1800U;
            UINT32 fv  = req->FloatVoltageMv ? req->FloatVoltageMv : 4380U;

            if (fcc < 500U) fcc = 500U;
            if (fcc > 2600U) fcc = 2600U;
            if (icl < 500U) icl = 500U;
            if (icl > 2000U) icl = 2000U;
            if (fv < 4100U) fv = 4100U;
            if (fv > 4400U) fv = 4400U;

            oldIrql = KeAcquireSpinLockRaiseToDpc(&g_Ctx.HwLock);
            g_Ctx.TargetFccMa = fcc;
            g_Ctx.TargetIclMa = icl;
            g_Ctx.TargetFvMv  = fv;
            g_Ctx.ActiveMode  = req->Mode;
            g_Ctx.ThermalFaultPaused = 0;

            if (req->Mode == LGE_USB_MODE_CHARGE) {
                ApplyChargeModeLocked();
            } else if (req->Mode == LGE_USB_MODE_OTG_HOST) {
                ApplyOtgHostModeLocked();
            }
            if (outLen >= sizeof(LGE_SMB5_STATUS)) {
                FillStatusLocked((LGE_SMB5_STATUS *)buf);
                info = sizeof(LGE_SMB5_STATUS);
            }
            KeReleaseSpinLock(&g_Ctx.HwLock, oldIrql);
        }
        break;

    case IOCTL_LGE_SMB5_READ_REG:
        if (inLen < sizeof(LGE_SMB5_REG_IO) || outLen < sizeof(LGE_SMB5_REG_IO) || !buf) {
            status = STATUS_BUFFER_TOO_SMALL;
            break;
        }
        {
            LGE_SMB5_REG_IO *io = (LGE_SMB5_REG_IO *)buf;
            int rc;
            oldIrql = KeAcquireSpinLockRaiseToDpc(&g_Ctx.HwLock);
            rc = Smb5ReadLocked(io->Address, &io->Value);
            KeReleaseSpinLock(&g_Ctx.HwLock, oldIrql);
            status = (rc == 0) ? STATUS_SUCCESS : STATUS_UNSUCCESSFUL;
            info = sizeof(LGE_SMB5_REG_IO);
        }
        break;

    case IOCTL_LGE_SMB5_WRITE_REG:
        if (inLen < sizeof(LGE_SMB5_REG_IO) || !buf) {
            status = STATUS_BUFFER_TOO_SMALL;
            break;
        }
        {
            const LGE_SMB5_REG_IO *io = (const LGE_SMB5_REG_IO *)buf;
            int rc;
            oldIrql = KeAcquireSpinLockRaiseToDpc(&g_Ctx.HwLock);
            rc = Smb5WriteLocked(io->Address, io->Value);
            KeReleaseSpinLock(&g_Ctx.HwLock, oldIrql);
            status = (rc == 0) ? STATUS_SUCCESS : STATUS_UNSUCCESSFUL;
        }
        break;

    default:
        status = STATUS_INVALID_PARAMETER;
        break;
    }

    Irp->IoStatus.Status = status;
    Irp->IoStatus.Information = info;
    IofCompleteRequest(Irp, IO_NO_INCREMENT);
    return status;
}

static void DriverUnload(PDRIVER_OBJECT DriverObject) {
    UNICODE_STRING symLink;
    (void)DriverObject;

    if (g_Ctx.TimerStarted) {
        KeCancelTimer(&g_Ctx.WatchdogTimer);
        KeFlushQueuedDpcs();
        g_Ctx.TimerStarted = 0;
    }

    RtlInitUnicodeString(&symLink, LGE_SMB5_DOS_DEVICE_NAME);
    IoDeleteSymbolicLink(&symLink);

    if (g_Ctx.DeviceObject) {
        IoDeleteDevice(g_Ctx.DeviceObject);
        g_Ctx.DeviceObject = 0;
    }

    UnmapAllHardware();
}

NTSTATUS DriverEntry(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath) {
    UNICODE_STRING devName, symLink;
    NTSTATUS status;
    LARGE_INTEGER dueTime;
    (void)RegistryPath;

    ZeroMem(&g_Ctx, sizeof(g_Ctx));
    KeInitializeSpinLock(&g_Ctx.HwLock);
    g_Ctx.TargetFccMa = 2000U;
    g_Ctx.TargetIclMa = 1800U;
    g_Ctx.TargetFvMv  = 4380U;
    g_Ctx.ActiveMode  = LGE_USB_MODE_CHARGE; /* Default on boot: enable safe USB charging! */

    status = InitSpmiHardware();
    if (!NT_SUCCESS(status)) {
        return status;
    }

    RtlInitUnicodeString(&devName, LGE_SMB5_DEVICE_NAME);
    status = IoCreateDevice(
        DriverObject,
        0,
        &devName,
        FILE_DEVICE_LGE_SMB5,
        FILE_DEVICE_SECURE_OPEN,
        0,
        &g_Ctx.DeviceObject
    );
    if (!NT_SUCCESS(status)) {
        UnmapAllHardware();
        return status;
    }

    RtlInitUnicodeString(&symLink, LGE_SMB5_DOS_DEVICE_NAME);
    status = IoCreateSymbolicLink(&symLink, &devName);
    if (!NT_SUCCESS(status)) {
        IoDeleteDevice(g_Ctx.DeviceObject);
        g_Ctx.DeviceObject = 0;
        UnmapAllHardware();
        return status;
    }

    DriverObject->MajorFunction[IRP_MJ_CREATE]         = DispatchCreateClose;
    DriverObject->MajorFunction[IRP_MJ_CLOSE]          = DispatchCreateClose;
    DriverObject->MajorFunction[IRP_MJ_DEVICE_CONTROL] = DispatchDeviceControl;
    DriverObject->DriverUnload                         = DriverUnload;

    g_Ctx.DeviceObject->Flags |= DO_BUFFERED_IO;
    g_Ctx.DeviceObject->Flags &= ~DO_DEVICE_INITIALIZING;

    /* Immediately enable charging on driver load and start 4s hardware safety watchdog */
    {
        KIRQL oldIrql = KeAcquireSpinLockRaiseToDpc(&g_Ctx.HwLock);
        ApplyChargeModeLocked();
        KeReleaseSpinLock(&g_Ctx.HwLock, oldIrql);
    }

    KeInitializeTimerEx(&g_Ctx.WatchdogTimer, NotificationTimer);
    KeInitializeDpc(&g_Ctx.WatchdogDpc, WatchdogDpcRoutine, 0);
    dueTime.QuadPart = -40000000LL; /* 4.0 seconds relative (100ns units) */
    KeSetTimerEx(&g_Ctx.WatchdogTimer, dueTime, 4000, &g_Ctx.WatchdogDpc);
    g_Ctx.TimerStarted = 1;

    return STATUS_SUCCESS;
}
