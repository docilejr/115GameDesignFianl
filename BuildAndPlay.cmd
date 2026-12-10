@echo off
setlocal EnableExtensions
set "PROJECT=%~dp0KeepWatching.uproject"
set "ENGINE=%UE424_ROOT%"
if defined ENGINE goto check
for /f "tokens=2,*" %%A in ('reg query "HKLM\SOFTWARE\EpicGames\Unreal Engine\4.24" /v InstalledDirectory /reg:64 2^>nul') do if /i "%%A"=="REG_SZ" set "ENGINE=%%B"
if not defined ENGINE set "ENGINE=%ProgramFiles%\Epic Games\UE_4.24"
:check
if not exist "%ENGINE%\Engine\Build\BatchFiles\Build.bat" (
    echo Unreal Engine 4.24 was not found. Set UE424_ROOT to your UE_4.24 folder.
    goto failed
)
echo Building KeepWatchingEditor. Close other copies of this project first.
call "%ENGINE%\Engine\Build\BatchFiles\Build.bat" KeepWatchingEditor Win64 Development -Project="%PROJECT%" -WaitMutex -NoHotReloadFromIDE
if errorlevel 1 (
    echo Build failed. Check the compiler output above and your Visual Studio C++ toolchain.
    goto failed
)
start "" "%ENGINE%\Engine\Binaries\Win64\UE4Editor.exe" "%PROJECT%" /Game/KeepWatchingGreybox/Maps/L_School_B -game -log
exit /b %errorlevel%
:failed
pause
exit /b 1
