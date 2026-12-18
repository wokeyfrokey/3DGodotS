@echo off
rem ==========================================================================
rem  3DGodotS - LOCAL OVERRIDE TEMPLATE (gitignored when saved as env.local.bat)
rem
rem  Copy this file to:  tools\3ds\env.local.bat
rem  Then edit the values below. setup.bat / build.bat / run.bat all call
rem  env.local.bat automatically if it exists, so you never have to hardcode
rem  paths into the shared scripts or dirty your git status.
rem ==========================================================================

rem --- devkitPro root (build.bat auto-detects if you leave this unset) ---
rem set "DEVKITPRO=C:\msys64\opt\devkitpro"
rem set "DEVKITPRO=C:\devkitPro"

rem --- Force a specific emulator executable (overrides Azahar auto-detect) ---
rem set "EMU_PATH=C:\Program Files\Azahar\azahar.exe"

rem --- Alternative name/location for the emulator ---
rem set "EMU_NAME=C:\Games\Lime3DS\lime3ds.exe"

rem --- Point SCons at a non-default devkitpro (build.bat passes this through) ---
rem set "SCONS_EXTRA=devkitpro=D:\devkitpro"

exit /b 0
