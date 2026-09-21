"""Gera src/generated_props.h - malhas assadas em arrays C++ (pedras e blocos de minerio).

Por que assar em codigo, e nao carregar um arquivo de modelo: o TERRAFORMA nao tem
carregador de malha nenhum (zero ocorrencias de LoadModel no projeto) e todo o visual e'
procedural - nao ha um unico arquivo de imagem ou de modelo no repositorio. Assar mantem
essa propriedade: o executavel continua autocontido e nada precisa ser distribuido ao lado.

O molde e' o terrain_mesh.cpp, que e' o unico consumidor de malha gerada que ja existia:
posicoes / texcoords / cores / indices, sem NORMAIS - o sombreado e' assado nas cores de
vertice. Este script faz igual: calcula a iluminacao por vertice aqui, com uma direcao de
luz fixa, e grava na cor. Assim os props nao introduzem um caminho de shading novo.

As UV saem em espaco de tile (0..1), NAO em coordenada de atlas: quem remapeia para o
retangulo do atlas e' prop_meshes.cpp, chamando atlas_uv() em tempo de execucao. Sem isso
o header geraria errado toda vez que um tile novo mudasse o layout do atlas.

DUAS FAMILIAS, com restricoes diferentes:

  PEDRA (decorativa)  - solta no chao, pegada normalizada em 1.0 tile, 80 triangulos.
                        Nao existe na camada de blocos; e' so' enfeite.

  MINERIO             - SUBSTITUI o cubo de minerio, entao tem restricoes duras:
                        * ocupa y = 0..1.0, porque tudo em volta assume esse volume - a
                          hitbox de mira (base_y-0.05..base_y+1.05), o overlay de rachadura
                          (base_y+1.002), a altura do drop (+0.95) e a luz do Cristal (+0.5);
                        * o envelope e' um CILINDRO de raio 0.50, nao um quadrado de lado 1.02.
                          A diferenca importa porque as instancias giram livremente em Y: uma
                          peca normalizada por BOUNDING BOX cabe no tile parada, mas a 45 graus
                          a diagonal chega a 1.41 e sai da AABB de mira, que e' tile_min..tile_max
                          = +-0.5 exatos (building_interaction.cpp:163). Normalizando pelo raio
                          maximo no plano XZ, a peca cabe em QUALQUER rotacao, por construcao.
                          (A justificativa anterior citava o cursor de mira de 1.04 - esse cursor
                          esta atras de DEBUG_DRAW_COLLISIONS = false e nao e' desenhado.);
                        * topo com media ~0.97 e faixa ~0.85..1.05, NAO "irregular ate 1.0":
                          a colisao (player_physics.cpp:523) e a camera (camera.cpp:249) somam
                          get_block_height() = 1.0 fixo, entao um topo com media baixa faria o
                          jogador FLUTUAR sobre as depressoes da rocha;
                        * base chata, para assentar no terreno sem flutuar;
                        * 80 triangulos, os MESMOS das pedras. Comecou com 20 para economizar
                          (minerio cobre ~3,6% do mundo e ha centenas de instancias visiveis),
                          mas 20 facetas numa peca do tamanho de um tile dao facetas enormes e
                          chapadas que leem como gema de vidro, nao como rocha - reprovado a
                          olho. O orcamento e' pago encurtando o RAIO da malha em main.cpp, que
                          custa area (quadratico) em vez de qualidade por peca.

Rodar:  python tools/gen_props.py
"""

import numpy as np
import trimesh

OUT = "src/generated_props.h"

ROCK_VARIANTS = 4
ROCK_SUBDIV = 1                 # 80 faces - proposital: a estetica do jogo e' facetada
ORE_VARIANTS = 10
ORE_SUBDIV = 1                  # 80 faces, o MESMO das pedras - ver a nota de orcamento
ORE_LOD_SUBDIV = 0              # 20 faces, para as instancias distantes (ver main.cpp)
ORE_RADIUS = 0.50               # RAIO no plano XZ - ver a nota no topo
ORE_CUBE_BLEND = 0.20           # quanto a icosfera e' puxada para a forma de cubo

LIGHT = np.array([-0.45, 0.80, -0.40])
LIGHT = LIGHT / np.linalg.norm(LIGHT)

# A cor de vertice e' um MULTIPLICADOR sobre a textura do atlas, nao a cor final da peca.
# Com um cinza absoluto aqui (116,120,126) a pedra escurecia duas vezes - textura ja cinza
# vezes 0,45 de cor - e saia quase preta no jogo, lida como um buraco no chao. Perto de
# branco, o que sobra e' so' o sombreado por face.
BASE_RGB = np.array([252.0, 252.0, 255.0])


def _craggy(seed, subdiv, waves, amp_lo, amp_hi):
    """Icosfera deformada por soma de ondas direcionais.

    Ruido por vertice independente vira uma bola de agulhas; ondas de baixa frequencia dao
    MASSA, que e' o que faz ler como rocha.
    """
    rng = np.random.default_rng(seed)
    m = trimesh.creation.icosphere(subdivisions=subdiv, radius=1.0)
    v = np.array(m.vertices, dtype=np.float64)

    disp = np.zeros(len(v))
    for _ in range(waves):
        d = rng.normal(size=3)
        d /= np.linalg.norm(d)
        freq = rng.uniform(1.2, 3.0)
        amp = rng.uniform(amp_lo, amp_hi)
        disp += amp * np.sin(freq * (v @ d) + rng.uniform(0, 6.28))
    v *= (1.0 + disp)[:, None]
    return v, np.array(m.faces), rng


def _finish(v, faces):
    m = trimesh.Trimesh(vertices=v, faces=faces, process=False)
    # trimesh 5.x: nondegenerate_faces() devolve a MASCARA, nao remove no lugar.
    m.update_faces(m.nondegenerate_faces())
    return m


def make_rock(seed):
    v, faces, rng = _craggy(seed, ROCK_SUBDIV, 5, 0.08, 0.20)

    # Achatamento nao-uniforme: pedra no chao e' mais larga que alta.
    v *= np.array([rng.uniform(0.9, 1.25), rng.uniform(0.75, 1.05), rng.uniform(0.9, 1.25)])

    # Normaliza a pegada horizontal para 1.0: assim a escala no call site e' em TILES, que
    # e' a unidade do mundo. Sem isto, mexer no ruido mudaria o tamanho das pedras no jogo.
    v /= max(np.ptp(v[:, 0]), np.ptp(v[:, 2]))

    # Assenta a base em y = 0 para o call site poder posicionar pela altura do terreno.
    v[:, 1] -= v[:, 1].min()
    return _finish(v, faces)


def make_ore_chunk(seed, subdiv=ORE_SUBDIV):
    """Massa rochosa que PREENCHE o tile. Ver a nota de restricoes no topo do arquivo.

    `subdiv` menor produz a versao de longe. As ondas de deformacao sao sorteadas do MESMO
    seed e na mesma ordem, entao as duas versoes tem a mesma silhueta - o que faz a troca de
    nivel nao piscar.
    """
    v, faces, _ = _craggy(seed, subdiv, 4, 0.10, 0.26)

    # Puxa a icosfera na direcao de um CUBO. Uma icosfera inscrita no tile deixa os quatro
    # cantos de solo a mostra, e uma jazida vira campo de pedregulhos com terra entre eles;
    # puxada para cubo, ela encosta nas bordas e tiles vizinhos formam massa continua - que e'
    # o que faz ler como afloramento. A normalizacao de Chebyshev (dividir pelo maior eixo em
    # modulo) e' exatamente "projetar na superficie do cubo".
    cheb = np.maximum(np.abs(v).max(axis=1), 1e-6)
    v = v * (1.0 - ORE_CUBE_BLEND) + (v / cheb[:, None]) * ORE_CUBE_BLEND

    # Normaliza pelo RAIO maximo no plano XZ, nao pela caixa. Ver a nota de rotacao no topo:
    # normalizar por caixa deixaria a peca sair do tile assim que ela girasse.
    v[:, 0] -= 0.5 * (v[:, 0].max() + v[:, 0].min())
    v[:, 2] -= 0.5 * (v[:, 2].max() + v[:, 2].min())
    # Escala pelo raio MEDIO e depois CORTA os poucos vertices que passarem de ORE_RADIUS.
    # Escalar pelo raio maximo (o obvio) encolhia o corpo inteiro por causa de uma ponta so': a
    # peca ficava com 0.64-0.88 de largura contra 1.05 de altura e lia como menir, nao como
    # pedregulho. Pelo raio medio o corpo preenche o disco, e o corte garante o limite de
    # rotacao do mesmo jeito.
    rad = np.sqrt(v[:, 0] ** 2 + v[:, 2] ** 2)
    v[:, 0] *= (ORE_RADIUS * 0.86) / float(rad.mean())
    v[:, 2] *= (ORE_RADIUS * 0.86) / float(rad.mean())
    rad = np.sqrt(v[:, 0] ** 2 + v[:, 2] ** 2)
    over = rad > ORE_RADIUS
    if over.any():
        f = ORE_RADIUS / rad[over]
        v[over, 0] *= f
        v[over, 2] *= f

    # Altura. Normaliza 0..1 e aplica uma CURVA DE POTENCIA, nao uma compressao de faixa.
    #
    # A versao anterior empurrava metade dos vertices (corte pela mediana) para dentro de uma
    # faixa estreita perto de 1.0. Isso punha o topo na altura certa, mas achatava a coroa: a
    # pedra virava um TAMBOR de topo plano e lados retos - reprovado a olho, e com razao, porque
    # o que se aprovou nas pedras decorativas e' justamente a silhueta abaulada.
    #
    # y^0.45 levanta o corpo todo (0.5 -> 0.73, 0.8 -> 0.91) mantendo a curvatura, entao o topo
    # sobe sem virar um disco. O topo fica em 1.05 e a superficie media em ~0.85 - o jogador
    # anda um pouco acima do vao entre pedras, e essa e' a troca consciente por uma silhueta que
    # le como rocha.
    v[:, 1] -= v[:, 1].min()
    v[:, 1] /= np.ptp(v[:, 1])
    v[:, 1] = np.power(v[:, 1], 0.62) * 1.05

    # AFUNILAMENTO POR ALTURA - e' isto que da silhueta de pedregulho em vez de tambor.
    # A icosfera, depois de normalizada em XZ, fica com o corpo cheio ate bem alto e um corte
    # no topo. Encolhendo o raio em funcao da altura, a peca vira um domo sobre um plinto baixo:
    # a base larga e' o que encosta nas pedras vizinhas e faz a jazida ler como macico, e o domo
    # e' o que faz cada pedra ler como pedra. O fator multiplica o raio EXISTENTE, entao toda a
    # irregularidade do ruido continua ali - nao vira um cone liso.
    t = np.clip((v[:, 1] - 0.34) / (1.05 - 0.34), 0.0, 1.0)
    t = t * t * (3.0 - 2.0 * t)
    shrink = 1.0 - 0.62 * t
    v[:, 0] *= shrink
    v[:, 2] *= shrink

    # Base chata: qualquer vertice na faixa mais baixa e' rebaixado a y = 0. Sem isto a rocha
    # toca o terreno em poucos pontos e le como se estivesse flutuando na borda.
    v[v[:, 1] < 0.07, 1] = 0.0

    return _finish(v, faces)


# --------------------------------------------------------------------------- sucata dos POIs
# Os 8 sitios espalhados pelo mapa (world.cpp, Passo 7) sao feitos de pecas de foguete, antena,
# tubos e vidro - todas desenhadas como CUBO ate agora. Sao ~55 tiles no mapa inteiro, entao o
# custo e' irrelevante e a unica questao e' a forma.
#
# Nao sao rocha: cada arquetipo e' montado com primitivas do trimesh e depois amassado por ruido,
# porque destroco reto le como caixa e destroco amassado le como destroco. Todos obedecem o MESMO
# envelope da rocha: raio <= 0.50 no plano XZ (para a rotacao por hash ser segura) e altura <= 1.05.

def _fit_envelope(v, height=1.02, radius=0.48):
    """Assenta em y=0, limita a altura e corta o raio em XZ. Mesmo contrato da rocha."""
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
    """Amassa por ondas direcionais - mesmo truque da rocha, com amplitude bem menor."""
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
    rocks = [bake(make_rock(1000 + i), 1000 + i) for i in range(ROCK_VARIANTS)]
    ores = [bake(make_ore_chunk(2000 + i), 2000 + i) for i in range(ORE_VARIANTS)]
    ores_lod = [bake(make_ore_chunk(2000 + i, ORE_LOD_SUBDIV), 2000 + i) for i in range(ORE_VARIANTS)]
    # A ordem desta lista E' a ordem dos indices usados por prop_meshes.cpp. Nao reordenar.
    scraps = [bake(make_scrap(k, 5000 + j), 5000 + j) for j, k in enumerate(SCRAP_KINDS)]

    L = []
    L.append("// GERADO POR tools/gen_props.py - NAO EDITAR A MAO.")
    L.append("//")
    L.append("// Sopa de triangulos (sem indices): cada 3 vertices sao uma face, com normal propria,")
    L.append("// que e' o que da o facetado. As cores ja tem a iluminacao assada - o projeto nao")
    L.append("// manda normais para a GPU em nenhum caminho de malha (ver terrain_mesh.cpp).")
    L.append("//")
    L.append("// UV em espaco de TILE (0..1). prop_meshes.cpp remapeia para o atlas em runtime.")
    L.append("//")
    L.append("// Rock = pedra decorativa solta (pegada 1.0 tile).")
    L.append("// Ore  = massa rochosa que SUBSTITUI o cubo de minerio. Ocupa y = 0..1.05 e cabe")
    L.append("//        num CILINDRO de raio %.2f, entao qualquer rotacao em Y ainda cabe no tile." % ORE_RADIUS)
    L.append("// OreLod = a MESMA rocha com 20 faces, para as instancias distantes e para os")
    L.append("//        satelites do aglomerado (ver prop_meshes.cpp).")
    L.append("#pragma once")
    L.append("")
    L.append("#include <cstdint>")
    L.append("")
    emit_family(L, "Rock", rocks)
    emit_family(L, "Ore", ores)
    emit_family(L, "OreLod", ores_lod)
    emit_family(L, "Scrap", scraps)

    with open(OUT, "w", encoding="ascii") as fh:
        fh.write("\n".join(L))

    print("%s:" % OUT)
    report("pedra", rocks)
    report("minerio", ores)
    report("minerio-lod", ores_lod)
    report("sucata", scraps)


if __name__ == "__main__":
    main()
