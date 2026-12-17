# Pinewater Valley

A free Unreal Engine 5.9 project that puts the OpenLevelKit plugins in one scene. Follow a river through 1,253 pines. Send walkers around a boulder, watch the grass give way and trace the route with the most traffic. Disturb the water and watch individual trees switch between meshes and octahedral impostors as the camera moves.

[Play in WebGPU](https://openlevelkit.dev/play/pinewater/) · [Compare the cameras](https://openlevelkit.dev/showcase/#pinewater) · [Build the web sample](Docs/Web.md) · [License](LICENSE) · [Credits](Docs/Credits.md)

![Water flowing through a rocky bend in the forest](Docs/Images/River.webp)

## Try it

| Control | Action |
| --- | --- |
| 1 / 2 / 3 / 4 | Go to River, Pines, Lookout or Trails and reset the viewing direction. |
| Space / left and right arrows | Start or stop a glide, or move along the route manually. |
| Drag / wheel | Look around and zoom. |
| I | Highlight the impostors in amber. The counter includes trees outside the camera frustum. |
| R / P | Add a ripple or pause the water simulation. Resume to see queued input. |
| H | Show or hide the controls. |
| F / N in Trails | Send eight walkers along the far or near fork. |
| G / T in Trails | Advance recovery by 90 seconds or toggle the route through worn ground. |
| X / B in Trails | Clear all traffic or reset to the original fork. |

### Change the trail

[Open Trails](https://openlevelkit.dev/play/pinewater/?scene=trails) or press **4**. The far fork starts with 24 walks and the near one with eight. Press **T** to see the preferred route around the rock. Press **G** twice. With six half-lives of recovery the route disappears. Press **N** and watch the group cross the clearing. The grass settles and a new route appears when the group arrives at the river. Press **B** to start over.

[See the fork without overlays](Docs/Images/Trails.webp)

| Preferred far fork | Recovered ground | New near fork |
| --- | --- | --- |
| ![The line follows the busy far path.](Docs/Images/TrailFar.webp) | ![Green grass covers both forks.](Docs/Images/TrailRegrown.webp) | ![The line now passes below the rock.](Docs/Images/TrailNear.webp) |

### Inspect the trees

Pick **Pines**, press **I** and hold the right arrow. Most nearby pines are meshes at first. As they shrink on screen, more of them turn amber.

![Individual distant trees highlighted in amber among the shaded near meshes](Docs/Images/PinesCards.webp)

## Build the editor project

Use a recent Git with SHA-256 repository support, Python 3.10+, Unreal Engine 5.9 and a compatible C++ toolchain. On Windows, use a Developer PowerShell with the x64 build tools. Set `UE_59_ROOT` to the folder containing `Engine` if discovery fails.

```powershell
git clone https://github.com/OpenLevelKit/Showcase.git
cd Showcase
python Tools/assemble.py
$UE = & ./Tools/engine.ps1
$Game = (Resolve-Path ./Pinewater.uproject).Path
& "$UE/Engine/Build/BatchFiles/Build.bat" PinewaterEditor Win64 Development "-Project=$Game" -WaitMutex
& "$UE/Engine/Binaries/Win64/UnrealEditor.exe" $Game -game
```

For Play In Editor, open `Pinewater.uproject` without `-game` and press Play. The empty Entry map is intentional. The game mode builds the scene when play starts. Use `-ValleyPines`, `-ValleyLookout` or `-ValleyTrails` for a different initial camera, or `-ValleyPortable` to exercise the portable water solver.

The installer fetches only the public [pinned revisions](Dependencies.json) and installs selected Git blobs in ignored project folders. It checks every blob, refuses to overwrite changed files and does not use other checkouts' working copies. Run `python Tools/assemble.py --check` for a read-only check. With all three plugin repositories alongside this checkout, add `--local ..` to either command for offline use. When changing pins, assemble into a fresh checkout to keep local edits and obsolete dependencies separate.

## What each plugin does

- [OpenWater](https://github.com/OpenLevelKit/OpenWater) simulates a 48 × 30 metre domain with a shaped bed, obstacles, paired source and drain, wind and impulses. Supported desktop hardware uses a 320 × 200 GPU-resident domain. The project enables Lumen and Nanite on the desktop path. WebGPU uses the 128 × 80 portable CPU solver with a rendered surface and fallback meshes.
- [OpenImpostor](https://github.com/OpenLevelKit/OpenImpostor) chooses the representation for each tree, selects three full-sphere atlas views and computes their UVs. Nearby trees share an instanced mesh. Distant trees share one batch of two-triangle cards. The [forest code](Source/Pinewater/ValleyForest.cpp) keeps the previous choice between 202 and 235 projected pixels to avoid flickering at the boundary.
- [OpenFootpaths](https://github.com/OpenLevelKit/OpenFootpaths) shares a 416 × 208 wear mask between the riverbank and grass. The [trail example](Source/Pinewater/ValleyTrails.cpp) uses grounded segments, a disk exclusion at the rock and an on-demand route query. Recovery advances only when requested so you can compare the forks. Use TrailLab in the plugin repository to capture walks and keep an editable spline in the editor.
- [OpenWater Agents](https://openlevelkit.dev/docs/automation/) is enabled for the editor. The compiled game has no MCP server. Work with a disposable editor level for agent experiments. The valley's runtime domain exists only while playing.

The showcase uses a precomputed 16 × 16 atlas, a four-pixel gutter and masked color blending. ImpostorLab separately tests depth alignment and packing. The two samples have different memory budgets and purposes. Distant cards do not cast shadows. Hard switches, lighting differences and thin foliage can still be visible. This is a demonstration, with no measured frame-time advantage claimed.

| Camera at 1920 × 1080 | Meshes | Impostors |
| --- | ---: | ---: |
| River | 217 | 1,036 |
| Pines | 338 | 915 |
| Lookout | 146 | 1,107 |
| Trails | 253 | 1,000 |

These are full-scene counts in the Windows test sequence with the default field of view. The viewport size, zoom and previous state affect the result.

### Cost at the Pines camera

One Windows development comparison alternated four runs each of [the earlier valley](https://github.com/OpenLevelKit/Showcase/tree/4fa6d451667967972530204a382f546091a431f9) and the version with the new clearing. At 1920 × 1080 the median frame time was 6.990 ms before and 6.992 ms after. The median of the per-run 95th percentiles went from 8.54 to 8.69 ms. Individual medians ranged from 6.71 to 7.93 ms across the eight runs. These small differences are within the observed variation.

To repeat, use each assembled editor project with `UnrealEditor-Cmd` and the flags below. Take the last 480 frames in each CSV, then compare the medians of the four runs per revision. The fixed view includes 60,198 additional grass triangles and an idle field. Profile active walkers, editor tools and WebGPU separately.

```text
-game -RenderOffscreen -windowed -ForceRes -ResX=1920 -ResY=1080 -NoTextureStreaming -unattended -nosplash -nosound -NoP4 -NoCrashDialog -NoLiveCoding -d3d12 -sm6 -ValleyPines -csvCaptureFrames=720 -ExitAfterCsvProfiling -NoVSync
```

![Lookout view of the channel and surrounding forest](Docs/Images/Lookout.webp)

## Test and extend

```powershell
python -m unittest discover -s Tests
node --test Tests/launcher.test.mjs
./Tests/verification.ps1
```

For Unreal integration tests, assemble the project first and run `./Tools/test_plugins.ps1` with DirectX 12. The current pins provide 38 automation tests across OpenWater, OpenWater Agents, OpenImpostor and OpenFootpaths. Keep the private report in `Saved/Automation` local.

For image tests, install Pillow. Run `./Tools/capture.ps1 -Mode Resident` on a compatible DirectX 12 GPU and `./Tools/capture.ps1 -Mode Portable` for the simulated mobile graphics path. Each run checks 16 frames including a worn fork, recovery, a fresh route and a reset. It reports the capture folder. A mobile preview is not a physical device test.

See [integration guidance](AGENTS.md) to update the pins, regenerate the atlas or add a plugin. Keep the same river, forest, clearing and camera route as the integration test grows.

Pinewater Valley and the OpenLevelKit plugins are MIT licensed. Personal and commercial use is free. Sponsorship is optional. The [art credits](Docs/Credits.md) and [browser runtime terms](Docs/Pinewater-Terms.txt) cover the other components.
