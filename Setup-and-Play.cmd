@echo off
setlocal
cd /d "%~dp0"

if not exist "OpenBattleBlitz.exe" (
    if exist "build\OpenBattleBlitz.exe" (
        set "APP=build\OpenBattleBlitz.exe"
    ) else (
        echo OpenBattleBlitz.exe was not found in this folder or build\.
        echo Download the Windows release zip or build with MinGW-w64: make win64
        pause
        exit /b 1
    )
) else (
    set "APP=OpenBattleBlitz.exe"
)

if not "%~1"=="" (
    start "" "%APP%" "%~1"
    exit /b 0
)

if exist "ttbattleblitz.zip" (
    start "" "%APP%" "ttbattleblitz.zip"
    exit /b 0
)

if exist "game.dcr" (
    start "" "%APP%" "."
    exit /b 0
)

echo.
echo OpenBattleBlitz — Bring-Your-Own-Assets Launcher
echo ------------------------------------------------
echo Place ttbattleblitz.zip (or game.dcr + char_*.cct + Dirapi.dll) next to
echo OpenBattleBlitz.exe, drag-and-drop it onto the window, or pick it now.
echo.
start "" "%APP%"
endlocal
