#!/bin/sh
set -e

SRC_DIR="/mnt/h/woa-alphaplus/LGE-G8-WOA-Charging-Driver/src"
BIN_DIR="/mnt/h/woa-alphaplus/LGE-G8-WOA-Charging-Driver/bin"
mkdir -p "$BIN_DIR"
cd "$SRC_DIR"

echo "[1/3] Building ntoskrnl.lib & LgeSmb5Charger.sys (ARM64 Kernel Driver)..."
llvm-dlltool -m arm64 -d ntoskrnl.def -l /tmp/ntoskrnl.lib
clang --target=aarch64-pc-windows-msvc -O2 -Wall -Wextra -Werror \
  -ffreestanding -fno-builtin -fno-stack-protector -mno-outline-atomics \
  -fshort-wchar -c LgeSmb5Charger.c -o /tmp/LgeSmb5Charger.obj
lld-link /DRIVER /SUBSYSTEM:NATIVE,10.0 /MACHINE:ARM64 /NODEFAULTLIB \
  /ENTRY:DriverEntry /FIXED:NO /RELEASE \
  /OUT:"$BIN_DIR/LgeSmb5Charger.sys" \
  /tmp/LgeSmb5Charger.obj /tmp/ntoskrnl.lib

echo "[2/3] Building Win32 import libs & WOA_Charge_OTG_Switch.exe (ARM64 GUI + CLI)..."
cat > /tmp/kernel32.def << 'EOF'
LIBRARY KERNEL32.dll
EXPORTS
GetModuleHandleW
GetCommandLineW
ExitProcess
CreateFileW
DeviceIoControl
CloseHandle
GetSystemPowerStatus
CreateProcessW
WaitForSingleObject
EOF

cat > /tmp/advapi32.def << 'EOF'
LIBRARY ADVAPI32.dll
EXPORTS
RegOpenKeyExW
RegQueryValueExW
RegSetValueExW
RegCloseKey
EOF

cat > /tmp/user32.def << 'EOF'
LIBRARY USER32.dll
EXPORTS
RegisterClassExW
CreateWindowExW
ShowWindow
UpdateWindow
GetMessageW
TranslateMessage
DispatchMessageW
DefWindowProcW
PostQuitMessage
SetWindowTextW
SendMessageW
SetTimer
KillTimer
MessageBoxW
LoadCursorW
SetProcessDPIAware
wsprintfW
EOF

cat > /tmp/gdi32.def << 'EOF'
LIBRARY GDI32.dll
EXPORTS
CreateFontW
DeleteObject
EOF

for dll in kernel32 advapi32 user32 gdi32; do
  llvm-dlltool -m arm64 -d "/tmp/${dll}.def" -l "/tmp/${dll}.lib"
done

llvm-rc /FO /tmp/app.res app.rc

clang --target=aarch64-pc-windows-msvc -O2 -Wall -Wextra -Werror \
  -ffreestanding -fno-builtin -fno-stack-protector -mno-outline-atomics \
  -fshort-wchar -c WOA_Charge_OTG_Switch.c -o /tmp/WOA_Charge_OTG_Switch.obj

lld-link /SUBSYSTEM:WINDOWS,10.0 /MACHINE:ARM64 /NODEFAULTLIB \
  /ENTRY:WinMainCRTStartup /FIXED:NO /RELEASE \
  /OUT:"$BIN_DIR/WOA_Charge_OTG_Switch.exe" \
  /tmp/WOA_Charge_OTG_Switch.obj /tmp/app.res \
  /tmp/kernel32.lib /tmp/advapi32.lib /tmp/user32.lib /tmp/gdi32.lib

echo "[3/3] Verifying ARM64 PE outputs..."
ls -la "$BIN_DIR/LgeSmb5Charger.sys" "$BIN_DIR/WOA_Charge_OTG_Switch.exe"
llvm-readobj --file-headers "$BIN_DIR/WOA_Charge_OTG_Switch.exe" | grep -E 'Machine|Subsystem|CheckSum|ResourceTable' -A 1
echo "BUILD_ARM64_COMPLETE"
