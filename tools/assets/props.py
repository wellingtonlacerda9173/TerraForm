"""Rochas e objetos: um GLB por item com lod0, lod1 e lod2 compartilhando o atlas."""
from pathlib import Path

import numpy as np

from mesh import Atlas, bake, decimate, load_gltf, make_lod, merged, pack_nr, write_glb
from PIL import Image
from textures import tint

ROCK_TRIANGLES = (2400, 580, 116)
STONE_TRIANGLES = (290, 150, 60)


def rock(source, size, target, **extra):
    return dict(source=source, size=size, target=target, contrast=24, chroma=0.5, crease=65) | extra


# size: maior dimensao final em metros. seed: fixa o bake, para regenerar sempre o mesmo arquivo.
PROPS = {
    "boulder_01": rock("namaqualand_boulder_03", 3.5, (136, 84, 60), seed=1000),
    "boulder_02": rock("namaqualand_boulder_04", 3.0, (128, 77, 55), seed=1001),
    "boulder_03": rock("boulder_01", 2.2, (118, 76, 58), seed=1002),
    "boulder_04": rock("moon_rock_04", 2.8, (132, 80, 56), seed=1003),
    "boulder_05": rock("namaqualand_boulder_05", 1.9, (146, 94, 66), seed=1004),
    "boulder_06": rock("namaqualand_boulder_06", 1.3, (112, 70, 52), seed=1005),
    "stone_01": rock("moon_rock_01", 0.45, (134, 84, 60), seed=1009),
    "stone_02": rock("moon_rock_03", 0.28, (122, 76, 55), seed=1010),
    "stone_03": rock("moon_rock_06", 0.19, (142, 92, 66), seed=1011),
    "stone_04": rock("rock_07", 0.38, (116, 72, 52), seed=1012),
    "stone_05": rock("rock_09", 0.50, (108, 68, 52), seed=1013),
    "stone_06": rock("stone_01", 0.16, (138, 88, 62), seed=1014),
}

def sources_for(cache, spec):
    return load_gltf(cache.ph_model(spec["source"]), lambda n: "LOD" not in n or n.endswith("_LOD0"))


def grounded(groups, size):
    """Escala para a dimensao pedida e apoia a base em y=0, centrada."""
    points = np.concatenate([s.tri.reshape(-1, 3) for s in groups[0]])
    low, high = points.min(0), points.max(0)
    scale = size / (high - low).max()
    offset = -scale * np.array([(low[0] + high[0]) / 2, low[1], (low[2] + high[2]) / 2])
    return [[s.transformed(np.eye(3) * scale, offset) for s in group] for group in groups]


def build_prop(cache, assets: Path, name, spec):
    small = name.startswith("stone")
    budget = STONE_TRIANGLES if small else ROCK_TRIANGLES
    sources = sources_for(cache, spec)
    sources, = grounded([sources], spec["size"])
    vertices, faces = merged(sources)
    meshes, v, f = [], vertices, faces
    for target in budget:
        v, f = decimate(v, f, target)
        meshes.append(np.asarray(v, np.float64)[np.asarray(f)])

    lift = meshes[0].reshape(-1, 3)[:, 1].min()
    for level, mesh in enumerate(meshes):
        meshes[level] = mesh - [0, mesh[..., 1].min(), 0]
    sources = [s.transformed(np.eye(3), (0, -lift, 0)) for s in sources]

    points = np.concatenate([m.reshape(-1, 3) for m in meshes] + [s.tri.reshape(-1, 3) for s in sources])
    size = 512 if small else 1024
    atlas = Atlas(points.min(0), points.max(0), 1024)
    lods, views = zip(*(make_lod(mesh, atlas, spec["crease"]) for mesh in meshes))
    color, local, gloss = bake(sources, atlas, lods[0], views[0], np.random.default_rng(spec["seed"]))

    used = np.zeros(color.shape[:2], bool)
    for v in range(6):
        (x0, y0), (w, h) = atlas.origin[v].astype(int), ((atlas.high[v] - atlas.low[v]) * atlas.scale).astype(int)
        used[y0:y0 + h, x0:x0 + w] = True
    flat = tint(color[used], spec["target"], spec["contrast"], spec["chroma"])
    color[used] = flat
    color[~used] = spec["target"]

    albedo = Image.fromarray(np.clip(color, 0, 255).astype(np.uint8)).resize((size, size), Image.LANCZOS)
    normal = pack_nr(local, gloss, 256 if small else 512)
    write_glb(assets / "models" / "props" / f"{name}.glb", list(lods), albedo, normal, name)
    print("prop", name, [lod.triangles for lod in lods])


def build_all(cache, assets: Path, only=None):
    (assets / "models" / "props").mkdir(parents=True, exist_ok=True)
    for name, spec in PROPS.items():
        if only and name not in only:
            continue
        build_prop(cache, assets, name, spec)
