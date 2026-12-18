@echo off
rem ==========================================================================
rem  3DGodotS - one-command .3dsx builder
rem  Usage: build.bat [extra scons args...]
rem  Output: bin\godot.3ds.template_release.arm32.elf.3dsx  (+ build_3ds.log)
rem ==========================================================================
setlocal enabledelayedexpansion
pushd "%~dp0..\.."

rem Local overrides (gitignored)
if exist "tools\3ds\env.local.bat" call "tools\3ds\env.local.bat"

rem ---------- Detect DEVKITPRO ----------
set "DKP="
if defined DEVKITPRO if exist "%DEVKITPRO%\devkitARM\bin\arm-none-eabi-gcc.exe" set "DKP=%DEVKITPRO%"
if not defined DKP if exist "C:\msys64\opt\devkitpro\devkitARM\bin\arm-none-eabi-gcc.exe" set "DKP=C:\msys64\opt\devkitpro"
if not defined DKP if exist "C:\devkitPro\devkitARM\bin\arm-none-eabi-gcc.exe" set "DKP=C:\devkitPro"
if not defined DKP (
    echo [ERROR] devkitPro not found. Run tools\3ds\setup.bat first,
    echo         or set DEVKITPRO in tools\3ds\env.local.bat.
    popd & exit /b 1
)

rem ---------- Ensure host tools resolve ----------
set "DEVKITPRO=!DKP!"
set "DEVKITARM=!DKP!\devkitARM"
set "PATH=!DKP!\tools\bin;!DKP!\devkitARM\bin;%APPDATA%\Python\Python314\Scripts;%PATH%"

where scons >nul 2>nul
if errorlevel 1 (
    echo [ERROR] scons not found in PATH. Run tools\3ds\setup.bat ^(or: python -m pip install --user scons^).
    popd & exit /b 1
)
where 3dsxtool >nul 2>nul || (
    echo [ERROR] 3dsxtool not reachable via !DKP!\tools\bin. Toolchain install is incomplete.
    popd & exit /b 1
)

echo [build] DEVKITPRO = !DKP!
echo [build] scons platform=3ds target=template_release %*
echo [build] live output below, tee'd to build_3ds.log ...
echo.

rem Live, unbuffered output streamed to console AND build_3ds.log.
rem (Avoids the PowerShell Select-Object -Last buffering trap.)
powershell -NoProfile -ExecutionPolicy Bypass -Command "$ErrorActionPreference='Continue'; scons platform=3ds target=template_release devkitpro='!DKP!' %* 2>&1 | Tee-Object -FilePath build_3ds.log; exit $LASTEXITCODE"
set "RC=!ERRORLEVEL!"

if not "!RC!"=="0" (
    echo.
    echo [FAILED] scons exited with code !RC! - see build_3ds.log
    popd & exit /b !RC!
)

set "OUT=bin\godot.3ds.template_release.arm32.elf.3dsx"
if exist "!OUT!" (
    for %%F in ("!OUT!") do (
        echo.
        echo [OK] Built: %%~fF
        echo [OK] Size : %%~zF bytes
    )
) else (
    echo.
    echo [WARN] scons succeeded but !OUT! is missing.
    popd & exit /b 1
)
echo Launch it with: tools\3ds\run.bat
popd & exit /b 0
