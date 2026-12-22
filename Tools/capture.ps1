# Capture the real Unreal project with both LOD representations and a moving river.
[CmdletBinding()]
param(
    [ValidateSet('Resident','Portable')][string]$Mode='Resident',
    [string]$EngineRoot=$env:UE_59_ROOT,
    [string]$Python='python'
)
$ErrorActionPreference='Stop'
. "$PSScriptRoot/windows_paths.ps1"
$EngineRoot=& "$PSScriptRoot/engine.ps1" -Root $EngineRoot
$Id=[guid]::NewGuid().ToString('N')
$Game=(Resolve-Path -LiteralPath "$PSScriptRoot/..").Path
$Report="$Game/Saved/Screenshots/Pinewater/$Id"
if (!(Test-Path -LiteralPath "$Game/Plugins/OpenImpostor/OpenImpostor.uplugin") -or
    !(Test-Path -LiteralPath "$Game/Plugins/OpenFootpaths/OpenFootpaths.uplugin") -or
    !(Test-Path -LiteralPath "$Game/Plugins/OpenGrass/OpenGrass.uplugin") -or
    !(Test-Path -LiteralPath "$Game/Plugins/OpenClouds/OpenClouds.uplugin") -or
    !(Test-Path -LiteralPath "$Game/Plugins/OpenWater/OpenWater.uplugin")) {
    throw 'Install dependencies first with python Tools/assemble.py'
}
New-Item -ItemType Directory -Path $Report | Out-Null
Invoke-PinewaterBuildPaths -EngineRoot $EngineRoot -ProjectRoot $Game -Command {
    param($Engine,$Project)
    $File="$Project/Pinewater.uproject"
    & "$Engine/Engine/Build/BatchFiles/Build.bat" PinewaterEditor Win64 Development "-Project=$File" -WaitMutex -MaxParallelActions=6 -NoUBA *> "$Report/build.log"
    if ($LASTEXITCODE) { throw 'Failed to build PinewaterEditor. See the local capture folder.' }
    # A cold shader cache can otherwise render the engine grid material
    # for procedurally spawned meshes while the capture suite is running.
    $Overrides='-ini:Engine:[DevOptions.Shaders]:bAllowAsynchronousShaderCompiling=False'
    $Backend=@('-d3d12','-sm6')
    if ($Mode -eq 'Portable') {
        $Backend=@('-ValleyPortable','-d3d11','-FeatureLevelES31')
        $Overrides+=',[/Script/Engine.RendererSettings]:r.Mobile.ShadingPath=0'
        $Overrides+=',[/Script/Engine.RendererSettings]:r.Mobile.AllowFramebufferFetch=0'
        $Overrides+=',[/Script/Engine.RendererSettings]:r.Mobile.LightFunctionAtlas=1'
        $Overrides+=',[SystemSettings]:r.Water.SingleLayer.MobileFallback=1,[SystemSettings]:r.ForceDebugViewModes=2'
    }
    & "$Engine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" $File -game -RenderOffscreen -windowed `
        '-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False' `
        -UseFixedTimeStep -FPS=30 -ForceRes -ResX=1920 -ResY=1080 -NoTextureStreaming -unattended -nosplash -nosound -NoP4 `
        -NoCrashDialog -NoLiveCoding -seconds=300 "-ValleyCapture=$Id" $Overrides @Backend *> "$Report/editor.log"
    if ($LASTEXITCODE) { throw 'Unreal capture failed.' }
    Copy-Item -LiteralPath "$Project/Saved/Logs/Pinewater.log" -Destination "$Report/game.log"
}
& $Python "$PSScriptRoot/check_scene.py" $Report "$Report/game.log" $Mode.ToLowerInvariant()
if ($LASTEXITCODE) { throw 'Visual regression test failed.' }
Write-Output "Local captures and private logs in Saved/Screenshots/Pinewater/$Id"
