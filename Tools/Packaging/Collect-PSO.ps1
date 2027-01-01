<#
.SYNOPSIS
  Last Dawn PSO cache: turn recorded PSOs into the bundled cache for the next build.
  Run AFTER playing a Development build on the phone with PSO logging on
  (see Docs/Packaging.md section 6 for the full collect -> expand -> repackage loop).
  ASCII-only (PowerShell 5.1 / zh-CN).

.EXAMPLE
  # 1) pull recordings off the phone first, e.g.:
  #    adb pull /sdcard/Android/data/com.lastdawn.game/files/UnrealGame/LastDawn/LastDawn/Saved/CollectedPSOs .\PSO-Recordings
  #    (exact on-device path varies by UE version; search the phone for CollectedPSOs)
  powershell -ExecutionPolicy Bypass -File .\Collect-PSO.ps1 -RecordingsDir .\PSO-Recordings

.NOTES
  Inputs it needs, all from the SAME build you recorded on:
    *.rec.upipelinecache   recorded on device (Saved/CollectedPSOs)
    *.shk (or *.scl.csv)   stable shader keys written by that cook to
                           Saved/Cooked/Android_ASTC/LastDawn/Metadata/PipelineCaches
  Output: Build/Android/PipelineCaches/<name>.stablepc.csv (name must match the
  shader format, or the cache is silently ignored). Then repackage.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$RecordingsDir,
    [string]$EngineRoot = '',
    # Shader format suffix. Verify against the .shk file name your cook produced
    # (e.g. ShaderStableInfo-LastDawn-SF_VULKAN_ES31_ANDROID.shk). If your UE
    # build names it differently, pass that exact suffix here.
    [string]$ShaderFormat = 'SF_VULKAN_ES31_ANDROID'
)

$ErrorActionPreference = 'Stop'
$ScriptDir   = Split-Path -Parent $MyInvocation.MyCommand.Path
$ProjectRoot = (Resolve-Path (Join-Path $ScriptDir '..\..')).Path
$UProject    = Join-Path $ProjectRoot 'LastDawn.uproject'

if (-not (Test-Path $RecordingsDir)) { throw "RecordingsDir not found: $RecordingsDir" }
$recs = Get-ChildItem $RecordingsDir -Filter *.rec.upipelinecache -ErrorAction SilentlyContinue
if (-not $recs) { throw "No *.rec.upipelinecache in $RecordingsDir. Play the Dev build with PSO logging first (Docs/Packaging.md section 6)." }

# Stable keys from the cook that produced the recorded build.
$metaDir = Join-Path $ProjectRoot 'Saved\Cooked\Android_ASTC\LastDawn\Metadata\PipelineCaches'
$keys = @()
if (Test-Path $metaDir) {
    $keys = Get-ChildItem $metaDir -Include *.shk, *.scl.csv -Recurse -ErrorAction SilentlyContinue
}
if (-not $keys) {
    throw @"
No stable shader keys (*.shk / *.scl.csv) under $metaDir.
They are written by a cook with NeedsShaderStableKeys=true (already set in
Config\DefaultEngine.ini). Rebuild the Dev APK, record PSOs on THAT build,
then re-run this script without cleaning Saved\Cooked in between.
"@
}
Write-Host "[LastDawn] Recordings: $($recs.Count) file(s); stable-key files: $($keys.Count)"
foreach ($k in $keys) { Write-Host "  key: $($k.Name)" }
Write-Host "[LastDawn] Shader format suffix: $ShaderFormat (must match the key file names above)"

# Engine / editor-cmd
$engine = $null
foreach ($c in @($EngineRoot, $env:UE_ROOT, $env:UE_5_5_ROOT,
                  'C:\Program Files\Epic Games\UE_5.5', 'D:\Epic Games\UE_5.5')) {
    if ($c -and (Test-Path (Join-Path $c 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'))) { $engine = $c; break }
}
if (-not $engine) { throw 'UnrealEditor-Cmd.exe not found. Pass -EngineRoot or set UE_ROOT.' }
$editorCmd = Join-Path $engine 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'

# Stage inputs in one folder (the commandlet expands rec + keys together).
$work = Join-Path $ProjectRoot 'Saved\PSOCollect'
New-Item -ItemType Directory -Force -Path $work | Out-Null
Copy-Item $recs.FullName $work -Force
Copy-Item $keys.FullName $work -Force

$outName = "LastDawn_$ShaderFormat.stablepc.csv"
$outPath = Join-Path $work $outName
Write-Host "[LastDawn] Expanding PSO recordings -> $outName"
& $editorCmd $UProject -run=ShaderPipelineCacheTools expand `
    (Join-Path $work '*.rec.upipelinecache') `
    (Join-Path $work '*.shk') `
    $outPath
if ($LASTEXITCODE -ne 0 -or -not (Test-Path $outPath)) {
    throw "ShaderPipelineCacheTools failed ($LASTEXITCODE). If your cook wrote .scl.csv instead of .shk, expand manually with those files (Docs/Packaging.md section 6)."
}

$destDir = Join-Path $ProjectRoot 'Build\Android\PipelineCaches'
New-Item -ItemType Directory -Force -Path $destDir | Out-Null
Copy-Item $outPath (Join-Path $destDir $outName) -Force
Write-Host "[LastDawn] Bundled PSO cache written: Build\Android\PipelineCaches\$outName"
Write-Host '[LastDawn] Now repackage (Build-DevAPK.bat / Build-ShippingAAB.bat) so it ships in the build.'
Write-Host '[LastDawn] Re-collect after material/shader changes; a stale cache is ignored, not harmful.'
