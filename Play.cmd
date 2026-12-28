@echo off
rem Build the project and start it, on Windows. Set UE_ROOT if Unreal Engine 5.9 is not where Epic's launcher puts it.
cd /d "%~dp0"
if "%UE_ROOT%"=="" set "UE_ROOT=C:\Program Files\Epic Games\UE_5.9"
if not exist "%UE_ROOT%\Engine" (
  echo Unreal Engine 5.9 was not found at %UE_ROOT%. Set UE_ROOT to its folder.
  pause
  exit /b 1
)
powershell -NoProfile -ExecutionPolicy Bypass -File Tools\unreal.ps1 build || (pause & exit /b 1)
start "" "%UE_ROOT%\Engine\Binaries\Win64\UnrealEditor.exe" "%~dp0Impactor.uproject" -game -windowed -ResX=1600 -ResY=1000 -NoSplash
