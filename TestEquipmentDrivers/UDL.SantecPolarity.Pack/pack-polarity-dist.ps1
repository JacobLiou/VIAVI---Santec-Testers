<#
.SYNOPSIS
  Build UDL.SantecPolarity (+ Cli + PolarityTestApp) and assemble ready-to-use dist for x64 and/or Win32 (x86).

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File .\pack-polarity-dist.ps1
  powershell -ExecutionPolicy Bypass -File .\pack-polarity-dist.ps1 -Configuration Release -Platform Both
  powershell -ExecutionPolicy Bypass -File .\pack-polarity-dist.ps1 -Platform x64 -SkipBuild
#>
[CmdletBinding()]
param(
    [ValidateSet("Debug", "Release")]
    [string]$Configuration = "Release",

    [ValidateSet("x64", "Win32", "Both")]
    [string]$Platform = "Both",

    [string]$MsBuild = "",

    [switch]$SkipBuild
)

$ErrorActionPreference = "Stop"
$PackRoot = $PSScriptRoot
$DriversRoot = Split-Path $PackRoot -Parent
$RepoRoot = Split-Path $DriversRoot -Parent

function Find-MSBuild {
    param([string]$Hint)
    if ($Hint -and (Test-Path $Hint)) { return $Hint }
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (Test-Path $vswhere) {
        $found = & $vswhere -latest -requires Microsoft.Component.MSBuild -find "MSBuild\**\Bin\MSBuild.exe" | Select-Object -First 1
        if ($found) { return $found }
    }
    foreach ($c in @(
        "${env:ProgramFiles}\Microsoft Visual Studio\2022\Professional\MSBuild\Current\Bin\MSBuild.exe",
        "${env:ProgramFiles}\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe",
        "${env:ProgramFiles}\Microsoft Visual Studio\2022\Enterprise\MSBuild\Current\Bin\MSBuild.exe"
    )) {
        if (Test-Path $c) { return $c }
    }
    throw "MSBuild.exe not found. Pass -MsBuild path."
}

function Copy-FileChecked {
    param([string]$Src, [string]$DstDir)
    if (-not (Test-Path $Src)) { throw "Missing required file: $Src" }
    New-Item -ItemType Directory -Force -Path $DstDir | Out-Null
    Copy-Item -Force $Src (Join-Path $DstDir (Split-Path $Src -Leaf))
}

function Get-ArchLabel {
    param([string]$Plat)
    if ($Plat -eq "Win32") { return "x86" }
    return "x64"
}

function Invoke-PackOnePlatform {
    param(
        [string]$Plat,
        [string]$Configuration,
        [string]$MsBuildPath,
        [bool]$DoBuild
    )

    $arch = Get-ArchLabel $Plat
    $platformTarget = if ($Plat -eq "Win32") { "x86" } else { "x64" }
    $vcRedistLabel = if ($Plat -eq "Win32") { "x86" } else { "x64" }

    $DistName = "UDL.SantecPolarity-$Plat"
    $DistRoot = Join-Path $RepoRoot "dist\$DistName"
    $BinDir = Join-Path $DistRoot "bin"
    $IncludeDir = Join-Path $DistRoot "include"
    $DocsDir = Join-Path $DistRoot "docs"

    Write-Host ""
    Write-Host "======== Pack $Plat ($Configuration) ========"
    Write-Host "==> Dist: $DistRoot"

    if ($DoBuild) {
        $cliProj = Join-Path $DriversRoot "UDL.SantecPolarity.Cli\UDL.SantecPolarity.Cli.vcxproj"
        $natProj = Join-Path $DriversRoot "UDL.SantecPolarity\UDL.SantecPolarity.vcxproj"
        $rlmProj = Join-Path $DriversRoot "UDL.SantecRLM\UDL.SantecRLM.vcxproj"
        $appProj = Join-Path $DriversRoot "PolarityTestApp\PolarityTestApp.vcxproj"
        Write-Host "==> MSBuild: $MsBuildPath"
        & $MsBuildPath $cliProj /p:Configuration=$Configuration /p:Platform=$Plat /m /v:minimal
        if ($LASTEXITCODE -ne 0) { throw "Cli build failed ($Plat): $LASTEXITCODE" }
        & $MsBuildPath $natProj /p:Configuration=$Configuration /p:Platform=$Plat /m /v:minimal
        if ($LASTEXITCODE -ne 0) { throw "Native polarity build failed ($Plat): $LASTEXITCODE" }
        & $MsBuildPath $rlmProj /p:Configuration=$Configuration /p:Platform=$Plat /m /v:minimal
        if ($LASTEXITCODE -ne 0) { throw "UDL.SantecRLM build failed ($Plat): $LASTEXITCODE" }
        & $MsBuildPath $appProj /p:Configuration=$Configuration /p:Platform=$Plat /m /v:minimal
        if ($LASTEXITCODE -ne 0) { throw "PolarityTestApp build failed ($Plat): $LASTEXITCODE" }
    }

    # VS default: x64 -> <proj>\x64\<Config>\ ; Win32 -> <proj>\<Config>\
    if ($Plat -eq "x64") {
        $nativeOut = Join-Path $DriversRoot "UDL.SantecPolarity\x64\$Configuration"
        $cliOut = Join-Path $DriversRoot "UDL.SantecPolarity.Cli\x64\$Configuration"
        $rlmOut = Join-Path $DriversRoot "UDL.SantecRLM\x64\$Configuration"
        $appOut = Join-Path $DriversRoot "PolarityTestApp\x64\$Configuration"
    } else {
        $nativeOut = Join-Path $DriversRoot "UDL.SantecPolarity\$Configuration"
        $cliOut = Join-Path $DriversRoot "UDL.SantecPolarity.Cli\$Configuration"
        $rlmOut = Join-Path $DriversRoot "UDL.SantecRLM\$Configuration"
        $appOut = Join-Path $DriversRoot "PolarityTestApp\$Configuration"
    }

    if (-not (Test-Path (Join-Path $nativeOut "UDL.SantecPolarity.dll"))) {
        throw "Native DLL not found under $nativeOut — build first or drop -SkipBuild"
    }
    if (-not (Test-Path (Join-Path $cliOut "UDL.SantecPolarity.Cli.dll"))) {
        throw "Cli DLL not found under $cliOut — build first or drop -SkipBuild"
    }
    if (-not (Test-Path (Join-Path $rlmOut "UDL.SantecRLM.dll"))) {
        throw "UDL.SantecRLM.dll not found under $rlmOut — build first or drop -SkipBuild"
    }
    if (-not (Test-Path (Join-Path $appOut "PolarityTestApp.exe"))) {
        throw "PolarityTestApp.exe not found under $appOut — build first or drop -SkipBuild"
    }

    $harnessProj = Join-Path $PackRoot "DepsHarness\DepsHarness.csproj"
    $harnessOut = Join-Path $PackRoot "DepsHarness\bin\$Configuration\$platformTarget"
    Write-Host "==> DepsHarness PlatformTarget=$platformTarget"
    dotnet restore $harnessProj | Out-Host
    dotnet build $harnessProj -c $Configuration -p:PlatformTarget=$platformTarget --no-restore | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "DepsHarness build failed ($platformTarget): $LASTEXITCODE" }

    # Prefer clean rebuild into a staging folder, then swap (avoids Explorer locks on docs/)
    $stageRoot = Join-Path $RepoRoot ("dist\.stage-UDL.SantecPolarity-$Plat")
    if (Test-Path $stageRoot) { Remove-Item -Recurse -Force $stageRoot -ErrorAction SilentlyContinue }
    $BinDir = Join-Path $stageRoot "bin"
    $IncludeDir = Join-Path $stageRoot "include"
    $DocsDir = Join-Path $stageRoot "docs"
    New-Item -ItemType Directory -Force -Path $BinDir, $IncludeDir, $DocsDir | Out-Null

    Copy-FileChecked (Join-Path $nativeOut "UDL.SantecPolarity.dll") $BinDir
    Copy-FileChecked (Join-Path $cliOut "UDL.SantecPolarity.Cli.dll") $BinDir
    Copy-FileChecked (Join-Path $rlmOut "UDL.SantecRLM.dll") $BinDir
    Copy-FileChecked (Join-Path $appOut "PolarityTestApp.exe") $BinDir
    if (Test-Path (Join-Path $nativeOut "UDL.SantecPolarity.pdb")) {
        Copy-Item -Force (Join-Path $nativeOut "UDL.SantecPolarity.pdb") $BinDir
    }
    if (Test-Path (Join-Path $cliOut "UDL.SantecPolarity.Cli.pdb")) {
        Copy-Item -Force (Join-Path $cliOut "UDL.SantecPolarity.Cli.pdb") $BinDir
    }
    if (Test-Path (Join-Path $rlmOut "UDL.SantecRLM.pdb")) {
        Copy-Item -Force (Join-Path $rlmOut "UDL.SantecRLM.pdb") $BinDir
    }
    if (Test-Path (Join-Path $appOut "PolarityTestApp.pdb")) {
        Copy-Item -Force (Join-Path $appOut "PolarityTestApp.pdb") $BinDir
    }

    $libs = Join-Path $DriversRoot "UDL.SantecPolarity.Cli\libs"
    if ($Plat -eq "x64") {
        Copy-FileChecked (Join-Path $libs "x64\Santec.Hardware.dll") $BinDir
    } else {
        Copy-FileChecked (Join-Path $libs "x86\Santec.Hardware.dll") $BinDir
    }
    Copy-FileChecked (Join-Path $libs "common\Santec.Core.dll") $BinDir
    if (Test-Path (Join-Path $libs "common\TIS.Imaging.ICImagingControl35.dll")) {
        Copy-Item -Force (Join-Path $libs "common\TIS.Imaging.ICImagingControl35.dll") $BinDir
    }

    Get-ChildItem $harnessOut -File | Where-Object {
        $_.Extension -match '^\.(dll|pdb)$' -and $_.Name -notmatch '^DepsHarness\.'
    } | ForEach-Object {
        Copy-Item -Force $_.FullName $BinDir
    }

    $opencvRid = if ($Plat -eq "Win32") { "win-x86" } else { "win-x64" }
    $opencvNative = Join-Path $env:USERPROFILE ".nuget\packages\opencvsharp4.runtime.win\4.6.0.20220608\runtimes\$opencvRid\native"
    if (Test-Path $opencvNative) {
        Get-ChildItem $opencvNative -File | ForEach-Object {
            Copy-Item -Force $_.FullName $BinDir
        }
    }

    if (Test-Path (Join-Path $cliOut "Ivi.Visa.dll")) {
        Copy-Item -Force (Join-Path $cliOut "Ivi.Visa.dll") $BinDir
    }

    Copy-FileChecked (Join-Path $DriversRoot "UDL.SantecPolarity\SPTypes.h") $IncludeDir
    Copy-FileChecked (Join-Path $DriversRoot "UDL.SantecPolarity\SPExports.h") $IncludeDir
    Copy-FileChecked (Join-Path $DriversRoot "UDL.SantecRLM\DriverExports.h") $IncludeDir
    Copy-FileChecked (Join-Path $DriversRoot "UDL.SantecRLM\DriverTypes.h") $IncludeDir

    $config = @"
<?xml version="1.0" encoding="utf-8"?>
<!-- Merge these redirects into YourHost.exe.config (same folder as host EXE). -->
<configuration>
  <runtime>
    <assemblyBinding xmlns="urn:schemas-microsoft-com:asm.v1">
      <dependentAssembly>
        <assemblyIdentity name="System.Text.Json" publicKeyToken="cc7b13ffcd2ddd51" culture="neutral" />
        <bindingRedirect oldVersion="0.0.0.0-10.0.0.0" newVersion="5.0.0.2" />
      </dependentAssembly>
      <dependentAssembly>
        <assemblyIdentity name="System.Runtime.CompilerServices.Unsafe" publicKeyToken="b03f5f7f11d50a3a" culture="neutral" />
        <bindingRedirect oldVersion="0.0.0.0-6.0.0.0" newVersion="6.0.0.0" />
      </dependentAssembly>
      <dependentAssembly>
        <assemblyIdentity name="System.Memory" publicKeyToken="cc7b13ffcd2ddd51" culture="neutral" />
        <bindingRedirect oldVersion="0.0.0.0-4.0.1.2" newVersion="4.0.1.2" />
      </dependentAssembly>
      <dependentAssembly>
        <assemblyIdentity name="System.Buffers" publicKeyToken="cc7b13ffcd2ddd51" culture="neutral" />
        <bindingRedirect oldVersion="0.0.0.0-4.0.3.0" newVersion="4.0.3.0" />
      </dependentAssembly>
      <dependentAssembly>
        <assemblyIdentity name="Zeroconf" publicKeyToken="dbbfcdb374507df0" culture="neutral" />
        <bindingRedirect oldVersion="0.0.0.0-3.7.16.0" newVersion="3.7.0.0" />
      </dependentAssembly>
      <dependentAssembly>
        <assemblyIdentity name="TIS.Imaging.ICImagingControl35" publicKeyToken="257805929e8b7928" culture="neutral" />
        <!-- Santec.Hardware 2.3.1 references 3.5.7.4039; keep redirect so older 3.5.6 probes still unify. -->
        <bindingRedirect oldVersion="0.0.0.0-3.5.7.4039" newVersion="3.5.7.4039" />
      </dependentAssembly>
    </assemblyBinding>
  </runtime>
</configuration>
"@
    Set-Content -Path (Join-Path $BinDir "Host.exe.config.sample") -Value $config -Encoding UTF8
    Copy-Item -Force (Join-Path $BinDir "Host.exe.config.sample") (Join-Path $BinDir "UDL.SantecPolarity.Cli.dll.config")
    # PolarityTestApp is the host EXE in this package — give it the same redirects
    Copy-Item -Force (Join-Path $BinDir "Host.exe.config.sample") (Join-Path $BinDir "PolarityTestApp.exe.config")

    foreach ($docName in @(
        "UDL.Santec-极性ILRL驱动封存索引.md",
        "UDL.SantecPolarity-API.md",
        "UDL.SantecRLM-API.md",
        "UDL.SantecPolarity-ILRL编排说明.md",
        "PolarityTestApp-基础使用说明书.md",
        "UDL.SantecPolarity-SDK交付说明.md",
        "UDL.SantecPolarity-周一上机清单.md",
        "UDL.SantecPolarity-现场工位分析.md"
    )) {
        $docSrc = Join-Path $RepoRoot "docs\$docName"
        if (Test-Path $docSrc) { Copy-Item -Force $docSrc $DocsDir }
    }

    $readme = @"
# UDL.SantecPolarity + RLM 部署验证包 ($Plat / $arch / $Configuration)

打开即用：将 ``bin`` 目录全部文件放在一起（勿拆散）。``PolarityTestApp.exe`` 编排**两个驱动**：
- ``UDL.SantecPolarity.dll`` — 极性 Mapping（``SP_*``）
- ``UDL.SantecRLM.dll`` — 光学参考 / IL/RL（``Driver*``，外部 SW1）

## 目录

| 路径 | 说明 |
|---|---|
| ``bin/PolarityTestApp.exe`` | 驱动验证工具（加载极性 + RLM） |
| ``bin/UDL.SantecPolarity.dll`` | 极性驱动 |
| ``bin/UDL.SantecRLM.dll`` | IL/RL / 参考驱动 |
| ``bin/PolarityTestApp.exe.config`` | bindingRedirect（勿删） |
| ``include/`` | ``SP*`` + ``DriverExports.h`` / ``DriverTypes.h`` |
| ``docs/`` | API 与编排说明 |

## 现场冒烟（USB）

1. 在 ``bin`` 目录启动 ``PolarityTestApp.exe``（工作目录必须是 ``bin``）。
2. 加载极性 DLL + RLM DLL（默认同目录文件名）。
3. **参考** → 光学归零（RLM + SW1）；失败看失败通道号。
4. **极性测试** → ``SP_RunMapping``（结束后自动 Close 释锁）。
5. **End A / End B** → RLM 测量（翻面仅提示）。
6. 关厂商 Cable Assembly，释放 Imaging Source 相机后再测。

互斥锁：``Global\UDL_SANTEC_RLM100_<serial>``（同一时刻仅一个驱动主控 RLM）。

## 必备运行环境

1. Windows 10/11（本包：**$Plat / $arch**）
2. **.NET Framework 4.8**
3. **VC++ 2015-2022 $vcRedistLabel 运行库**
4. RD-SP：TIS / IC Imaging Control
5. USB 仪器路径：NI-VISA（RLM USB）

## Host 集成

1. 极性：只 ``LoadLibrary(UDL.SantecPolarity.dll)``，勿直接加载 Cli/Hardware。
2. IL/RL：``LoadLibrary(UDL.SantecRLM.dll)``；USB 用 ``CreateDriverEx(..., commType=2)``。
3. ``bin`` 内 DLL 勿拆散；合并 ``Host.exe.config.sample`` 的 redirects。
4. 调用顺序见 ``docs/UDL.SantecPolarity-ILRL编排说明.md``。

## 打包信息

- 生成时间: $(Get-Date -Format "yyyy-MM-dd HH:mm:ss")
- Configuration: $Configuration
- Platform: $Plat ($arch)
- Santec.Hardware: 2.3.1.0（极性 Cli 钉死）
- 含 PolarityTestApp + UDL.SantecRLM
"@
    Set-Content -Path (Join-Path $stageRoot "README.md") -Value $readme -Encoding UTF8

    $files = Get-ChildItem $BinDir -File | Sort-Object Name
    $manifest = @("# bin manifest ($Plat)", "")
    foreach ($f in $files) {
        $hash = (Get-FileHash -Algorithm SHA256 $f.FullName).Hash
        $manifest += ("{0,-48} {1,12}  SHA256={2}" -f $f.Name, $f.Length, $hash)
    }
    Set-Content -Path (Join-Path $stageRoot "MANIFEST.txt") -Value ($manifest -join "`r`n") -Encoding UTF8

    $required = @(
        "UDL.SantecPolarity.dll",
        "UDL.SantecPolarity.Cli.dll",
        "UDL.SantecRLM.dll",
        "PolarityTestApp.exe",
        "PolarityTestApp.exe.config",
        "Santec.Hardware.dll",
        "Santec.Core.dll",
        "OpenCvSharp.dll",
        "OpenCvSharpExtern.dll",
        "Zeroconf.dll",
        "TIS.Imaging.ICImagingControl35.dll",
        "Nito.AsyncEx.Context.dll",
        "NGettext.dll",
        "System.Text.Json.dll"
    )
    $missing = @()
    foreach ($r in $required) {
        if (-not (Test-Path (Join-Path $BinDir $r))) { $missing += $r }
    }
    if ($missing.Count -gt 0) {
        throw ("Dist incomplete ($Plat), missing: " + ($missing -join ", "))
    }

    # Promote staging -> DistRoot (best-effort replace if locked)
    if (Test-Path $DistRoot) {
        $bak = "$DistRoot.bak"
        if (Test-Path $bak) { Remove-Item -Recurse -Force $bak -ErrorAction SilentlyContinue }
        try {
            Rename-Item -LiteralPath $DistRoot -NewName (Split-Path $bak -Leaf) -ErrorAction Stop
        } catch {
            Write-Warning "Could not rename old dist ($Plat); overlaying files instead. Close Explorer on dist if possible."
        }
    }
    if (-not (Test-Path $DistRoot)) {
        Move-Item -LiteralPath $stageRoot -Destination $DistRoot
    } else {
        Copy-Item -Recurse -Force (Join-Path $stageRoot "*") $DistRoot
        Remove-Item -Recurse -Force $stageRoot -ErrorAction SilentlyContinue
    }

    $zipPath = "$DistRoot.zip"
    if (Test-Path $zipPath) { Remove-Item -Force $zipPath }
    Compress-Archive -Path (Join-Path $DistRoot "*") -DestinationPath $zipPath -Force

    Write-Host "OK: dist ready -> $DistRoot"
    Write-Host ("bin files: {0}" -f $files.Count)
    Write-Host "OK: zip ready -> $zipPath ($((Get-Item $zipPath).Length) bytes)"

    return @{ DistRoot = $DistRoot; ZipPath = $zipPath; FileCount = $files.Count }
}

# ---- main ----
$platforms = @()
if ($Platform -eq "Both") {
    $platforms = @("x64", "Win32")
} else {
    $platforms = @($Platform)
}

$msb = $null
if (-not $SkipBuild) {
    $msb = Find-MSBuild -Hint $MsBuild
}

$results = @()
foreach ($p in $platforms) {
    $results += Invoke-PackOnePlatform -Plat $p -Configuration $Configuration -MsBuildPath $msb -DoBuild (-not $SkipBuild)
}

if ($platforms.Count -gt 1) {
    $bundleRoot = Join-Path $RepoRoot "dist\UDL.SantecPolarity-Both"
    if (Test-Path $bundleRoot) { Remove-Item -Recurse -Force $bundleRoot }
    New-Item -ItemType Directory -Force -Path $bundleRoot | Out-Null
    foreach ($p in $platforms) {
        $src = Join-Path $RepoRoot "dist\UDL.SantecPolarity-$p"
        Copy-Item -Recurse -Force $src (Join-Path $bundleRoot $p)
    }
    $bundleReadme = @"
# UDL.SantecPolarity 双平台包

| 子目录 | 平台 |
|---|---|
| ``x64/`` | 64-bit Host / PolarityTestApp |
| ``Win32/`` | 32-bit (x86) Host / PolarityTestApp |

每个子目录内结构相同：``bin``（含 ``PolarityTestApp.exe``）/ ``include`` / ``docs``。
位数必须与业务 Host 一致，勿混用。
"@
    Set-Content -Path (Join-Path $bundleRoot "README.md") -Value $bundleReadme -Encoding UTF8
    $bundleZip = "$bundleRoot.zip"
    if (Test-Path $bundleZip) { Remove-Item -Force $bundleZip }
    Compress-Archive -Path (Join-Path $bundleRoot "*") -DestinationPath $bundleZip -Force
    Write-Host ""
    Write-Host "OK: dual-platform bundle -> $bundleRoot"
    Write-Host "OK: dual-platform zip -> $bundleZip ($((Get-Item $bundleZip).Length) bytes)"
}

Write-Host ""
Write-Host "All done."
