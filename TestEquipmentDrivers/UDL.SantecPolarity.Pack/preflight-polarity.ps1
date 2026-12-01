<#
.SYNOPSIS
  Monday on-site preflight for UDL.SantecPolarity x64 bin package.
#>
[CmdletBinding()]
param(
    [string]$BinDir = ""
)

$ErrorActionPreference = "Continue"
$PackRoot = $PSScriptRoot
$RepoRoot = Split-Path (Split-Path $PackRoot -Parent) -Parent
if (-not $BinDir) {
    $BinDir = Join-Path $RepoRoot "dist\UDL.SantecPolarity-x64\bin"
}

Write-Host "=== Polarity preflight ==="
Write-Host "BinDir: $BinDir"

$ok = $true
function Check([bool]$cond, [string]$msg) {
    if ($cond) { Write-Host "[OK] $msg" -ForegroundColor Green }
    else { Write-Host "[!!] $msg" -ForegroundColor Red; $script:ok = $false }
}

Check (Test-Path $BinDir) "bin directory exists"
$required = @(
    "UDL.SantecPolarity.dll",
    "UDL.SantecPolarity.Cli.dll",
    "PolarityTestApp.exe",
    "PolarityTestApp.exe.config",
    "Santec.Hardware.dll",
    "Santec.Core.dll",
    "TIS.Imaging.ICImagingControl35.dll",
    "OpenCvSharp.dll",
    "OpenCvSharpExtern.dll"
)
foreach ($r in $required) {
    Check (Test-Path (Join-Path $BinDir $r)) "present: $r"
}

# .NET 4.8 release key
$ndp = "HKLM:\SOFTWARE\Microsoft\NET Framework Setup\NDP\v4\Full"
$release = 0
if (Test-Path $ndp) { $release = (Get-ItemProperty $ndp).Release }
Check ($release -ge 528040) (".NET Framework 4.8 (Release=$release, need >=528040)")

# VC++ runtime rough check (x64)
$vc = Get-ChildItem "HKLM:\SOFTWARE\Microsoft\VisualStudio\14.0\VC\Runtimes\x64" -ErrorAction SilentlyContinue
if (-not $vc) {
    $vc = Get-ItemProperty "HKLM:\SOFTWARE\WOW6432Node\Microsoft\VisualStudio\14.0\VC\Runtimes\x64" -ErrorAction SilentlyContinue
}
Check ($null -ne $vc -or (Test-Path "$env:SystemRoot\System32\vcruntime140.dll")) "VC++ x64 runtime (vcruntime140 / VS14 Runtime key)"

Write-Host ""
Write-Host "Manual (cannot auto-verify):"
Write-Host "  - TIS / IC Imaging Control camera driver installed; Device Manager shows RD-SP"
Write-Host "  - RLM link: USB (leave IP empty) OR Ethernet (know IPv4)"
Write-Host "  - Bring known straight-through 12-fiber MPO for first smoke"
Write-Host "  - See docs/UDL.SantecPolarity-周一上机清单.md"

if ($ok) {
    Write-Host "`nPREFLIGHT PASS (file + .NET checks). Complete manual items on site." -ForegroundColor Green
    exit 0
} else {
    Write-Host "`nPREFLIGHT FAIL — fix [!!] items before Monday." -ForegroundColor Red
    exit 1
}
