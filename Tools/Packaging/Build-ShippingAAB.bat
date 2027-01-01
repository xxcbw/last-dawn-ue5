@echo off
rem Last Dawn - double-click Shipping AAB build (store upload).
rem Requires a release keystore; the script stops with instructions if none is set.
rem ASCII only: cmd.exe on zh-CN Windows mis-decodes UTF-8 batch files.
setlocal
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0Build-Android.ps1" -Configuration Shipping %*
set EXITCODE=%ERRORLEVEL%
echo.
if %EXITCODE% NEQ 0 (
  echo [LastDawn] BUILD FAILED, exit code %EXITCODE%. See Docs\Packaging.md sections 4 and 9.
) else (
  echo [LastDawn] BUILD OK. AAB is under ..\..\Packaged\Android\ ^(newest folder^).
  echo Bump StoreVersion in Config\DefaultEngine.ini before the NEXT upload.
)
pause
exit /b %EXITCODE%
