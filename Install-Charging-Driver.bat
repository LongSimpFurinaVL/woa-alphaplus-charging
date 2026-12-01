@echo off
setlocal
:: Auto-elevate to Administrator
net session >nul 2>&1
if %errorlevel% neq 0 (
    powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
    exit /b
)

cd /d "%~dp0"
set "BIN=%~dp0bin"
if not exist "%BIN%\LgeSmb5Charger.sys" set "BIN=%~dp0"

echo ====================================================================
echo   LG G8 ThinQ (alphaplus) Windows 11 ARM64 All-in-One Fix v1.1
echo   1) PM8150B SMB5 USB-C Charging Driver + 1-Tap Charge/OTG Switcher
echo   2) SW43410 OLED Brightness Flicker ^& Black-Screen Fix (G8OemPanel)
echo ====================================================================
echo.

echo [1/7] Enabling TestSigning ^& NoIntegrityChecks in BCD...
bcdedit /set {current} testsigning on >nul 2>&1
bcdedit /set {current} nointegritychecks on >nul 2>&1

echo [2/7] Installing Test Signing Certificate...
certutil -f -addstore Root "%BIN%\LgeSmb5TestCert.cer" >nul
certutil -f -addstore TrustedPublisher "%BIN%\LgeSmb5TestCert.cer" >nul

echo [3/7] Installing LgeSmb5Charger.sys to System32\drivers...
sc.exe stop LgeSmb5Charger >nul 2>&1
copy /y "%BIN%\LgeSmb5Charger.sys" "%SystemRoot%\System32\drivers\LgeSmb5Charger.sys" >nul
sc.exe query LgeSmb5Charger >nul 2>&1
if %errorlevel% neq 0 (
    sc.exe create LgeSmb5Charger type= kernel start= auto error= normal binPath= "System32\drivers\LgeSmb5Charger.sys" DisplayName= "LG G8 PM8150B SMB5 Charger & OTG Driver" >nul
) else (
    sc.exe config LgeSmb5Charger type= kernel start= auto error= normal binPath= "System32\drivers\LgeSmb5Charger.sys" >nul
)

echo [4/7] Applying Patched G8OemPanel.sys (Fixes OLED Brightness Flicker ^& Black Screen)...
if exist "%BIN%\G8OemPanel.sys" (
    copy /y "%BIN%\G8OemPanel.sys" "%SystemRoot%\System32\drivers\G8OemPanel_Fixed.sys" >nul
    powershell -NoProfile -Command ^
      "$svc = 'HKLM:\SYSTEM\CurrentControlSet\Services\G8OemPanel';" ^
      "if (Test-Path $svc) {" ^
      "  $cur = (Get-ItemProperty -Path $svc -Name 'ImagePath' -ErrorAction SilentlyContinue).ImagePath;" ^
      "  $orig = (Get-ItemProperty -Path $svc -Name 'OrigImagePath' -ErrorAction SilentlyContinue).OrigImagePath;" ^
      "  if (-not $orig -and $cur -and ($cur -notlike '*G8OemPanel_Fixed.sys*')) {" ^
      "    New-ItemProperty -Path $svc -Name 'OrigImagePath' -PropertyType String -Value $cur -Force | Out-Null;" ^
      "  }" ^
      "  Set-ItemProperty -Path $svc -Name 'ImagePath' -Value 'System32\drivers\G8OemPanel_Fixed.sys';" ^
      "}"
    pnputil /restart-device "ACPI\OPLG0800\0" >nul 2>&1
)

echo [5/7] Applying ACPI DSDT Battery ID Override (Fixes 91kOhm LGE_BLT41 DebugBatt trap)...
if exist "%BIN%\dsdt_lge_charging.aml" (
    if not exist "C:\WOA-Tools" mkdir "C:\WOA-Tools"
    copy /y "%BIN%\dsdt_lge_charging.aml" "C:\WOA-Tools\dsdt_lge_charging.aml" >nul
    powershell -NoProfile -Command ^
      "$p = 'HKLM:\SYSTEM\CurrentControlSet\Services\ACPI\Parameters\DSDT\QCOMM_\SDM8150_\00000004';" ^
      "New-Item -Path $p -Force | Out-Null;" ^
      "$b = [System.IO.File]::ReadAllBytes('C:\WOA-Tools\dsdt_lge_charging.aml');" ^
      "New-ItemProperty -Path $p -Name '00000000' -PropertyType Binary -Value $b -Force | Out-Null"
)

echo [6/7] Installing WOA_Charge_OTG_Switch.exe ^& Desktop Buttons...
if not exist "C:\WOA-Tools" mkdir "C:\WOA-Tools"
copy /y "%BIN%\WOA_Charge_OTG_Switch.exe" "C:\WOA-Tools\WOA_Charge_OTG_Switch.exe" >nul

echo Installing RTL9210B-CG SSD BOT compatibility driver...
if exist "%BIN%\RTL9210BOT.inf" if exist "%~dp0src\Install-RTL9210-BOT.ps1" (
    powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0src\Install-RTL9210-BOT.ps1" -InfPath "%BIN%\RTL9210BOT.inf"
    if errorlevel 1 (
        echo ERROR: RTL9210 BOT compatibility driver installation failed.
        exit /b 1
    )
)

powershell -NoProfile -Command ^
  "$ws = New-Object -ComObject WScript.Shell;" ^
  "$dirs = @([Environment]::GetFolderPath('Desktop'), 'C:\Users\Public\Desktop') | Select-Object -Unique;" ^
  "foreach ($d in $dirs) {" ^
  "  if (Test-Path $d) {" ^
  "    $s1 = $ws.CreateShortcut(\"$d\WOA Chuyen Sac - OTG.lnk\"); $s1.TargetPath = 'C:\WOA-Tools\WOA_Charge_OTG_Switch.exe'; $s1.Description = 'Bang dieu khien Sac Pin, OTG, Do Sang & Am Luong LG G8'; $s1.Save();" ^
  "    $s2 = $ws.CreateShortcut(\"$d\Bat SAC PIN (USB Charge).lnk\"); $s2.TargetPath = 'C:\WOA-Tools\WOA_Charge_OTG_Switch.exe'; $s2.Arguments = '--charge'; $s2.Save();" ^
  "    $s3 = $ws.CreateShortcut(\"$d\Bat CONG CHUYEN DL (OTG).lnk\"); $s3.TargetPath = 'C:\WOA-Tools\WOA_Charge_OTG_Switch.exe'; $s3.Arguments = '--otg'; $s3.Save();" ^
  "    $s4 = $ws.CreateShortcut(\"$d\Do Sang 25%% (Tiet Kiem Pin).lnk\"); $s4.TargetPath = 'C:\WOA-Tools\WOA_Charge_OTG_Switch.exe'; $s4.Arguments = '--bright25'; $s4.Save();" ^
  "  }" ^
  "}"

echo [7/7] Starting LgeSmb5Charger Driver, Volume Fix, MPO/Transparency Fix, Charging ^& 25%% Brightness...
reg add "HKLM\SOFTWARE\Microsoft\Windows\Dwm" /v OverlayTestMode /t REG_DWORD /d 5 /f >nul
reg add "HKCU\SOFTWARE\Microsoft\Windows\CurrentVersion\Themes\Personalize" /v EnableTransparency /t REG_DWORD /d 0 /f >nul
sc.exe start LgeSmb5Charger
reg add "HKCU\SOFTWARE\Microsoft\Windows\CurrentVersion\Run" /v "WoaLgG8VolFix" /t REG_SZ /d "\"C:\WOA-Tools\WOA_Charge_OTG_Switch.exe\" --volfix" /f >nul
start "" "C:\WOA-Tools\WOA_Charge_OTG_Switch.exe" --volfix
"C:\WOA-Tools\WOA_Charge_OTG_Switch.exe" --charge
"C:\WOA-Tools\WOA_Charge_OTG_Switch.exe" --bright25

echo.
echo ====================================================================
echo   CAI DAT HOAN TAT (v1.2.0)!
echo   - Da cai LgeSmb5Charger.sys ^& nut chuyen Sac Pin / Cong Chuyen DL (OTG).
echo   - Da va loi G8OemPanel.sys (het nhap nhay ^& het den man hinh khi keo do sang).
echo   - Da bat Fix Am Luong Loa (0-100%% muot ma) ^& tu chay cung Windows.
echo   - Vui long KHOI DONG LAI WINDOWS 1 LAN de DSDT Pin ^& G8OemPanel nap day du!
echo ====================================================================
start "" "C:\WOA-Tools\WOA_Charge_OTG_Switch.exe"
pause
