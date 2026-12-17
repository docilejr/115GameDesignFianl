@echo off
setlocal
set "ROOT=%~dp0"
set "PROJECT=%ROOT%KeepWatching.uproject"
if not exist "%PROJECT%" (
    echo Extract all files into the folder containing KeepWatching.uproject.
    goto failed
)
set "UE=%UE424_ROOT%"
if not defined UE if exist "D:\unreal\UE_4.24\Engine\Build\BatchFiles\Build.bat" set "UE=D:\unreal\UE_4.24"
if not defined UE set "UE=%ProgramFiles%\Epic Games\UE_4.24"
if not exist "%UE%\Engine\Build\BatchFiles\Build.bat" (
    echo Set UE424_ROOT to your UE_4.24 folder.
    goto failed
)
echo Close Unreal Editor before building. The preview runs once per launch.
call "%UE%\Engine\Build\BatchFiles\Build.bat" KeepWatchingEditor Win64 Development -Project="%PROJECT%" -WaitMutex -NoHotReloadFromIDE -NoUBTMakefiles
if errorlevel 1 goto failed
powershell.exe -NoProfile -Command "$dll=Join-Path $env:ROOT 'Binaries\Win64\UE4Editor-KeepWatching.dll'; if (!(Test-Path -LiteralPath $dll)) {exit 1}; $data=[IO.File]::ReadAllBytes($dll); if (![Text.Encoding]::Unicode.GetString($data).Contains('KWPreviewGrab')) {exit 1}"
if errorlevel 1 (
    echo Preview code missing from DLL. Check that Source is next to KeepWatching.uproject.
    goto failed
)
start "" "%UE%\Engine\Binaries\Win64\UE4Editor.exe" "%PROJECT%" /Game/KeepWatchingGreybox/Maps/L_School_B -game -KWPreviewGrab -log
exit /b 0
:failed
pause
exit /b 1
