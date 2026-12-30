# The same as unreal.sh, on Windows: powershell -File Tools\unreal.ps1 build|materials [names joined with +]|shots [presets or numbers]|controls [sections]
#
# Needs Unreal Engine 5.9 (set UE_ROOT if it is not where the launcher puts it) and Visual Studio 2022. SIZE sets the size of the pictures, EXTRA more options for controls.
param([Parameter(Mandatory)][ValidateSet("build", "materials", "shots", "controls")][string]$What, [string]$Only = "")
[Console]::OutputEncoding = [Text.Encoding]::UTF8 # which Unreal writes, or every sign that is not English comes out wrong in the logs
$repo = Split-Path -Parent $PSScriptRoot
Set-Location $repo
$engine = Join-Path $(if ($env:UE_ROOT) { $env:UE_ROOT } else { "C:\Program Files\Epic Games\UE_5.9" }) "Engine"
$logs = Join-Path $repo "Saved\Logs"
New-Item -ItemType Directory -Force $logs | Out-Null
$log = Join-Path $logs "$What.log"
$size = if ($env:SIZE) { $env:SIZE } else { "1600x1000" }
$across, $up = $size -split "x"
$fps = if ($env:FPS) { $env:FPS } else { 0 } # pictures a second at most, for a computer that somebody else is using. 0 is as many as it can
$extra = @("$env:EXTRA" -split " " | Where-Object { $_ })
$bakedArgs = @()
if (($What -eq "shots" -or $What -eq "controls") -and -not ($extra | Where-Object { $_ -like "-NoBaked*" -or $_ -like "-BakedDir=*" })) {
    $have = if (Test-Path "$repo\Content\Data\Baked\stamp.txt") { (Get-Content -Raw "$repo\Content\Data\Baked\stamp.txt").Trim() } else { "" }
    $want = ""
    $bakeExe = @("$repo\out\Release\bake.exe", "$repo\out\bake.exe") | Where-Object { Test-Path $_ } | Select-Object -First 1
    if ($bakeExe) { $want = (& $bakeExe --stamp 2>$null | Out-String).Trim() }
    if (-not $have -or $have -ne $want) { $bakedArgs = @("-NoBaked") }
}
$editor = "$engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$game = @("$repo\Impactor.uproject", "-game", "-RenderOffscreen", "-ForceRes", "-ResX=$across", "-ResY=$up", "-nosound", "-unattended", "-NoSplash", "-NoLoadingScreen", "-ExecCmds=`"t.MaxFPS $fps`"", "-stdout", "-FullStdOutLogOutput")
switch ($What) {
    "build" { & "$engine\Build\BatchFiles\Build.bat" ImpactorEditor Win64 Development "-Project=$repo\Impactor.uproject" *> $log; $code = $LASTEXITCODE }
    "materials" {
        $env:IMPACT_MATERIALS = $Only
        & $editor "$repo\Impactor.uproject" -run=pythonscript "-script=$repo\Art\materials.py" -AllowCommandletRendering -unattended -nop4 -nosound -nosplash *> $log
        $code = $LASTEXITCODE
    }
    "shots" {
        & $editor @game -ImpactShots $(if ($Only) { "-ShotsOnly=$Only" }) @bakedArgs *> $log
        $code = $LASTEXITCODE
        Select-String $log -Pattern "SHOT .*" | ForEach-Object { $_.Matches[0].Value } | Sort-Object -Unique
    }
    "controls" {
        & $editor @game -ImpactControls -ImpactWords $(if ($Only) { "-ControlsOnly=$Only" }) @bakedArgs @extra *> $log
        Select-String $log -Pattern "(CHECK|CONTROLS) .*" -CaseSensitive | ForEach-Object { $_.Matches[0].Value } | Select-Object -Unique
        $code = [int](-not (Select-String -Quiet $log -Pattern "CONTROLS [0-9]+ checks, 0 failed") -or (Select-String -Quiet $log -Pattern "Failed to compile Material"))
    }
}
Select-String $log -Pattern "error C|error LNK|error:|LogPython: Error|Failed to compile Material|Fatal error|Ensure condition failed|Assertion failed" | ForEach-Object { $_.Line } | Sort-Object -Unique | Select-Object -First 30
"${What}: exit $code (log: $log)"
exit $code
