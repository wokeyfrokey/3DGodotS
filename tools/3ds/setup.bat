@echo off
rem ==========================================================================
rem  3DGodotS - Windows dev environment setup / onboarding (idempotent)
rem  Usage:   setup.bat          full check + offer installs
rem           setup.bat /check   verification only, no installs/prompts
rem ==========================================================================
setlocal enabledelayedexpansion
set "CHECKONLY="
if /i "%~1"=="/check" set "CHECKONLY=1"

set "PASS=0"
set "FAIL=0"
set "DEVKITPRO_FOUND="
set "DEVKITPRO_BASH="

echo.
echo ==================== 3DGodotS environment setup ====================
echo.

rem ---------- 1. Detect DEVKITPRO ----------
echo [1/6] Detecting devkitPro...
if defined DEVKITPRO (
    if exist "%DEVKITPRO%\devkitARM\bin\arm-none-eabi-gcc.exe" set "DEVKITPRO_FOUND=%DEVKITPRO%"
)
if not defined DEVKITPRO_FOUND if exist "C:\devkitPro\devkitARM\bin\arm-none-eabi-gcc.exe" set "DEVKITPRO_FOUND=C:\devkitPro"
if not defined DEVKITPRO_FOUND if exist "C:\msys64\opt\devkitpro\devkitARM\bin\arm-none-eabi-gcc.exe" set "DEVKITPRO_FOUND=C:\msys64\opt\devkitpro"
if not defined DEVKITPRO_FOUND if exist "%USERPROFILE%\devkitPro\devkitARM\bin\arm-none-eabi-gcc.exe" set "DEVKITPRO_FOUND=%USERPROFILE%\devkitPro"

if defined DEVKITPRO_FOUND (
    set "DEVKITPRO=%DEVKITPRO_FOUND%"
    echo       [OK] devkitPro found at: !DEVKITPRO!
    set /a PASS+=1
) else (
    echo       [MISSING] devkitPro not found.
    echo.
    echo       Install it first - devkitPro is NOT available on winget or Chocolatey.
    echo         1. Download the official installer from:
    echo            https://devkitpro.org/wiki/Getting_Started
    echo            ^(https://github.com/devkitPro/installer/releases^)
    echo         2. Install to the default C:\devkitPro with the "3DS" platform selected,
    echo            or attach the devkitPro repos to an existing MSYS2:
    echo            https://devkitpro.org/wiki/devkitPro_pacman
    echo         3. Re-run this script.
    echo.
    echo       Skipping package install; continuing with remaining checks.
    set /a FAIL+=1
)

rem ---------- 2. Python ----------
echo [2/6] Checking Python...
python --version >nul 2>nul
if errorlevel 1 (
    echo       [MISSING] python not found in PATH. Install Python 3 from python.org.
    set /a FAIL+=1
) else (
    for /f "delims=" %%V in ('python --version 2^>^&1') do echo       [OK] %%V
    set /a PASS+=1
)

rem ---------- 3. SCons ----------
echo [3/6] Checking SCons...
set "SCONS_OK="
where scons >nul 2>nul && set "SCONS_OK=1"
if not defined SCONS_OK python -m SCons --version >nul 2>nul && set "SCONS_OK=moduleonly"
if defined SCONS_OK (
    echo       [OK] scons available
    set /a PASS+=1
) else (
    if defined CHECKONLY (
        echo       [MISSING] scons not found. Run: python -m pip install scons
        set /a FAIL+=1
    ) else (
        choice /c YN /m "       scons is missing. Install it now with pip [Y/N]?"
        if errorlevel 2 (
            echo       [SKIP] Install later with: python -m pip install scons
            set /a FAIL+=1
        ) else (
            python -m pip install --user scons
            echo       [OK] scons installed ^(user site-packages^)
            set /a PASS+=1
        )
    )
)

rem ---------- 4. devkitPro packages ----------
echo [4/6] Installing devkitARM + 3DS libraries/portlibs...
if not defined DEVKITPRO_FOUND (
    echo       [SKIP] No devkitPro installation to manage.
) else if defined CHECKONLY (
    echo       [SKIP] /check mode - packages not touched.
) else (
    set "PACMAN_DONE="
    where dkp-pacman >nul 2>nul
    if not errorlevel 1 (
        set "PACMAN_DONE=1"
        dkp-pacman -Sy
        dkp-pacman -S --noconfirm --needed devkitARM 3ds-dev 3ds-freetype 3ds-bzip2 3ds-libpng 3ds-zlib
    )
    if not defined PACMAN_DONE if exist "C:\msys64\usr\bin\bash.exe" (
        set "PACMAN_DONE=1"
        echo       Using MSYS2 pacman ^(C:\msys64^)...
        "C:\msys64\usr\bin\bash.exe" -lc "pacman -Sy && pacman -S --noconfirm --needed devkitARM 3ds-dev 3ds-freetype 3ds-bzip2 3ds-libpng 3ds-zlib"
    )
    if not defined PACMAN_DONE if exist "!DEVKITPRO!\msys2\usr\bin\bash.exe" (
        set "PACMAN_DONE=1"
        "!DEVKITPRO!\msys2\usr\bin\bash.exe" -lc "pacman -Sy && pacman -S --noconfirm --needed devkitARM 3ds-dev 3ds-freetype 3ds-bzip2 3ds-libpng 3ds-zlib"
    )
    if not defined PACMAN_DONE (
        echo       [WARN] No pacman entry point found ^(dkp-pacman / msys2 bash^).
        echo              Install manually: pacman -S devkitARM 3ds-dev
        echo              ^(3ds-dev group = libctru, citro2d, citro3d, picasso, tex3ds, 3dstools^)
        set /a FAIL+=1
    ) else (
        echo       [OK] Package step finished.
        set /a PASS+=1
    )
)

rem ---------- 5. Host tools ----------
echo [5/6] Verifying 3dsxtool and picasso...
set "TOOLS_BIN="
if defined DEVKITPRO_FOUND if exist "!DEVKITPRO!\tools\bin\3dsxtool.exe" set "TOOLS_BIN=!DEVKITPRO!\tools\bin"
if not defined TOOLS_BIN where 3dsxtool >nul 2>nul && set "TOOLS_BIN=PATH"
if defined TOOLS_BIN (
    echo       [OK] 3dsxtool reachable via: !TOOLS_BIN!
    set /a PASS+=1
) else (
    echo       [MISSING] 3dsxtool not found in %DEVKITPRO%\tools\bin nor PATH.
    echo              Add %DEVKITPRO%\tools\bin to your PATH environment variable.
    set /a FAIL+=1
)
if defined TOOLS_BIN (
    where picasso >nul 2>nul
    if errorlevel 1 if not exist "!DEVKITPRO!\tools\bin\picasso.exe" (
        echo       [MISSING] picasso not found. Install the 'picasso' portlib package.
        set /a FAIL+=1
    ) else (
        echo       [OK] picasso reachable
        set /a PASS+=1
    )
)

rem ---------- 6. Emulator ----------
echo [6/6] Checking for a 3DS emulator ^(Azahar preferred^)...
set "EMU="
where azahar >nul 2>nul && set "EMU=azahar ^(PATH^)"
if not defined EMU if exist "C:\Program Files\Azahar\azahar.exe" set "EMU=C:\Program Files\Azahar\azahar.exe"
if not defined EMU if exist "%LOCALAPPDATA%\Azahar\azahar.exe" set "EMU=%LOCALAPPDATA%\Azahar\azahar.exe"
if not defined EMU if exist "C:\Program Files\Lime3DS\lime3ds.exe" set "EMU=C:\Program Files\Lime3DS\lime3ds.exe"
if not defined EMU if exist "C:\Program Files\Citra\citra-qt.exe" set "EMU=C:\Program Files\Citra\citra-qt.exe"
if defined EMU (
    echo       [OK] Emulator found: !EMU!
    set /a PASS+=1
) else (
    echo       [INFO] No emulator found. Preferred: Azahar
    echo              winget install AzaharEmu.Azahar
    echo              ^(Lime3DS / Citra also work; on hardware use 3dslink or SD card.^)
)

rem ---------- Summary ----------
echo.
echo ==================== Result: !PASS! pass / !FAIL! fail ====================
if !FAIL! GTR 0 (
    echo Fix the [MISSING]/[WARN] items above, then re-run setup.bat.
    echo Tip: copy tools\3ds\env.example.bat to tools\3ds\env.local.bat to pin
    echo      custom DEVKITPRO / EMU_PATH values without dirtying git.
    exit /b 1
)
echo All critical checks passed. Next: tools\3ds\build.bat
exit /b 0
