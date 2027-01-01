"""Gera assets/icon.ico e os PNGs soltos - o planeta de TERRAFORMA.

Substitui o antigo tools/make_icon.ps1, que desenhava dois hemisferios de cor CHAPADA com um
corte no meio: um disco bicolor com sombreado esferico, e nada mais. O pedido foi um mundo
desenhado de verdade, com detalhe.

O que este script desenha, por pixel, sem nenhuma biblioteca de imagem alem do numpy/Pillow:

  * a esfera de verdade - normal por pixel, e a partir dela o ponto na superficie do planeta,
    entao todo o relevo e' mapeado na esfera e encurva junto com ela no limbo;
  * relevo por fBm 3D. TRES dimensoes, nao duas: ruido 2D em lat/lon costura mal nos polos e
    na linha de data. Amostrando o ruido no ponto 3D da superficie isso simplesmente nao
    existe;
  * o arco do jogo no mesmo globo - hemisferio arido (rocha marciana, bacias secas, crateras)
    de um lado, hemisferio vivo (oceano, vegetacao, nuvens) do outro, com o terminador
    passando POR CIMA do relevo, entao le como um mundo so' em transformacao, nao como dois
    discos colados;
  * calotas polares, mais largas e mais brancas no lado ja terraformado;
  * nuvens em fBm proprio, so' no lado vivo - Marte arido nao tem atmosfera para elas;
  * halo de atmosfera no limbo, tambem so' no lado vivo.

Supersampling 4x e reducao em LANCZOS. Um render so', de 1024, reduzido para os quatro
tamanhos: garante que os quatro sejam a MESMA imagem, e nao quatro desenhos parecidos.

Rodar:  python tools/make_icon.py
"""

import os
import struct
import numpy as np
from PIL import Image

OUT_DIR = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "assets")
SIZES = [16, 32, 48, 256]        # os tamanhos que o Windows realmente usa
RENDER = 1024                    # 4x o maior tamanho
DISC = 0.95                      # fracao do quadro ocupada pelo disco (deixa margem)

# Direcao da luz, em espaco de VISTA: vinda de cima-esquerda-frente.
LIGHT = np.array([-0.42, 0.46, 0.78])
LIGHT = LIGHT / np.linalg.norm(LIGHT)


# --------------------------------------------------------------------------- ruido
def _hash01(ix, iy, iz, seed):
    """Hash inteiro -> [0,1). Tudo em uint32 para o overflow ser o do C, nao excecao."""
    h = (ix.astype(np.uint32) * np.uint32(374761393)) ^ \
        (iy.astype(np.uint32) * np.uint32(668265263)) ^ \
        (iz.astype(np.uint32) * np.uint32(2147483647)) ^ np.uint32((seed * 2246822519) & 0xFFFFFFFF)
    h ^= h >> np.uint32(13)
    h *= np.uint32(1274126177)
    h ^= h >> np.uint32(16)
    return (h & np.uint32(0xFFFFFF)).astype(np.float32) / np.float32(0xFFFFFF)


def value_noise(p, seed):
    """Ruido de valor trilinear num ponto 3D. p: array (..., 3)."""
    f = np.floor(p)
    i = f.astype(np.int64)
    t = p - f
    t = t * t * (3.0 - 2.0 * t)                      # smoothstep, senao aparece a grade
    ix, iy, iz = i[..., 0], i[..., 1], i[..., 2]
    tx, ty, tz = t[..., 0], t[..., 1], t[..., 2]

    def c(dx, dy, dz):
        return _hash01(ix + dx, iy + dy, iz + dz, seed)

    c00 = c(0, 0, 0) + (c(1, 0, 0) - c(0, 0, 0)) * tx
    c10 = c(0, 1, 0) + (c(1, 1, 0) - c(0, 1, 0)) * tx
    c01 = c(0, 0, 1) + (c(1, 0, 1) - c(0, 0, 1)) * tx
    c11 = c(0, 1, 1) + (c(1, 1, 1) - c(0, 1, 1)) * tx
    c0 = c00 + (c10 - c00) * ty
    c1 = c01 + (c11 - c01) * ty
    return c0 + (c1 - c0) * tz


def fbm(p, seed, octaves=5, freq=1.0, gain=0.5, lacunarity=2.0):
    total = np.zeros(p.shape[:-1], np.float32)
    amp, norm = 1.0, 0.0
    for o in range(octaves):
        total += amp * value_noise(p * freq, seed + o * 101)
        norm += amp
        amp *= gain
        freq *= lacunarity
    return total / norm


def smoothstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


# --------------------------------------------------------------------------- planeta
def render(n):
    ax = (np.arange(n, dtype=np.float32) + 0.5) / n * 2.0 - 1.0
    u, v = np.meshgrid(ax, ax)
    u = u / DISC
    v = v / DISC
    d2 = u * u + v * v
    inside = d2 <= 1.0

    # Normal da esfera em espaco de VISTA. Fora do disco o sqrt seria negativo - preenchido
    # com zero e descartado pela mascara `inside`.
    nz = np.sqrt(np.clip(1.0 - d2, 0.0, 1.0))
    nrm = np.stack([u, v, nz], axis=-1).astype(np.float32)

    # Ponto na superficie, em espaco do PLANETA: inclina o eixo para os polos nao ficarem
    # exatamente na vertical (planeta com eixo reto le como bola de bilhar).
    tilt = np.deg2rad(16.0)
    ct, st = np.cos(tilt), np.sin(tilt)
    px = nrm[..., 0] * ct - nrm[..., 1] * st
    py = nrm[..., 0] * st + nrm[..., 1] * ct
    pz = nrm[..., 2]
    p = np.stack([px, py, pz], axis=-1)

    lat = np.clip(py, -1.0, 1.0)                     # seno da latitude
    elev = fbm(p * 2.1 + 11.0, seed=7, octaves=6)
    detail = fbm(p * 7.0 + 3.0, seed=23, octaves=3)
    elev = np.clip(elev * 0.82 + detail * 0.18, 0.0, 1.0)

    # Terminador: eixo X do planeta, mas PERTURBADO por ruido. Reto, ele le como dois discos
    # colados; irregular, le como uma frente de terraformacao avancando sobre o relevo - que e'
    # literalmente o que o jogo faz. A faixa de mistura continua estreita, porque uma banda
    # larga passa por um meio-termo CINZA que le como uma mancha/borrao vertical no disco: o
    # laranja da rocha e o azul do oceano sao quase complementares, entao a media deles e'
    # cinza. E' o mesmo defeito que a versao anterior deste icone teve com um meio-termo oliva,
    # so' que em outra cor. Quem da a forma irregular da frente e' o RUIDO, nao a largura da
    # mistura - por isso a faixa e' estreita e a perturbacao e' grande.
    front = fbm(p * 2.6 + 77.0, seed=131, octaves=4)
    terra = smoothstep(-0.025, 0.025, px + (front - 0.5) * 0.46)

    # ---- lado arido (Marte de hoje) ----
    rock_hi = np.array([206.0, 126.0, 84.0])
    rock_lo = np.array([150.0, 68.0, 42.0])
    basin = np.array([116.0, 52.0, 36.0])
    m = np.clip((elev - 0.35) / 0.5, 0.0, 1.0)[..., None]
    arid = rock_lo + (rock_hi - rock_lo) * m
    arid = np.where((elev < 0.34)[..., None], basin + (rock_lo - basin) * (elev / 0.34)[..., None], arid)

    # Crateras: aneis a partir de um ruido de celula barato - onde o fBm de alta frequencia
    # cruza uma faixa estreita, desenha borda clara e fundo escuro.
    cr = fbm(p * 13.0 + 41.0, seed=91, octaves=2)
    rim = smoothstep(0.55, 0.60, cr) * (1.0 - smoothstep(0.62, 0.68, cr))
    floor_ = smoothstep(0.62, 0.72, cr)
    arid = arid * (1.0 + 0.16 * rim[..., None]) * (1.0 - 0.13 * floor_[..., None])

    # ---- lado vivo (terraformado) ----
    sea = 0.47
    ocean_deep = np.array([18.0, 62.0, 112.0])
    ocean_shal = np.array([46.0, 134.0, 172.0])
    land_lo = np.array([58.0, 138.0, 82.0])
    land_hi = np.array([126.0, 156.0, 98.0])
    depth = np.clip((sea - elev) / sea, 0.0, 1.0)[..., None]
    ocean = ocean_shal + (ocean_deep - ocean_shal) * depth
    lm = np.clip((elev - sea) / (1.0 - sea), 0.0, 1.0)[..., None]
    land = land_lo + (land_hi - land_lo) * lm
    living = np.where((elev < sea)[..., None], ocean, land)

    # ---- calotas polares ----
    ice = np.array([236.0, 243.0, 250.0])
    cap_a = smoothstep(0.87, 0.97, np.abs(lat))                   # arido: calota bem menor
    cap_l = smoothstep(0.68, 0.84, np.abs(lat))                   # vivo: maior e mais branca
    cap_a = np.clip(cap_a - 0.25 * elev, 0.0, 1.0)                # borda irregular, nao circulo
    cap_l = np.clip(cap_l - 0.25 * elev, 0.0, 1.0)
    arid = arid + (ice * 0.88 - arid) * cap_a[..., None]
    living = living + (ice - living) * cap_l[..., None]

    col = arid + (living - arid) * terra[..., None]

    # ---- nuvens, so' no lado vivo ----
    cl = fbm(p * 3.4 + np.array([5.0, 0.0, 0.0], np.float32), seed=55, octaves=5)
    cloud = smoothstep(0.52, 0.72, cl) * terra
    col = col + (np.array([248.0, 250.0, 255.0]) - col) * (cloud * 0.72)[..., None]

    # ---- iluminacao ----
    lam = np.clip(nrm @ LIGHT, 0.0, 1.0)
    shade = 0.30 + 0.92 * lam
    # Brilho especular so' no oceano - e' o que faz agua parecer agua.
    water = ((elev < sea) & (terra > 0.5)).astype(np.float32)
    spec = np.power(lam, 26.0) * water * 0.55
    col = col * shade[..., None] + 255.0 * spec[..., None]

    # ---- atmosfera ----
    # Anel interno no limbo (dentro do disco) + brilho externo (fora dele). Bem mais forte no
    # lado vivo: e' a leitura de "este lado ja tem ar".
    # Faixa ESTREITA, colada na borda. Comecando em 0.72 ela lavava o terco externo do disco
    # inteiro de azul claro - inclusive o lado arido - e o icone lia como uma BOLHA DE SABAO
    # com um planeta dentro, defeito que so' apareceu ao olhar o de 16 px.
    r = np.sqrt(np.clip(d2, 0.0, 4.0))
    limb = smoothstep(0.88, 1.0, r)
    atmo = np.array([120.0, 200.0, 235.0])
    col = col + (atmo - col) * (limb * (0.04 + 0.34 * terra))[..., None]

    rgb = np.clip(col, 0, 255)
    a = np.where(inside, 255.0, 0.0)

    # Halo externo: um anel FINO colado no disco. A versao anterior usava raio 1.30, e como o
    # disco ocupa 0.92 do quadro, 1.30 alcanca os cantos - o icone saia com as quinas lavadas
    # de azul claro em vez de transparentes.
    outer = smoothstep(1.055, 1.0, r) * (~inside)
    halo_str = outer * (0.02 + 0.40 * np.clip(terra, 0.0, 1.0))
    rgb = np.where((~inside)[..., None], atmo, rgb)
    a = np.where(~inside, halo_str * 255.0, a)

    out = np.concatenate([rgb, a[..., None]], axis=-1)
    return Image.fromarray(np.clip(out, 0, 255).astype(np.uint8), "RGBA")


# --------------------------------------------------------------------------- ico
def write_ico(path, pngs):
    """ICONDIR + N x ICONDIRENTRY + os PNGs. PNG dentro de .ico e' aceito desde o Vista e
    evita montar DIB de cabeca para baixo com mascara AND, que e' onde este tipo de script
    costuma errar."""
    with open(path, "wb") as fh:
        fh.write(struct.pack("<HHH", 0, 1, len(pngs)))
        offset = 6 + 16 * len(pngs)
        for size, data in pngs:
            b = 0 if size >= 256 else size
            fh.write(struct.pack("<BBBBHHII", b, b, 0, 0, 1, 32, len(data), offset))
            offset += len(data)
        for _, data in pngs:
            fh.write(data)


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    print("renderizando %dx%d..." % (RENDER, RENDER))
    big = render(RENDER)

    pngs = []
    for s in SIZES:
        img = big.resize((s, s), Image.LANCZOS)
        p = os.path.join(OUT_DIR, "icon_%d.png" % s)
        img.save(p)
        with open(p, "rb") as fh:
            pngs.append((s, fh.read()))
        print("  icon_%d.png" % s)

    ico = os.path.join(OUT_DIR, "icon.ico")
    write_ico(ico, pngs)
    print("icon.ico: %d bytes, %d tamanhos (%s)"
          % (os.path.getsize(ico), len(SIZES), ", ".join(str(s) for s in SIZES)))


if __name__ == "__main__":
    main()
