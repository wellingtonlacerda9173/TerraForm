"""Conteiner e destrocos gerados por codigo, texturizados com os materiais ja processados."""
from pathlib import Path

import numpy as np
from PIL import Image

from mesh import Source, corner_normals, face_cross, unit


def _material(assets: Path, name, color=None, rough=None):
    folder = assets / "textures" / "build"
    albedo = np.asarray(Image.open(folder / f"{name}_albedo.jpg").convert("RGB"), np.float32)
    nrh = np.asarray(Image.open(folder / f"{name}_nrh.png"), np.float32)
    if color is not None:
        detail = albedo.mean(2) / albedo.mean()
        albedo = np.clip(np.asarray(color, np.float32) * detail[..., None], 0, 255)
    xy = nrh[..., :2] / 127.5 - 1
    z = np.sqrt(np.clip(1 - (xy ** 2).sum(2), 0, 1))
    normal = (np.dstack([xy, z]) + 1) * 127.5
    return albedo, normal, nrh[..., 2] if rough is None else np.full(z.shape, rough * 255.0)


def _source(tri, material, scale=1.5, crease=35):
    tri = np.asarray(tri, np.float64)
    tri = tri[np.linalg.norm(face_cross(tri), axis=1) > 1e-9]
    axis = np.abs(face_cross(tri)).argmax(1)
    planes = np.array([[2, 1], [0, 2], [0, 1]])[axis]
    uv = np.take_along_axis(tri, np.repeat(planes[:, None], 3, 1), 2) / scale
    uv[..., 1] *= -1
    return Source(tri, corner_normals(tri, crease), uv, *material)


def quad(a, b, c, d):
    return [[a, b, c], [a, c, d]]


def box(center, size, rotation=None):
    h = np.asarray(size) / 2
    r = np.eye(3) if rotation is None else rotation
    p = [np.asarray(center) + r @ (h * [x, y, z]) for x in (-1, 1) for y in (-1, 1) for z in (-1, 1)]
    faces = [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)]
    return [t for f in faces for t in quad(*(p[i] for i in f))]


def tube(start, end, radius, sides, jag=0.0, rng=None):
    start, end = np.asarray(start, float), np.asarray(end, float)
    axis = unit(end - start)
    u = unit(np.cross(axis, [0.3, 1, 0.2]))
    v = np.cross(axis, u)
    ring = [u * np.cos(a) * radius + v * np.sin(a) * radius for a in np.linspace(0, 2 * np.pi, sides + 1)[:-1]]
    tips = [end + axis * (rng.uniform(-jag, jag) if jag else 0) for _ in ring]
    tris = []
    for i in range(sides):
        j = (i + 1) % sides
        tris += quad(start + ring[i], start + ring[j], tips[j] + ring[j], tips[i] + ring[i])
        tris += [[start, start + ring[j], start + ring[i]], [tips[i] + ring[i], tips[j] + ring[j], end - axis * radius * bool(jag)]]
    return tris


def rot(axis, angle):
    x, y, z = unit(np.asarray(axis, float))
    k = np.array([[0, -z, y], [z, 0, -x], [-y, x, 0]])
    return np.eye(3) + np.sin(angle) * k + (1 - np.cos(angle)) * (k @ k)


def corrugated(origin, along, up, out, length, height, ribs, depth=0.05):
    origin, along, up, out = (np.asarray(v, float) for v in (origin, along, up, out))
    step = length / ribs
    profile = [(0, 0)]
    for i in range(ribs):
        profile += [((i + 0.2) * step, 0), ((i + 0.35) * step, -depth), ((i + 0.65) * step, -depth), ((i + 0.8) * step, 0)]
    profile.append((length, 0))
    tris = []
    for (s0, d0), (s1, d1) in zip(profile, profile[1:]):
        a, b = origin + along * s0 + out * d0, origin + along * s1 + out * d1
        tris += quad(a, b, b + up * height, a + up * height)
    return tris


def container(assets: Path, level):
    length, height, width = 6.06, 2.59, 2.44
    hx, hz = length / 2, width / 2
    paint = _material(assets, "panel_white", color=(158, 92, 54), rough=0.6)
    frame = _material(assets, "metal_worn", color=(78, 68, 60))
    stripe = _material(assets, "panel_white", color=(176, 172, 160))
    if level == 2:
        return [_source(box((0, height / 2, 0), (length, height, width)), paint)]

    side, end = (22, 8) if level == 0 else (7, 3)
    inner_l, inner_h = length - 0.2, height - 0.24
    walls = (corrugated((-hx + 0.1, 0.14, hz - 0.03), (1, 0, 0), (0, 1, 0), (0, 0, 1), inner_l, inner_h, side)
             + corrugated((hx - 0.1, 0.14, -hz + 0.03), (-1, 0, 0), (0, 1, 0), (0, 0, -1), inner_l, inner_h, side)
             + corrugated((-hx + 0.03, 0.14, -hz + 0.1), (0, 0, 1), (0, 1, 0), (-1, 0, 0), width - 0.2, inner_h, end)
             + corrugated((-hx + 0.1, height - 0.05, -hz + 0.1), (1, 0, 0), (0, 0, 1), (0, 1, 0), inner_l, width - 0.2, side, 0.03))
    walls += box((hx - 0.08, height / 2, 0), (0.06, inner_h, width - 0.2))

    beams = []
    for y in (0.09, height - 0.07):
        for z in (-hz + 0.06, hz - 0.06):
            beams += box((0, y, z), (length - 0.1, 0.14, 0.12))
        for x in (-hx + 0.06, hx - 0.06):
            beams += box((x, y, 0), (0.12, 0.14, width - 0.1))
    for x in (-hx + 0.07, hx - 0.07):
        for z in (-hz + 0.07, hz - 0.07):
            beams += box((x, height / 2, z), (0.13, height - 0.1, 0.13))
            for y in (0.09, height - 0.09):
                beams += box((x, y, z), (0.19, 0.18, 0.19))
    if level == 0:
        for z in (-0.75, -0.28, 0.28, 0.75):
            beams += tube((hx - 0.01, 0.16, z), (hx - 0.01, height - 0.16, z), 0.025, 6)
            beams += box((hx, 1.1, z + 0.1), (0.04, 0.05, 0.24))
        beams += box((hx - 0.04, height / 2, 0), (0.04, inner_h, 0.03))
    bands = box((0, 1.95, hz - 0.015), (1.8, 0.22, 0.03)) + box((0, 1.95, -hz + 0.015), (1.8, 0.22, 0.03))
    return [_source(walls, paint), _source(beams, frame), _source(bands, stripe)]


def sheet(width, depth, columns, rows, rng_seed, bend, center, rotation):
    """Chapa rasgada: grade curvada, bordas irregulares e espessura real."""
    rng = np.random.default_rng(rng_seed)
    phase = rng.uniform(0, 6.28, 4)

    def point(u, v):
        x, z = (u - 0.5) * width, (v - 0.5) * depth
        y = bend * (4 * (u - 0.5) ** 2) + 0.09 * np.sin(5 * u + phase[0]) * np.sin(4 * v + phase[1])
        ragged = 0.16 * np.sin(11 * v + phase[2]) + 0.09 * np.sin(23 * v + phase[3])
        x *= 1 + ragged * abs(u - 0.5)
        z *= 1 + 0.2 * np.sin(13 * u + phase[2]) * abs(v - 0.5)
        return np.asarray(center) + rotation @ np.array([x, y, z])

    grid = [[point(i / columns, j / rows) for j in range(rows + 1)] for i in range(columns + 1)]
    thick = rotation @ np.array([0, 0.035, 0])
    tris = []
    for i in range(columns):
        for j in range(rows):
            a, b, c, d = grid[i][j], grid[i][j + 1], grid[i + 1][j + 1], grid[i + 1][j]
            tris += quad(a + thick, b + thick, c + thick, d + thick) + quad(d, c, b, a)
    border = ([grid[0][j] for j in range(rows + 1)] + [grid[i][rows] for i in range(1, columns + 1)]
              + [grid[columns][j] for j in range(rows - 1, -1, -1)] + [grid[i][0] for i in range(columns - 1, -1, -1)])
    for a, b in zip(border, border[1:]):
        tris += quad(a, b, b + thick, a + thick)
    return tris


def debris_01(assets: Path, level):
    """Secao de fuselagem caida: chapa curva, nervuras e tubos partidos."""
    hull = _material(assets, "panel_white")
    frame = _material(assets, "metal_worn")
    dark = _material(assets, "panel_dark")
    columns, rows, sides = [(16, 10, 10), (8, 5, 6), (3, 2, 3)][level]
    plates = sheet(2.6, 1.7, columns, rows, 3, 0.7, (0, 0.25, 0), rot((0, 0, 1), 0.18))
    loose = sheet(1.1, 0.8, columns // 2, rows // 2 or 1, 8, 0.15, (1.15, 0.18, 0.95), rot((1, 0, 0.3), -0.3))
    bars = []
    for z in (-0.6, 0.05, 0.62)[:3 if level < 2 else 1]:
        bars += box((-0.1, 0.34, z), (2.5, 0.1, 0.07), rot((0, 0, 1), 0.14))
    rng = np.random.default_rng(5)
    bars += tube((-1.5, 0.12, 0.5), (0.3, 0.75, 0.95), 0.07, sides, 0.08, rng)
    if level < 2:
        bars += tube((0.2, 0.2, -0.95), (1.7, 0.1, -0.55), 0.05, sides, 0.06, rng)
    return [_source(plates, hull, 1.2, 50), _source(loose, dark, 1.0, 50), _source(bars, frame, 0.8, 60)]


def debris_02(assets: Path, level):
    """Trelica retorcida com um tanque rompido."""
    frame = _material(assets, "metal_worn")
    dark = _material(assets, "panel_dark")
    tank = _material(assets, "panel_white", color=(150, 128, 104))
    sides = [16, 8, 4][level]
    rng = np.random.default_rng(11)
    body = tube((-0.9, 0.42, -0.15), (0.55, 0.36, 0.2), 0.45, sides, 0.22, rng)
    ribs = []
    if level < 2:
        for t in (0.15, 0.55):
            c = np.array([-0.9, 0.42, -0.15]) + t * np.array([1.45, -0.06, 0.35])
            ribs += tube(c, c + [0.09, 0, 0.022], 0.48, sides)
    rails = [((-1.2, 0.08, 0.55), (1.6, 0.55, 0.75)), ((-1.0, 0.75, 0.6), (1.45, 1.15, 0.5))]
    girder = []
    for a, b in rails:
        girder += tube(a, b, 0.045, max(sides // 2, 3))
    if level < 2:
        a0, b0, a1, b1 = (np.array(p) for r in rails for p in r)
        steps = 5 if level == 0 else 3
        for i in range(steps):
            low = a0 + (b0 - a0) * i / steps
            high = a1 + (b1 - a1) * (i + 0.6) / steps
            girder += tube(low, high, 0.028, 5 if level == 0 else 3)
    plate = sheet(1.0, 0.9, *[(8, 6), (4, 3), (2, 1)][level], 21, 0.3, (0.95, 0.12, -0.55), rot((1, 0, 1), 0.35))
    return [_source(body, tank, 1.0, 45), _source(ribs or body[:2], dark, 0.8, 45),
            _source(girder, frame, 0.6, 60), _source(plate, dark, 0.9, 50)]


GENERATORS = {"container_01": container, "debris_01": debris_01, "debris_02": debris_02}
