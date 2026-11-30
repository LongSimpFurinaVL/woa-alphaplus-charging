@echo off
setlocal
net session >nul 2>&1
if %errorlevel% neq 0 (
    powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
    exit /b
)

echo Stopping and removing LgeSmb5Charger driver & DSDT override...
sc.exe stop LgeSmb5Charger >nul 2>&1
sc.exe delete LgeSmb5Charger >nul 2>&1
del /f /q "%SystemRoot%\System32\drivers\LgeSmb5Charger.sys" >nul 2>&1
reg delete "HKLM\SYSTEM\CurrentControlSet\Services\ACPI\Parameters\DSDT\QCOMM_\SDM8150_\00000004" /f >nul 2>&1
del /f /q "C:\Users\Public\Desktop\WOA Chuyen Sac - OTG.lnk" >nul 2>&1
del /f /q "C:\Users\Public\Desktop\Bat SAC PIN (USB Charge).lnk" >nul 2>&1
del /f /q "C:\Users\Public\Desktop\Bat CONG CHUYEN DL (OTG).lnk" >nul 2>&1
del /f /q "C:\Users\Public\Desktop\Do Sang 25% (Tiet Kiem Pin).lnk" >nul 2>&1
echo Uninstalled cleanly.
pause
