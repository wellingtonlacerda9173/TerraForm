"""Materiais sintetizados por codigo, para os casos em que nenhuma foto CC0 ladrilha sem denunciar."""
import numpy as np
from PIL import Image, ImageDraw
from scipy.ndimage import gaussian_filter
from scipy.spatial import cKDTree

SIZE = 1024
SUPER = 2


def noise(rng, beta, low=4, high=512):
    """Ruido periodico de espectro 1/f^beta; o corte inferior impede manchas que revelam o ladrilho."""
    fy, fx = np.meshgrid(np.fft.fftfreq(SIZE, 1 / SIZE), np.fft.fftfreq(SIZE, 1 / SIZE), indexing="ij")
    f = np.hypot(fx, fy)
    band = np.clip(f - low + 1, 0, 1) * np.exp(-(f / high) ** 4)
    spectrum = np.fft.fft2(rng.standard_normal((SIZE, SIZE))) * band / np.maximum(f, 1) ** (beta / 2)
    field = np.fft.ifft2(spectrum).real
    return (field / field.std()).astype(np.float32)


def strokes(lines, width, blur=0.4):
    """Mascara 0..1 de polilinhas que dao a volta nas bordas."""
    big = SIZE * SUPER
    canvas = Image.new("L", (big, big))
    draw = ImageDraw.Draw(canvas)
    for points, strength in lines:
        for dx in (-SIZE, 0, SIZE):
            for dy in (-SIZE, 0, SIZE):
                draw.line([((x + dx) * SUPER, (y + dy) * SUPER) for x, y in points],
                          fill=int(255 * strength), width=max(int(width * SUPER), 1))
    mask = np.asarray(canvas.resize((SIZE, SIZE), Image.LANCZOS), np.float32) / 255
    return gaussian_filter(mask, blur, mode="wrap")


def walks(rng, count, steps, step, wander, strength=(0.4, 1.0)):
    lines = []
    for _ in range(count):
        heading = rng.uniform(0, 2 * np.pi)
        point = rng.uniform(0, SIZE, 2)
        points = [tuple(point)]
        for _ in range(rng.integers(*steps)):
            heading += rng.normal(0, wander)
            point = point + step * np.array([np.cos(heading), np.sin(heading)])
            points.append(tuple(point))
        lines.append((points, rng.uniform(*strength)))
    return lines


def discs(rng, count, radius, softness):
    canvas = np.zeros((SIZE, SIZE), np.float32)
    for _ in range(count):
        r = radius[0] * (radius[1] / radius[0]) ** rng.random() ** 2
        cx, cy = rng.uniform(0, SIZE, 2)
        reach = int(r * 1.6) + 2
        ys, xs = np.mgrid[-reach:reach + 1, -reach:reach + 1]
        stretch, angle = rng.uniform(0.65, 1.0), rng.uniform(0, np.pi)
        u = xs * np.cos(angle) + ys * np.sin(angle)
        v = (ys * np.cos(angle) - xs * np.sin(angle)) / stretch
        value = np.clip((r - np.hypot(u, v)) / max(r * softness, 0.8) + 0.5, 0, 1)
        iy, ix = (ys + int(cy)) % SIZE, (xs + int(cx)) % SIZE
        canvas[iy, ix] = np.maximum(canvas[iy, ix], value)
    return canvas


def facets(rng, count):
    """Celulas de Voronoi periodicas e distorcidas: relevo quebrado de rocha, sem direcao dominante."""
    points = rng.uniform(0, SIZE, (count, 2))
    ys, xs = np.mgrid[0:SIZE, 0:SIZE]
    query = np.stack([(xs + noise(rng, 2.6, 10, 200) * 11) % SIZE, (ys + noise(rng, 2.6, 10, 200) * 11) % SIZE], -1)
    distance, index = cKDTree(points, boxsize=SIZE).query(query, k=2)
    cell = index[..., 0]
    offset = (query - points[cell] + SIZE / 2) % SIZE - SIZE / 2
    tilt = rng.normal(0, 0.012, (count, 2))
    plane = (offset * tilt[cell]).sum(-1) + rng.normal(0, 0.3, count)[cell]
    crevice = np.clip(1 - (distance[..., 1] - distance[..., 0]) / 7, 0, 1)
    return plane.astype(np.float32), rng.normal(0, 1, count)[cell].astype(np.float32), crevice.astype(np.float32)


def _shade(color, amount):
    return np.asarray(color, np.float32) + amount[..., None]


def _mix(base, color, mask):
    return base + (np.asarray(color, np.float32) - base) * mask[..., None]


def _maps(color, height, depth, rough):
    """depth: relevo em pixels correspondente a uma unidade de altura."""
    dx = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) * depth / 2
    down = (np.roll(height, -1, 0) - np.roll(height, 1, 0)) * depth / 2
    normal = np.dstack([-dx, down, np.ones_like(dx)])
    normal /= np.linalg.norm(normal, axis=2, keepdims=True)
    lo, hi = np.percentile(height, (0.5, 99.5))
    image = lambda data: Image.fromarray(np.clip(data, 0, 255).astype(np.uint8))
    return {"color": image(color), "normal": image((normal + 1) * 127.5), "rough": image(rough * 255),
            "height": image((height - lo) / max(hi - lo, 1e-6) * 255)}


def basalt(rng):
    body = noise(rng, 2.2, 5)
    grain = noise(rng, 0.6, 40, 420)
    ridges = 1 - np.abs(noise(rng, 2.6, 6, 180))
    plane, tone, crevice = facets(rng, 150)
    crevice *= np.clip(noise(rng, 2.0, 8, 120) * 0.8 + 0.5, 0, 1)
    pores = np.maximum(discs(rng, 1100, (1.6, 8), 0.45), discs(rng, 50, (6, 13), 0.35))
    pores *= np.clip(noise(rng, 2.4, 6, 100) + 0.7, 0, 1)
    crystals = discs(rng, 1400, (1.0, 2.6), 0.5)
    color = _shade((61, 55.5, 52), body * 4 + grain * 5 + np.clip(ridges, -1, 1) * 3 + tone * 3.5)
    color = _mix(color, (90, 68, 54), np.clip(noise(rng, 2.4, 5) - 0.6, 0, 1) * 0.4)
    color = _mix(color, (34, 31, 29), np.maximum(pores * 0.65, crevice * 0.55))
    color = _mix(color, (112, 103, 94), crystals * 0.45)
    height = plane + body * 0.45 + ridges * 0.4 + grain * 0.1 - pores * 0.7 - crevice * 0.6
    return _maps(color, height, 5.0, 0.86 + grain * 0.03)


def snow(rng):
    drift = noise(rng, 3.0, 4, 90)
    clumps = noise(rng, 2.0, 16, 200)
    grain = noise(rng, 0.4, 90, 400)
    color = _shade((209, 216, 225), drift * 2.2 + clumps * 1.6 + grain * 2.0)
    color[..., 2] += np.clip(-drift, 0, 2) * 1.5
    height = drift * 0.8 + clumps * 0.15 + grain * 0.01
    return _maps(color, height, 2.0, 0.78 + grain * 0.02)


def ice(rng):
    cloud = noise(rng, 2.6, 4, 90)
    deep = noise(rng, 2.2, 7, 70)
    frost = np.clip(noise(rng, 1.4, 20, 300) - 1.0, 0, 2)
    warp_x, warp_y = noise(rng, 2.8, 8, 60) * 4, noise(rng, 2.8, 8, 60) * 4
    ys, xs = np.mgrid[0:SIZE, 0:SIZE]
    warp = lambda m: m[(ys + warp_y.astype(int)) % SIZE, (xs + warp_x.astype(int)) % SIZE]
    main = warp(strokes(walks(rng, 20, (10, 26), 24, 0.22, (0.5, 1.0)), 2.2, 0.8))
    fine = warp(strokes(walks(rng, 80, (3, 10), 15, 0.3, (0.3, 0.8)), 1.2, 0.6))
    halo = gaussian_filter(main, 7, mode="wrap")
    bubbles = gaussian_filter(np.maximum(discs(rng, 170, (4, 12), 0.5), discs(rng, 800, (1.5, 3.5), 0.6)), 0.9, mode="wrap")
    color = _shade((154, 180, 199), cloud * 4)
    color = _mix(color, (116, 147, 171), np.clip(deep * 0.5 + 0.1, 0, 1) * 0.5)
    color = _mix(color, (201, 217, 228), np.clip(main * 0.55 + fine * 0.3 + halo * 1.2 + frost * 0.12, 0, 0.65))
    color = _mix(color, (194, 213, 226), bubbles * 0.5)
    height = cloud * 0.2 - main * 0.8 - fine * 0.3
    return _maps(color, height, 2.0, 0.18 + frost * 0.08 + main * 0.2)


def panel_white(rng):
    """Ladrilho de 2 m: quatro chapas de 1 m, com as juntas afastadas da borda da textura."""
    ys, xs = np.mgrid[0:SIZE, 0:SIZE].astype(np.float32)
    half = SIZE / 2
    seam_x = np.abs((xs - SIZE / 4 + half / 2) % half - half / 2)
    seam_y = np.abs((ys - SIZE / 4 + half / 2) % half - half / 2)
    seam = np.minimum(seam_x, seam_y)
    groove = np.clip(2.6 - seam, 0, 1)
    lip = np.clip(1 - np.abs(seam - 5) / 3, 0, 1)

    screws = np.zeros((SIZE, SIZE), np.float32)
    for sx in (-1, 1):
        for sy in (-1, 1):
            dx = (xs - SIZE / 4 - sx * 22 + half / 2) % half - half / 2
            dy = (ys - SIZE / 4 - sy * 22 + half / 2) % half - half / 2
            screws = np.maximum(screws, np.clip(5.5 - np.hypot(dx, dy), 0, 1))

    mottling = noise(rng, 2.4, 6)
    grain = noise(rng, 0.8, 80, 420)
    scratches = strokes(walks(rng, 130, (2, 7), 9, 0.08, (0.2, 0.8)), 0.8, 0.3)
    dust_noise = noise(rng, 1.9, 8, 320)
    dust = np.clip(dust_noise * 0.5 + 0.15, 0, 1) * np.exp(-seam / 22) * 0.4 + np.clip(dust_noise - 1.1, 0, 1) * 0.12

    color = _shade((190, 188, 181), mottling * 2.4 + grain * 1.8 + lip * 4 - screws * 22)
    color = _mix(color, (154, 108, 82), np.clip(dust, 0, 0.45))
    color = _mix(color, (137, 134, 128), scratches * 0.35)
    color = _mix(color, (92, 82, 74), groove * 0.7)
    height = 1 - groove * 1.0 + screws * 0.25 + grain * 0.012 + mottling * 0.03
    return _maps(color, height, 2.5, 0.52 + dust * 0.6 + grain * 0.02 - scratches * 0.08)


def metal_worn(rng):
    brushed = gaussian_filter(rng.standard_normal((SIZE, SIZE)).astype(np.float32), (0.7, 16), mode="wrap")
    brushed /= brushed.std()
    cloud = noise(rng, 2.6, 5, 200)
    grain = noise(rng, 0.5, 100, 420)
    bright = strokes(walks(rng, 210, (3, 12), 10, 0.05, (0.2, 0.9)), 0.8, 0.3)
    dark = strokes(walks(rng, 90, (3, 10), 9, 0.07, (0.2, 0.8)), 0.8, 0.3)
    rust = np.maximum(discs(rng, 14, (5, 17), 1.1), discs(rng, 90, (1, 3.5), 0.8))
    rust = np.clip(rust * (1 + noise(rng, 1.2, 30, 300) * 0.6), 0, 1)

    color = _shade((127, 121, 113), brushed * 5.5 + cloud * 4 + grain * 2)
    color = _mix(color, (178, 173, 164), bright * 0.55)
    color = _mix(color, (78, 73, 68), dark * 0.5)
    color = _mix(color, (124, 80, 56), rust * 0.65)
    height = brushed * 0.06 - bright * 0.25 - dark * 0.3 + rust * 0.2 + cloud * 0.08
    return _maps(color, height, 1.8, np.clip(0.38 + brushed * 0.025 + cloud * 0.02 + rust * 0.4 - bright * 0.08, 0.2, 1))


MATERIALS = {"basalt": basalt, "snow": snow, "ice": ice, "panel_white": panel_white, "metal_worn": metal_worn}


def build(name):
    return MATERIALS[name](np.random.default_rng(sorted(MATERIALS).index(name) + 71))
