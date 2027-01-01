@echo off
rem Last Dawn - create YOUR OWN release keystore (interactive).
rem This template contains NO password and generates nothing until YOU run it
rem and type your own passwords. Never commit the .keystore or its passwords.
rem ASCII only: cmd.exe on zh-CN Windows mis-decodes UTF-8 batch files.
setlocal
set "PROJECT_ROOT=%~dp0..\.."
set "KS_DIR=%PROJECT_ROOT%\Build\Android"
set "KS_FILE=%KS_DIR%\lastdawn-release.keystore"
set "KS_ALIAS=lastdawn"

if exist "%KS_FILE%" (
  echo [LastDawn] %KS_FILE% already exists. Refusing to overwrite a release key.
  echo Losing/replacing it means you can never update the same store listing.
  pause
  exit /b 1
)

rem keytool ships with the JDK that Turnkey installs (JDK 17 for UE 5.5).
where keytool >nul 2>nul
if %ERRORLEVEL% NEQ 0 (
  if defined JAVA_HOME if exist "%JAVA_HOME%\bin\keytool.exe" set "PATH=%JAVA_HOME%\bin;%PATH%"
)
where keytool >nul 2>nul
if %ERRORLEVEL% NEQ 0 (
  echo [LastDawn] keytool not found. Install the Android toolchain first
  echo ^(Turnkey / SetupAndroid.bat, see Docs\Packaging.md section 2^),
  echo then set JAVA_HOME to that JDK and re-run.
  pause
  exit /b 1
)

if not exist "%KS_DIR%" mkdir "%KS_DIR%"
echo [LastDawn] Creating %KS_FILE% with alias "%KS_ALIAS%".
echo You will be asked for a keystore password and your name/org details.
echo Use a strong password, store it in a password manager, and back up the
echo .keystore file OUTSIDE the project. It cannot be recovered if lost.
echo.
keytool -genkeypair -v -keystore "%KS_FILE%" -alias %KS_ALIAS% -keyalg RSA -keysize 2048 -validity 10000
if %ERRORLEVEL% NEQ 0 (
  echo [LastDawn] keytool failed. Nothing was configured.
  pause
  exit /b %ERRORLEVEL%
)
echo.
echo [LastDawn] Done. Now fill in Project Settings ^> Platforms ^> Android ^>
echo Distribution Signing:  Key Store = lastdawn-release.keystore
echo                        Key Alias = lastdawn
echo                        Key Store Password / Key Password = what you just typed
echo WARNING: UE stores those passwords in plain text in Config\DefaultEngine.ini.
echo Do not commit that file with passwords filled in to any shared repo.
echo Details: Docs\Packaging.md section 4.
pause
