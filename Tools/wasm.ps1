# Produce a browser candidate from tracked inputs. This script never publishes.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$OutputFolder,
    [string]$SdkRoot=$env:WASM_EMSDK_ROOT,
    [string]$EngineRoot=$env:UE_59_ROOT,
    [string]$LocalSources,
    [string]$Python='python',
    [switch]$KeepStage,
    [switch]$CaptureFrames
)
$ErrorActionPreference='Stop'
. "$PSScriptRoot/windows_paths.ps1"
. "$PSScriptRoot/verification.ps1"

$EngineRoot=& "$PSScriptRoot/engine.ps1" -Root $EngineRoot
if (!$env:OPENLEVELKIT_RELEASE_CHECKS) { throw 'Set OPENLEVELKIT_RELEASE_CHECKS to a private UTF-8 checks file.' }
if (!$SdkRoot) { throw 'Set WASM_EMSDK_ROOT to the SDK selected for Unreal Engine 5.9.' }
$SdkRoot=(Get-Item -LiteralPath $SdkRoot).FullName
$OutputFolder=$ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputFolder)
if (Test-Path -LiteralPath $OutputFolder) { throw 'Choose a new release folder.' }
$Package=Join-Path $PSScriptRoot 'package_wasm.py'
$Reports=Join-Path "$PSScriptRoot/../build" ("browser-"+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $Reports | Out-Null
$OldEnvironment=@{}
foreach ($Key in 'WASM_EMSDK_ROOT','USERNAME','USER','UE-LocalDataCachePath') {
    $OldEnvironment[$Key]=[Environment]::GetEnvironmentVariable($Key,'Process')
}
function Restore-BuildEnvironment {
    foreach ($Key in $OldEnvironment.Keys) {
        [Environment]::SetEnvironmentVariable($Key,$OldEnvironment[$Key],'Process')
    }
}
& $Python -c 'import brotli, PIL, playwright.sync_api'
if ($LASTEXITCODE) { throw 'Install the browser check dependencies in the selected Python environment.' }
Write-Output ("Private logs in build/"+(Split-Path -Leaf $Reports))
Invoke-PinewaterVerification -Command {
    param($Work)
    $Lab=Join-Path $Work 'Pinewater'
    $Sources=@()
    if ($LocalSources) { $Sources='--local', (Resolve-Path -LiteralPath $LocalSources).Path }
    & $Python $Package inputs $Lab @Sources
    if ($LASTEXITCODE) { throw 'Could not prepare the isolated project.' }
    $Cache=Join-Path $Work 'Cache'
    New-Item -ItemType Directory -Path $Cache | Out-Null
    try {
        $env:WASM_EMSDK_ROOT=$SdkRoot
        $env:USERNAME='builder'
        $env:USER='builder'
        Set-Item -LiteralPath 'Env:UE-LocalDataCachePath' -Value $Cache
        & "$EngineRoot/Engine/Binaries/DotNET/UnrealBuildTool/UnrealBuildTool.exe" -Mode=ValidatePlatforms -Platforms=Wasm -WaitMutex *> "$Reports/sdk.log"
        if ($LASTEXITCODE -or !(Select-String -LiteralPath "$Reports/sdk.log" -SimpleMatch 'Wasm VALID' -Quiet)) {
            throw 'Check the Wasm SDK version and installation.'
        }
        Invoke-PinewaterBuildPaths -EngineRoot $EngineRoot -ProjectRoot $Lab -Command {
            param($Root,$Project)
            $Build="$Root\Engine\Build\BatchFiles"
            $UProject="-Project=$Project\Pinewater.uproject"
            Write-Output 'Building Wasm Shipping and the Windows cook host'
            & "$Build\Build.bat" Pinewater Wasm Shipping $UProject -WaitMutex -MaxParallelActions=6 -NoUBA *> "$Reports/game.log"
            if ($LASTEXITCODE) { throw 'Wasm Shipping build failed.' }
            & "$Build\Build.bat" PinewaterEditor Win64 Development $UProject -WaitMutex -MaxParallelActions=6 -NoUBA *> "$Reports/editor.log"
            if ($LASTEXITCODE) { throw 'Windows cook host build failed.' }

            $Cook='-CustomConfig=CloudLabWeb -unattended -nopause -nosplash -nullrhi -SkipZenStore -DDC=(InstalledEnginePak,Local)'
            & "$Build\RunUAT.bat" BuildCookRun $UProject -platform=Wasm -clientconfig=Shipping -NoP4 -NoCompileEditor `
                -skipbuild -cook '-map=/Engine/Maps/Entry' -stage -pak -iostore -package -archive `
                "-archivedirectory=$Work\Shipping" -unattended -nopause -nosplash -utf8output `
                "-AdditionalCookerOptions=$Cook" *> "$Reports/cook.log"
            if ($LASTEXITCODE) { throw 'Wasm Shipping cook failed.' }
        }
    } finally {
        Restore-BuildEnvironment
    }
    # Keep only a requested private diagnostic stage. Release artifacts go to the separate output folder.
    if ($KeepStage) {
        Copy-Item -LiteralPath "$Work/Shipping/Wasm" -Destination "$Reports/Wasm" -Recurse -ErrorAction Stop
    }
    $Frames=@()
    if ($CaptureFrames) { $Frames='--shots', "$Reports/frames" }
    & $Python $Package record --stage "$Work/Shipping/Wasm" `
        --folder $OutputFolder --engine $EngineRoot --sdk $SdkRoot @Frames
    if ($LASTEXITCODE) { throw 'Wasm verification failed.' }
}
