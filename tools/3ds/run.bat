@echo off
rem ==========================================================================
rem  3DGodotS - emulator-agnostic launcher (prefers Azahar)
rem  Usage: run.bat [path\to\file.3dsx]
rem  Default target: bin\godot.3ds.template_release.arm32.elf.3dsx
rem  Override emulator with EMU_PATH / EMU_NAME in tools\3ds\env.local.bat
rem ==========================================================================
setlocal enabledelayedexpansion
pushd "%~dp0..\.."

if exist "tools\3ds\env.local.bat" call "tools\3ds\env.local.bat"

rem ---------- Resolve .3dsx ----------
set "TARGET=%~1"
if not defined TARGET set "TARGET=bin\godot.3ds.template_release.arm32.elf.3dsx"
if not exist "!TARGET!" (
    echo [ERROR] Not found: !TARGET!
    echo         Build it first: tools\3ds\build.bat
    popd & exit /b 1
)
echo [run] Target: "!TARGET!"

rem ---------- Locate an emulator ----------
set "EMU_EXE="

rem 0) Explicit override wins over everything.
if defined EMU_PATH if exist "%EMU_PATH%" set "EMU_EXE=%EMU_PATH%"

rem 1) Azahar (preferred default)
if not defined EMU_EXE if defined EMU_NAME if exist "%EMU_NAME%" set "EMU_EXE=%EMU_NAME%"
if not defined EMU_EXE where azahar >nul 2>nul && for /f "delims=" %%P in ('where azahar') do if not defined EMU_EXE set "EMU_EXE=%%P"
if not defined EMU_EXE if exist "C:\Program Files\Azahar\azahar.exe" set "EMU_EXE=C:\Program Files\Azahar\azahar.exe"
if not defined EMU_EXE if exist "%LOCALAPPDATA%\Azahar\azahar.exe" set "EMU_EXE=%LOCALAPPDATA%\Azahar\azahar.exe"
if not defined EMU_EXE if exist "%~dp0..\..\..\Azahar\azahar.exe" set "EMU_EXE=%~dp0..\..\..\Azahar\azahar.exe"

rem 2) Lime3DS
if not defined EMU_EXE where lime3ds >nul 2>nul && for /f "delims=" %%P in ('where lime3ds') do if not defined EMU_EXE set "EMU_EXE=%%P"
if not defined EMU_EXE if exist "C:\Program Files\Lime3DS\lime3ds.exe" set "EMU_EXE=C:\Program Files\Lime3DS\lime3ds.exe"

rem 3) Citra
if not defined EMU_EXE where citra-qt >nul 2>nul && for /f "delims=" %%P in ('where citra-qt') do if not defined EMU_EXE set "EMU_EXE=%%P"
if not defined EMU_EXE if exist "C:\Program Files\Citra\citra-qt.exe" set "EMU_EXE=C:\Program Files\Citra\citra-qt.exe"

rem ---------- Launch or guide ----------
if defined EMU_EXE (
    echo [run] Emulator: "!EMU_EXE!"
    echo [run] Launching... ^(black top screen + GDScript prints on bottom console = healthy Phase 0^)
    start "" "!EMU_EXE!" "%TARGET%"
    popd & exit /b 0
)

echo.
echo [INFO] No emulator found on this system. Options:
echo.
echo   Install Azahar ^(preferred^):
echo       winget install AzaharEmu.Azahar
echo   Or Lime3DS / Citra. Then set EMU_PATH in tools\3ds\env.local.bat if
echo   it is not on PATH or in a standard install folder.
echo.
echo   On real hardware, either:
echo     - copy the .3dsx to the SD card at  SD:\3ds\godot\godot.3dsx , or
echo     - stream it over Wi-Fi with 3dslink:
echo         3dslink "%TARGET%" ^<console-ip^>
echo       ^(run the emulator or a 3dslink receiver first; the engine prints
echo        GDScript output to that console^).
echo.
popd & exit /b 2
