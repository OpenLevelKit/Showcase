# Pinewater Valley

A free Unreal Engine 5.9 project that puts the OpenLevelKit plugins in one scene. Follow a river through 1,253 pines and 66,017 grass clumps. Send walkers around a boulder, watch the grass give way and trace the route with the most traffic. Disturb the water and watch individual trees switch between meshes and octahedral impostors as the camera moves.

[Play in WebGPU](https://openlevelkit.dev/play/pinewater/) · [Compare the cameras](https://openlevelkit.dev/showcase/#pinewater) · [Build the web sample](Docs/Web.md) · [License](LICENSE) · [Credits](Docs/Credits.md)

![Water flowing through a rocky bend in the forest](Docs/Images/River.webp)

## Try it

| Control | Action |
| --- | --- |
| 1 / 2 / 3 / 4 / 5 | Go to River, Pines, Lookout, Trails or Meadow and reset the viewing direction. |
| Space / left and right arrows | Start or stop a glide, or move along the route manually. |
| Drag / wheel | Look around and zoom. |
| I | Highlight tree impostors in amber and grass cards in blue. The counters include off-screen plants. |
| R / P | Add a ripple or pause the simulation. Resume to see queued input. |
| H | Show or hide the controls. |
| F / N in Trails or Meadow | Send eight walkers along the far or near fork. |
| G / T in Trails or Meadow | Advance recovery by 90 seconds or toggle the route through worn ground. |
| X / B in Trails or Meadow | Clear all traffic or reset to the original fork. |
| A / L in Trails or Meadow | Toggle automatic growth or switch between adaptive grass and all cards. |

### Follow the grass across the river

[Open Meadow](https://openlevelkit.dev/play/pinewater/?scene=meadow) or press **5**. Press **N** for a group of walkers. The grass gives way as they pass. The preset trail starts to fade after three seconds. For a new group, recovery starts two seconds after the last walker reaches the river. Wear then halves every five seconds. Press **A** to pause or resume growth.

Press **I** and look across the river to see where grass changes to cards. Try **L** to force all 66,017 clumps onto cards, then walk the trail again. The ground, blades and cards share the same wear field.

Press **Space** to glide along the river. Watch the grass and tree counts change as the camera moves. The tour pauses regrowth. Press **5** to return to Meadow and resume it.

| Adaptive grass | Blue grass cards and amber tree impostors |
| --- | --- |
| ![View through the meadow to the river](Docs/Images/Meadow.webp) | ![Highlighted impostors beyond the boulder](Docs/Images/MeadowTint.webp) |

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

For Play In Editor, open `Pinewater.uproject` without `-game` and press Play. The empty Entry map is intentional. The game mode builds the scene when play starts. Use `-ValleyPines`, `-ValleyLookout`, `-ValleyTrails` or `-ValleyMeadow` for a different initial camera, or `-ValleyPortable` to exercise the portable water solver.

The installer fetches only the public [pinned revisions](Dependencies.json) and installs selected Git blobs in ignored project folders. It checks every blob, refuses to overwrite changed files and does not use other checkouts' working copies. Run `python Tools/assemble.py --check` for a read-only check. With all four plugin repositories alongside this checkout, add `--local ..` to either command for offline use. When changing pins, assemble into a fresh checkout to keep local edits and obsolete dependencies separate.

## What each plugin does

- [OpenWater](https://github.com/OpenLevelKit/OpenWater) simulates a 48 × 30 metre domain with a shaped bed, obstacles, paired source and drain, wind and impulses. Supported desktop hardware uses a 320 × 200 GPU-resident domain. The project enables Lumen and Nanite on the desktop path. WebGPU uses the 128 × 80 portable CPU solver with a rendered surface and fallback meshes.
- [OpenImpostor](https://github.com/OpenLevelKit/OpenImpostor) chooses the representation for each tree, selects three full-sphere atlas views and computes their UVs. Nearby trees share an instanced mesh. Distant trees share one batch of two-triangle cards. The [forest code](Source/Pinewater/ValleyForest.cpp) keeps the previous choice between 202 and 235 projected pixels to avoid flickering at the boundary.
- [OpenFootpaths](https://github.com/OpenLevelKit/OpenFootpaths) shares a 416 × 208 wear mask between the riverbank and grass. The [trail example](Source/Pinewater/ValleyTrails.cpp) uses grounded segments, a disk exclusion at the rock and an on-demand route query. Trails starts with recovery paused for comparison. Meadow starts with growth enabled. [Draw your own path in TrailLab](https://openlevelkit.dev/play/traillab/) or use the desktop editor to capture a spline.
- [OpenGrass](https://github.com/OpenLevelKit/OpenGrass) scatters clumps on the bank triangles over a roughly 253 × 190 metre plot. The [valley code](Source/Pinewater/ValleyGrass.cpp) excludes water, rocks and steep faces. It switches whole patches between 64-blade clumps and two-triangle cards using OpenImpostor at 33 and 39 pixels. Each card selects a view from an 8 × 8 upper hemisphere atlas. Both grass materials stay bound to the field as the camera moves.
- [OpenWater Agents](https://openlevelkit.dev/docs/automation/) is enabled for the editor. The compiled game has no MCP server. Work with a disposable editor level for agent experiments. The valley's runtime domain exists only while playing.

The pine trees use a precomputed 16 × 16 atlas, a four-pixel gutter and masked color blending. ImpostorLab separately tests depth alignment and packing. The two samples have different memory budgets and purposes. Distant cards do not cast shadows. Hard switches, lighting differences and thin foliage can still be visible. Measure tree changes separately from the grass experiment.

| Camera at 1920 × 1080 | Pine meshes | Pine impostors | Grass tufts | Grass cards |
| --- | ---: | ---: | ---: | ---: |
| River | 217 | 1,036 | 21,035 | 44,982 |
| Pines | 338 | 915 | 28,074 | 37,943 |
| Lookout | 146 | 1,107 | 14,485 | 51,532 |
| Trails | 253 | 1,000 | 10,696 | 55,321 |
| Meadow | 324 | 929 | 14,698 | 51,319 |

These are full-scene counts in the Windows capture sequence with the default field of view. Viewport width, zoom and the direction you approach from affect the result. With wind stopped, the [image test](Tools/check_scene.py) uses the blue highlight to isolate distant grass pixels and compares adaptive grass to full blades. Mean absolute RGB difference on those pixels was 6.64 out of 255 with resident water and 5.02 in portable preview. This fixed view does not measure popping in motion.

## Measuring grass

Run the [paired benchmark](Tools/benchmark_grass.py) after warming shaders with the corresponding capture. Both variants start directly at Meadow with wind, forest, river, camera and seeded wear held to the same settings. Automatic growth and the HUD are off. Each run launches a fresh editor game at 1920 × 1080 with VSync off. Four pairs alternate order. Each run keeps the last 480 of 720 frames. The table shows medians across the four runs, including the median of the four per-run 95th percentiles.

```powershell
./Tools/capture.ps1 -Mode Resident
./Tools/benchmark_grass.ps1 -Mode Resident -Pairs 4
./Tools/capture.ps1 -Mode Portable
./Tools/benchmark_grass.ps1 -Mode Portable -Pairs 4
```

| Windows development game | Frame (ms) | Range of run medians (ms) | p95 frame (ms) | GPU (ms) |
| --- | ---: | ---: | ---: | ---: |
| D3D12 SM6, full blades | 28.35 | 20.53–40.49 | 37.11 | 27.97 |
| D3D12 SM6, adaptive | 13.96 | 9.57–16.14 | 19.94 | 13.16 |
| D3D11 ES3.1 preview, full blades | 3.812 | 2.541–4.045 | 6.799 | 3.407 |
| D3D11 ES3.1 preview, adaptive | 3.225 | 2.482–3.346 | 5.303 | 2.888 |

A fresh camera starts with 17,584 blade clumps and 48,433 cards in adaptive mode. The full plot has 3,472,994 grass triangles with this split and 12,675,264 with blades everywhere, before culling. Adaptive was faster in all four pairs per renderer on this machine, with substantial timing variation under shared load. The smallest portable difference was 0.059 ms. Compare within each renderer because lighting and water settings differ. The comparison holds the grass population fixed. It measures neither the cost of adding grass to an empty valley nor WebGPU performance. Profile masked overdraw, camera movement and active walkers on your own target.

![Lookout view of the channel and surrounding forest](Docs/Images/Lookout.webp)

## Test and extend

```powershell
python -m unittest discover -s Tests
node --test Tests/launcher.test.mjs
./Tests/verification.ps1
```

For Unreal integration tests, assemble the project first and run `./Tools/test_plugins.ps1` with DirectX 12. The current pins provide 40 automation tests across OpenWater, OpenWater Agents, OpenImpostor, OpenFootpaths and OpenGrass. Keep the private report in `Saved/Automation` local.

For image tests, install Pillow. Run `./Tools/capture.ps1 -Mode Resident` on a compatible DirectX 12 GPU and `./Tools/capture.ps1 -Mode Portable` for the simulated mobile graphics path. Each run checks 23 frames including full blades, adaptive grass, forced cards, a worn fork, recovery, a fresh route and a reset. It reports the capture folder. A mobile preview is not a physical device test.

See [integration guidance](AGENTS.md) to update the pins, regenerate the atlas or add a plugin. Keep the same river, forest, clearing and camera route as the integration test grows.

Pinewater Valley and the OpenLevelKit plugins are MIT licensed. Personal and commercial use is free. Sponsorship is optional. The [art credits](Docs/Credits.md) and [browser runtime terms](Docs/Pinewater-Terms.txt) cover the other components.
