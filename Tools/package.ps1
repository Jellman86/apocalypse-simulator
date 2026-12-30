# Make the app for Windows and its installer: powershell -File Tools\package.ps1 [-Version 1.0]
#
# Needs Unreal Engine 5.9 (set UE_ROOT if it is not where the launcher puts it), Visual Studio 2022 and Inno Setup 6.
param([string]$Version = "")
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
Set-Location $repo
if (-not $Version) { $Version = (git describe --tags --always) }
$Version = $Version -replace '^v', ''
$engine = if ($env:UE_ROOT) { $env:UE_ROOT } else { "C:\Program Files\Epic Games\UE_5.9" }
$out = Join-Path $repo "Saved\Package"
$logs = Join-Path $repo "Saved\Logs"
New-Item -ItemType Directory -Force $out, $logs | Out-Null
if (Test-Path "$out\Windows") { Remove-Item -Recurse -Force "$out\Windows" }

cmake -S . -B out
if ($LASTEXITCODE -ne 0) { exit 1 }
cmake --build out --config Release --target bake
if ($LASTEXITCODE -ne 0) { exit 1 }
$bakeExe = @("$repo\out\Release\bake.exe", "$repo\out\bake.exe") | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $bakeExe) { throw "bake.exe was not found" }
& $bakeExe --platform desktop
if ($LASTEXITCODE -ne 0) { exit 1 }

& "$engine\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun "-project=$repo\Impactor.uproject" -target=Impactor -platform=Win64 `
    -clientconfig=Shipping -build -cook -stage -pak -iostore -compressed -package -archive "-archivedirectory=$out" -prereqs "-applocaldirectory=$engine\Engine\Binaries\ThirdParty\AppLocalDependencies" `
    -nop4 -utf8output -unattended -nodebuginfo *> "$logs\package.log"
if ($LASTEXITCODE -ne 0) {
    Select-String -Path "$logs\package.log" -Pattern "ERROR|error C|Error:" | Select-Object -First 20 | ForEach-Object { $_.Line }
    exit 1
}

$iscc = @("${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe", "$env:ProgramFiles\Inno Setup 6\ISCC.exe", "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe") |
    Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $iscc) { throw "Inno Setup 6 was not found" }
& $iscc /Q "/DVersion=$Version" "/DFrom=$out\Windows" "/O$out" "$repo\Tools\windows.iss"
if ($LASTEXITCODE -ne 0) { exit 1 }
Write-Output "$out\Common-Apocalypse-Simulator-$Version-Setup.exe"
