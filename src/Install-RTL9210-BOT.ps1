param(
    [Parameter(Mandatory = $true)]
    [string] $InfPath,
    [switch] $Remove
)

$ErrorActionPreference = 'Stop'
$packageDir = 'C:\WOA-Tools\RTL9210BOT'
$publishedNameFile = 'C:\WOA-Tools\RTL9210BOT-published-name.txt'
$devicePattern = 'USB\VID_0BDA&PID_9210*'

function Remove-Rtl9210Instances {
    Get-PnpDevice -PresentOnly:$false -ErrorAction SilentlyContinue |
        Where-Object { $_.InstanceId -like $devicePattern } |
        ForEach-Object {
            & "$env:WINDIR\System32\pnputil.exe" /remove-device $_.InstanceId | Out-Host
            if ($LASTEXITCODE -ne 0) {
                throw "Failed to remove stale RTL9210 device instance: $($_.InstanceId)"
            }
        }
}

if ($Remove) {
    Remove-Rtl9210Instances
    if (Test-Path -LiteralPath $publishedNameFile) {
        $publishedName = (Get-Content -LiteralPath $publishedNameFile -Raw).Trim()
        if ($publishedName -match '^oem\d+\.inf$') {
            & "$env:WINDIR\System32\pnputil.exe" /delete-driver $publishedName /uninstall | Out-Host
        }
    }
    & "$env:WINDIR\System32\pnputil.exe" /scan-devices | Out-Host
    exit 0
}

if (-not (Test-Path -LiteralPath $InfPath)) {
    throw "RTL9210 BOT INF was not found: $InfPath"
}

New-Item -ItemType Directory -Path $packageDir -Force | Out-Null
$packageInf = Join-Path $packageDir 'RTL9210BOT.inf'
$catalog = Join-Path $packageDir 'RTL9210BOT.cat'
$certificateFile = Join-Path $packageDir 'RTL9210BOT.cer'
Copy-Item -LiteralPath $InfPath -Destination $packageInf -Force
Remove-Item -LiteralPath $catalog -Force -ErrorAction SilentlyContinue

$certificate = Get-ChildItem Cert:\LocalMachine\My |
    Where-Object {
        $_.Subject -eq 'CN=LG G8 RTL9210 BOT Test Driver' -and
        $_.HasPrivateKey -and
        $_.NotAfter -gt (Get-Date).AddMonths(1)
    } |
    Sort-Object NotAfter -Descending |
    Select-Object -First 1

if ($null -eq $certificate) {
    $certificate = New-SelfSignedCertificate `
        -Type CodeSigningCert `
        -Subject 'CN=LG G8 RTL9210 BOT Test Driver' `
        -CertStoreLocation 'Cert:\LocalMachine\My' `
        -HashAlgorithm SHA256 `
        -NotAfter (Get-Date).AddYears(3)
}

Export-Certificate -Cert $certificate -FilePath $certificateFile -Force | Out-Null
Import-Certificate -FilePath $certificateFile -CertStoreLocation 'Cert:\LocalMachine\Root' | Out-Null
Import-Certificate -FilePath $certificateFile -CertStoreLocation 'Cert:\LocalMachine\TrustedPublisher' | Out-Null

New-FileCatalog -Path $packageDir -CatalogFilePath $catalog -CatalogVersion 2.0 | Out-Null
$signature = Set-AuthenticodeSignature -FilePath $catalog -Certificate $certificate -HashAlgorithm SHA256
if ($signature.Status -ne 'Valid') {
    throw "Failed to sign RTL9210 BOT driver catalog: $($signature.StatusMessage)"
}

$output = & "$env:WINDIR\System32\pnputil.exe" /add-driver $packageInf /install 2>&1
$output | Out-Host
if ($LASTEXITCODE -ne 0 -and $LASTEXITCODE -ne 3010) {
    throw "RTL9210 BOT driver installation failed with exit code $LASTEXITCODE"
}

$publishedName = ($output | Select-String -Pattern 'Published Name:\s*(oem\d+\.inf)' | Select-Object -First 1).Matches.Groups[1].Value
if ($publishedName) {
    $publishedName | Set-Content -LiteralPath $publishedNameFile -Encoding ASCII
}

Remove-Rtl9210Instances
& "$env:WINDIR\System32\pnputil.exe" /scan-devices | Out-Host

Write-Host 'RTL9210 BOT compatibility driver installed. Keep the SSD connected and reboot Windows once.'
