"""Leitura de glTF, simplificacao, atlas por 6 projecoes, bake e escrita de GLB."""
import io
import json
import struct
from dataclasses import dataclass
from pathlib import Path

import fast_simplification
import numpy as np
import trimesh
from PIL import Image
from scipy.ndimage import distance_transform_edt

# (eixo, direita, cima) com direita x cima = eixo: mantem TANGENT.w = +1 em todas as vistas.
VIEWS = np.array([
    [[1, 0, 0], [0, 0, -1], [0, 1, 0]], [[-1, 0, 0], [0, 0, 1], [0, 1, 0]],
    [[0, 1, 0], [1, 0, 0], [0, 0, -1]], [[0, -1, 0], [1, 0, 0], [0, 0, 1]],
    [[0, 0, 1], [1, 0, 0], [0, 1, 0]], [[0, 0, -1], [-1, 0, 0], [0, 1, 0]],
], np.float64)
PADDING = 6


@dataclass
class Source:
    """Triangulos nao indexados com UV (origem no topo) e seus mapas em float 0..255."""
    tri: np.ndarray
    normal: np.ndarray
    uv: np.ndarray
    albedo: np.ndarray
    normal_map: np.ndarray
    rough: np.ndarray

    def transformed(self, matrix, offset=(0, 0, 0)):
        return Source(self.tri @ matrix.T + offset, unit(self.normal @ np.linalg.inv(matrix)), self.uv,
                      self.albedo, self.normal_map, self.rough)


def unit(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-12)


def face_cross(tri):
    return np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])


def _quat(q):
    x, y, z, w = q
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                     [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                     [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])


def load_gltf(path: Path, select) -> list[Source]:
    doc = json.loads(path.read_text(encoding="utf8"))
    buffers = [(path.parent / b["uri"]).read_bytes() for b in doc["buffers"]]
    types = {5121: np.uint8, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}

    def accessor(index):
        acc = doc["accessors"][index]
        view = doc["bufferViews"][acc["bufferView"]]
        dtype, width = types[acc["componentType"]], {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[acc["type"]]
        stride = view.get("byteStride", dtype().itemsize * width)
        start = view.get("byteOffset", 0) + acc.get("byteOffset", 0)
        raw = np.frombuffer(buffers[view["buffer"]], np.uint8, stride * (acc["count"] - 1) + dtype().itemsize * width, start)
        rows = np.lib.stride_tricks.sliding_window_view(raw, dtype().itemsize * width)[::stride]
        return rows.copy().view(dtype).reshape(acc["count"], width)

    def image(info):
        uri = doc["images"][doc["textures"][info["index"]]["source"]]["uri"]
        return np.asarray(Image.open(path.parent / uri).convert("RGB"), np.float32)

    sources = []
    for node in doc["nodes"]:
        if "mesh" not in node or not select(node["name"]):
            continue
        matrix = _quat(node.get("rotation", [0, 0, 0, 1])) @ np.diag(node.get("scale", [1, 1, 1]))
        for prim in doc["meshes"][node["mesh"]]["primitives"]:
            attrs = prim["attributes"]
            index = accessor(prim["indices"]).ravel().astype(np.int64).reshape(-1, 3)
            position = accessor(attrs["POSITION"]).astype(np.float64) @ matrix.T + node.get("translation", [0, 0, 0])
            normal = unit(accessor(attrs["NORMAL"]).astype(np.float64) @ np.linalg.inv(matrix))
            material = doc["materials"][prim["material"]]
            pbr = material["pbrMetallicRoughness"]
            arm = image(pbr["metallicRoughnessTexture"])
            sources.append(Source(position[index], normal[index], accessor(attrs["TEXCOORD_0"])[index],
                                  image(pbr["baseColorTexture"]), image(material["normalTexture"]), arm[..., 1]))
    if not sources:
        raise ValueError(f"nenhum no selecionado em {path.name}")
    return sources


def merged(sources):
    tri = np.concatenate([s.tri for s in sources])
    vertices, index = np.unique(np.round(tri.reshape(-1, 3), 5), axis=0, return_inverse=True)
    faces = index.reshape(-1, 3)
    valid = (faces[:, 0] != faces[:, 1]) & (faces[:, 1] != faces[:, 2]) & (faces[:, 0] != faces[:, 2])
    return vertices, faces[valid]


def decimate(vertices, faces, target):
    """Colapso quadratico; insiste com mais agressividade e, em ultimo caso, usa o casco convexo."""
    v, f = vertices, faces
    for aggression in (5, 7, 9, 10):
        if len(f) <= target:
            return v, f
        v, f = fast_simplification.simplify(v.astype(np.float32), f.astype(np.int32),
                                            target_count=target, agg=aggression)
    if len(f) <= target * 1.05:
        return v, f
    hull = trimesh.convex.convex_hull(vertices)
    return decimate(np.asarray(hull.vertices), np.asarray(hull.faces), target)


def corner_normals(tri, crease):
    cross = face_cross(tri)
    face = unit(cross)
    _, index = np.unique(np.round(tri.reshape(-1, 3), 5), axis=0, return_inverse=True)
    around = {}
    for corner, vertex in enumerate(index):
        around.setdefault(vertex, []).append(corner // 3)
    limit = np.cos(np.radians(crease))
    result = np.empty((len(tri) * 3, 3))
    for corner, vertex in enumerate(index):
        near = around[vertex]
        keep = face[near] @ face[corner // 3] >= limit
        result[corner] = cross[near][keep].sum(0)
    return unit(result).reshape(-1, 3, 3)


class Atlas:
    """Empacota em prateleiras as seis vistas ortograficas da caixa envolvente."""

    def __init__(self, low, high, size):
        self.size = size
        corners = np.array([[x, y, z] for x in (low[0], high[0]) for y in (low[1], high[1]) for z in (low[2], high[2])])
        self.low = np.array([(corners @ v[1:].T).min(0) for v in VIEWS])
        self.high = np.array([(corners @ v[1:].T).max(0) for v in VIEWS])
        extent = np.maximum(self.high - self.low, 1e-4)
        lower, upper = 1.0, size / extent.max() * 2
        for _ in range(40):
            middle = (lower + upper) / 2
            lower, upper = (middle, upper) if self._pack(extent * middle) is not None else (lower, middle)
        self.scale = lower
        self.origin = self._pack(extent * lower)

    def _pack(self, sizes):
        x = y = row = 0.0
        origin = np.zeros((6, 2))
        for view in np.argsort(-sizes[:, 1]):
            w, h = np.ceil(sizes[view]) + 2 * PADDING
            if x + w > self.size:
                x, y, row = 0.0, y + row, 0.0
            if w > self.size or y + h > self.size:
                return None
            origin[view] = x + PADDING, y + PADDING
            x, row = x + w, max(row, h)
        return origin

    def project(self, points, view):
        """Posicao em pixels (y para baixo) na celula da vista."""
        right, up = VIEWS[view, 1], VIEWS[view, 2]
        px = self.origin[view, 0] + (points @ right - self.low[view, 0]) * self.scale
        py = self.origin[view, 1] + (self.high[view, 1] - points @ up) * self.scale
        return np.stack([px, py], -1)


def sample(sources, count, rng):
    areas = [np.linalg.norm(face_cross(s.tri), axis=1) for s in sources]
    total = sum(a.sum() for a in areas)
    parts = []
    for source, area in zip(sources, areas):
        n = max(int(count * area.sum() / total), 1)
        face = np.searchsorted(np.cumsum(area) / area.sum(), rng.random(n)).clip(0, len(area) - 1)
        r1, r2 = np.sqrt(rng.random(n)), rng.random(n)
        weight = np.stack([1 - r1, r1 * (1 - r2), r1 * r2], 1)
        blend = lambda data: np.einsum("nk,nkc->nc", weight, data[face])
        position, normal, uv = blend(source.tri), unit(blend(source.normal)), blend(source.uv)

        tri, st = source.tri[face], source.uv[face]
        e1, e2 = tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0]
        d1, d2 = st[:, 1] - st[:, 0], st[:, 2] - st[:, 0]
        sign = np.sign(d1[:, 0] * d2[:, 1] - d2[:, 0] * d1[:, 1])[:, None]
        tangent = unit((e1 * d2[:, 1:] - e2 * d1[:, 1:]) * sign)
        tangent = unit(tangent - normal * (tangent * normal).sum(1, keepdims=True))
        up = -(e2 * d1[:, :1] - e1 * d2[:, :1]) * sign
        bitangent = np.cross(normal, tangent)
        bitangent *= np.where((bitangent * up).sum(1) < 0, -1, 1)[:, None]

        def texel(image):
            h, w = image.shape[:2]
            return image[((uv[:, 1] % 1) * h).astype(int) % h, ((uv[:, 0] % 1) * w).astype(int) % w]

        detail = texel(source.normal_map) / 127.5 - 1
        shading = unit(tangent * detail[:, :1] + bitangent * detail[:, 1:2] + normal * detail[:, 2:])
        parts.append((position, normal, shading, texel(source.albedo), texel(source.rough)))
    return [np.concatenate(column) for column in zip(*parts)]


def raster(points, width, height):
    """Itera (triangulo, ys, xs, baricentricas) dos pixels cobertos."""
    for i, p in enumerate(points):
        x0, y0 = np.floor(p.min(0)).astype(int)
        x1, y1 = np.ceil(p.max(0)).astype(int)
        x0, y0, x1, y1 = max(x0, 0), max(y0, 0), min(x1, width - 1), min(y1, height - 1)
        a, b = p[1] - p[0], p[2] - p[0]
        det = a[0] * b[1] - a[1] * b[0]
        if x1 < x0 or y1 < y0 or abs(det) < 1e-9:
            continue
        ys, xs = np.mgrid[y0:y1 + 1, x0:x1 + 1]
        dx, dy = xs + 0.5 - p[0, 0], ys + 0.5 - p[0, 1]
        u, v = (dx * b[1] - dy * b[0]) / det, (dy * a[0] - dx * a[1]) / det
        inside = (u >= -0.02) & (v >= -0.02) & (u + v <= 1.02)
        if inside.any():
            u, v = u[inside], v[inside]
            yield i, ys[inside], xs[inside], np.stack([1 - u - v, u, v], 1)


def dilate(image, mask):
    _, (iy, ix) = distance_transform_edt(~mask, return_indices=True)
    return image[iy, ix]


@dataclass
class Lod:
    position: np.ndarray
    normal: np.ndarray
    uv: np.ndarray
    tangent: np.ndarray
    index: np.ndarray

    @property
    def triangles(self):
        return len(self.index) // 3


def make_lod(tri, atlas, crease):
    tri = tri[np.linalg.norm(face_cross(tri), axis=1) > 1e-9]
    normal = corner_normals(tri, crease)
    view = np.argmax(unit(face_cross(tri)) @ VIEWS[:, 0].T, axis=1)
    uv = np.empty((len(tri), 3, 2))
    tangent = np.empty((len(tri), 3, 3))
    for v in range(6):
        chosen = view == v
        uv[chosen] = atlas.project(tri[chosen], v) / atlas.size
        right = VIEWS[v, 1]
        tangent[chosen] = unit(right - normal[chosen] * (normal[chosen] @ right)[..., None])
    packed = np.concatenate([tri, normal, uv, tangent], axis=2).reshape(-1, 11).astype(np.float32)
    unique, index = np.unique(np.round(packed, 5), axis=0, return_inverse=True)
    tangent4 = np.column_stack([unique[:, 8:11], np.ones(len(unique))]).astype(np.float32)
    return Lod(unique[:, :3], unique[:, 3:6], unique[:, 6:8], tangent4, index.astype(np.uint16).ravel()), view


def bake(sources, atlas, lod, view, rng, samples=2_500_000):
    size = atlas.size
    position, normal, shading, albedo, rough = sample(sources, samples, rng)
    color = np.zeros((size, size, 3), np.float32)
    detail = np.zeros((size, size, 3), np.float32)
    gloss = np.zeros((size, size), np.float32)
    filled = np.zeros((size, size), bool)
    for v in range(6):
        axis = VIEWS[v, 0]
        chosen = np.flatnonzero(normal @ axis > -0.1)
        chosen = chosen[np.argsort(position[chosen] @ axis)]
        px = atlas.project(position[chosen], v).astype(int).clip(0, size - 1)
        color[px[:, 1], px[:, 0]] = albedo[chosen]
        detail[px[:, 1], px[:, 0]] = shading[chosen]
        gloss[px[:, 1], px[:, 0]] = rough[chosen]
        filled[px[:, 1], px[:, 0]] = True
    color, detail, gloss = dilate(color, filled), dilate(detail, filled), dilate(gloss, filled)

    low_normal = np.zeros((size, size, 3), np.float32)
    low_tangent = np.zeros((size, size, 3), np.float32)
    depth = np.full((size, size), -np.inf)
    index = lod.index.reshape(-1, 3).astype(int)
    for i, ys, xs, w in raster(lod.uv[index] * size, size, size):
        corners = index[i]
        d = w @ (lod.position[corners] @ VIEWS[view[i], 0])
        front = d > depth[ys, xs]
        ys, xs, w, d = ys[front], xs[front], w[front], d[front]
        depth[ys, xs] = d
        low_normal[ys, xs] = w @ lod.normal[corners]
        low_tangent[ys, xs] = w @ lod.tangent[corners, :3]
    covered = np.isfinite(depth)
    n = unit(dilate(low_normal, covered))
    t = dilate(low_tangent, covered)
    t = unit(t - n * (t * n).sum(2, keepdims=True))
    b = np.cross(n, t)
    local = np.stack([(detail * t).sum(2), (detail * b).sum(2), (detail * n).sum(2)], 2)
    local[..., 2] = np.maximum(local[..., 2], 0.45)
    return color, unit(local), gloss


def pack_nr(local, gloss, size):
    data = np.dstack([(local[..., 0] + 1) * 127.5, (local[..., 1] + 1) * 127.5, gloss, np.full(gloss.shape, 255.0)])
    image = Image.fromarray(np.clip(data, 0, 255).astype(np.uint8), "RGBA").resize((size, size), Image.BILINEAR)
    quantized = (np.asarray(image).astype(np.int32) + 2) // 4 * 4
    return Image.fromarray(np.clip(quantized, 0, 255).astype(np.uint8), "RGBA")


def write_glb(path: Path, lods: list[Lod], albedo: Image.Image, normal: Image.Image, name: str):
    chunk = bytearray()
    views, accessors, meshes = [], [], []

    def add_view(data: bytes, target=None):
        chunk.extend(b"\0" * (-len(chunk) % 4))
        views.append({"buffer": 0, "byteOffset": len(chunk), "byteLength": len(data)} | ({"target": target} if target else {}))
        chunk.extend(data)
        return len(views) - 1

    def add(array, kind, component, target, bounds=False):
        entry = {"bufferView": add_view(array.tobytes(), target), "componentType": component,
                 "count": len(array), "type": kind}
        if bounds:
            entry |= {"min": array.min(0).tolist(), "max": array.max(0).tolist()}
        accessors.append(entry)
        return len(accessors) - 1

    for level, lod in enumerate(lods):
        attributes = {
            "POSITION": add(lod.position.astype(np.float32), "VEC3", 5126, 34962, bounds=True),
            "NORMAL": add(lod.normal.astype(np.float32), "VEC3", 5126, 34962),
            "TEXCOORD_0": add(lod.uv.astype(np.float32), "VEC2", 5126, 34962),
            "TANGENT": add(lod.tangent.astype(np.float32), "VEC4", 5126, 34962),
        }
        indices = add(lod.index, "SCALAR", 5123, 34963)
        meshes.append({"name": f"lod{level}", "primitives": [{"attributes": attributes, "indices": indices, "material": 0}]})

    images = []
    for image, mime, options in ((albedo, "image/jpeg", dict(format="JPEG", quality=88, optimize=True)),
                                 (normal, "image/png", dict(format="PNG", optimize=True))):
        stream = io.BytesIO()
        image.save(stream, **options)
        images.append({"bufferView": add_view(stream.getvalue()), "mimeType": mime})

    chunk.extend(b"\0" * (-len(chunk) % 4))
    doc = {
        "asset": {"version": "2.0", "generator": "TerraForm build_environment"},
        "scene": 0, "scenes": [{"nodes": [0, 1, 2]}],
        "nodes": [{"name": f"lod{i}", "mesh": i} for i in range(3)],
        "meshes": meshes,
        "materials": [{"name": name, "normalTexture": {"index": 1},
                       "pbrMetallicRoughness": {"baseColorTexture": {"index": 0}, "metallicFactor": 0.0,
                                                "roughnessFactor": 1.0}}],
        "textures": [{"source": 0, "sampler": 0}, {"source": 1, "sampler": 0}],
        "samplers": [{"magFilter": 9729, "minFilter": 9987, "wrapS": 33071, "wrapT": 33071}],
        "images": images, "accessors": accessors, "bufferViews": views, "buffers": [{"byteLength": len(chunk)}],
    }
    header = json.dumps(doc, separators=(",", ":")).encode()
    header += b" " * (-len(header) % 4)
    path.write_bytes(struct.pack("<4sII", b"glTF", 2, 28 + len(header) + len(chunk))
                     + struct.pack("<I4s", len(header), b"JSON") + header
                     + struct.pack("<I4s", len(chunk), b"BIN\0") + bytes(chunk))


def read_glb(path: Path):
    """Releitura do proprio arquivo gerado, para validacao e folha de contato."""
    data = path.read_bytes()
    length = struct.unpack_from("<I", data, 12)[0]
    doc, chunk = json.loads(data[20:20 + length]), data[28 + length:]

    def view(i):
        v = doc["bufferViews"][i]
        return chunk[v["byteOffset"]:v["byteOffset"] + v["byteLength"]]

    def accessor(i):
        a = doc["accessors"][i]
        dtype = np.uint16 if a["componentType"] == 5123 else np.float32
        return np.frombuffer(view(a["bufferView"]), dtype).reshape(a["count"], -1)

    lods = {}
    for mesh in doc["meshes"]:
        prim = mesh["primitives"][0]
        attrs = {k: accessor(i) for k, i in prim["attributes"].items()}
        lods[mesh["name"]] = Lod(attrs["POSITION"], attrs["NORMAL"], attrs["TEXCOORD_0"], attrs["TANGENT"],
                                 accessor(prim["indices"]).ravel())
    albedo, normal = [Image.open(io.BytesIO(view(i["bufferView"]))) for i in doc["images"]]
    return lods, albedo, normal
