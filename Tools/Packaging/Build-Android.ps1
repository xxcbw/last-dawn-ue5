<#
.SYNOPSIS
  Last Dawn (UE 5.5) one-click Android packaging.
  Development -> installable APK (universal APK from bundle, for adb / real-device test)
  Shipping    -> AAB for store upload (requires a release keystore, see Docs/Packaging.md)

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File .\Build-Android.ps1 -Configuration Development
  powershell -ExecutionPolicy Bypass -File .\Build-Android.ps1 -Configuration Shipping
  powershell -ExecutionPolicy Bypass -File .\Build-Android.ps1 -Configuration Development -Install

.NOTES
  ASCII-only on purpose: Windows PowerShell 5.1 on a zh-CN machine mis-decodes
  UTF-8-without-BOM scripts. Keep this file ASCII.
  This script does NOT create a keystore and never prints passwords.
  Prerequisite: UE 5.5 + Android toolchain installed via Turnkey / SetupAndroid.bat
  (see Docs/Packaging.md section 2). First run also compiles the C++ module.
#>
[CmdletBinding()]
param(
    [ValidateSet('Development', 'Shipping')]
    [string]$Configuration = 'Development',

    # Engine root, e.g. 'C:\Program Files\Epic Games\UE_5.5'. Auto-detected if omitted.
    [string]$EngineRoot = '',

    # Output root. Default: <Project>\Packaged\Android\<timestamp>-<Configuration>
    [string]$ArchiveDir = '',

    # Clean cooked data before cooking (slow, use after big asset/config changes).
    [switch]$CleanCook,

    # Incremental cook (fast iteration; do NOT use for a store build).
    [switch]$IterativeCook,

    # After a Development build, adb install -r the APK onto a connected device.
    [switch]$Install,

    # Shipping only: allow building without a release keystore (debug-signed AAB,
    # NOT uploadable to a store). Exists so the pipeline can be smoke-tested.
    [switch]$AllowDebugSigning
)

$ErrorActionPreference = 'Stop'

# ---------- locate project ----------
$ScriptDir   = Split-Path -Parent $MyInvocation.MyCommand.Path
$ProjectRoot = (Resolve-Path (Join-Path $ScriptDir '..\..')).Path
$UProject    = Join-Path $ProjectRoot 'LastDawn.uproject'
if (-not (Test-Path $UProject)) {
    throw "LastDawn.uproject not found at $UProject (script must stay in Tools\Packaging)."
}

# ---------- locate engine ----------
function Find-EngineRoot {
    param([string]$Explicit)
    $candidates = @()
    if ($Explicit) { $candidates += $Explicit }
    if ($env:UE_ROOT) { $candidates += $env:UE_ROOT }
    if ($env:UE_5_5_ROOT) { $candidates += $env:UE_5_5_ROOT }
    # Launcher installs register here:
    foreach ($ver in @('5.5', '5.6', '5.4')) {
        $reg = "HKLM:\SOFTWARE\EpicGames\Unreal Engine\$ver"
        if (Test-Path $reg) {
            $dir = (Get-ItemProperty $reg -ErrorAction SilentlyContinue).InstalledDirectory
            if ($dir) { $candidates += $dir }
        }
    }
    $candidates += @(
        'C:\Program Files\Epic Games\UE_5.5',
        'D:\Epic Games\UE_5.5',
        'E:\Epic Games\UE_5.5',
        'C:\UE_5.5',
        'D:\UE_5.5'
    )
    foreach ($c in $candidates) {
        if ($c -and (Test-Path (Join-Path $c 'Engine\Build\BatchFiles\RunUAT.bat'))) {
            return (Resolve-Path $c).Path
        }
    }
    return $null
}

$Engine = Find-EngineRoot -Explicit $EngineRoot
if (-not $Engine) {
    throw @"
Unreal Engine not found. Install UE 5.5 (with Android platform support) via the
Epic Games Launcher, then either set env var UE_ROOT to the engine folder or pass
-EngineRoot 'C:\Program Files\Epic Games\UE_5.5'. See Docs/Packaging.md.
"@
}
$RunUAT = Join-Path $Engine 'Engine\Build\BatchFiles\RunUAT.bat'
Write-Host "[LastDawn] Engine : $Engine"
Write-Host "[LastDawn] Project: $UProject"
Write-Host "[LastDawn] Config : $Configuration (Android, ASTC, arm64, Vulkan)"

# ---------- preflight: disk space ----------
$drive = Get-PSDrive -Name ([IO.Path]::GetPathRoot($ProjectRoot).TrimEnd(':\')) -ErrorAction SilentlyContinue
if ($drive -and $drive.Free -lt 60GB) {
    Write-Warning ("Only {0:N1} GB free on the project drive. UE cook/DDC can need 60-150 GB; build may fail midway." -f ($drive.Free / 1GB))
}

# ---------- preflight: signing (Shipping) ----------
# Read KeyStore= from DefaultEngine.ini without ever echoing passwords.
$EngineIni = Join-Path $ProjectRoot 'Config\DefaultEngine.ini'
$keyStore = ''
if (Test-Path $EngineIni) {
    foreach ($line in Get-Content $EngineIni) {
        if ($line -match '^\s*KeyStore\s*=\s*(.+?)\s*$') { $keyStore = $Matches[1] }
    }
}
if ($Configuration -eq 'Shipping') {
    if (-not $keyStore) {
        if (-not $AllowDebugSigning) {
            throw @"
No release keystore configured (KeyStore= is empty in Config\DefaultEngine.ini).
A Shipping AAB signed with the debug key cannot be uploaded to any store.
Create your own keystore and fill in the signing settings first:
  Tools\Packaging\Make-Keystore.bat   (interactive, you type the passwords)
  Docs\Packaging.md section 4         (where each value goes)
To smoke-test the pipeline anyway, re-run with -AllowDebugSigning.
"@
        }
        Write-Warning 'Building Shipping WITHOUT a release keystore (-AllowDebugSigning): output is debug-signed, do NOT upload it.'
    } else {
        # UE resolves a bare file name relative to <Project>\Build\Android
        $ksPath = $keyStore
        if (-not [IO.Path]::IsPathRooted($ksPath)) {
            $ksPath = Join-Path $ProjectRoot "Build\Android\$keyStore"
        }
        if (-not (Test-Path $ksPath)) {
            throw "KeyStore is set to '$keyStore' but the file was not found at $ksPath. Put the .keystore there (never commit it) or fix the setting. See Docs/Packaging.md section 4."
        }
        Write-Host "[LastDawn] Release keystore found (path not printed beyond this check)."
    }
}

# ---------- preflight: chunk / PAD config consistency ----------
# Single-package phase: bGenerateChunks=False + bPackageDataInsideApk=True.
# Chunked (Play Asset Delivery) phase: both flipped together, plus Primary
# Asset Labels assigning chunk IDs (Docs/Packaging.md section 5).
# The two mixed states are both wrong; catch them before a long cook:
#   chunks=False + insideApk=False -> package with missing game data (fatal)
#   chunks=True  + insideApk=True  -> chunks generated but data still in APK,
#                                     PAD delivery not actually in effect (warn)
$GameIni = Join-Path $ProjectRoot 'Config\DefaultGame.ini'
function Get-IniValue {
    param([string]$Path, [string]$Key)
    if (-not (Test-Path $Path)) { return $null }
    foreach ($line in Get-Content $Path) {
        if ($line -match "^\s*$Key\s*=\s*(\S+)\s*$") { return $Matches[1] }
    }
    return $null
}
$genChunks  = Get-IniValue $GameIni   'bGenerateChunks'
$insideApk  = Get-IniValue $EngineIni 'bPackageDataInsideApk'
if ($genChunks -eq 'False' -and $insideApk -eq 'False') {
    throw 'Bad packaging config: bGenerateChunks=False (DefaultGame.ini) but bPackageDataInsideApk=False (DefaultEngine.ini) would produce a package with missing game data. Flip both together when enabling chunking/PAD. See Docs/Packaging.md section 5.'
}
if ($genChunks -eq 'True' -and $insideApk -eq 'True') {
    Write-Warning 'bGenerateChunks=True but bPackageDataInsideApk=True: chunks will be generated yet game data stays inside the APK/AAB, so Play Asset Delivery is NOT in effect. See Docs/Packaging.md section 5.'
}
if ($genChunks -eq 'True' -and $insideApk -eq 'False') {
    Write-Host '[LastDawn] Chunked packaging mode (PAD): verify chunk IDs / Primary Asset Labels and local-testing delivery before upload.'
}

# ---------- archive dir ----------
if (-not $ArchiveDir) {
    $stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
    $ArchiveDir = Join-Path $ProjectRoot "Packaged\Android\$stamp-$Configuration"
}
New-Item -ItemType Directory -Force -Path $ArchiveDir | Out-Null
Write-Host "[LastDawn] Output : $ArchiveDir"

# ---------- BuildCookRun ----------
# -cookflavor=ASTC      : ASTC textures only (target device class supports ASTC;
#                         avoids ETC2/DXT multi-format bloat)
# -pak                  : pack content into .pak (required for PAD chunking later)
# -distribution         : Shipping/store semantics (implies for-distribution packaging)
# Bundle on/off lives in Config\DefaultEngine.ini (bEnableBundle=True +
# bEnableUniversalAPK=True), so Development yields an installable universal APK
# and Shipping yields the .aab from the same config. See Docs/Packaging.md.
$uatArgs = @(
    'BuildCookRun',
    "-project=$UProject",
    '-noP4',
    '-platform=Android',
    '-cookflavor=ASTC',
    "-clientconfig=$Configuration",
    '-build',
    '-cook',
    '-stage',
    '-pak',
    '-package',
    '-archive',
    "-archivedirectory=$ArchiveDir",
    '-unattended',
    '-utf8output'
)
if ($Configuration -eq 'Shipping') { $uatArgs += '-distribution' }
if ($CleanCook)     { $uatArgs += '-clean' }
if ($IterativeCook) {
    if ($Configuration -eq 'Shipping') { throw '-IterativeCook is not allowed for Shipping store builds.' }
    $uatArgs += '-iterativecooking'
}

Write-Host "[LastDawn] Running RunUAT BuildCookRun ... (first build: C++ compile + full cook, can take a long time)"
$sw = [Diagnostics.Stopwatch]::StartNew()
& $RunUAT @uatArgs
$exit = $LASTEXITCODE
$sw.Stop()
if ($exit -ne 0) {
    throw "RunUAT failed with exit code $exit after $([int]$sw.Elapsed.TotalMinutes) min. First 'Error:' line in the log above is the one to fix; full UAT logs: %AppData%\Unreal Engine\AutomationTool\Logs"
}

# ---------- report artifacts (facts only: what is actually on disk) ----------
Write-Host ("[LastDawn] BuildCookRun finished in {0:N1} min. Artifacts:" -f $sw.Elapsed.TotalMinutes)
$artifacts = Get-ChildItem -Path $ArchiveDir -Recurse -Include *.apk, *.aab -ErrorAction SilentlyContinue
if (-not $artifacts) {
    # UAT also leaves binaries under <Project>\Binaries\Android
    $artifacts = Get-ChildItem -Path (Join-Path $ProjectRoot 'Binaries\Android') -Include *.apk, *.aab -ErrorAction SilentlyContinue
}
if ($artifacts) {
    foreach ($a in $artifacts) {
        Write-Host ("  {0}  ({1:N1} MB)" -f $a.FullName, ($a.Length / 1MB))
    }
} else {
    Write-Warning 'No .apk/.aab found in the archive dir or Binaries\Android. Treat this build as FAILED until an artifact is located.'
    exit 2
}

# ---------- optional install ----------
if ($Install) {
    $apk = $artifacts | Where-Object { $_.Extension -eq '.apk' } | Select-Object -First 1
    if (-not $apk) { throw '-Install requested but no .apk was produced (AAB cannot be adb-installed directly).' }
    $adb = Get-Command adb -ErrorAction SilentlyContinue
    if (-not $adb) {
        # Turnkey installs platform-tools under the Android SDK; try the usual env vars.
        foreach ($root in @($env:ANDROID_HOME, $env:ANDROID_SDK_ROOT)) {
            if ($root -and (Test-Path (Join-Path $root 'platform-tools\adb.exe'))) {
                $adb = Join-Path $root 'platform-tools\adb.exe'; break
            }
        }
    }
    if (-not $adb) { throw 'adb not found on PATH or under ANDROID_HOME. Install platform-tools via Turnkey, or install the APK manually.' }
    Write-Host "[LastDawn] adb install -r $($apk.Name) (device must have USB debugging on)"
    & $adb install -r $apk.FullName
    if ($LASTEXITCODE -ne 0) { throw "adb install failed ($LASTEXITCODE). Check 'adb devices' and that the phone accepted the USB-debugging prompt." }
    Write-Host '[LastDawn] Installed. Launch it on the phone and test with real touch input (frame rate / heat).'
}
