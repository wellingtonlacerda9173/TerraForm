"""Gera src/generated_props.h - malhas assadas em arrays C++ (sucata dos pontos de interesse).

Posicoes / texcoords / cores, sem NORMAIS - o sombreado e' assado nas cores de vertice, com uma direcao de
luz fixa.

As UV saem em espaco de tile (0..1), NAO em coordenada de atlas: quem remapeia para o
retangulo do atlas e' prop_meshes.cpp, chamando atlas_uv() em tempo de execucao. Sem isso
o header geraria errado toda vez que um tile novo mudasse o layout do atlas.

So' a SUCATA dos pontos de interesse. Pedra e minerio sao desenhados com o solo (src/terrain/rocks.h).

Cada peca SUBSTITUI um bloco: ocupa y = 0..1.05 e cabe num CILINDRO de raio 0.50, para girar livremente
em Y sem sair da caixa de mira do tile (+-0.5).

Rodar:  python tools/gen_props.py
"""

import numpy as np
import trimesh

OUT = "src/generated_props.h"

LIGHT = np.array([-0.45, 0.80, -0.40])
LIGHT = LIGHT / np.linalg.norm(LIGHT)

# A cor de vertice e' um MULTIPLICADOR sobre a textura do atlas, nao a cor final da peca.
# Com um cinza absoluto aqui (116,120,126) a pedra escurecia duas vezes - textura ja cinza
# vezes 0,45 de cor - e saia quase preta no jogo, lida como um buraco no chao. Perto de
# branco, o que sobra e' so' o sombreado por face.
BASE_RGB = np.array([252.0, 252.0, 255.0])


def _finish(v, faces):
    m = trimesh.Trimesh(vertices=v, faces=faces, process=False)
    # trimesh 5.x: nondegenerate_faces() devolve a MASCARA, nao remove no lugar.
    m.update_faces(m.nondegenerate_faces())
    return m


# --------------------------------------------------------------------------- sucata dos POIs
# Os sitios espalhados pelo mapa sao feitos de pecas de foguete, antena,
# tubos e vidro. Sao ~55 tiles no mapa inteiro, entao o
# custo e' irrelevante e a unica questao e' a forma.
#
# Cada arquetipo e' montado com primitivas do trimesh e depois amassado por ruido,
# porque destroco reto le como caixa e destroco amassado le como destroco. Todos obedecem ao mesmo
# envelope: raio <= 0.50 no plano XZ (para a rotacao por hash ser segura) e altura <= 1.05.

def _fit_envelope(v, height=1.02, radius=0.48):
    """Assenta em y=0, limita a altura e corta o raio em XZ. """
    v[:, 0] -= 0.5 * (v[:, 0].max() + v[:, 0].min())
    v[:, 2] -= 0.5 * (v[:, 2].max() + v[:, 2].min())
    v[:, 1] -= v[:, 1].min()
    h = float(np.ptp(v[:, 1]))
    if h > 1e-6:
        v[:, 1] *= height / h
    rad = np.sqrt(v[:, 0] ** 2 + v[:, 2] ** 2)
    rmax = float(rad.max())
    if rmax > radius:
        v[:, 0] *= radius / rmax
        v[:, 2] *= radius / rmax
    return v


def _dent(v, rng, amp=0.05, waves=3):
    """Amassa por ondas direcionais com amplitude pequena."""
    d = np.zeros(len(v))
    for _ in range(waves):
        k = rng.normal(size=3)
        k /= np.linalg.norm(k)
        d += amp * np.sin(rng.uniform(2.0, 5.0) * (v @ k) + rng.uniform(0, 6.28))
    n = np.linalg.norm(v, axis=1, keepdims=True)
    n[n < 1e-6] = 1.0
    return v + (v / n) * d[:, None]


def make_scrap(kind, seed):
    rng = np.random.default_rng(seed)
    if kind == "plate":          # chapa de casco torcida
        m = trimesh.creation.box(extents=[0.95, 0.16, 0.85])
        v = _dent(np.array(m.vertices, float), rng, 0.10, 2)
        tw = rng.uniform(-0.28, 0.28)
        v[:, 1] += v[:, 0] * tw          # torce a chapa
        v[:, 1] += np.abs(v[:, 2]) * rng.uniform(-0.2, 0.2)
        return _finish(_fit_envelope(v, 0.55), np.array(m.faces))
    if kind == "cone":           # ogiva
        m = trimesh.creation.cone(radius=0.46, height=1.0, sections=10)
        v = _dent(np.array(m.vertices, float), rng, 0.07)
        return _finish(_fit_envelope(v), np.array(m.faces))
    if kind == "wedge":          # aleta
        m = trimesh.creation.box(extents=[0.22, 1.0, 0.9])
        v = np.array(m.vertices, float)
        top = v[:, 1] > 0
        v[top, 2] *= 0.35                # afina para cima
        v[top, 0] *= 0.6
        v = _dent(v, rng, 0.05, 2)
        return _finish(_fit_envelope(v), np.array(m.faces))
    if kind == "bell":           # bocal de motor
        m = trimesh.creation.cone(radius=0.48, height=0.95, sections=10)
        v = np.array(m.vertices, float)
        v[:, 1] = v[:, 1].max() - v[:, 1]   # inverte: boca para baixo
        v = _dent(v, rng, 0.05)
        return _finish(_fit_envelope(v), np.array(m.faces))
    if kind == "cyl":            # tubo com flanges
        m = trimesh.creation.cylinder(radius=0.30, height=1.0, sections=10)
        v = np.array(m.vertices, float)
        edge = np.abs(v[:, 1]) > 0.40 * np.abs(v[:, 1]).max()
        v[edge, 0] *= 1.35                # flange nas pontas
        v[edge, 2] *= 1.35
        v = _dent(v, rng, 0.03, 2)
        return _finish(_fit_envelope(v), np.array(m.faces))
    if kind == "mast":           # mastro com prato
        mast = trimesh.creation.box(extents=[0.16, 1.0, 0.16])
        dish = trimesh.creation.cone(radius=0.40, height=0.30, sections=9)
        dv = np.array(dish.vertices, float)
        dv[:, 1] = dv[:, 1].max() - dv[:, 1]
        dv[:, 1] += 0.52
        v = np.vstack([np.array(mast.vertices, float), dv])
        f = np.vstack([np.array(mast.faces), np.array(dish.faces) + len(mast.vertices)])
        return _finish(_fit_envelope(_dent(v, rng, 0.02, 2)), f)
    if kind == "disc":           # vigia / painel de vidro, em pe
        m = trimesh.creation.cylinder(radius=0.42, height=0.20, sections=12)
        v = np.array(m.vertices, float)
        v = v[:, [0, 2, 1]]              # deita o cilindro: eixo passa a ser Z
        v = _dent(v, rng, 0.03, 2)
        return _finish(_fit_envelope(v, 0.90), np.array(m.faces))
    raise ValueError(kind)


SCRAP_KINDS = ["plate", "cone", "wedge", "bell", "cyl", "mast", "disc"]


def bake(m, seed, density_px=24.0):
    rng = np.random.default_rng(seed ^ 0x9E37)
    v = np.asarray(m.vertices)
    f = np.asarray(m.faces)
    fn = np.asarray(m.face_normals)

    pos, uv, col = [], [], []
    for fi, tri in enumerate(f):
        n = fn[fi]
        lam = max(0.0, float(n @ LIGHT))
        # Faixa 0,55..1,07: da mesma ordem dos tres niveis que o terreno usa em modo imediato
        # (topo 1,00 / lado 0,72 / escuro 0,52), para a peca nao destoar do que esta em volta.
        shade = 0.55 + 0.52 * lam
        shade *= rng.uniform(0.94, 1.06)                # quebra a leitura de "facetas iguais"
        c = np.clip(BASE_RGB * shade, 0, 255).astype(np.uint8)

        # UV: projeta o triangulo no plano da propria face e recorta um pedaco do tile.
        #
        # A janela de UV e' PROPORCIONAL ao tamanho da faceta, nao um valor sorteado fixo. Com
        # janela fixa, uma faceta de 1.0 unidade e uma de 0.3 mostravam o MESMO pedaco de
        # textura, ou seja densidade de textura 3x diferente na mesma peca - e' isso que fazia
        # as pintas do carvao virarem blocos pretos em algumas faces e poeira em outras.
        # density_px = quantos pixels do atlas por unidade de mundo (o chao usa 16).
        t0 = np.cross(n, [0.0, 1.0, 0.0])
        if np.linalg.norm(t0) < 1e-6:
            t0 = np.cross(n, [1.0, 0.0, 0.0])
        t0 /= np.linalg.norm(t0)
        t1 = np.cross(n, t0)
        p = v[tri]
        a = p @ t0
        b = p @ t1
        # numpy 2.x removeu ndarray.ptp(); a funcao livre np.ptp continua.
        span = max(np.ptp(a), np.ptp(b), 1e-6)
        scale = density_px / 16.0
        # Deslocamento sorteado dentro do que sobra do tile, para as facetas nao repetirem o
        # mesmo recorte. Se a faceta ja ocupa o tile inteiro, nao sobra folga e o offset e' 0.
        eu = min(np.ptp(a) * scale, 1.0)
        ev = min(np.ptp(b) * scale, 1.0)
        ou = rng.uniform(0.0, max(0.0, 1.0 - eu))
        ov = rng.uniform(0.0, max(0.0, 1.0 - ev))
        for k in range(3):
            pos.append(p[k])
            uv.append([ou + (a[k] - a.min()) * scale, ov + (b[k] - b.min()) * scale])
            col.append(c)
    return np.array(pos, np.float32), np.array(uv, np.float32), np.array(col, np.uint8)


def fmt(values, per_line, conv):
    out, line = [], []
    for x in values:
        line.append(conv(x))
        if len(line) == per_line:
            out.append("    " + " ".join(line))
            line = []
    if line:
        out.append("    " + " ".join(line))
    return "\n".join(out)


def emit_family(L, name, baked):
    n = len(baked)
    L.append("inline constexpr int kProp%sVariants = %d;" % (name, n))
    L.append("inline constexpr int kProp%sVertexCount[%d] = { %s };"
             % (name, n, ", ".join(str(len(p)) for p, _, _ in baked)))
    L.append("")
    for i, (p, u, c) in enumerate(baked):
        L.append("inline constexpr float kProp%s%dPos[%d] = {" % (name, i, p.size))
        L.append(fmt(p.reshape(-1), 9, lambda x: "%.4ff," % x))
        L.append("};")
        L.append("inline constexpr float kProp%s%dUv[%d] = {" % (name, i, u.size))
        L.append(fmt(u.reshape(-1), 10, lambda x: "%.4ff," % x))
        L.append("};")
        L.append("inline constexpr uint8_t kProp%s%dCol[%d] = {" % (name, i, c.size))
        L.append(fmt(c.reshape(-1), 18, lambda x: "%d," % int(x)))
        L.append("};")
        L.append("")
    for field in ("Pos", "Uv", "Col"):
        ctype = "uint8_t" if field == "Col" else "float"
        L.append("inline constexpr const %s* kProp%s%s[kProp%sVariants] = { %s };"
                 % (ctype, name, field, name,
                    ", ".join("kProp%s%d%s" % (name, i, field) for i in range(n))))
    L.append("")


def report(title, baked):
    total = sum(len(p) for p, _, _ in baked)
    print("  %s: %d variantes, %d triangulos no total" % (title, len(baked), total // 3))
    for i, (p, _, _) in enumerate(baked):
        bb = p.max(axis=0) - p.min(axis=0)
        print("    %s %d: %3d tri  caixa %.2f x %.2f x %.2f"
              % (title, i, len(p) // 3, bb[0], bb[1], bb[2]))


def main():
    # A ordem desta lista E' a ordem dos indices usados por prop_meshes.cpp. Nao reordenar.
    scraps = [bake(make_scrap(k, 5000 + j), 5000 + j) for j, k in enumerate(SCRAP_KINDS)]

    L = []
    L.append("// GERADO POR tools/gen_props.py - NAO EDITAR A MAO.")
    L.append("//")
    L.append("// Sopa de triangulos (sem indices): cada 3 vertices sao uma face, com normal propria,")
    L.append("// que e' o que da o facetado. As cores ja tem a iluminacao assada.")
    L.append("//")
    L.append("// UV em espaco de TILE (0..1). prop_meshes.cpp remapeia para o atlas em runtime.")
    L.append("//")
    L.append("// Scrap = destroco que SUBSTITUI o cubo do bloco. Ocupa y = 0..1.05 e cabe num CILINDRO de raio")
    L.append("//        0.50, entao qualquer rotacao em Y ainda cabe no tile.")
    L.append("#pragma once")
    L.append("")
    L.append("#include <cstdint>")
    L.append("")
    emit_family(L, "Scrap", scraps)

    with open(OUT, "w", encoding="ascii") as fh:
        fh.write("\n".join(L))

    print("%s:" % OUT)
    report("sucata", scraps)


if __name__ == "__main__":
    main()
