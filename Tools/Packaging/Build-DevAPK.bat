@echo off
rem Last Dawn - double-click Development APK build (installable on a real phone).
rem ASCII only: cmd.exe on zh-CN Windows mis-decodes UTF-8 batch files.
setlocal
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0Build-Android.ps1" -Configuration Development %*
set EXITCODE=%ERRORLEVEL%
echo.
if %EXITCODE% NEQ 0 (
  echo [LastDawn] BUILD FAILED, exit code %EXITCODE%. See Docs\Packaging.md troubleshooting.
) else (
  echo [LastDawn] BUILD OK. APK is under ..\..\Packaged\Android\ ^(newest folder^).
  echo Install:  adb install -r ^<the .apk^>   or re-run with -Install
)
pause
exit /b %EXITCODE%
