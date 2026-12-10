$ErrorActionPreference = 'Stop'
function Resolve-Engine([string]$path) {
    if (!$path) { return }
    $dir = Get-Item -LiteralPath $path -ErrorAction SilentlyContinue
    while ($dir) {
        $build = Join-Path $dir.FullName 'Engine\Build\BatchFiles\Build.bat'
        if (Test-Path -LiteralPath $build) {
            $version = Get-Content -Raw -LiteralPath (Join-Path $dir.FullName 'Engine\Build\Build.version') | ConvertFrom-Json
            if ($version.MajorVersion -eq 4 -and $version.MinorVersion -eq 24) { return $dir.FullName }
            return
        }
        $dir = $dir.Parent
    }
}
try {
    $paths = @($env:UE424_ROOT, 'D:\unreal\UE_4.24')
    $reg = Get-ItemProperty 'HKLM:\SOFTWARE\EpicGames\Unreal Engine\4.24' -ErrorAction SilentlyContinue
    $paths += $reg.InstalledDirectory
    $custom = Get-Item 'HKCU:\Software\Epic Games\Unreal Engine\Builds' -ErrorAction SilentlyContinue
    if ($custom) { $paths += @($custom.GetValueNames() | ForEach-Object { $custom.GetValue($_) }) }
    $manifest = Join-Path $env:ProgramData 'Epic\UnrealEngineLauncher\LauncherInstalled.dat'
    if (Test-Path -LiteralPath $manifest) {
        $installs = (Get-Content -LiteralPath $manifest -Raw | ConvertFrom-Json).InstallationList
        $paths += @($installs | Where-Object AppName -eq 'UE_4.24' | ForEach-Object { $_.InstallLocation })
    }
    foreach ($disk in Get-PSDrive -PSProvider FileSystem) {
        foreach ($suffix in @('Program Files\Epic Games\UE_4.24','Epic Games\UE_4.24','UE_4.24')) {
            $paths += Join-Path $disk.Root $suffix
        }
    }
    $engine = $null
    foreach ($path in $paths) {
        $engine = Resolve-Engine $path
        if ($engine) { break }
    }
    if (!$engine) {
        Add-Type -AssemblyName System.Windows.Forms
        $dialog = New-Object System.Windows.Forms.FolderBrowserDialog
        $dialog.Description = 'Select the Unreal Engine 4.24 installation folder (usually UE_4.24).'
        $dialog.ShowNewFolderButton = $false
        if ($dialog.ShowDialog() -ne 'OK') { throw 'No folder selected. Install UE 4.24 if needed, then run BuildAndPlay.cmd again.' }
        $engine = Resolve-Engine $dialog.SelectedPath
        if (!$engine) { throw 'This folder does not contain Unreal Engine 4.24. Select the installed engine folder, not the game project.' }
    }
    Write-Host "Using engine: $engine"
    $project = Join-Path $PSScriptRoot 'KeepWatching.uproject'
    if (!(Test-Path -LiteralPath $project)) { throw 'Extract the ZIP beside KeepWatching.uproject first.' }
    & (Join-Path $engine 'Engine\Build\BatchFiles\Build.bat') KeepWatchingEditor Win64 Development "-Project=$project" -WaitMutex -NoHotReloadFromIDE | Tee-Object -FilePath (Join-Path $PSScriptRoot 'KeepWatching-Build.log')
    if ($LASTEXITCODE -ne 0) { throw 'Build failed. See compiler output above.' }
    & (Join-Path $engine 'Engine\Binaries\Win64\UE4Editor.exe') $project '/Game/KeepWatchingGreybox/Maps/L_School_B' -game -log
} catch {
    Write-Host $_.Exception.Message -ForegroundColor Red
    exit 1
}
