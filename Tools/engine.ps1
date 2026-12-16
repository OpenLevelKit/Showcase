# Use a local Unreal 5.9 installation without recording its path in the project.
[CmdletBinding()]
param([string]$Root = $env:UE_59_ROOT)
$ErrorActionPreference = 'Stop'
if (!$Root) {
    $key = 'HKCU:\Software\Epic Games\Unreal Engine\Builds'
    $Root = (Get-ItemProperty -LiteralPath $key -ErrorAction SilentlyContinue).'5.9'
}
if (!$Root) { $Root = Join-Path $env:ProgramFiles 'Epic Games/UE_5.9' }
if (!(Test-Path -LiteralPath "$Root/Engine/Binaries/Win64/UnrealEditor-Cmd.exe")) {
    throw 'Set UE_59_ROOT to the Unreal Engine 5.9 installation folder.'
}
$version = Get-Content -LiteralPath "$Root/Engine/Build/Build.version" -Raw | ConvertFrom-Json
if ($version.MajorVersion -ne 5 -or $version.MinorVersion -ne 9) { throw 'Expected Unreal Engine 5.9.' }
(Resolve-Path -LiteralPath $Root).Path
