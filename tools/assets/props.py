"""Rochas e objetos: um GLB por item com lod0, lod1 e lod2 compartilhando o atlas."""
from pathlib import Path

import numpy as np

import procedural
from mesh import (Atlas, bake, decimate, face_cross, load_gltf, make_lod, merged, pack_nr, unit, write_glb)
from PIL import Image
from textures import tint

ROCK_TRIANGLES = (2400, 580, 116)
STONE_TRIANGLES = (290, 150, 60)


def rock(source, size, target, **extra):
    return dict(source=source, size=size, target=target, contrast=24, chroma=0.5, crease=65) | extra


def item(source, size, **extra):
    return dict(source=source, size=size, crease=38, saturation=0.7) | extra


# size: maior dimensao final em metros.
PROPS = {
    "boulder_01": rock("namaqualand_boulder_03", 3.5, (136, 84, 60)),
    "boulder_02": rock("namaqualand_boulder_04", 3.0, (128, 77, 55)),
    "boulder_03": rock("boulder_01", 2.2, (118, 76, 58)),
    "boulder_04": rock("moon_rock_04", 2.8, (132, 80, 56)),
    "boulder_05": rock("namaqualand_boulder_05", 1.9, (146, 94, 66)),
    "boulder_06": rock("namaqualand_boulder_06", 1.3, (112, 70, 52)),
    "outcrop_01": rock("namaqualand_cliff_01", 8.5, (132, 80, 57)),
    "outcrop_02": rock("namaqualand_cliff_02", 12.0, (124, 76, 55)),
    "outcrop_03": rock("rock_face_01", 6.5, (138, 86, 62)),
    "stone_01": rock("moon_rock_01", 0.45, (134, 84, 60)),
    "stone_02": rock("moon_rock_03", 0.28, (122, 76, 55)),
    "stone_03": rock("moon_rock_06", 0.19, (142, 92, 66)),
    "stone_04": rock("rock_07", 0.38, (116, 72, 52)),
    "stone_05": rock("rock_09", 0.50, (108, 68, 52)),
    "stone_06": rock("stone_01", 0.16, (138, 88, 62)),
    "crate_01": item("old_military_crate", 0.95, nodes=lambda n: n.endswith("_a")),
    "crate_02": item("plastic_container", 0.95),
    "crate_03": item("industrial_pastic_container", 0.85, target=(150, 144, 132), contrast=26),
    "barrel_01": item("barrel_03", 0.95, target=(112, 112, 108), contrast=24),
    "barrel_02": item("propane_tank", 0.9),
    "container_01": dict(size=None, crease=30),
    "debris_01": dict(size=None, crease=45),
    "debris_02": dict(size=None, crease=45),
}


def sources_for(cache, name, spec):
    pick = spec.get("nodes", lambda n: "LOD" not in n or n.endswith("_LOD0"))
    return load_gltf(cache.ph_model(spec["source"]), pick)


def close_shell(sources):
    """Paredoes escaneados so tem a face da frente; uma copia girada 180 graus fecha o verso."""
    tri = np.concatenate([s.tri for s in sources])
    mean = face_cross(tri).sum(0) / np.linalg.norm(face_cross(tri), axis=1).sum()
    heading = np.array([mean[0], 0, mean[2]])
    if np.linalg.norm(heading) < 0.15:
        return sources
    x, _, z = unit(heading)
    facing = np.array([[z, 0, -x], [0, 1, 0], [x, 0, z]])
    front = [s.transformed(facing) for s in sources]
    points = np.concatenate([s.tri for s in front]).reshape(-1, 3)
    middle = (points.min(0) + points.max(0)) / 2
    depth = np.ptp(points[:, 2])
    shift = np.array([-middle[0], 0, -np.median(points[:, 2]) + 0.22 * depth])
    front = [s.transformed(np.eye(3), shift) for s in front]
    turn = np.diag([-1.0, 1.0, -1.0])
    return front + [s.transformed(turn) for s in front]


def grounded(groups, size):
    """Escala para a dimensao pedida e apoia a base em y=0, centrada."""
    points = np.concatenate([s.tri.reshape(-1, 3) for s in groups[0]])
    low, high = points.min(0), points.max(0)
    scale = size / (high - low).max() if size else 1.0
    offset = -scale * np.array([(low[0] + high[0]) / 2, low[1], (low[2] + high[2]) / 2])
    return [[s.transformed(np.eye(3) * scale, offset) for s in group] for group in groups]


def build_prop(cache, assets: Path, name, spec, rng):
    small = name.startswith("stone")
    budget = STONE_TRIANGLES if small else ROCK_TRIANGLES
    if "source" in spec:
        sources = sources_for(cache, name, spec)
        if name.startswith("outcrop"):
            sources = close_shell(sources)
        sources, = grounded([sources], spec["size"])
        vertices, faces = merged(sources)
        meshes, v, f = [], vertices, faces
        for target in budget:
            v, f = decimate(v, f, target)
            meshes.append(np.asarray(v, np.float64)[np.asarray(f)])
    else:
        generator = procedural.GENERATORS[name]
        groups = grounded([generator(assets, level) for level in range(3)], spec["size"])
        sources = groups[0]
        meshes = [np.concatenate([s.tri for s in group]) for group in groups]
        for level, target in enumerate(ROCK_TRIANGLES):
            if len(meshes[level]) > target * 1.04:
                v, index = np.unique(np.round(meshes[level].reshape(-1, 3), 5), axis=0, return_inverse=True)
                v, f = decimate(v, index.reshape(-1, 3), target)
                meshes[level] = np.asarray(v, np.float64)[np.asarray(f)]

    lift = meshes[0].reshape(-1, 3)[:, 1].min()
    for level, mesh in enumerate(meshes):
        meshes[level] = mesh - [0, mesh[..., 1].min(), 0]
    sources = [s.transformed(np.eye(3), (0, -lift, 0)) for s in sources]

    points = np.concatenate([m.reshape(-1, 3) for m in meshes] + [s.tri.reshape(-1, 3) for s in sources])
    size = 512 if small else 1024
    atlas = Atlas(points.min(0), points.max(0), 1024)
    lods, views = zip(*(make_lod(mesh, atlas, spec["crease"]) for mesh in meshes))
    color, local, gloss = bake(sources, atlas, lods[0], views[0], rng)

    if "target" in spec:
        used = np.zeros(color.shape[:2], bool)
        for v in range(6):
            (x0, y0), (w, h) = atlas.origin[v].astype(int), ((atlas.high[v] - atlas.low[v]) * atlas.scale).astype(int)
            used[y0:y0 + h, x0:x0 + w] = True
        flat = tint(color[used], spec["target"], spec["contrast"], spec.get("chroma", 0.2))
        color[used] = flat
        color[~used] = spec["target"]
    elif "saturation" in spec:
        grey = color @ np.array([0.2126, 0.7152, 0.0722], np.float32)
        color = grey[..., None] + (color - grey[..., None]) * spec["saturation"]

    albedo = Image.fromarray(np.clip(color, 0, 255).astype(np.uint8)).resize((size, size), Image.LANCZOS)
    normal = pack_nr(local, gloss, 256 if small else 512)
    write_glb(assets / "models" / "props" / f"{name}.glb", list(lods), albedo, normal, name)
    print("prop", name, [lod.triangles for lod in lods])


def build_all(cache, assets: Path, only=None):
    (assets / "models" / "props").mkdir(parents=True, exist_ok=True)
    for index, (name, spec) in enumerate(PROPS.items()):
        if only and name not in only:
            continue
        build_prop(cache, assets, name, spec, np.random.default_rng(1000 + index))
