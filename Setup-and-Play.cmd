@echo off
setlocal
cd /d "%~dp0"
set "APP=%~dp0OpenBattleBlitz.exe"
if not exist "%APP%" set "APP=%~dp0build\OpenBattleBlitz.exe"
if not exist "%APP%" (
    echo OpenBattleBlitz.exe was not found. Extract the whole Windows package or run make win64.
    pause
    exit /b 1
)
if "%~1"=="" (
    start "" "%APP%" --setup
) else (
    start "" "%APP%" --setup "%~f1"
)
