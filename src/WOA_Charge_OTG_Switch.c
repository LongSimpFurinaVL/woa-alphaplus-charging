/*
 * WOA_Charge_OTG_Switch.c
 * Native Windows 11 ARM64 Control Panel & 1-Tap Mode Switcher for LG G8 ThinQ (alphaplus)
 * Toggles seamlessly between:
 *   1. USB-C CHARGING MODE (URS Function Role=2 + PM8150B SMB5 Sink Charging ON, OTG OFF)
 *   2. USB-C OTG DATA HUB MODE (PM8150B SMB5 5V/1.5A OTG Boost ON, Charging OFF + URS Host Role=1)
 */

#include "LgeSmb5Charger.h"

typedef int                BOOL;
typedef unsigned long      DWORD;
typedef unsigned short     WORD;
typedef unsigned short     WCHAR;
typedef long               LONG;
typedef long long          LONG_PTR;
typedef unsigned long long ULONG_PTR;
typedef ULONG_PTR          UINT_PTR;
typedef LONG_PTR           LRESULT;
typedef UINT_PTR           WPARAM;
typedef LONG_PTR           LPARAM;
typedef void              *HANDLE;
typedef void              *HWND;
typedef void              *HINSTANCE;
typedef void              *HMENU;
typedef void              *HICON;
typedef void              *HCURSOR;
typedef void              *HBRUSH;
typedef void              *HFONT;
typedef void              *HDC;
typedef void              *HGDIOBJ;
typedef void              *HKEY;

#define WINAPI
#define CALLBACK
#define TRUE  1
#define FALSE 0
#define INVALID_HANDLE_VALUE ((HANDLE)(LONG_PTR)-1)

#define GENERIC_READ          0x80000000UL
#define GENERIC_WRITE         0x40000000UL
#define FILE_SHARE_READ       0x00000001UL
#define FILE_SHARE_WRITE      0x00000002UL
#define OPEN_EXISTING         3UL

#define HKEY_LOCAL_MACHINE    ((HKEY)(ULONG_PTR)0x80000002ULL)
#define KEY_READ              0x20019UL
#define KEY_SET_VALUE         0x0002UL
#define REG_DWORD             4UL

#define WS_OVERLAPPED         0x00000000UL
#define WS_CAPTION            0x00C00000UL
#define WS_SYSMENU            0x00080000UL
#define WS_MINIMIZEBOX        0x00020000UL
#define WS_VISIBLE            0x10000000UL
#define WS_CHILD              0x40000000UL
#define WS_TABSTOP            0x00010000UL
#define WS_BORDER             0x00800000UL
#define BS_PUSHBUTTON         0x00000000UL
#define BS_DEFPUSHBUTTON      0x00000001UL
#define SS_LEFT               0x00000000UL

#define WM_CREATE             0x0001U
#define WM_DESTROY            0x0002U
#define WM_SETFONT            0x0030U
#define WM_COMMAND            0x0111U
#define WM_TIMER              0x0113U
#define WM_CTLCOLORSTATIC     0x0138U

#define COLOR_WINDOW          5
#define SW_SHOW               5
#define SW_HIDE               0
#define MB_OK                 0x00000000UL
#define MB_ICONERROR          0x00000010UL
#define MB_ICONINFORMATION    0x00000040UL

#define ID_BTN_CHARGE         101
#define ID_BTN_OTG            102
#define ID_BTN_BRIGHT25       103
#define ID_BTN_ANDROID        104
#define ID_TIMER_POLL         201

/* Qualcomm URS RoleSwitchMode values (verified from USB_Mode_Control_V9.4.exe & qcursext.inf) */
#define URS_ROLE_HOST         1UL
#define URS_ROLE_FUNCTION     2UL

typedef LRESULT (CALLBACK *WNDPROC)(HWND, unsigned int, WPARAM, LPARAM);

typedef struct _WNDCLASSEXW {
    unsigned int cbSize;
    unsigned int style;
    WNDPROC      lpfnWndProc;
    int          cbClsExtra;
    int          cbWndExtra;
    HINSTANCE    hInstance;
    HICON        hIcon;
    HCURSOR      hCursor;
    HBRUSH       hbrBackground;
    const WCHAR *lpszMenuName;
    const WCHAR *lpszClassName;
    HICON        hIconSm;
} WNDCLASSEXW;

typedef struct _POINT { LONG x; LONG y; } POINT;
typedef struct _MSG {
    HWND         hwnd;
    unsigned int message;
    WPARAM       wParam;
    LPARAM       lParam;
    DWORD        time;
    POINT        pt;
    DWORD        lPrivate;
} MSG;

typedef struct _SYSTEM_POWER_STATUS {
    UINT8 ACLineStatus;
    UINT8 BatteryFlag;
    UINT8 BatteryLifePercent;
    UINT8 SystemStatusFlag;
    DWORD BatteryLifeTime;
    DWORD BatteryFullLifeTime;
} SYSTEM_POWER_STATUS;

typedef struct _STARTUPINFOW {
    DWORD  cb;
    WCHAR *lpReserved;
    WCHAR *lpDesktop;
    WCHAR *lpTitle;
    DWORD  dwX, dwY, dwXSize, dwYSize, dwXCountChars, dwYCountChars, dwFillAttribute, dwFlags;
    WORD   wShowWindow, cbReserved2;
    UINT8 *lpReserved2;
    HANDLE hStdInput, hStdOutput, hStdError;
} STARTUPINFOW;

typedef struct _PROCESS_INFORMATION {
    HANDLE hProcess;
    HANDLE hThread;
    DWORD  dwProcessId;
    DWORD  dwThreadId;
} PROCESS_INFORMATION;

/* Win32 DLL Imports */
__declspec(dllimport) HINSTANCE GetModuleHandleW(const WCHAR *lpModuleName);
__declspec(dllimport) WCHAR    *GetCommandLineW(void);
__declspec(dllimport) void      ExitProcess(unsigned int uExitCode);
__declspec(dllimport) HANDLE    CreateFileW(const WCHAR *lpFileName, DWORD dwDesiredAccess, DWORD dwShareMode, void *lpSecurityAttributes, DWORD dwCreationDisposition, DWORD dwFlagsAndAttributes, HANDLE hTemplateFile);
__declspec(dllimport) BOOL      DeviceIoControl(HANDLE hDevice, DWORD dwIoControlCode, void *lpInBuffer, DWORD nInBufferSize, void *lpOutBuffer, DWORD nOutBufferSize, DWORD *lpBytesReturned, void *lpOverlapped);
__declspec(dllimport) BOOL      CloseHandle(HANDLE hObject);
__declspec(dllimport) BOOL      GetSystemPowerStatus(SYSTEM_POWER_STATUS *lpSystemPowerStatus);
__declspec(dllimport) BOOL      CreateProcessW(const WCHAR *lpApplicationName, WCHAR *lpCommandLine, void *lpProcessAttributes, void *lpThreadAttributes, BOOL bInheritHandles, DWORD dwCreationFlags, void *lpEnvironment, const WCHAR *lpCurrentDirectory, STARTUPINFOW *lpStartupInfo, PROCESS_INFORMATION *lpProcessInformation);
__declspec(dllimport) DWORD     WaitForSingleObject(HANDLE hHandle, DWORD dwMilliseconds);

__declspec(dllimport) LONG      RegOpenKeyExW(HKEY hKey, const WCHAR *lpSubKey, DWORD ulOptions, DWORD samDesired, HKEY *phkResult);
__declspec(dllimport) LONG      RegQueryValueExW(HKEY hKey, const WCHAR *lpValueName, DWORD *lpReserved, DWORD *lpType, UINT8 *lpData, DWORD *lpcbData);
__declspec(dllimport) LONG      RegSetValueExW(HKEY hKey, const WCHAR *lpValueName, DWORD Reserved, DWORD dwType, const UINT8 *lpData, DWORD cbData);
__declspec(dllimport) LONG      RegCloseKey(HKEY hKey);

__declspec(dllimport) WORD      RegisterClassExW(const WNDCLASSEXW *lpwcx);
__declspec(dllimport) HWND      CreateWindowExW(DWORD dwExStyle, const WCHAR *lpClassName, const WCHAR *lpWindowName, DWORD dwStyle, int X, int Y, int nWidth, int nHeight, HWND hWndParent, HMENU hMenu, HINSTANCE hInstance, void *lpParam);
__declspec(dllimport) BOOL      ShowWindow(HWND hWnd, int nCmdShow);
__declspec(dllimport) BOOL      UpdateWindow(HWND hWnd);
__declspec(dllimport) BOOL      GetMessageW(MSG *lpMsg, HWND hWnd, unsigned int wMsgFilterMin, unsigned int wMsgFilterMax);
__declspec(dllimport) BOOL      TranslateMessage(const MSG *lpMsg);
__declspec(dllimport) LRESULT   DispatchMessageW(const MSG *lpMsg);
__declspec(dllimport) LRESULT   DefWindowProcW(HWND hWnd, unsigned int Msg, WPARAM wParam, LPARAM lParam);
__declspec(dllimport) void      PostQuitMessage(int nExitCode);
__declspec(dllimport) BOOL      SetWindowTextW(HWND hWnd, const WCHAR *lpString);
__declspec(dllimport) LRESULT   SendMessageW(HWND hWnd, unsigned int Msg, WPARAM wParam, LPARAM lParam);
__declspec(dllimport) UINT_PTR  SetTimer(HWND hWnd, UINT_PTR nIDEvent, unsigned int uElapse, void *lpTimerFunc);
__declspec(dllimport) BOOL      KillTimer(HWND hWnd, UINT_PTR uIDEvent);
__declspec(dllimport) int       MessageBoxW(HWND hWnd, const WCHAR *lpText, const WCHAR *lpCaption, unsigned int uType);
__declspec(dllimport) HCURSOR   LoadCursorW(HINSTANCE hInstance, const WCHAR *lpCursorName);
__declspec(dllimport) BOOL      SetProcessDPIAware(void);
__declspec(dllimport) int       wsprintfW(WCHAR *buf, const WCHAR *fmt, ...);

__declspec(dllimport) HFONT     CreateFontW(int cHeight, int cWidth, int cEscapement, int cOrientation, int cWeight, DWORD bItalic, DWORD bUnderline, DWORD bStrikeOut, DWORD iCharSet, DWORD iOutPrecision, DWORD iClipPrecision, DWORD iQuality, DWORD iPitchAndFamily, const WCHAR *pszFaceName);
__declspec(dllimport) BOOL      DeleteObject(HGDIOBJ ho);

static HWND  g_LblStatus = 0;
static HFONT g_FontTitle = 0;
static HFONT g_FontBody  = 0;

static const WCHAR * const g_UrsIds[] = {
    L"ACPI\\QCOM0597\\0",
    L"ACPI\\QCOM0304\\0",
    L"ACPI\\QCOM1A8B\\0",
    L"ACPI\\QCOM0497\\0",
    L"ACPI\\QCOM0897\\0"
};

static void ZeroBuf(void *p, ULONG_PTR n) {
    volatile UINT8 *b = (volatile UINT8 *)p;
    while (n--) *b++ = 0;
}

static BOOL HasArg(const WCHAR *cmd, const WCHAR *needle) {
    const WCHAR *p = cmd;
    while (*p) {
        const WCHAR *a = p, *b = needle;
        while (*a && *b && *a == *b) { a++; b++; }
        if (*b == 0) return TRUE;
        p++;
    }
    return FALSE;
}

static int RunHiddenCmd(WCHAR *mutableCmdLine, DWORD timeoutMs) {
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    ZeroBuf(&si, sizeof(si));
    ZeroBuf(&pi, sizeof(pi));
    si.cb = sizeof(si);
    si.dwFlags = 0x00000001UL; /* STARTF_USESHOWWINDOW */
    si.wShowWindow = SW_HIDE;
    if (!CreateProcessW(0, mutableCmdLine, 0, 0, FALSE, 0x08000000UL /* CREATE_NO_WINDOW */, 0, 0, &si, &pi)) {
        return -1;
    }
    WaitForSingleObject(pi.hProcess, timeoutMs);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return 0;
}

static DWORD GetCurrentUrsRole(const WCHAR **outMatchedId) {
    unsigned int i;
    for (i = 0; i < (sizeof(g_UrsIds) / sizeof(g_UrsIds[0])); i++) {
        WCHAR subKey[128];
        HKEY hk = 0;
        wsprintfW(subKey, L"SYSTEM\\CurrentControlSet\\Enum\\%s\\Device Parameters", g_UrsIds[i]);
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, subKey, 0, KEY_READ, &hk) == 0) {
            DWORD val = 0, sz = sizeof(val), type = 0;
            if (RegQueryValueExW(hk, L"RoleSwitchMode", 0, &type, (UINT8 *)&val, &sz) == 0) {
                RegCloseKey(hk);
                if (outMatchedId) *outMatchedId = g_UrsIds[i];
                return val;
            }
            RegCloseKey(hk);
            if (outMatchedId) *outMatchedId = g_UrsIds[i];
        }
    }
    return 0;
}

static BOOL SetUrsRoleAndRestart(DWORD roleVal) {
    const WCHAR *devId = 0;
    WCHAR subKey[128];
    WCHAR cmd[256];
    HKEY hk = 0;

    GetCurrentUrsRole(&devId);
    if (!devId) devId = g_UrsIds[0];

    wsprintfW(subKey, L"SYSTEM\\CurrentControlSet\\Enum\\%s\\Device Parameters", devId);
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, subKey, 0, KEY_SET_VALUE | KEY_READ, &hk) != 0) {
        return FALSE;
    }
    if (RegSetValueExW(hk, L"RoleSwitchMode", 0, REG_DWORD, (const UINT8 *)&roleVal, sizeof(roleVal)) != 0) {
        RegCloseKey(hk);
        return FALSE;
    }
    RegCloseKey(hk);

    wsprintfW(cmd, L"pnputil.exe /restart-device \"%s\"", devId);
    RunHiddenCmd(cmd, 8000);
    return TRUE;
}

static BOOL EnsureDriverRunning(void) {
    HANDLE h = CreateFileW(L"\\\\.\\LgeSmb5Charger", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING, 0, 0);
    if (h != INVALID_HANDLE_VALUE) {
        CloseHandle(h);
        return TRUE;
    }
    {
        WCHAR cmd[128];
        wsprintfW(cmd, L"sc.exe start LgeSmb5Charger");
        RunHiddenCmd(cmd, 4000);
    }
    h = CreateFileW(L"\\\\.\\LgeSmb5Charger", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING, 0, 0);
    if (h != INVALID_HANDLE_VALUE) {
        CloseHandle(h);
        return TRUE;
    }
    return FALSE;
}

static BOOL SendDriverMode(UINT32 mode, LGE_SMB5_STATUS *outSt) {
    HANDLE h;
    LGE_SMB5_SET_MODE_REQ req;
    LGE_SMB5_STATUS st;
    DWORD bytes = 0;
    BOOL ok;

    EnsureDriverRunning();
    h = CreateFileW(L"\\\\.\\LgeSmb5Charger", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING, 0, 0);
    if (h == INVALID_HANDLE_VALUE) return FALSE;

    req.Mode = mode;
    req.FastChargeMa = 2000;
    req.UsbInputLimitMa = 1800;
    req.FloatVoltageMv = 4380;
    ZeroBuf(&st, sizeof(st));

    ok = DeviceIoControl(h, IOCTL_LGE_SMB5_SET_MODE, &req, sizeof(req), &st, sizeof(st), &bytes, 0);
    CloseHandle(h);
    if (ok && outSt) *outSt = st;
    return ok;
}

static BOOL QueryDriverStatus(LGE_SMB5_STATUS *outSt) {
    HANDLE h = CreateFileW(L"\\\\.\\LgeSmb5Charger", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING, 0, 0);
    DWORD bytes = 0;
    BOOL ok;
    if (h == INVALID_HANDLE_VALUE) return FALSE;
    ZeroBuf(outSt, sizeof(*outSt));
    ok = DeviceIoControl(h, IOCTL_LGE_SMB5_GET_STATUS, 0, 0, outSt, sizeof(*outSt), &bytes, 0);
    CloseHandle(h);
    return ok;
}

static int SwitchToChargeMode(void) {
    /* 1. Switch USB controller from Host -> Function/Device so OTG VBUS stops driving */
    SetUrsRoleAndRestart(URS_ROLE_FUNCTION);
    /* 2. Enable PM8150B SMB5 Sink Charging */
    return SendDriverMode(LGE_USB_MODE_CHARGE, 0) ? 0 : 1;
}

static int SwitchToOtgHostMode(void) {
    /* 1. Turn off charging & enable PM8150B 5V/1.5A OTG Boost */
    BOOL drvOk = SendDriverMode(LGE_USB_MODE_OTG_HOST, 0);
    /* 2. Switch USB controller to XHCI Host role */
    BOOL ursOk = SetUrsRoleAndRestart(URS_ROLE_HOST);
    return (drvOk || ursOk) ? 0 : 1;
}

static void SetSafeLowBrightness25(void) {
    WCHAR cmd[256];
    wsprintfW(cmd, L"powershell.exe -NoProfile -WindowStyle Hidden -Command \"(Get-WmiObject -Namespace root/WMI -Class WmiMonitorBrightnessMethods).WmiSetBrightness(1,25)\"");
    RunHiddenCmd(cmd, 5000);
}

static const WCHAR *ChgStateName(UINT8 s1) {
    switch (s1 & 0x07U) {
    case 0: return L"Inhibit (Đầy/Chờ)";
    case 1: return L"Trickle Charge";
    case 2: return L"Pre-Charge";
    case 3: return L"Fast Charge (Đang sạc nhanh)";
    case 4: return L"Taper Charge (Sạc duy trì CV)";
    case 5: return L"Terminated (Đã sạc đầy)";
    case 6: return L"Paused";
    case 7: return L"Disabled (Đang tắt sạc)";
    default: return L"Unknown";
    }
}

static void RefreshUiStatus(void) {
    SYSTEM_POWER_STATUS sps;
    LGE_SMB5_STATUS st;
    DWORD ursRole = GetCurrentUrsRole(0);
    WCHAR text[1024];
    int battPct = -1;

    ZeroBuf(&sps, sizeof(sps));
    if (GetSystemPowerStatus(&sps) && sps.BatteryLifePercent <= 100) {
        battPct = (int)sps.BatteryLifePercent;
    }

    if (QueryDriverStatus(&st)) {
        const WCHAR *modeStr = (st.ActiveMode == LGE_USB_MODE_CHARGE)
            ? L"SẠC PIN QUA USB-C (Sink Charge)"
            : (st.ActiveMode == LGE_USB_MODE_OTG_HOST ? L"CỔNG CHUYỂN DL / OTG (5V Host)" : L"Tự động");
        const WCHAR *ursStr = (ursRole == URS_ROLE_HOST) ? L"HOST (OTG)" : (ursRole == URS_ROLE_FUNCTION ? L"DEVICE (Sạc/MTP)" : L"Auto");
        const WCHAR *vbusStr = ((st.UsbinRtSts & 0x10U) || (st.PowerPathStatus & 0x01U)) ? L"CÓ NGUỒN USB (Connected)" : L"Chưa cắm sạc";
        const WCHAR *otgStr  = (st.OtgCmd & 0x01U) ? L"ĐANG CẤP 5V OTG" : L"Tắt";
        UINT32 fccMa = (UINT32)st.FastChargeCfg * 50U;
        UINT32 iclMa = (UINT32)st.UsbinLimitCfg * 50U;
        UINT32 fvMv  = 3600U + (UINT32)st.FloatVoltageCfg * 10U;

        wsprintfW(
            text,
            L"Pin Windows hiện tại: %d%%\r\n"
            L"Chế độ đang chọn:     %s\r\n"
            L"Cổng USB RoleSwitch:  %s\r\n"
            L"Nguồn VBUS đầu vào:   %s\r\n"
            L"Trạng thái PM8150B:   %s\r\n"
            L"Dòng sạc / Giới hạn:  FCC = %u mA | USB ICL = %u mA | FV = %u mV\r\n"
            L"Nguồn 5V OTG Boost:   %s | Watchdog: #%u (SPMI v0x%X)",
            battPct, modeStr, ursStr, vbusStr,
            st.ThermalFaultPaused ? L"TẠM DỪNG BẢO VỆ NHIỆT JEITA" : ChgStateName(st.ChgrStatus1),
            fccMa, iclMa, fvMv, otgStr, st.WatchdogTicks, st.ArbiterVersion
        );
    } else {
        const WCHAR *ursStr = (ursRole == URS_ROLE_HOST) ? L"HOST (OTG)" : (ursRole == URS_ROLE_FUNCTION ? L"DEVICE (Sạc/MTP)" : L"Auto");
        wsprintfW(
            text,
            L"Pin Windows hiện tại: %d%%\r\n"
            L"Cổng USB RoleSwitch:  %s\r\n"
            L"Driver LgeSmb5Charger: CHƯA CHẠY (Hãy chạy Install-Charging-Driver.bat bằng quyền Admin trước!)",
            battPct, ursStr
        );
    }
    SetWindowTextW(g_LblStatus, text);
}

static LRESULT CALLBACK WndProc(HWND hWnd, unsigned int msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        HINSTANCE hInst = GetModuleHandleW(0);
        HWND hTitle, b1, b2, b3, b4;

        g_FontTitle = CreateFontW(-20, 0, 0, 0, 700, 0, 0, 0, 1, 0, 0, 5, 0, L"Segoe UI");
        g_FontBody  = CreateFontW(-15, 0, 0, 0, 400, 0, 0, 0, 1, 0, 0, 5, 0, L"Segoe UI");

        hTitle = CreateWindowExW(0, L"STATIC", L"LG G8 ThinQ WOA — Điều Khiển Sạc Pin & USB OTG",
            WS_CHILD | WS_VISIBLE | SS_LEFT, 20, 14, 520, 30, hWnd, 0, hInst, 0);
        SendMessageW(hTitle, WM_SETFONT, (WPARAM)g_FontTitle, TRUE);

        g_LblStatus = CreateWindowExW(WS_BORDER, L"STATIC", L"Đang đọc trạng thái phần cứng PM8150B...",
            WS_CHILD | WS_VISIBLE | SS_LEFT, 20, 52, 520, 165, hWnd, 0, hInst, 0);
        SendMessageW(g_LblStatus, WM_SETFONT, (WPARAM)g_FontBody, TRUE);

        b1 = CreateWindowExW(0, L"BUTTON", L"1. CHẾ ĐỘ SẠC PIN (Tắt OTG, Bật Sạc PM8150B 5V / 1.8A)",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, 20, 232, 520, 48, hWnd, (HMENU)(ULONG_PTR)ID_BTN_CHARGE, hInst, 0);
        SendMessageW(b1, WM_SETFONT, (WPARAM)g_FontTitle, TRUE);

        b2 = CreateWindowExW(0, L"BUTTON", L"2. DÙNG CỔNG CHUYỂN DL / OTG (Tắt Sạc, Cấp Nguồn 5V USB Host)",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, 20, 290, 520, 48, hWnd, (HMENU)(ULONG_PTR)ID_BTN_OTG, hInst, 0);
        SendMessageW(b2, WM_SETFONT, (WPARAM)g_FontTitle, TRUE);

        b3 = CreateWindowExW(0, L"BUTTON", L"Độ Sáng 25% (Tiết Kiệm Pin OLED)",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, 20, 350, 252, 40, hWnd, (HMENU)(ULONG_PTR)ID_BTN_BRIGHT25, hInst, 0);
        SendMessageW(b3, WM_SETFONT, (WPARAM)g_FontBody, TRUE);

        b4 = CreateWindowExW(0, L"BUTTON", L"Chuyển Về Android (FurinaOS)",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, 288, 350, 252, 40, hWnd, (HMENU)(ULONG_PTR)ID_BTN_ANDROID, hInst, 0);
        SendMessageW(b4, WM_SETFONT, (WPARAM)g_FontBody, TRUE);

        RefreshUiStatus();
        SetTimer(hWnd, ID_TIMER_POLL, 2000, 0);
        return 0;
    }

    case WM_TIMER:
        if (wParam == ID_TIMER_POLL) {
            RefreshUiStatus();
        }
        return 0;

    case WM_COMMAND:
        switch ((int)(wParam & 0xFFFFU)) {
        case ID_BTN_CHARGE:
            if (SwitchToChargeMode() == 0) {
                RefreshUiStatus();
                MessageBoxW(hWnd, L"Đã chuyển sang CHẾ ĐỘ SẠC PIN!\n- Đã tắt nguồn 5V OTG ngược\n- Đã chuyển USB về Device Mode\n- Đã kích hoạt mạch sạc PM8150B SMB5 (5V / 1.8A)", L"LG G8 WOA Charging", MB_OK | MB_ICONINFORMATION);
            } else {
                RefreshUiStatus();
                MessageBoxW(hWnd, L"Đã chuyển USB về Device Mode, nhưng chưa kết nối được driver LgeSmb5Charger.sys.\nHãy chạy Install-Charging-Driver.bat với quyền Administrator trước!", L"Cần cài Driver", MB_OK | MB_ICONERROR);
            }
            break;

        case ID_BTN_OTG:
            SwitchToOtgHostMode();
            RefreshUiStatus();
            MessageBoxW(hWnd, L"Đã chuyển sang CHẾ ĐỘ CỔNG CHUYỂN DỮ LIỆU (USB OTG HOST)!\n- Đã ngắt mạch sạc vào và bật cấp nguồn 5V / 1.5A ra cổng USB-C\n- Bạn có thể cắm Hub USB, chuột, bàn phím, USB dữ liệu ngay.", L"LG G8 WOA OTG Mode", MB_OK | MB_ICONINFORMATION);
            break;

        case ID_BTN_BRIGHT25:
            SetSafeLowBrightness25();
            break;

        case ID_BTN_ANDROID: {
            WCHAR cmd[128];
            wsprintfW(cmd, L"C:\\sta\\sta.exe");
            RunHiddenCmd(cmd, 2000);
            break;
        }
        }
        return 0;

    case WM_DESTROY:
        KillTimer(hWnd, ID_TIMER_POLL);
        if (g_FontTitle) DeleteObject(g_FontTitle);
        if (g_FontBody)  DeleteObject(g_FontBody);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

void WinMainCRTStartup(void) {
    const WCHAR *cmd = GetCommandLineW();
    HINSTANCE hInst = GetModuleHandleW(0);
    WNDCLASSEXW wc;
    HWND hWnd;
    MSG msg;

    if (HasArg(cmd, L"--charge")) {
        ExitProcess((unsigned int)SwitchToChargeMode());
    }
    if (HasArg(cmd, L"--otg")) {
        ExitProcess((unsigned int)SwitchToOtgHostMode());
    }
    if (HasArg(cmd, L"--bright25")) {
        SetSafeLowBrightness25();
        ExitProcess(0);
    }

    SetProcessDPIAware();
    ZeroBuf(&wc, sizeof(wc));
    wc.cbSize        = sizeof(wc);
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInst;
    wc.hCursor       = LoadCursorW(0, (const WCHAR *)(ULONG_PTR)32512ULL);
    wc.hbrBackground = (HBRUSH)(ULONG_PTR)(COLOR_WINDOW + 1);
    wc.lpszClassName = L"LgeG8WoaUsbSwitchCls";
    RegisterClassExW(&wc);

    hWnd = CreateWindowExW(
        0,
        wc.lpszClassName,
        L"LG G8 WOA — Chuyển Sạc Pin & Cổng Chuyển DL (OTG)",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_VISIBLE,
        120, 120, 575, 445,
        0, 0, hInst, 0
    );
    ShowWindow(hWnd, SW_SHOW);
    UpdateWindow(hWnd);

    while (GetMessageW(&msg, 0, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    ExitProcess(0);
}
