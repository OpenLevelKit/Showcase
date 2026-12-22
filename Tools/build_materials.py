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
    scan = "/Game/WaterLab/Scans/river_small_rocks_"
    kinds = u.MaterialSamplerType
    def tex(suffix, kind):
        return g.node("TextureObject", texture=assets.load_asset(scan + suffix), sampler_type=kind)
    wet = g.node("ScalarParameter", parameter_name="WetBank", default_value=0.0)
    uv = g.node("TextureCoordinate")
    layer = g.node("VertexColor")  # Moss, rock and snow weights from ValleyTerrain.cpp.
    worn = g.shader("Moss, gravel and worn earth", """
float3 gravel = Texture2DSample(Stone, StoneSampler, UV).rgb;
float3 detail = Texture2DSample(Stone, StoneSampler, UV.yx * 0.201 + 0.4).rgb;
float3 tint = lerp(float3(.065,.047,.026), float3(.021,.058,.015), Layer.r);
tint = lerp(lerp(tint, float3(.076,.115,.142), Layer.g), float3(.82,.87,.89), Layer.b);
float3 bank = tint * (0.4 + 1.65 * gravel + 0.6 * detail);
float grain = dot(gravel, float3(.24, .63, .13));
float edge = saturate(Wear * 5.0) * clamp(1.3 * (grain - .18) + detail.r - .13, -.32, .37);
float path = smoothstep(.04, .82, Wear + edge);
float3 dirt = float3(.089, .049, .022) * (.41 + 2.68 * grain + .89 * detail);
// Rain darkens the path optically without writing to the wear field.
float damp = Wet * (1.0 - Layer.b);
return float4(lerp(bank, dirt, path) * (1.0 - damp*(.22+.26*path)), path);
""", 4, Stone=tex("D", kinds.SAMPLERTYPE_COLOR), UV=uv, Layer=layer, Wear=wear(g), Wet=wet)
    relief = g.shader("Two sizes of stone", """
// Slopes add. Swapping UV swaps the two slopes and keeps the relief outward.
float3 a = UnpackNormalMap(Texture2DSample(Relief, ReliefSampler, UV)).xyz;
float3 b = UnpackNormalMap(Texture2DSample(Relief, ReliefSampler, UV.yx * 0.201 + 0.4)).xyz;
float keep = lerp(1.0, .6, Path) * (1.0 - .8 * Layer.b);
float2 slope = keep * (.5 * a.xy / max(a.z, .1414) + .2 * b.yx / max(b.z, .1414));
// Roughness regains the slope variance removed by mips. Measured from the 2K map.
float2 dx = ddx(UV) * 2048.0, dy = ddy(UV) * 2048.0;
float longest = max(dot(dx, dx), dot(dy, dy));
float area = max(abs(dx.x * dy.y - dx.y * dy.x), longest * .125);
float2 mip = max(0.0, .5 * log2(max(area, 1.0)) - float2(0.0, 2.31));
float2 lost = 1.0 - exp(-mip * (.2 + .07 * mip));
// Slope variance of the 2K map after normalising RGB, as the texture build does.
float variance = .60 * keep * keep * dot(lost, float2(.25, .04));
return float4(slope, variance, Texture2DSample(Rough, RoughSampler, UV).r);
""", 4, Relief=tex("N", kinds.SAMPLERTYPE_NORMAL), Rough=tex("R", kinds.SAMPLERTYPE_LINEAR_COLOR),
                    UV=uv, Layer=layer, Path=g.channels(worn, "a"))
    normal = g.shader("Ground normal", "return normalize(float3(S.xy, 1.0));", 3, S=relief)
    rough = g.shader("Filtered roughness", """
float r = lerp(S.w, .48, Wet * (1.0 - Layer.b));
return pow(saturate(r*r*r*r + S.z), .25);
""", 1, S=relief, Layer=layer, Wet=wet)
    # A water film has F0 near .02. Dry mineral keeps the engine default of .04.
    shine = g.shader("Water film", "return lerp(.5, .255, Wet * (1.0 - Layer.b));", 1, Layer=layer, Wet=wet)
    g.finish([(g.channels(worn, "rgb"), props.MP_BASE_COLOR), (normal, props.MP_NORMAL),
              (rough, props.MP_ROUGHNESS), (shine, props.MP_SPECULAR)])


if not assets.does_directory_exist(folder):
    assets.make_directory(folder)
if "-TrailsOnly" not in u.SystemLibrary.get_command_line().split():
    forest()
ground()
print("PINEWATER_MATERIALS_READY")
