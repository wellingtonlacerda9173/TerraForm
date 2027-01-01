"""Materiais de terreno e construcao: albedo JPG + NRH (normal XY, rugosidade, altura)."""
from pathlib import Path

import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter

import synth

SIZE = 1024
LUMA = np.array([0.2126, 0.7152, 0.0722], np.float32)

# source: ("ph"|"acg", id) ou ("synth", nome), que ja sai na cor final e ignora os ajustes. target: cor media sRGB. contrast: desvio de luminancia (0-255).
# chroma: fracao da variacao de matiz original. rough: (media, amplitude). relief: ganho do normal.
MARS = dict(chroma=0.45, flatten=0.8)
TERRAIN = {
    "regolith": dict(source=("ph", "red_laterite_soil_stones"), target=(138, 82, 56), contrast=17, **MARS),
    "sand": dict(source=("ph", "aerial_beach_01"), target=(172, 116, 74), contrast=12, rough=(0.92, 0.6), **MARS),
    "dirt": dict(source=("ph", "red_dirt_mud_01"), target=(114, 68, 47), contrast=16, **MARS),
    "rock": dict(source=("ph", "rock_face_03"), target=(132, 78, 57), contrast=23, **MARS),
    "gravel": dict(source=("ph", "gray_rocks"), target=(124, 87, 68), contrast=24, **MARS),
    "basalt": dict(source=("synth", "basalt")),
    "snow": dict(source=("synth", "snow")),
    "ice": dict(source=("synth", "ice")),
    "grass": dict(source=("acg", "Ground037"), target=(96, 100, 55), contrast=19, chroma=0.7, flatten=0.8),
    "mud": dict(source=("ph", "brown_mud_02"), target=(84, 54, 39), contrast=14, chroma=0.35, flatten=0.8,
                rough=(0.55, 0.8)),
}
BUILD = {
    "panel_white": dict(source=("synth", "panel_white")),
    "panel_dark": dict(source=("ph", "metal_plate_02"), target=(62, 63, 66), contrast=11, chroma=0.2,
                       flatten=0.7, rough=(0.5, 0.7)),
    "metal_worn": dict(source=("synth", "metal_worn")),
    "concrete": dict(source=("ph", "brushed_concrete"), target=(128, 121, 112), contrast=11, chroma=0.3,
                     flatten=0.85),
    "grate": dict(source=("acg", "MetalWalkway012"), target=(92, 89, 85), contrast=34, chroma=0.15,
                  flatten=0.5, rough=(0.5, 0.6)),
    "rubber": dict(source=("acg", "Rubber004"), target=(42, 42, 45), contrast=5, chroma=0.2, flatten=0.9),
    "alien": dict(source=("acg", "MetalPlates006"), veins=("acg", "Onyx013"), target=(48, 58, 56), contrast=12,
                  chroma=0.3, flatten=0.8, rough=(0.36, 0.7)),
}


def tint(rgb, target, contrast, chroma=0.4, max_gain=1.8):
    """Leva as cores a uma media/contraste alvo preservando parte da variacao de matiz."""
    target = np.asarray(target, np.float32)
    lum = rgb @ LUMA
    gain = min(contrast / max(float(lum.std()), 1e-3), max_gain)
    color = rgb - lum[..., None]
    color = color - color.reshape(-1, 3).mean(0)
    detail = (lum - lum.mean())[..., None] * gain
    return np.clip(target + detail * (target / (target @ LUMA)) ** 0.6 + color * chroma, 0, 255)


def _fit(image, mode):
    if image.mode.startswith("I"):
        data = np.asarray(image, np.float32)
        image = Image.fromarray((data / max(data.max(), 1) * 255).astype(np.uint8))
    image = image.convert(mode)
    if image.size != (SIZE, SIZE):
        image = image.resize((SIZE, SIZE), Image.LANCZOS)
    return np.asarray(image, np.float32)


def _quantize(channel, step):
    # Descartar bits de ruido reduz o PNG pela metade sem diferenca visivel.
    return np.clip(np.round(channel / step) * step, 0, 255)


def build_material(cache, spec):
    kind, asset = spec["source"]
    maps = synth.build(asset) if kind == "synth" else getattr(cache, f"{kind}_texture")(asset)
    rgb = _fit(maps["color"], "RGB")
    if kind == "synth":
        albedo = rgb
    else:
        lum = rgb @ LUMA
        low = gaussian_filter(lum, 90, mode="wrap")
        rgb = np.clip(rgb - (spec["flatten"] * (low - lum.mean()))[..., None], 0, 255)
        albedo = tint(rgb, spec["target"], spec["contrast"], spec["chroma"])

    if "veins" in spec:
        veins = _fit(getattr(cache, f"{spec['veins'][0]}_texture")(spec["veins"][1])["color"], "RGB") @ LUMA
        mask = np.clip((veins - np.percentile(veins, 70)) / 70, 0, 1)[..., None]
        albedo = albedo * (1 - 0.6 * mask) + np.array((118, 92, 60), np.float32) * 0.6 * mask

    normal = _fit(maps["normal"], "RGB") / 127.5 - 1
    normal[..., :2] *= spec.get("relief", 1.0)
    normal /= np.linalg.norm(normal, axis=2, keepdims=True)

    rough = _fit(maps["rough"], "L")
    if "rough" in spec:
        mean, amplitude = spec["rough"]
        rough = np.clip(mean * 255 + (rough - rough.mean()) * amplitude, 0, 255)

    height = _fit(maps["height"], "L") if "height" in maps else gaussian_filter(rgb @ LUMA, 2, mode="wrap")
    lo, hi = np.percentile(height, (0.5, 99.5))
    height = np.clip((height - lo) / max(hi - lo, 1e-3) * 255, 0, 255)

    nrh = np.dstack([_quantize((normal[..., 0] + 1) * 127.5, 4), _quantize((normal[..., 1] + 1) * 127.5, 4),
                     _quantize(rough, 6), _quantize(height, 3)]).astype(np.uint8)
    return Image.fromarray(albedo.astype(np.uint8), "RGB"), Image.fromarray(nrh, "RGBA")


def build_all(cache, out: Path):
    for folder, materials in (("terrain", TERRAIN), ("build", BUILD)):
        target = out / "textures" / folder
        target.mkdir(parents=True, exist_ok=True)
        for name, spec in materials.items():
            albedo, nrh = build_material(cache, spec)
            albedo.save(target / f"{name}_albedo.jpg", quality=90, optimize=True)
            nrh.save(target / f"{name}_nrh.png", optimize=True)
            print("textura", folder, name)
