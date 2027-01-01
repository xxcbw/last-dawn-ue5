<#
.SYNOPSIS
  Last Dawn packaging preflight: report what this machine has / lacks.
  Read-only. Never prints passwords. ASCII-only (PowerShell 5.1 / zh-CN).
.EXAMPLE
  powershell -ExecutionPolicy Bypass -File .\Check-Environment.ps1
#>
[CmdletBinding()]
param([string]$EngineRoot = '')

$ScriptDir   = Split-Path -Parent $MyInvocation.MyCommand.Path
$ProjectRoot = (Resolve-Path (Join-Path $ScriptDir '..\..')).Path

$script:MissCount = 0
$script:WarnCount = 0
function Report {
    # -WarnOnly: not required for a Development APK (release keystore, GPU,
    # connected phone). Reported as [WARN] and does not fail the exit code.
    param([string]$Name, [bool]$Ok, [string]$Detail, [switch]$WarnOnly)
    if ($Ok) { $mark = '[ OK ]' }
    elseif ($WarnOnly) { $mark = '[WARN]'; $script:WarnCount++ }
    else { $mark = '[MISS]'; $script:MissCount++ }
    Write-Host ("{0} {1,-28} {2}" -f $mark, $Name, $Detail)
}

Write-Host '=== Last Dawn packaging environment check ==='
Write-Host "Project: $ProjectRoot"

# OS / RAM / disk
$os = Get-CimInstance Win32_OperatingSystem -ErrorAction SilentlyContinue
if ($os) {
    $ramGB = [math]::Round($os.TotalVisibleMemorySize / 1MB, 0)
    Report 'Windows' $true "$($os.Caption) build $($os.BuildNumber)"
    Report 'RAM' ($ramGB -ge 32) "$ramGB GB (UE 5.5 editor+cook wants >=32 GB, 64 GB comfortable; 16 GB will swap)"
}
$drive = Get-PSDrive -Name ([IO.Path]::GetPathRoot($ProjectRoot).TrimEnd(':\')) -ErrorAction SilentlyContinue
if ($drive) {
    Report 'Free disk (project)' ($drive.Free -ge 100GB) ("{0:N0} GB free (engine+DDC+cook: budget 200 GB+, 100 GB bare minimum)" -f ($drive.Free / 1GB))
}
$gpu = Get-CimInstance Win32_VideoController -ErrorAction SilentlyContinue | Select-Object -First 1
if ($gpu) {
    Report 'GPU' ($gpu.Name -notmatch 'Basic Display|Microsoft') -WarnOnly "$($gpu.Name) (no discrete GPU = editor viewport/bake suffer; Android cook itself is mostly CPU)"
}

# Engine
$engine = $null
$candidates = @($EngineRoot, $env:UE_ROOT, $env:UE_5_5_ROOT,
    'C:\Program Files\Epic Games\UE_5.5', 'D:\Epic Games\UE_5.5', 'E:\Epic Games\UE_5.5')
foreach ($ver in @('5.5', '5.6', '5.4')) {
    $reg = "HKLM:\SOFTWARE\EpicGames\Unreal Engine\$ver"
    if (Test-Path $reg) {
        $dir = (Get-ItemProperty $reg -ErrorAction SilentlyContinue).InstalledDirectory
        if ($dir) { $candidates += $dir }
    }
}
foreach ($c in $candidates) {
    if ($c -and (Test-Path (Join-Path $c 'Engine\Build\BatchFiles\RunUAT.bat'))) { $engine = $c; break }
}
Report 'Unreal Engine (RunUAT)' ([bool]$engine) $(if ($engine) { $engine } else { 'not found - install UE 5.5 via Epic Launcher, tick Android support' })
if ($engine) {
    $setupAndroid = Join-Path $engine 'Engine\Extras\Android\SetupAndroid.bat'
    Report 'SetupAndroid.bat' (Test-Path $setupAndroid) $setupAndroid
    $buildVer = Join-Path $engine 'Engine\Build\Build.version'
    if (Test-Path $buildVer) {
        $bv = Get-Content $buildVer -Raw
        $is55 = ($bv -match '"MajorVersion"\s*:\s*5') -and ($bv -match '"MinorVersion"\s*:\s*5')
        Report 'Engine version 5.5' $is55 $(if ($is55) { 'UE 5.5 (project target)' } else { 'not 5.5 - project targets 5.5; other 5.x may need API fixes, re-verify Android toolchain versions' })
    }
    $androidPlatform = Join-Path $engine 'Engine\Binaries\Android'
    Report 'Android platform files' (Test-Path $androidPlatform) $(if (Test-Path $androidPlatform) { 'present' } else { 'missing - Launcher > UE 5.5 > Options > Android' })
}

# Visual Studio 2022 (UE 5.5 wants 17.10+, MSVC 14.38+, Win11 SDK 22621)
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (Test-Path $vswhere) {
    $vs = & $vswhere -latest -products * -property installationVersion 2>$null
    Report 'Visual Studio' ([bool]$vs) $(if ($vs) { "version $vs (need 2022 17.10+)" } else { 'vswhere found no VS install' })
    if ($vs) {
        $gameWorkload = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Workload.NativeGame -property installationPath 2>$null
        Report 'VS C++ game workload' ([bool]$gameWorkload) $(if ($gameWorkload) { 'Game development with C++ present' } else { 'missing - VS Installer > Modify > Game development with C++ (MSVC 14.38+)' })
        $winSdk = Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10\Include\10.0.22621.0'
        Report 'Windows 11 SDK 22621' (Test-Path $winSdk) $(if (Test-Path $winSdk) { 'present' } else { 'missing - add via VS Installer individual components (UE 5.5 requirement)' })
    }
} else {
    Report 'Visual Studio' $false 'not found - install VS 2022, workload: Game development with C++'
}

# JDK / Android SDK / NDK (Turnkey sets these env vars)
Report 'JAVA_HOME' ([bool]$env:JAVA_HOME) $(if ($env:JAVA_HOME) { "$env:JAVA_HOME (UE 5.5 expects JDK 17)" } else { 'unset - run Turnkey / SetupAndroid.bat' })
if ($env:JAVA_HOME -and (Test-Path (Join-Path $env:JAVA_HOME 'bin\java.exe'))) {
    $jv = (& (Join-Path $env:JAVA_HOME 'bin\java.exe') -version 2>&1 | Select-Object -First 1)
    Report 'java -version' ($jv -match '17\.') "$jv"
}
$sdkRoot = if ($env:ANDROID_HOME) { $env:ANDROID_HOME } else { $env:ANDROID_SDK_ROOT }
Report 'ANDROID_HOME' ([bool]$sdkRoot) $(if ($sdkRoot) { $sdkRoot } else { 'unset - run Turnkey / SetupAndroid.bat' })
if ($sdkRoot) {
    foreach ($sub in @('platform-tools\adb.exe', 'platforms\android-34', 'build-tools\34.0.0')) {
        Report "SDK $sub" (Test-Path (Join-Path $sdkRoot $sub)) $(if (Test-Path (Join-Path $sdkRoot $sub)) { 'present' } else { 'missing (UE 5.5: SDK 34, build-tools 34.0.0 - not 35.x)' })
    }
}
Report 'NDKROOT' ([bool]$env:NDKROOT) $(if ($env:NDKROOT) { $env:NDKROOT } else { 'unset - run Turnkey / SetupAndroid.bat' })
if ($env:NDKROOT) {
    $ndkProps = Join-Path $env:NDKROOT 'source.properties'
    $ndkRev = ''
    if (Test-Path $ndkProps) {
        foreach ($line in Get-Content $ndkProps) {
            if ($line -match '^Pkg\.Revision\s*=\s*(.+)$') { $ndkRev = $Matches[1].Trim() }
        }
    }
    Report 'NDK revision (r25 line)' ($ndkRev -match '^25\.') $(if ($ndkRev) { "Pkg.Revision=$ndkRev (UE 5.5 Turnkey: r25b line; do not hand-swap)" } else { 'source.properties not readable - NDK install may be incomplete, re-run Turnkey' })
}

# Project config sanity (values only, never passwords)
$ini = Join-Path $ProjectRoot 'Config\DefaultEngine.ini'
if (Test-Path $ini) {
    $text = Get-Content $ini -Raw
    foreach ($pair in @(
        @('PackageName', 'PackageName=com.lastdawn.game'),
        @('arm64 only', 'bBuildForArm64=True'),
        @('Vulkan', 'bSupportsVulkan=True'),
        @('Vulkan default', 'bDetectVulkanByDefault=True'),
        @('Landscape', 'Orientation=Landscape'),
        @('No x86_64', 'bBuildForX8664=False'),
        @('Bundle (AAB)', 'bEnableBundle=True'),
        @('Universal APK', 'bEnableUniversalAPK=True'),
        @('PSO stable keys', 'NeedsShaderStableKeys=true'),
        @('Mobile Forward', 'r.Mobile.ShadingPath=0'),
        @('PSO precaching', 'r.PSOPrecaching=1'),
        @('Bundled PSO cache', 'r.ShaderPipelineCache.Enabled=1'),
        @('Texture pool 768MB', 'r.Streaming.PoolSize=768'),
        @('Default map L_Main', 'GameDefaultMap=/Game/Maps/L_Main.L_Main')
    )) {
        Report "Config: $($pair[0])" ($text -match [regex]::Escape($pair[1])) $pair[1]
    }
    $ksSet = $text -match '(?m)^\s*KeyStore\s*=\s*\S+'
    Report 'Config: release keystore' $ksSet -WarnOnly $(if ($ksSet) { 'KeyStore= is set (value not printed)' } else { 'empty - Dev APK fine, Shipping AAB will stop (see Make-Keystore.bat)' })
    # Chunk/PAD switch pair must flip together (Docs/Packaging.md section 5)
    $gameIni = Join-Path $ProjectRoot 'Config\DefaultGame.ini'
    if (Test-Path $gameIni) {
        $gtext = Get-Content $gameIni -Raw
        $genChunks = $gtext -match '(?m)^\s*bGenerateChunks\s*=\s*True'
        $insideApk = $text  -match '(?m)^\s*bPackageDataInsideApk\s*=\s*True'
        # valid: single-package (F+T) or chunked (T+F); broken: F+F (missing data)
        $pairOk = $genChunks -or $insideApk
        Report 'Config: chunk switch pair' $pairOk "bGenerateChunks=$genChunks bPackageDataInsideApk=$insideApk (F+T=single package, T+F=PAD chunked, F+F=missing data)"
        if ($genChunks -and $insideApk) {
            Write-Host '[WARN] Chunks on but data inside APK: PAD delivery not in effect (see Docs/Packaging.md section 5).'
        }
    }
    # Device profiles: three quality tiers present with expected shadow sizes
    $dpIni = Join-Path $ProjectRoot 'Config\DefaultDeviceProfiles.ini'
    if (Test-Path $dpIni) {
        $dp = Get-Content $dpIni -Raw
        Report 'Config: device profiles' (($dp -match 'Android_Low') -and ($dp -match 'Android_Mid') -and ($dp -match 'Android_High')) 'Android_Low/Mid/High present (Low=Smooth, Mid/High=Balanced default, Extreme manual only)'
        Report 'Config: tier shadows' (($dp -match 'r\.Shadow\.MaxResolution=1024') -and ($dp -match 'r\.Shadow\.MaxResolution=2048') -and ($dp -match 'r\.Shadow\.MaxResolution=4096')) 'Smooth 1024 / Balanced 2048 / Extreme 4096'
    } else {
        Report 'Config: device profiles' $false 'Config\DefaultDeviceProfiles.ini missing'
    }
    if ($text -match '(?m)^\s*KeyStorePassword\s*=\s*\S+') {
        Write-Host '[WARN] KeyStorePassword is filled in DefaultEngine.ini (UE stores it in plain text). Do not commit/share that file as-is.'
    }
}

# adb device
$adb = Get-Command adb -ErrorAction SilentlyContinue
if (-not $adb -and $sdkRoot -and (Test-Path (Join-Path $sdkRoot 'platform-tools\adb.exe'))) {
    $adb = Join-Path $sdkRoot 'platform-tools\adb.exe'
}
if ($adb) {
    $devices = (& $adb devices 2>$null | Select-Object -Skip 1 | Where-Object { $_ -match '\S' })
    Report 'adb device' ([bool]$devices) -WarnOnly $(if ($devices) { ($devices -join '; ') } else { 'none - connect phone, enable USB debugging, accept the prompt' })
} else {
    Report 'adb' $false 'not found'
}

Write-Host ''
Write-Host ("Summary: {0} [MISS], {1} [WARN] (warn = not needed for a Dev APK)." -f $script:MissCount, $script:WarnCount)
if ($script:MissCount -gt 0) {
    Write-Host 'Fix every [MISS] top-down, then re-run this check. Full steps: Docs\Packaging.md'
    exit 1
}
Write-Host 'No [MISS]: ready to try Build-DevAPK.bat (first run compiles C++ + cooks, slow).'
Write-Host 'Operator checklist + acceptance criteria: Docs\BuildHandoff.md'
exit 0
