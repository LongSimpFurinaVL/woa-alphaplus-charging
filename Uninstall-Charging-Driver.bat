@echo off
setlocal
net session >nul 2>&1
if %errorlevel% neq 0 (
    powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
    exit /b
)

echo Stopping and removing LgeSmb5Charger driver, DSDT override & G8OemPanel patch...
sc.exe stop LgeSmb5Charger >nul 2>&1
sc.exe delete LgeSmb5Charger >nul 2>&1
del /f /q "%SystemRoot%\System32\drivers\LgeSmb5Charger.sys" >nul 2>&1
reg delete "HKLM\SYSTEM\CurrentControlSet\Services\ACPI\Parameters\DSDT\QCOMM_\SDM8150_\00000004" /f >nul 2>&1
reg delete "HKLM\SOFTWARE\Microsoft\Windows\Dwm" /v OverlayTestMode /f >nul 2>&1
reg delete "HKCU\SOFTWARE\Microsoft\Windows\CurrentVersion\Run" /v "WoaLgG8VolFix" /f >nul 2>&1
taskkill /f /im WOA_Charge_OTG_Switch.exe >nul 2>&1

if exist "%~dp0src\Install-RTL9210-BOT.ps1" (
    powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0src\Install-RTL9210-BOT.ps1" -InfPath "%~dp0bin\RTL9210BOT.inf" -Remove
)

powershell -NoProfile -Command ^
  "$svc = 'HKLM:\SYSTEM\CurrentControlSet\Services\G8OemPanel';" ^
  "if (Test-Path $svc) {" ^
  "  $orig = (Get-ItemProperty -Path $svc -Name 'OrigImagePath' -ErrorAction SilentlyContinue).OrigImagePath;" ^
  "  if ($orig) {" ^
  "    Set-ItemProperty -Path $svc -Name 'ImagePath' -Value $orig;" ^
  "    Remove-ItemProperty -Path $svc -Name 'OrigImagePath' -ErrorAction SilentlyContinue;" ^
  "  }" ^
  "}"
pnputil /restart-device "ACPI\OPLG0800\0" >nul 2>&1
del /f /q "%SystemRoot%\System32\drivers\G8OemPanel_Fixed.sys" >nul 2>&1

del /f /q "%USERPROFILE%\Desktop\WOA Chuyen Sac - OTG.lnk" >nul 2>&1
del /f /q "%USERPROFILE%\Desktop\Bat SAC PIN (USB Charge).lnk" >nul 2>&1
del /f /q "%USERPROFILE%\Desktop\Bat CONG CHUYEN DL (OTG).lnk" >nul 2>&1
del /f /q "%USERPROFILE%\Desktop\Do Sang 25% (Tiet Kiem Pin).lnk" >nul 2>&1
del /f /q "C:\Users\Public\Desktop\WOA Chuyen Sac - OTG.lnk" >nul 2>&1
del /f /q "C:\Users\Public\Desktop\Bat SAC PIN (USB Charge).lnk" >nul 2>&1
del /f /q "C:\Users\Public\Desktop\Bat CONG CHUYEN DL (OTG).lnk" >nul 2>&1
del /f /q "C:\Users\Public\Desktop\Do Sang 25% (Tiet Kiem Pin).lnk" >nul 2>&1
echo Uninstalled cleanly. Please reboot Windows to reload stock drivers.
pause
