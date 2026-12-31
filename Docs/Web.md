# Pinewater Valley for WebAssembly

[Play online](https://openlevelkit.dev/play/pinewater/) with a current desktop browser, hardware acceleration, WebGPU and BC textures. The site previews are static. The Unreal Engine 5.9 Shipping game downloads when you choose Play. Read the [demo terms](Pinewater-Terms.txt) first.

| Start | What to try |
| --- | --- |
| [River](https://openlevelkit.dev/play/pinewater/?scene=river) | Press R for a ripple and watch the water fold air into foam. Pause with P, then resume and follow the current. |
| [Pines](https://openlevelkit.dev/play/pinewater/?scene=pines) | Press I to see which trees use impostors. Move the camera with the left and right arrows. |
| [Lookout](https://openlevelkit.dev/play/pinewater/?scene=lookout) | Press Space to glide. Watch the counts change as the nearest trees grow on screen. |
| [Trails](https://openlevelkit.dev/play/pinewater/?scene=trails) | Press T to see the far route, G twice to let the grass recover and N to wear a new path along the near fork. F sends walkers along the far fork. X clears traffic and B restores the initial fork. |
| [Meadow](https://openlevelkit.dev/play/pinewater/?scene=meadow) | Press I for blue grass cards and amber pines. Press L to force grass cards, then N for eight walkers. Watch both kinds of grass recover. A pauses or resumes automatic growth. |
| [River fog](https://openlevelkit.dev/play/pinewater/?scene=fog) | Press G to clear or restore the bank, then M for a marine layer. The reading shows the fraction of direct sun passing through liquid at the river. Take it to the river view with 1. |
| [Broken cloud](https://openlevelkit.dev/play/pinewater/?scene=broken) | Watch gaps in the deck carry sunlight and shade across the river, trees and grass. Press D to bring the clear sky back. |
| [Weather](https://openlevelkit.dev/play/pinewater/?scene=weather) | Press E to shelter and watch water keep entering the river. Press F to play a storm. D, W, S and N choose day, rain, sunset and night. Other cameras keep the selected sky. |

The launcher shows the download size for each renderer. It accepts eight named starts across six cameras and the engine selects Forward or Deferred. Free-form Unreal query arguments are disabled. The CPU runs the portable OpenWater solver and the OpenFootpaths field. WebGPU renders the river, forest, grass, a projected sky, depth-integrated fog and low cloud, and a bounded mesh of wind-driven rain. The web cook uses [the browser profile](../Config/Custom/CloudLabWeb/DefaultGame.ini) and checks the cooked inventory for the projected materials and the absence of the native volume. For the **M** overcast preset, the valley uses its fixed skylight with the directional sun switched off. **G** changes only the local fog. The browser tests check that foreground contrast softens under the deck and recovers when the sun returns. Both the nearby blades and distant grass cards read the same trail mask as the ground. The route is a preview for the current game session. Desktop GPU simulation, Lumen, Nanite, editor automation and physical mobile devices are outside this browser test.

## Run the downloaded build

Download the two [release files](https://github.com/OpenLevelKit/Showcase/releases/tag/v0.6.0-wasm.1). Use PowerShell, Python and a UE 5.9 installation with Wasm enabled. Set `UE_59_ROOT` to the directory containing `Engine`. In the download folder run the following.

```powershell
$zip = 'Pinewater-0.6.0-wasm.1-Shipping.zip'
$hash = (Get-FileHash -Algorithm SHA256 $zip).Hash.ToLowerInvariant()
if ((Get-Content Pinewater-0.6.0-wasm.1-SHA256.txt) -cne "$hash  $zip") { throw 'Checksum mismatch' }
Expand-Archive -LiteralPath $zip -DestinationPath ./pinewater-browser
python "$env:UE_59_ROOT/Engine/Platforms/Wasm/Build/Tools/web/serve.py" --root ./pinewater-browser/Wasm --bind 127.0.0.1 --port 8080 --immutable
```

Open [the river](http://127.0.0.1:8080/?scene=river&tab=browser). The engine needs a web server for range requests, isolation and the service worker. Stop the server with Ctrl+C.

## Build from source

Use a clean checkout with Windows, PowerShell 7, MSVC x64 tools, UE 5.9 with Wasm enabled, a recent Git, Python 3.10+, Node.js and Chrome with WebGPU. Set `WASM_EMSDK_ROOT` to the activated engine-compatible SDK. This prerelease used Emscripten 6.0.10. Set `OPENLEVELKIT_RELEASE_CHECKS` to a private UTF-8 file outside the repository with one exclusion per line. Include personal account names, private contact details, organizations, host names and hardware identifiers. Keep the exclusions and raw logs private.

```powershell
python -m pip install brotli pillow playwright
python -m unittest discover -s Tests
node --test Tests/launcher.test.mjs
./Tests/verification.ps1
$out = Join-Path (Split-Path -Parent $PWD.Path) 'pinewater-release'
./Tools/wasm.ps1 -OutputFolder $out
python Tools/package_wasm.py verify --folder $out --engine $env:UE_59_ROOT
```

Stop on a failed step. Choose a new external output folder. The build wrapper reads committed inputs and installs the pins in an isolated project. Use `-LocalSources ..` to read pinned Git objects from sibling repositories. It checks the stage, the R2 hosting plan, both browser tiers, the decoded assets in cooked containers, the final archive and its checksum. Add `-KeepStage` to inspect a private copy of the stage or `-CaptureFrames` to keep browser frames with the private logs under `build/`. The temporary workspace is scoped to this run. A protected entry stops cleanup. A verified ZIP and its SHA-256 file remain separate from the local checksum record in `build/`. Keep that record for the release review.

## Check a deployment

```powershell
$url = 'https://play.openlevelkit.dev/pinewater/v0.6.0-wasm.1/'
python Tools/check_wasm.py --engine $env:UE_59_ROOT --url $url --host-only
python Tools/check_wasm.py --engine $env:UE_59_ROOT --url $url
```

The first check uses Unreal Web Doctor with container hashing. The second opens each camera in Forward and Deferred, checks the active renderer, inspects pixels and exercises the controls. Pass `--shots <folder>` for local screenshots. Replace `--url $url` with `--stage ./pinewater-browser/Wasm` for an isolated local browser test.

## Publish a reviewed prerelease

Review the sources, terms, credits, images and checks. The local verifier must pass immediately before uploading. Use the tested commit for the version tag. Create a GitHub draft prerelease titled `Pinewater 0.6.0-wasm.1 for WebGPU` using the exact text in [the notes](../.github/wasm-release.md). Attach only the two verified output files.

Run **Publish Wasm prerelease** on the default branch with the numeric release ID, SHA-256 of the independent checksum file and publishing disabled. The workflow reruns the portable suite and verifies the tag, draft metadata and both downloads. Review the result before explicitly enabling publication. For subsequent versions change the version, tag references, notes, demonstration links and website catalog together.
