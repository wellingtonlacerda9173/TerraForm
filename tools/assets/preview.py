"""Folhas de contato (texturas e props) e mosaicos para conferir emendas."""
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

from mesh import raster, read_glb, unit
from props import PROPS
from textures import BUILD, TERRAIN

BACKGROUND = (34, 36, 40)


def _materials(assets: Path):
    for folder, specs in (("terrain", TERRAIN), ("build", BUILD)):
        for name in specs:
            yield folder, name, assets / "textures" / folder / name


def _tile(image, count, cell):
    small = image.resize((cell // count, cell // count), Image.LANCZOS)
    tiled = Image.new("RGB", (small.width * count,) * 2)
    for i in range(count):
        for j in range(count):
            tiled.paste(small, (i * small.width, j * small.height))
    return tiled


def _sheet(cells, columns, width, height, path):
    sheet = Image.new("RGB", (columns * width, ((len(cells) + columns - 1) // columns) * height), BACKGROUND)
    draw = ImageDraw.Draw(sheet)
    for i, (label, image) in enumerate(cells):
        x, y = (i % columns) * width, (i // columns) * height
        sheet.paste(image, (x, y))
        draw.text((x + 6, y + height - 14), label, fill=(235, 235, 235))
    sheet.save(path)


def textures_sheets(assets: Path, out: Path):
    cells, mosaics = [], []
    for folder, name, base in _materials(assets):
        albedo = Image.open(f"{base}_albedo.jpg").convert("RGB")
        nrh = np.asarray(Image.open(f"{base}_nrh.png"), np.float32)
        xy = nrh[..., :2] / 127.5 - 1
        normal = np.dstack([xy, np.sqrt(np.clip(1 - (xy ** 2).sum(2), 0, 1))])
        light = unit(np.array([-0.55, 0.55, 0.62]))
        lit = np.asarray(albedo, np.float32) * (0.35 + 1.05 * np.clip(normal @ light, 0, 1))[..., None]
        cell = Image.new("RGB", (600, 320), BACKGROUND)
        cell.paste(_tile(albedo, 2, 300), (0, 0))
        cell.paste(_tile(Image.fromarray(np.clip(lit, 0, 255).astype(np.uint8)), 2, 300), (300, 0))
        cells.append((f"{folder}/{name}  (albedo 2x2 | iluminado 2x2)", cell))
        mosaics.append((name, _tile(albedo, 3, 450)))
    _sheet(cells, 3, 600, 320, out / "texturas.png")
    _sheet(mosaics, 5, 450, 466, out / "mosaicos3x3.png")


def render(lod, albedo, normal_map, frame, cell=300, yaw=35, pitch=22):
    a, b = np.radians(yaw), np.radians(pitch)
    turn = np.array([[np.cos(a), 0, -np.sin(a)], [0, 1, 0], [np.sin(a), 0, np.cos(a)]])
    tip = np.array([[1, 0, 0], [0, np.cos(b), -np.sin(b)], [0, np.sin(b), np.cos(b)]])
    view = tip @ turn
    center, radius = frame
    position = (lod.position - center) @ view.T
    screen = np.stack([position[:, 0], -position[:, 1]], 1) / radius * cell * 0.47 + cell / 2
    color, data = np.asarray(albedo.convert("RGB"), np.float32), np.asarray(normal_map, np.float32)
    image = np.full((cell, cell, 3), BACKGROUND, np.float32)
    depth = np.full((cell, cell), -np.inf)
    light = unit(np.array([-0.5, 0.65, 0.57]))
    index = lod.index.reshape(-1, 3).astype(int)
    for i, ys, xs, w in raster(screen[index], cell, cell):
        corners = index[i]
        d = w @ position[corners, 2]
        front = d > depth[ys, xs]
        ys, xs, w = ys[front], xs[front], w[front]
        depth[ys, xs] = d[front]
        uv = w @ lod.uv[corners]
        n = unit(w @ lod.normal[corners])
        t = unit(w @ lod.tangent[corners, :3])
        th, tw = data.shape[:2]
        sample = data[(uv[:, 1] * th).astype(int).clip(0, th - 1), (uv[:, 0] * tw).astype(int).clip(0, tw - 1)]
        xy = sample[:, :2] / 127.5 - 1
        z = np.sqrt(np.clip(1 - (xy ** 2).sum(1), 0, 1))
        shading = unit(t * xy[:, :1] + np.cross(n, t) * xy[:, 1:] + n * z[:, None]) @ view.T
        ch, cw = color.shape[:2]
        texel = color[(uv[:, 1] * ch).astype(int).clip(0, ch - 1), (uv[:, 0] * cw).astype(int).clip(0, cw - 1)]
        image[ys, xs] = texel * (0.4 + 1.1 * np.clip(shading @ light, 0, 1))[:, None]
    return Image.fromarray(np.clip(image, 0, 255).astype(np.uint8))


def props_sheet(assets: Path, out: Path):
    cells = []
    for name in PROPS:
        path = assets / "models" / "props" / f"{name}.glb"
        lods, albedo, normal = read_glb(path)
        low, high = lods["lod0"].position.min(0), lods["lod0"].position.max(0)
        frame = ((low + high) / 2, np.linalg.norm(high - low) / 2)
        row = Image.new("RGB", (1200, 318), BACKGROUND)
        for column, level in enumerate(("lod0", "lod1", "lod2")):
            row.paste(render(lods[level], albedo, normal, frame), (column * 300, 0))
        row.paste(render(lods["lod0"], albedo, normal, frame, yaw=215, pitch=30), (900, 0))
        size = " x ".join(f"{v:.2f}" for v in high - low)
        tris = " / ".join(str(lods[k].triangles) for k in ("lod0", "lod1", "lod2"))
        cells.append((f"{name}   {size} m   tris {tris}   (lod0 | lod1 | lod2 | lod0 verso)", row))
    _sheet(cells, 2, 1200, 318, out / "props.png")
