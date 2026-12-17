"""Generate Pinewater materials. Use -TrailsOnly to preserve the reviewed pine atlas and card."""

import unreal as u

assets = u.EditorAssetLibrary
edit = u.MaterialEditingLibrary
tools = u.AssetToolsHelpers.get_asset_tools()
folder = "/Game/Pinewater"
props = u.MaterialProperty


class Graph:
    def __init__(self, name, **settings):
        path = folder + "/" + name
        self.mat = (assets.load_asset(path) if assets.does_asset_exist(path) else
                    tools.create_asset(name, folder, u.Material, u.MaterialFactoryNew()))
        edit.delete_all_material_expressions(self.mat)
        if settings:
            self.mat.set_editor_properties(settings)
        self.y = 0

    def node(self, kind, **fields):
        value = edit.create_material_expression(self.mat, getattr(u, "MaterialExpression" + kind), -700, self.y)
        self.y += 200
        if fields:
            value.set_editor_properties(fields)
        return value

    def shader(self, title, code, size, **inputs):
        names = []
        for key in inputs:
            item = u.CustomInput()
            item.set_editor_property("input_name", key)
            names.append(item)
        output = getattr(u.CustomMaterialOutputType, "CMOT_FLOAT" + str(size))
        result = self.node("Custom", description=title, inputs=names, code=code, output_type=output)
        for key, expr in inputs.items():
            if not edit.connect_material_expressions(expr, "", result, key):
                raise RuntimeError(key)
        return result

    def channels(self, expr, rgba):
        mask = self.node("ComponentMask", **{channel: channel in rgba for channel in "rgba"})
        if not edit.connect_material_expressions(expr, "", mask, ""):
            raise RuntimeError("Invalid channel mask")
        return mask

    def finish(self, pins):
        for expr, prop in pins:
            if not edit.connect_material_property(expr, "", prop):
                raise RuntimeError(prop)
        edit.layout_material_expressions(self.mat)
        edit.recompile_material(self.mat)
        if not assets.save_loaded_asset(self.mat, False):
            raise RuntimeError(self.mat.get_name())


def forest():
    # UV0-2 are projected into three views. UV3 covers the unit disk. The
    # four-pixel gutter isolates the bilinear footprint through mip two.
    g = Graph("M_PineCard", blend_mode=u.BlendMode.BLEND_MASKED, two_sided=True,
              opacity_mask_clip_value=0.24, shading_model=u.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    coords = [g.node("TextureCoordinate", coordinate_index=n) for n in range(4)]
    debug = g.node("ScalarParameter", parameter_name="Highlight", default_value=0.0)
    tree = g.shader("Three pine views", """
float lod = clamp(log2(max(1.0, 59.5 * max(length(ddx(Disc)), length(ddy(Disc))))), 0, 2);
float4 col = Texture2DSampleLevel(Atlas, AtlasSampler, One, lod) * W.r
           + Texture2DSampleLevel(Atlas, AtlasSampler, Two, lod) * W.g
           + Texture2DSampleLevel(Atlas, AtlasSampler, Three, lod) * W.b;
float alpha = col.a * step(dot(Disc, Disc), 1.0);
return float4(col.rgb / max(col.a, 0.02), alpha);
""", 4, Atlas=g.node("TextureObject", texture=assets.load_asset(folder + "/T_PineAtlas"), sampler_type=u.MaterialSamplerType.SAMPLERTYPE_COLOR),
                    One=coords[0], Two=coords[1], Three=coords[2], Disc=coords[3], W=g.node("VertexColor"))
    base = g.channels(tree, "rgb")
    emissive = g.shader("Show distant trees", "return Highlight * float3(1.2, 0.27, 0.035);", 3, Highlight=debug)
    g.finish([(base, props.MP_BASE_COLOR), (base, props.MP_SUBSURFACE_COLOR),
              (g.channels(tree, "a"), props.MP_OPACITY_MASK), (emissive, props.MP_EMISSIVE_COLOR),
              (g.node("Constant", r=0.85), props.MP_ROUGHNESS)])


def wear(graph):
    # A commandlet can run before the asset registry has scanned a newly assembled plugin.
    lookup = u.load_object(None, "/OpenFootpaths/Materials/MF_FootpathWear.MF_FootpathWear")
    if not lookup:
        raise RuntimeError("Assemble the pinned OpenFootpaths material first")
    return edit.create_material_function_call(graph.mat, lookup, -850, 50)


def ground():
    g = Graph("M_Bank", two_sided=True)
    stone = assets.load_asset("/Game/WaterLab/Scans/river_small_rocks_D")
    color = g.shader("Moss, gravel and worn earth", """
float3 gravel = Texture2DSample(Stone, StoneSampler, UV).rgb;
float3 detail = Texture2DSample(Stone, StoneSampler, UV.yx * 0.201 + 0.4).rgb;
float3 bank = Tint * (0.4 + 1.65 * gravel + 0.6 * detail);
float grain = dot(gravel, float3(.24, .63, .13));
float edge = saturate(Wear * 5.0) * clamp(1.3 * (grain - .18) + detail.r - .13, -.32, .37);
float path = smoothstep(.04, .82, Wear + edge);
float3 dirt = float3(.089, .049, .022) * (.41 + 2.68 * grain + .89 * detail);
return lerp(bank, dirt, path);
""", 3, Stone=g.node("TextureObject", texture=stone, sampler_type=u.MaterialSamplerType.SAMPLERTYPE_COLOR),
                     UV=g.node("TextureCoordinate"), Tint=g.node("VertexColor"), Wear=wear(g))
    g.finish([(color, props.MP_BASE_COLOR), (g.node("Constant", r=0.90), props.MP_ROUGHNESS)])


def grass():
    g = Graph("M_TrailGrass", two_sided=True)
    settle = g.shader("Settle worn vegetation", """
float k = smoothstep(.03, .62, Wear);
return float3(6.0 * Blade.y * k, 0, -(Blade.x + 4.0) * k);
""", 3, Blade=g.node("TextureCoordinate"), Wear=wear(g))
    normal = g.shader("Light both blade faces", "return float3(0, 0, Facing);", 3, Facing=g.node("TwoSidedSign"))
    g.finish([(g.node("VertexColor"), props.MP_BASE_COLOR), (settle, props.MP_WORLD_POSITION_OFFSET),
              (normal, props.MP_NORMAL), (g.node("Constant", r=.88), props.MP_ROUGHNESS)])


if not assets.does_directory_exist(folder):
    assets.make_directory(folder)
if "-TrailsOnly" not in u.SystemLibrary.get_command_line().split():
    forest()
ground()
grass()
print("PINEWATER_MATERIALS_READY")
