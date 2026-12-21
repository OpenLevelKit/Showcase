# Exercise the plugin automation tests together in the sample's actual host.
[CmdletBinding()]
param([string]$EngineRoot=$env:UE_59_ROOT)
$ErrorActionPreference='Stop'
. "$PSScriptRoot/windows_paths.ps1"
$EngineRoot=& "$PSScriptRoot/engine.ps1" -Root $EngineRoot
$Game=(Resolve-Path -LiteralPath "$PSScriptRoot/..").Path
$Folder=Join-Path "$Game/Saved/Automation" ([guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $Folder | Out-Null
Invoke-PinewaterBuildPaths -EngineRoot $EngineRoot -ProjectRoot $Game -Command {
    param($Engine,$Project)
    $File="$Project/Pinewater.uproject"
    & "$Engine/Engine/Build/BatchFiles/Build.bat" PinewaterEditor Win64 Development "-Project=$File" -WaitMutex -MaxParallelActions=6 -NoUBA *> "$Folder/build.log"
    if ($LASTEXITCODE) { throw 'Failed to build PinewaterEditor. Assemble dependencies first.' }
    & "$Engine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" $File -RenderOffscreen -unattended -NoP4 -nosound `
        -nosplash -NoCrashDialog -NoLiveCoding -d3d12 -sm6 -rhivalidation -FootpathTestSession `
        '-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False' `
        '-ExecCmds=Automation RunTests OpenWater.+OpenImpostor.+OpenFootpaths.+OpenGrass.+OpenClouds.' `
        '-TestExit=Automation Test Queue Empty' "-ReportExportPath=$Folder/report" *> "$Folder/console.log"
    if ($LASTEXITCODE -or !(Test-Path "$Folder/report/index.json")) { throw 'No successful automation report.' }
    $Log="$Folder/editor.log"
    Copy-Item -LiteralPath "$Project/Saved/Logs/Pinewater.log" -Destination $Log
    if (!(Select-String -LiteralPath $Log -Quiet -SimpleMatch 'RHI D3D12 with Feature Level SM6 is supported') -or
        (Select-String -LiteralPath $Log -Quiet -Pattern 'Log(?:D3D12)?RHI: (?:Error|Fatal):')) {
        throw 'Check D3D12 and RHI validation in the private report.'
    }
}
$Report=Get-Content "$Folder/report/index.json" -Raw | ConvertFrom-Json
$Passed=@($Report.tests | Where-Object state -eq 'Success' | ForEach-Object fullTestPath)
# A missing module or unloaded editor extension must fail even if Unreal
# reports success for all the tests it managed to discover.
$Required='OpenImpostor.Blueprint.Selection','OpenWater.Editor.Tools','OpenWater.Editor.Portable',
    'OpenWater.GPU.Resident','OpenWater.GPU.SurfaceReconstruction','OpenWater.Simulation.Conservation'
$Required+='OpenFootpaths.Runtime.DirtyUpload','OpenFootpaths.Runtime.Walker','OpenFootpaths.Runtime.Persistence','OpenFootpaths.Editor.KeepRoute'
$Required+='OpenGrass.Runtime.Placement','OpenGrass.Runtime.Transitions'
$Required+='OpenWater.GPU.Rainfall','OpenClouds.Runtime.Weather','OpenClouds.Runtime.Renderers','OpenClouds.Runtime.Optics','OpenClouds.Runtime.EarthLight'
$Missing=@($Required | Where-Object { $_ -notin $Passed })
if ($Report.failed -or $Report.notRun -or $Passed.Count -lt 45 -or $Missing.Count) {
    throw 'Missing or failed plugin tests. Inspect the local report in Saved/Automation.'
}
"Passed $($Passed.Count) Unreal automation tests across five runtime plugins and editor tools."
