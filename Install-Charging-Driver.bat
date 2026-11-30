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
echo   LG G8 ThinQ (alphaplus) Windows 11 ARM64 Charging + OTG Installer
echo   PM8150B SMB5 SPMI Kernel Driver + 1-Tap Charge / OTG Switcher
echo ====================================================================
echo.

echo [1/6] Enabling TestSigning ^& NoIntegrityChecks in BCD...
bcdedit /set {current} testsigning on >nul 2>&1
bcdedit /set {current} nointegritychecks on >nul 2>&1

echo [2/6] Installing Test Signing Certificate...
certutil -f -addstore Root "%BIN%\LgeSmb5TestCert.cer" >nul
certutil -f -addstore TrustedPublisher "%BIN%\LgeSmb5TestCert.cer" >nul

echo [3/6] Installing LgeSmb5Charger.sys to System32\drivers...
sc.exe stop LgeSmb5Charger >nul 2>&1
copy /y "%BIN%\LgeSmb5Charger.sys" "%SystemRoot%\System32\drivers\LgeSmb5Charger.sys" >nul
sc.exe query LgeSmb5Charger >nul 2>&1
if %errorlevel% neq 0 (
    sc.exe create LgeSmb5Charger type= kernel start= auto error= normal binPath= "System32\drivers\LgeSmb5Charger.sys" DisplayName= "LG G8 PM8150B SMB5 Charger & OTG Driver" >nul
) else (
    sc.exe config LgeSmb5Charger type= kernel start= auto error= normal binPath= "System32\drivers\LgeSmb5Charger.sys" >nul
)

echo [4/6] Applying ACPI DSDT Battery ID Override (fixes 91kOhm LGE_BLT41 DebugBatt trap)...
if exist "%BIN%\dsdt_lge_charging.aml" (
    if not exist "C:\WOA-Tools" mkdir "C:\WOA-Tools"
    copy /y "%BIN%\dsdt_lge_charging.aml" "C:\WOA-Tools\dsdt_lge_charging.aml" >nul
    powershell -NoProfile -Command ^
      "$p = 'HKLM:\SYSTEM\CurrentControlSet\Services\ACPI\Parameters\DSDT\QCOMM_\SDM8150_\00000004';" ^
      "New-Item -Path $p -Force | Out-Null;" ^
      "$b = [System.IO.File]::ReadAllBytes('C:\WOA-Tools\dsdt_lge_charging.aml');" ^
      "New-ItemProperty -Path $p -Name '00000000' -PropertyType Binary -Value $b -Force | Out-Null"
)

echo [5/6] Installing WOA_Charge_OTG_Switch.exe ^& Desktop Buttons...
if not exist "C:\WOA-Tools" mkdir "C:\WOA-Tools"
copy /y "%BIN%\WOA_Charge_OTG_Switch.exe" "C:\WOA-Tools\WOA_Charge_OTG_Switch.exe" >nul

powershell -NoProfile -Command ^
  "$ws = New-Object -ComObject WScript.Shell;" ^
  "$pub = 'C:\Users\Public\Desktop';" ^
  "$s1 = $ws.CreateShortcut(\"$pub\WOA Chuyen Sac - OTG.lnk\"); $s1.TargetPath = 'C:\WOA-Tools\WOA_Charge_OTG_Switch.exe'; $s1.Description = 'Bang dieu khien Sac Pin va USB OTG cho LG G8'; $s1.Save();" ^
  "$s2 = $ws.CreateShortcut(\"$pub\Bat SAC PIN (USB Charge).lnk\"); $s2.TargetPath = 'C:\WOA-Tools\WOA_Charge_OTG_Switch.exe'; $s2.Arguments = '--charge'; $s2.Save();" ^
  "$s3 = $ws.CreateShortcut(\"$pub\Bat CONG CHUYEN DL (OTG).lnk\"); $s3.TargetPath = 'C:\WOA-Tools\WOA_Charge_OTG_Switch.exe'; $s3.Arguments = '--otg'; $s3.Save();" ^
  "$s4 = $ws.CreateShortcut(\"$pub\Do Sang 25%% (Tiet Kiem Pin).lnk\"); $s4.TargetPath = 'C:\WOA-Tools\WOA_Charge_OTG_Switch.exe'; $s4.Arguments = '--bright25'; $s4.Save();"

echo [6/6] Starting LgeSmb5Charger Kernel Driver ^& Enabling USB Charging...
sc.exe start LgeSmb5Charger
"C:\WOA-Tools\WOA_Charge_OTG_Switch.exe" --charge

echo.
echo ====================================================================
echo   CAI DAT HOAN TAT!
echo   - Driver LgeSmb5Charger.sys da chay ^& tu dong khoi dong cung Windows.
echo   - Ngoai Desktop da co nut "WOA Chuyen Sac - OTG", "Bat SAC PIN"
echo     va "Bat CONG CHUYEN DL (OTG)".
echo   - Khoi dong lai Windows 1 lan de bang DSDT Battery ID moi co hieu luc!
echo ====================================================================
start "" "C:\WOA-Tools\WOA_Charge_OTG_Switch.exe"
pause
