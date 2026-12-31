# Pinewater Valley

A free Unreal Engine 5.9 project that puts the OpenLevelKit plugins in one scene. Follow a rainstorm across a river, 1,253 pines and 66,175 grass clumps. Send walkers around a boulder, watch the grass give way and trace the route with the most traffic. Disturb the water and watch individual trees switch between meshes and octahedral impostors as the camera moves.

[Play in WebGPU](https://openlevelkit.dev/play/pinewater/) · [Compare the cameras](https://openlevelkit.dev/showcase/#pinewater) · [Build the web sample](Docs/Web.md) · [License](LICENSE) · [Credits](Docs/Credits.md)

![Water flowing through a rocky bend in the forest](Docs/Images/River.webp)

## Try it

| Control | Action |
| --- | --- |
| 1 / 2 / 3 / 4 / 5 / 6 | Go to River, Pines, Lookout, Trails, Meadow or Weather and reset the viewing direction. |
| Space / left and right arrows | Start or stop a glide, or move along the route manually. |
| Drag / wheel | Look around and zoom. |
| I | Highlight tree impostors in amber and grass cards in blue. The counters include off-screen plants. |
| R / P | Add a ripple or pause the simulation. Resume to see queued input. |
| H | Show or hide the controls. |
| F / N in Trails or Meadow | Send eight walkers along the far or near fork. |
| G / T in Trails or Meadow | Advance recovery by 90 seconds or toggle the route through worn ground. |
| X / B in Trails or Meadow | Clear all traffic or reset to the original fork. |
| A / L in Trails or Meadow | Toggle automatic growth or switch between adaptive grass and all cards. |
| D / W / F in Weather | Choose daylight, jump to peak rain or play a travelling storm. |
| M / G in Weather | Select a marine cloud deck or toggle a stationary bank of fog over the river. |
| C in Weather | Break the cloud cover. Sunlight and shade cross the valley. |
| S / N / E in Weather | Switch to sunset or night, or toggle shelter at the camera. |

### Follow rain into the river

[Open Weather](https://openlevelkit.dev/play/pinewater/?scene=weather) or press **6**. Peak rainfall is 36 mm/h. Watch the litre counter, then press **E** for shelter. Near drops stop. The rain curtain and river remain outside. Press **E** again and **F** to watch a storm approach, pass overhead and clear. Try **S** at sunset and **N** at night. The sky follows you when you switch to another camera. Return to **6** and press **D** for daylight.

| Afternoon | Peak rain |
| --- | --- |
| ![Clouds in sunlight above the river](Docs/Images/WeatherDay.webp) | ![Rain crosses the river and dampens the banks](Docs/Images/Weather.webp) |
| **Sunset** | **Night** |
| ![Warm light on the pines](Docs/Images/WeatherSunset.webp) | ![Stars over the river at night](Docs/Images/WeatherNight.webp) |

The [weather bridge](Source/Pinewater/ValleyWeather.cpp) samples a single point for the whole 48 × 30 metre grid, small beside a cell with a 4.6 km radius. One millimetre on one square metre gives one litre. At 36 mm/h the catchment receives **14.4 litres per simulated second**. The HUD counts applied depth. A gauge holds tiny amounts between deposits, so the counter advances in steps. It counts rain across the grid, including the banks, independently of the river's outlet and inflow.

The travelling storm runs at 32× from 270 weather seconds. The **W** view holds the peak at 990 seconds. Drops, rings and water use their own simulation time. Shadows and mist vary with the weather. Grass responds to wind and wet soil darkens without adding walks to the trail. **P** pauses the water and weather together. The shelter button models exposure at the observer and does not create a roof.

### Follow light through fog

![Fog above the river with the nearest rocks still visible and the far pines fading out](Docs/Images/WeatherFog.webp)

[Start in river fog](https://openlevelkit.dev/play/pinewater/?scene=fog) or press **6**, **D**, **G**. The **G** control toggles a bank under any sky and preserves the storm clock. With the bank present, the river gets about 50% of the direct beam through the liquid. Press **G** to clear the bank and read 100%. Press **M** for a marine deck. Direct transmission drops below 0.001%, displayed as 0%, while diffuse light still reaches the water. Press **1** to look across the water through the same air. Return with **6**.

[ValleyWeather](Source/Pinewater/ValleyWeather.cpp) places a bank of radius 65 m centred upstream at (−35, −14) metres relative to the sky actor. It rises 28 m above the weather origin. The core has an [optical range](https://github.com/OpenLevelKit/OpenClouds/blob/main/Docs/Visibility.md) of 90 m, an artistic choice corresponding to about 0.14 g/m³ at the default droplet size. **Direct beam** shows the [reference direct sun fraction](https://github.com/OpenLevelKit/OpenClouds/blob/main/Docs/Scattering.md) at the centre of the water grid through liquid fog and marine cloud. The terrain, other artistic clouds and light scattered back into view are separate. On the native resident water path, this factor attenuates focused light on the riverbed. The portable view shows the same reading without the native caustic effect. Neither fog nor a dry overcast adds water to the gauge.

On desktop the native volume casts cloud shadows. The projected sky has no cloud shadow map. Under **M**, all six cameras are below a continuous deck, so the portable valley switches off the directional sun and lights the ground from its fixed riverbank cubemap. Returning to another sky restores both lights to their usual settings. The local fog bank never disables the global sun.

The portable overcast uses 1.5 times the usual ambient scale for this cube and exposure. We compared six settings against the native view, checking the foreground ferns, rocks and distant trees. The tests check that shadows soften without losing detail and that daylight returns. Display contrast depends on exposure and tone mapping. It is separate from the direct transmission reading.

### See the light a camera would

Desktop uses the [Earth lighting](https://github.com/OpenLevelKit/OpenClouds/blob/main/Docs/EarthLighting.md) in OpenClouds, a live sky light and a fixed exposure for each weather. The camera follows an estimate of the light on the ground, never the picture, so every run looks the same and a cloud shadow still darkens the valley.

| Weather | Estimated light on level ground (lux) | Gray card in the scene (lux) |
| --- | ---: | ---: |
| Afternoon | 54,990 | 58,724 |
| Marine deck | 19,594 | 20,899 |
| Sunset | 12,450 | 13,470 |
| Peak rain | 6,061 | 5,321 |
| Full moon | 0.11 | 0.12 |

The storm fraction is fitted to that card as the front arrives and leaves. It reads the shade where the sun's rays cross the cloud, so light returns when a low sun shines in under the back of the storm. Over 19 times in one passage the two agree within 0.35 stops, except while the front covers the sun, where the camera opens up to 0.9 stops early. The other weathers use the sun's height and the cloud column. Exposure follows 83% of each change in stops, so rain and dusk stay darker than noon. The amount is an artistic choice.

Contrast falls to 2% at 40 km in clear air and 20 km under the marine deck. Rain adds extinction with [its rate](https://doi.org/10.20937/ATM.53491). At 36 mm/h that leaves about 1.5 km. Unreal draws this haze over clouds in the live sky capture, so the bridge returns the light it hides there. The portable view keeps its fixed riverbank cube and display exposure. It cannot show these light levels.

The stream carries dissolved organic matter and a little sediment, which gives it the brown of a forest river instead of a pool's turquoise. See [natural water](https://github.com/OpenLevelKit/OpenWater/blob/main/Docs/Rendering.md) for the units.

### Watch cloud shadows cross the valley

Press **6**, then **C**. The deck breaks up, shafts show in the haze and patches of sunlight move over the river, trees and grass. The first gap arrives about ten seconds later. Weather runs at 4×, so the 8 m/s wind carries the shadows at 32 m/s. **Direct beam** shows how much sunlight reaches the centre of the river through the clouds. Turn on **G** to add fog to the same beam. Press **3** or **4** to see the pattern on the ground from higher up. The game argument `-ValleyBroken` starts here.

[ValleyWeather](Source/Pinewater/ValleyWeather.cpp) asks for a deck with a base at 1,200 m, a depth of 350 m and 60% cover, repeating every 7,000 m, with a 20 km haze range. It is 17:00, and north is turned to bring the sun over the trees. The clouds, the light on the ground, the shafts and the reading come from [one field in OpenClouds](https://github.com/OpenLevelKit/OpenClouds/blob/main/Docs/BrokenClouds.md). The desktop caustics use the reading at the river centre, so the whole 48 × 30 metre grid brightens and dims together. The river surface takes the moving shadow through `r.SingleLayerWater.UsesLightFunctionAtlas` in the project settings. This light covers a window of 3,200 m around the camera.

### Follow the grass across the river

[Open Meadow](https://openlevelkit.dev/play/pinewater/?scene=meadow) or press **5**. Press **N** for a group of walkers. The grass gives way as they pass. The preset trail starts to fade after three seconds. For a new group, recovery starts two seconds after the last walker reaches the river. Wear then halves every five seconds. Press **A** to pause or resume growth.

Press **I** and look across the river to see where grass changes to cards. Try **L** to force all 66,175 clumps onto cards, then walk the trail again. The ground, blades and cards share the same wear field.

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

For Play In Editor, open `Pinewater.uproject` without `-game` and press Play. The empty Entry map is intentional. The game mode builds the scene when play starts. Use `-ValleyPines`, `-ValleyLookout`, `-ValleyTrails`, `-ValleyMeadow` or `-ValleyWeather` for a different initial camera, or `-ValleyPortable` to exercise the portable water solver.

The installer fetches only the public [pinned revisions](Dependencies.json) and installs selected Git blobs in ignored project folders. It checks every blob, refuses to overwrite changed files and does not use other checkouts' working copies. Run `python Tools/assemble.py --check` for a read-only check. With all five plugin repositories alongside this checkout, add `--local ..` to either command for offline use. When changing pins, assemble into a fresh checkout to keep local edits and obsolete dependencies separate.

## What each plugin does

- [OpenClouds](https://github.com/OpenLevelKit/OpenClouds) supplies the atmosphere, local rain, sun, moon and wind. Desktop uses a volumetric sky. The web sample uses a projected deck, local storm and a bounded mesh of falling streaks. Both share the forecast. Desktop lights the valley from the live sky. The portable view uses a fixed riverbank reflection cube.
- [OpenWater](https://github.com/OpenLevelKit/OpenWater) simulates a 48 × 30 metre domain with a shaped bed, obstacles, paired source and drain, wind and impulses. Supported desktop hardware uses a 320 × 200 GPU-resident domain. The project enables Lumen and Nanite on the desktop path. WebGPU uses the 128 × 80 portable CPU solver with a rendered surface and fallback meshes. Press **R** at the river to fold [air into the water](https://github.com/OpenLevelKit/OpenWater/blob/main/Docs/Foam.md). The bubbles rise into foam that fades over a few seconds. The finer desktop grid also resolves the froth on the jet at the centre. Calm water stays clear.
- [OpenImpostor](https://github.com/OpenLevelKit/OpenImpostor) chooses the representation for each tree, selects three full-sphere atlas views and computes their UVs. Nearby trees share an instanced mesh. Distant trees share one batch of two-triangle cards. The [forest code](Source/Pinewater/ValleyForest.cpp) keeps the previous choice between 202 and 235 projected pixels to avoid flickering at the boundary.
- [OpenFootpaths](https://github.com/OpenLevelKit/OpenFootpaths) shares a 416 × 208 wear mask between the riverbank and grass. The [trail example](Source/Pinewater/ValleyTrails.cpp) uses grounded segments, a disk exclusion at the rock and an on-demand route query. Trails starts with recovery paused for comparison. Meadow starts with growth enabled. [Draw your own path in TrailLab](https://openlevelkit.dev/play/traillab/) or use the desktop editor to capture a spline.
- [OpenGrass](https://github.com/OpenLevelKit/OpenGrass) scatters clumps on the bank triangles over a roughly 253 × 190 metre plot. The [valley code](Source/Pinewater/ValleyGrass.cpp) excludes water, rocks and steep faces. It switches whole patches between 64-blade clumps and two-triangle cards using OpenImpostor at 33 and 39 pixels. Each card selects a view from an 8 × 8 upper hemisphere atlas. Both grass materials stay bound to the field as the camera moves.
- [OpenWater Agents](https://openlevelkit.dev/docs/automation/) is enabled for the editor. The compiled game has no MCP server. Work with a disposable editor level for agent experiments. The valley's runtime domain exists only while playing.

The pine trees use a precomputed 16 × 16 atlas, a four-pixel gutter and masked color blending. ImpostorLab separately tests depth alignment and packing. The two samples have different memory budgets and purposes. Distant cards do not cast shadows. Hard switches, lighting differences and thin foliage can still be visible. Measure tree changes separately from the grass experiment.

| Camera at 1920 × 1080 | Pine meshes | Pine impostors | Grass tufts | Grass cards |
| --- | ---: | ---: | ---: | ---: |
| River | 217 | 1,036 | 21,035 | 45,140 |
| Pines | 337 | 916 | 28,074 | 38,101 |
| Lookout | 146 | 1,107 | 14,485 | 51,690 |
| Trails | 253 | 1,000 | 10,696 | 55,479 |
| Meadow | 324 | 929 | 14,698 | 51,477 |
| Weather | 88 | 1,165 | 6,751 | 59,424 |

These are full-scene counts in the Windows capture sequence with the default field of view. Viewport width, zoom and the direction you approach from affect the result. With wind stopped, the [image test](Tools/check_scene.py) uses the blue highlight to isolate distant grass pixels and compares adaptive grass to full blades. Mean absolute RGB difference on those pixels was 10.64 out of 255 with resident water and 7.41 in portable preview. Clearer air and stronger light make the same differences easier to see. This fixed view does not measure popping in motion.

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
| D3D12 SM6, full blades | 22.748 | 20.143–28.975 | 29.450 | 22.327 |
| D3D12 SM6, adaptive | 8.325 | 8.282–9.057 | 10.712 | 7.984 |
| D3D11 ES3.1 preview, full blades | 2.447 | 2.181–3.125 | 3.630 | 2.382 |
| D3D11 ES3.1 preview, adaptive | 1.909 | 1.871–2.016 | 2.513 | 1.906 |

A fresh camera starts with 17,584 blade clumps and 48,591 cards in adaptive mode. The full plot has 3,473,310 grass triangles with this split and 12,705,600 with blades everywhere, before culling. Adaptive was faster in every pair on this machine. The differences between paired frame medians ranged from 11.854 to 20.613 ms in the resident setup and 0.310 to 1.196 ms in the portable preview. These measurements include OpenClouds in afternoon daylight. These timings predate the current cloud scattering and water foam, which have not been timed. An earlier release, timed alternately with that one, had an adaptive median of 9.231 ms resident and 1.888 ms portable. Resident runs of either version settle near 8.3 or 10.2 ms, so four runs cannot resolve a smaller lighting cost. Rain, night and broken cloud were not timed. Compare within each renderer because lighting and water settings differ. The comparison holds the grass population fixed. It cannot predict the cost of adding grass to an empty valley or performance on WebGPU. Profile masked overdraw, camera movement and active walkers on your own target.

![Lookout view of the channel and surrounding forest](Docs/Images/Lookout.webp)

## Test and extend

```powershell
python -m unittest discover -s Tests
node --test Tests/launcher.test.mjs
./Tests/verification.ps1
```

For Unreal integration tests, assemble the project first and run `./Tools/test_plugins.ps1` with DirectX 12. The current pins provide 46 automation tests across OpenWater, OpenWater Agents, OpenImpostor, OpenFootpaths, OpenGrass and OpenClouds. Keep the private report in `Saved/Automation` local.

For image tests, install Pillow. Run `./Tools/capture.ps1 -Mode Resident` on a compatible DirectX 12 GPU and `./Tools/capture.ps1 -Mode Portable` for the simulated mobile graphics path. Each run checks 46 frames including full blades, adaptive grass, forced cards, both forks, shelter, sunset, night, a moving storm and a fog bank under different skies. The two peak rain intervals deliver 76.32 litres by the front capture and 76.8 litres after the last wet step at 30 Hz, including the pending fraction. The checks compare the transmitted beam, caustics and return to clear daylight. The desktop run also lights an 18% gray card above the trees with Lumen and requires the camera's estimate to agree within 0.35 stops in every steady weather. The stream test drops the bed by known depths and recovers the water's colour from the pixels. The hill test looks for streaks narrower than the ground mesh can hold. The fog test compares amber pines and blue grass against paired clear daylight views. At least three quarters of the patches for each plant group must still show that tint through fog at a reduced strength. Saturated highlights cannot count toward that minimum. Verify deployment on actual hardware separately.

See [integration guidance](AGENTS.md) to update the pins, regenerate the atlas or add a plugin. Keep the same river, forest, clearing and camera route as the integration test grows.

Pinewater Valley and the OpenLevelKit plugins are MIT licensed. Personal and commercial use is free. Sponsorship is optional. The [art credits](Docs/Credits.md) and [browser runtime terms](Docs/Pinewater-Terms.txt) cover the other components.
