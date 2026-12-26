# -*- coding: utf-8 -*-
"""P12: author the original UE grass wind / colour master material and material instances with MaterialEditingLibrary.

Run (UnrealEditor closed):
  UnrealEditor-Cmd.exe D:\\ai_game\\AITown.uproject -run=pythonscript ^
      -script="D:\\ai_game\\Tools\\Unreal\\build_grass_materials.py" -unattended -nosplash

Creates (all under /Game/AITown/Art/Created/Grass/Materials):
  M_Grass_MeadowWind          opaque, DefaultLit, TwoSided, UsedWithInstancedStaticMeshes. True vertex WPO wind.
  M_Meadow_GroundTint         translucent unlit soft radial colour patch (secondary ground tint overlay).
  MI_Grass_Meadow / _Shade / _Dry      blade palette defaults (runtime MIDs re-apply GrassTuning.json values)
  MI_Flower_* / MI_Reed_*              blossom / heart / foliage / reed defaults
  MI_Meadow_GroundTint_Warm/_Cool/_Gold
Report: Saved/Review/GrassSample/material_build_report.json

Wind channel facts (measured on the raw GLBs, see Art/Created/Production/Grass/manifest.md):
  Blender glTF exporter wrote TEXCOORD_0.y = 1 - windWeight; COLOR_0 = (height, windWeight, per-element random, 1), linear.
  The material therefore has explicit source switches (scalars, runtime-set):
      WeightFromVertexColor  1 = use COLOR_0.G (canonical), 0 = use UV0.y with InvertUVWind
      InvertUVWind           1 = wind = 1 - UV0.y (raw GLB convention), 0 = wind = UV0.y
      UseVertexColorRandom   1 = COLOR_0.B per-element random, 0 = deterministic position hash + per-instance variation
  C++ (ATownMeadowLayer) sets these from the in-game vertex-buffer audit (FTownMeadowTest logs the measured channels).
"""
import json
import os
import traceback

import unreal

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
MAT_DIR = "/Game/AITown/Art/Created/Grass/Materials"
REPORT_PATH = os.path.join(ROOT, "Saved", "Review", "GrassSample", "material_build_report.json")
REPORT = {"materials": [], "instances": [], "errors": []}
MEL = unreal.MaterialEditingLibrary


def log(msg):
    unreal.log("[AITownGrassMat] " + str(msg))


def lin(hexstr):
    """sRGB hex -> linear RGBA tuple for UE colour parameters."""
    h = hexstr.lstrip("#")
    out = []
    for i in (0, 2, 4):
        c = int(h[i:i + 2], 16) / 255.0
        out.append(c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4)
    return [round(v, 5) for v in out] + [1.0]


def lc(hexstr):
    r, g, b, a = lin(hexstr)
    return unreal.LinearColor(r, g, b, a)


def scalar(mat, name, default, x, y, group="Wind"):
    e = MEL.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, x, y)
    e.set_editor_property("parameter_name", name)
    e.set_editor_property("default_value", float(default))
    try:
        e.set_editor_property("group", group)
    except Exception:
        pass
    return e


def vector(mat, name, hexstr, x, y, group="Color"):
    e = MEL.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, x, y)
    e.set_editor_property("parameter_name", name)
    e.set_editor_property("default_value", lc(hexstr))
    try:
        e.set_editor_property("group", group)
    except Exception:
        pass
    return e


def custom(mat, code, out_type, inputs, x, y, desc=""):
    e = MEL.create_material_expression(mat, unreal.MaterialExpressionCustom, x, y)
    e.set_editor_property("code", code)
    e.set_editor_property("output_type", out_type)
    e.set_editor_property("description", desc or "GrassCustom")
    arr = []
    for name, expr in inputs:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", name)
        arr.append(ci)
    e.set_editor_property("inputs", arr)
    # UE 5.9 Python: CustomInput.input is protected; the supported route is to declare the pins then connect by name.
    for name, expr in inputs:
        if not MEL.connect_material_expressions(expr, "", e, name):
            raise RuntimeError("Custom input connection failed: %s (%s)" % (name, desc))
    return e


WPO_CODE = r"""
// P12 original grass wind: root (weight 0) never moves; motion grows toward the tip.
// Wind weight: canonical COLOR_0.G, with a UV0.y fallback and an explicit inversion switch.
float wc = saturate(VCol.g);
float wUV = saturate(InvertUVWind > 0.5 ? (1.0 - UV.y) : UV.y);
float w = lerp(wUV, wc, saturate(WeightFromVertexColor));
w = saturate(w);
float t = Time * max(WindSpeed, 0.0);
float2 dir = float2(cos(radians(WindDirectionDeg)), sin(radians(WindDirectionDeg)));
float2 perp = float2(-dir.y, dir.x);
float k = 6.2831853 / max(WaveLengthCm, 1.0);
float basePhase = dot(WPos.xy, dir) * k;
// per-element random: COLOR_0.B when available, else a stable per-tuft hash
float hashRand = frac(sin(dot(WPos.xy, float2(12.9898, 78.233))) * 43758.5453);
float elem = lerp(hashRand, saturate(VCol.b), saturate(UseVertexColorRandom));
float elemPhase = elem * 6.2831853;
// travelling gust wave across the meadow + a detuned slower wave + slow gust envelope
float wave = sin(basePhase - t * 1.35 + elemPhase * 0.7);
float wave2 = sin(basePhase * 0.57 - t * 2.05 + elemPhase * 1.3 + 1.7);
float gust = 0.5 + 0.5 * sin(basePhase * 0.31 - t * 0.47 + 0.9);
float gustMod = lerp(1.0, gust, saturate(GustStrength));
float sway = (wave * 0.68 + wave2 * 0.32) * gustMod;
float steady = 0.30 + 0.70 * (0.5 + 0.5 * sin(basePhase * 0.43 - t * 0.55 + elemPhase * 0.5 + 2.1));
// small high-frequency flutter at the tips
float flutter = sin(t * 3.3 + elemPhase * 2.0 + WPos.x * 0.019) * 0.6 + sin(t * 5.1 + elemPhase * 3.1 + WPos.y * 0.023) * 0.4;
float amp = max(AmplitudeCm, 0.0) * max(WindStrength, 0.0) * pow(w, 1.25);
float flutterScale = saturate(FlutterCm / max(AmplitudeCm, 0.01));
float sideAmt = amp * (sway * 0.52 + flutter * flutterScale * 0.42);
float along = amp * steady * 0.95;
float3 offset = float3(0.0, 0.0, 0.0);
offset.xy = dir * along + perp * sideAmt;
// tips dip slightly while leaning so the blade does not visibly stretch
offset.z = -amp * (steady * 0.20 + abs(sideAmt) / max(amp, 0.0001) * 0.10);
return offset * step(0.00001, w);
"""

COLOR_CODE = r"""
// P12 original root->tip gradient colour, driven by UV0.x (per-element 0 root .. 1 tip), not baked vertex colour.
float grad = saturate(pow(saturate(UV.x), ColorGamma));
float3 c = lerp(RootColor, TipColor, grad);
float dry = saturate(Dryness);
float3 dryCol = lerp(RootColor * 0.62 + DryTipColor * 0.38, DryTipColor, grad);
c = lerp(c, dryCol, dry * saturate(0.22 + 0.78 * grad));
// per-element tone variation (COLOR_0.B when present, otherwise stable per-tuft hash)
float hashRand = frac(sin(dot(WPos.xy, float2(12.9898, 78.233))) * 43758.5453);
float elem = lerp(hashRand, saturate(VCol.b), saturate(UseVertexColorRandom));
float vary = lerp(0.82, 1.12, elem);
c *= vary * max(Brightness, 0.0);
c *= Tint;
return c;
"""

TINT_OPACITY_CODE = r"""
// soft radial patch so colour overlays never show a hard edge
float2 p = UV * 2.0 - 1.0;
float r2 = dot(p, p);
float falloff = saturate(1.0 - r2);
return pow(falloff, max(FalloffPower, 0.5)) * saturate(Opacity);
"""

TINT_EMISSIVE_CODE = r"""
return Color * max(Brightness, 0.0);
"""


def build_master():
    at = unreal.AssetToolsHelpers.get_asset_tools()
    mat = at.create_asset("M_Grass_MeadowWind", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
    if not mat:
        raise RuntimeError("create_asset M_Grass_MeadowWind returned None")
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    mat.set_editor_property("used_with_static_mesh", True)
    try:
        mat.set_editor_property("opacity_mask_clip_default", 0.5)
    except Exception:
        pass

    uv = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1900, 0)
    uv.set_editor_property("coordinate_index", 0)
    vcol = MEL.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -1900, 160)
    wpos = MEL.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -1900, 320)
    time = MEL.create_material_expression(mat, unreal.MaterialExpressionTime, -1900, 480)

    # --- source switches ---
    p_weight_vc = scalar(mat, "WeightFromVertexColor", 1.0, -1600, 620, "Channels")
    p_invert_uv = scalar(mat, "InvertUVWind", 1.0, -1600, 700, "Channels")
    p_rand_vc = scalar(mat, "UseVertexColorRandom", 1.0, -1600, 780, "Channels")

    # --- wind parameters ---
    p_strength = scalar(mat, "WindStrength", 1.0, -1600, -100, "Wind")
    p_speed = scalar(mat, "WindSpeed", 1.0, -1600, -20, "Wind")
    p_dir = scalar(mat, "WindDirectionDeg", 38.0, -1600, 60, "Wind")
    p_amp = scalar(mat, "AmplitudeCm", 6.5, -1600, 140, "Wind")
    p_flutter = scalar(mat, "FlutterCm", 2.0, -1600, 220, "Wind")
    p_wave = scalar(mat, "WaveLengthCm", 240.0, -1600, 300, "Wind")
    p_gust = scalar(mat, "GustStrength", 0.55, -1600, 380, "Wind")

    # --- colour parameters ---
    p_root = vector(mat, "RootColor", "#1F4A24", -1600, -300, "Color")
    p_tip = vector(mat, "TipColor", "#9BCB52", -1600, -220, "Color")
    p_drytip = vector(mat, "DryTipColor", "#D8C26A", -1600, -140, "Color")
    p_dry = scalar(mat, "Dryness", 0.0, -1600, 860, "Color")
    p_bright = scalar(mat, "Brightness", 1.0, -1600, 940, "Color")
    p_tint = vector(mat, "Tint", "#FFFFFF", -1600, -60, "Color")
    p_gamma = scalar(mat, "ColorGamma", 0.85, -1600, 1020, "Color")
    p_rough = scalar(mat, "Roughness", 0.82, -1600, 1100, "Surface")
    p_spec = scalar(mat, "Specular", 0.22, -1600, 1180, "Surface")

    wpo = custom(mat, WPO_CODE, unreal.CustomMaterialOutputType.CMOT_FLOAT3, [
        ("UV", uv), ("VCol", vcol), ("WPos", wpos), ("Time", time),
        ("WeightFromVertexColor", p_weight_vc), ("InvertUVWind", p_invert_uv), ("UseVertexColorRandom", p_rand_vc),
        ("WindStrength", p_strength), ("WindSpeed", p_speed), ("WindDirectionDeg", p_dir), ("AmplitudeCm", p_amp),
        ("FlutterCm", p_flutter), ("WaveLengthCm", p_wave), ("GustStrength", p_gust),
    ], -700, -120, "P12_WindWorldPositionOffset")
    base = custom(mat, COLOR_CODE, unreal.CustomMaterialOutputType.CMOT_FLOAT3, [
        ("UV", uv), ("VCol", vcol), ("WPos", wpos),
        ("RootColor", p_root), ("TipColor", p_tip), ("DryTipColor", p_drytip), ("Dryness", p_dry),
        ("Brightness", p_bright), ("Tint", p_tint), ("ColorGamma", p_gamma), ("UseVertexColorRandom", p_rand_vc),
    ], -700, 260, "P12_RootTipColor")

    ok = []
    ok.append(("WPO", MEL.connect_material_property(wpo, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)))
    ok.append(("BASE", MEL.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)))
    ok.append(("ROUGH", MEL.connect_material_property(p_rough, "", unreal.MaterialProperty.MP_ROUGHNESS)))
    ok.append(("SPEC", MEL.connect_material_property(p_spec, "", unreal.MaterialProperty.MP_SPECULAR)))
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat, False)
    REPORT["materials"].append({"path": mat.get_path_name(), "connections": ok, "twoSided": True, "wpo": True})
    log("MASTER %s connections=%s" % (mat.get_path_name(), ok))
    return mat


def build_ground_tint_master():
    at = unreal.AssetToolsHelpers.get_asset_tools()
    mat = at.create_asset("M_Meadow_GroundTint", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
    if not mat:
        raise RuntimeError("create_asset M_Meadow_GroundTint returned None")
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("two_sided", False)
    mat.set_editor_property("used_with_static_mesh", True)
    try:
        mat.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_UNLIT)
    except Exception:
        pass
    uv = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1100, 0)
    p_color = vector(mat, "Color", "#D8E38A", -1100, 160, "Tint")
    p_opacity = scalar(mat, "Opacity", 0.16, -1100, 260, "Tint")
    p_power = scalar(mat, "FalloffPower", 1.7, -1100, 340, "Tint")
    p_bright = scalar(mat, "Brightness", 1.0, -1100, 420, "Tint")
    emissive = custom(mat, TINT_EMISSIVE_CODE, unreal.CustomMaterialOutputType.CMOT_FLOAT3, [
        ("Color", p_color), ("Brightness", p_bright)], -600, 100, "P12_GroundTintEmissive")
    opacity = custom(mat, TINT_OPACITY_CODE, unreal.CustomMaterialOutputType.CMOT_FLOAT1, [
        ("UV", uv), ("Opacity", p_opacity), ("FalloffPower", p_power)], -600, 320, "P12_GroundTintSoftMask")
    ok = []
    ok.append(("EMISSIVE", MEL.connect_material_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)))
    ok.append(("OPACITY", MEL.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY)))
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat, False)
    REPORT["materials"].append({"path": mat.get_path_name(), "connections": ok, "translucentUnlitTint": True})
    log("TINTMASTER %s connections=%s" % (mat.get_path_name(), ok))
    return mat


def create_mi(name, parent, scalars, vectors):
    at = unreal.AssetToolsHelpers.get_asset_tools()
    mi = at.create_asset(name, MAT_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    if not mi:
        raise RuntimeError("create_asset " + name + " returned None")
    MEL.set_material_instance_parent(mi, parent)
    for k, v in scalars.items():
        MEL.set_material_instance_scalar_parameter_value(mi, k, float(v))
    for k, v in vectors.items():
        MEL.set_material_instance_vector_parameter_value(mi, k, lc(v) if isinstance(v, str) else unreal.LinearColor(*v))
    MEL.update_material_instance(mi)
    unreal.EditorAssetLibrary.save_loaded_asset(mi, False)
    REPORT["instances"].append({"path": mi.get_path_name(), "parent": parent.get_path_name(), "scalars": scalars, "vectors": vectors})
    return mi


def main():
    log("ROOT=" + ROOT)
    ed = unreal.EditorAssetLibrary
    if ed.does_directory_exist(MAT_DIR):
        ed.delete_directory(MAT_DIR)
    master = build_master()
    tint_master = build_ground_tint_master()

    wind = {"WindStrength": 1.0, "WindSpeed": 1.0, "WindDirectionDeg": 38.0, "AmplitudeCm": 6.5, "FlutterCm": 2.0,
            "WaveLengthCm": 240.0, "GustStrength": 0.55, "WeightFromVertexColor": 1.0, "InvertUVWind": 1.0,
            "UseVertexColorRandom": 1.0, "ColorGamma": 0.85, "Roughness": 0.82, "Specular": 0.22, "Brightness": 1.0}
    # palette MIs (default colours; the client re-applies values from GrassTuning.json to MIDs at runtime)
    create_mi("MI_Grass_Meadow", master, dict(wind, Dryness=0.0), {"RootColor": "#1F4A24", "TipColor": "#9BCB52", "DryTipColor": "#D8C26A", "Tint": "#FFFFFF"})
    create_mi("MI_Grass_Shade", master, dict(wind, Dryness=0.05, Brightness=0.92), {"RootColor": "#123B2B", "TipColor": "#2F7F55", "DryTipColor": "#9A8A4C", "Tint": "#FFFFFF"})
    create_mi("MI_Grass_Dry", master, dict(wind, Dryness=0.35, AmplitudeCm=7.5), {"RootColor": "#6B4A1F", "TipColor": "#D9A94E", "DryTipColor": "#EBC56B", "Tint": "#FFFFFF"})
    # flowers (batch 2)
    petal_amp = dict(wind, AmplitudeCm=5.8, FlutterCm=1.8, ColorGamma=0.8)
    create_mi("MI_Flower_WhitePetal", master, dict(petal_amp, Dryness=0.0), {"RootColor": "#E8E0C8", "TipColor": "#FFF9EC", "DryTipColor": "#F2E2A8", "Tint": "#FFFFFF"})
    create_mi("MI_Flower_PinkPetal", master, dict(petal_amp, Dryness=0.0), {"RootColor": "#E36A9A", "TipColor": "#FFB1CE", "DryTipColor": "#F5C0A0", "Tint": "#FFFFFF"})
    create_mi("MI_Flower_YellowPetal", master, dict(petal_amp, Dryness=0.0), {"RootColor": "#E6B32E", "TipColor": "#FFE36A", "DryTipColor": "#F4D88A", "Tint": "#FFFFFF"})
    create_mi("MI_Flower_Heart", master, dict(petal_amp, Dryness=0.0), {"RootColor": "#D78B22", "TipColor": "#FFD35C", "DryTipColor": "#F5D27A", "Tint": "#FFFFFF"})
    create_mi("MI_Flower_Foliage", master, dict(wind, AmplitudeCm=5.2, FlutterCm=1.4, Dryness=0.0), {"RootColor": "#234D2A", "TipColor": "#6FAB48", "DryTipColor": "#A7B45F", "Tint": "#FFFFFF"})
    create_mi("MI_Reed_Foliage", master, dict(wind, AmplitudeCm=8.5, FlutterCm=2.4, Dryness=0.08), {"RootColor": "#2C4A25", "TipColor": "#9AAD58", "DryTipColor": "#C7B36B", "Tint": "#FFFFFF"})
    create_mi("MI_Reed_Spike", master, dict(wind, AmplitudeCm=8.5, FlutterCm=1.4, Dryness=0.15), {"RootColor": "#5A3A1E", "TipColor": "#A9733A", "DryTipColor": "#C79A5A", "Tint": "#FFFFFF"})
    # ground tint patches
    for name, color, opacity in (("MI_Meadow_GroundTint_Warm", "#E6E08A", 0.15), ("MI_Meadow_GroundTint_Cool", "#5D7F3F", 0.17), ("MI_Meadow_GroundTint_Gold", "#E3B65C", 0.14)):
        create_mi(name, tint_master, {"Opacity": opacity, "FalloffPower": 1.7, "Brightness": 1.0}, {"Color": color})

    # Save + report parameter surface.
    try:
        REPORT["scalarParameters"] = sorted(str(n) for n in MEL.get_scalar_parameter_names(master))
        REPORT["vectorParameters"] = sorted(str(n) for n in MEL.get_vector_parameter_names(master))
        REPORT["materialUsage"] = {k: bool(master.get_editor_property(k)) for k in ("used_with_instanced_static_meshes", "two_sided")}
    except Exception as exc:  # noqa: BLE001
        REPORT["parameterProbeError"] = repr(exc)
    os.makedirs(os.path.dirname(REPORT_PATH), exist_ok=True)
    with open(REPORT_PATH, "w", encoding="utf-8") as fp:
        json.dump(REPORT, fp, indent=1)
    log("DONE materials=%d instances=%d errors=%d report=%s" % (len(REPORT["materials"]), len(REPORT["instances"]), len(REPORT["errors"]), REPORT_PATH))


try:
    main()
except Exception:  # noqa: BLE001
    err = traceback.format_exc()
    REPORT["errors"].append(err)
    log("FATAL\n" + err)
    os.makedirs(os.path.dirname(REPORT_PATH), exist_ok=True)
    with open(REPORT_PATH, "w", encoding="utf-8") as fp:
        json.dump(REPORT, fp, indent=1)
