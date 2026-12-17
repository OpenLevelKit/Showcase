# Working on Pinewater Valley

Keep this one Unreal Engine 5.9 project a runnable integration example for the OpenLevelKit catalog. Do not vendor build outputs or unpublished plugin checkouts.

## Refresh a dependency

1. Read [README.md](README.md) and the relevant plugin guide. Review the changes since the current [pin](Dependencies.json), including descriptor, API, asset references and licenses. Use the full tested commit from the public OpenLevelKit repository. Keep unrelated pins unchanged.
2. Edit the pin and adjust only the required source and asset patterns. In a fresh project run `python Tools/assemble.py` and `python Tools/assemble.py --check`. For an offline rehearsal add `--local ..`. The pins can have different Git object formats. Avoid copying untracked files and local config.
3. Run the repository tests, `./Tools/test_plugins.ps1` and both Unreal captures from the README. Inspect the river, the forest, the cards, the trail forks, recovery and the grass transitions. Compare at a consistent viewport and field of view. Recheck the [browser sample](Docs/Web.md) on both WebGPU tiers for runtime, rendering or asset changes. Report any gaps. A pin update is still a change worth testing.
4. Update the public guide, credits, test expectations and reference images as needed. Include a companion documentation PR on `OpenLevelKit/OpenLevelKit:main` in the same task, using the separate website checkout and its instructions. Reuse the website PR for related plugin changes. Explain revision-only updates. Publication, merge and deployment require authorization.

## Add a plugin

- Declare its repository and allowlist in `Dependencies.json`, enable it in `Pinewater.uproject` and link only needed runtime modules in `Source/Pinewater/Pinewater.Build.cs`. Restrict editor tools to the Editor target.
- Give the feature its own small implementation in `Source/Pinewater`. Assemble it from `FValley::Build`. Reuse `Channel` for the water centerline and `FValley::Grade` for the height of the rendered triangles. For example, run a future road alongside the bank, using the same terrain and keeping the river view open.
- Keep the camera route and existing inputs stable. Add a representative assertion, a new view only if needed, and a way to see the feature in the existing scene. Preserve the portable path and label any missing platform coverage.
- Check the asset licenses and keep private paths, credentials, raw logs, debug builds and imported source metadata out of commits and release files.

## Update the pine bake

The three Unreal assets under `Content/Pinewater` are generated locally. After changing the source pine or the projection constants, use a disposable assembled project with its editor target built. Run `UnrealEditor-Cmd.exe Pinewater.uproject -game -RenderOffscreen -unattended -NoTextureStreaming -BakePines` with absolute executable and project paths. The editor-only path in `PineBake.cpp` validates 256 full-sphere views and writes the atlas from memory. Then run the editor Python commandlet with `-run=pythonscript -script=<absolute path to Tools/build_materials.py> -unattended -AllowCommandletRendering`. For a ground-only change, skip the bake and add `-TrailsOnly` to the Python commandlet to regenerate `M_Bank` using the pinned OpenFootpaths material function. Grass materials and their atlas come from `/OpenGrass/Meadow`. Rebuild those in the plugin and follow the pin update procedure. Run `./Tools/benchmark_grass.ps1` after changes to detail selection or rendering. Check the materials, atlas, import metadata and visual tests before promoting only the intended assets. Preserve existing work on failure.
