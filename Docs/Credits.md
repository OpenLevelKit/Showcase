# Pinewater Valley credits

Pinewater Valley and the OpenLevelKit plugin sources use the MIT license. Each dependency retains its own license. The project requires a separate Unreal Engine 5.9 installation.

OpenWater's WaterLab provides the converted [Poly Haven CC0 assets](https://polyhaven.com/license) listed below. Pinewater Valley uses its own layout, water domain and forest. The atlas depicts the same pine as the nearby mesh.

- [Pine Sapling Small](https://polyhaven.com/a/pine_sapling_small)
- [Rock Moss Set 01](https://polyhaven.com/a/rock_moss_set_01) and [Rock Moss Set 02](https://polyhaven.com/a/rock_moss_set_02)
- [Fern 02](https://polyhaven.com/a/fern_02)
- [Dead Tree Trunk 02](https://polyhaven.com/a/dead_tree_trunk_02)
- [River Small Rocks](https://polyhaven.com/a/river_small_rocks)
- [Monbachtal Riverbank](https://polyhaven.com/a/monbachtal_riverbank)

The clearing uses [OpenFootpaths](https://github.com/OpenLevelKit/OpenFootpaths) for the wear mask and route selection. [OpenGrass](https://github.com/OpenLevelKit/OpenGrass) provides the procedural clumps, octahedral atlas and materials. The valley uses [OpenImpostor](https://github.com/OpenLevelKit/OpenImpostor) to choose grass and tree detail. The walking paths, brush settings and camera are part of this project. The [dependency file](../Dependencies.json) records the exact revisions.

[OpenClouds](https://github.com/OpenLevelKit/OpenClouds) supplies the volumetric and projected skies, shared weather fields, liquid optics, bank of fog and streaks. See the [plugin’s study](https://github.com/OpenLevelKit/OpenClouds/blob/main/Docs/Optics.md) for the droplet references. The cloud textures are generated from the plugin's own periodic noise. The Weather camera uses the same riverbank environment map and valley assets as the other cameras.

The browser packaging tools adapt the MIT-licensed [OpenImpostor tools](https://github.com/OpenLevelKit/OpenImpostor/tree/a22b784e3c9ea42aa1e3d1b27ce76d9c8eda6b0d/Tools), including OpenWater's release checks. The same MIT notice covers all six projects.

See [WaterLab credits](https://github.com/OpenLevelKit/OpenWater/blob/main/Docs/ThirdParty.md) for the upstream import process.
