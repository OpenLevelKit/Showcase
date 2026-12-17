# Run capture.ps1 first to compile the project and warm the shaders.
[CmdletBinding()]
param(
    [ValidateRange(1,12)][int]$Pairs=4,
    [ValidateSet('Resident','Portable')][string]$Mode='Resident',
    [string]$EngineRoot=$env:UE_59_ROOT,
    [string]$Python='python'
)
$ErrorActionPreference='Stop'
. "$PSScriptRoot/windows_paths.ps1"
$EngineRoot=& "$PSScriptRoot/engine.ps1" -Root $EngineRoot
$Game=(Resolve-Path -LiteralPath "$PSScriptRoot/..").Path
Invoke-PinewaterBuildPaths -EngineRoot $EngineRoot -ProjectRoot $Game -Command {
    param($Engine,$Project)
    & $Python "$PSScriptRoot/benchmark_grass.py" "$Engine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" `
        "$Project/Pinewater.uproject" $Mode $Pairs
    if ($LASTEXITCODE) { throw 'Grass profile failed. Inspect the local Saved/Profiling folder.' }
}
