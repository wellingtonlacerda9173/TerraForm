"""As ruínas da Sementeira: obeliscos com símbolo, mural da ordem, altar, pilares, portal, lajes e a Semente.

Pedra escura lavrada por quem não era gente: planos que torcem, juntas finas e luz por dentro. +Z é a frente. Os três
símbolos (0 círculo, 1 triângulo, 2 onda) são os mesmos no obelisco e no mural: src/campaign/campaign_props.cpp mostra
só a parte certa."""

from __future__ import annotations

import math

import numpy as np

from kit.malha import COBRE, LUZ_FRIA, OURO, PEDRA, PEDRA_CLARA, QUITINA, Material, retangulo
from kit.saida import modelo

BASALTO = PEDRA._replace(cor=(74, 66, 64), sujo=0.05)
LAVRADO = PEDRA_CLARA._replace(cor=(112, 98, 88), sujo=0.04)
FUNDO = Material(QUITINA, (34, 30, 32))
BRONZE = COBRE._replace(cor=(150, 104, 66), sujo=0.10)
LUME = LUZ_FRIA._replace(cor=(96, 244, 206))
SEIVA = LUZ_FRIA._replace(cor=(150, 255, 170))
POEIRA = dict(base=0.14, baixo=0.75, altura=0.7, topo=0.42, fresta=0.40)


# --- formas -------------------------------------------------------------------------------------------

def rocha(k, tam, pos, semente, mat=BASALTO, giro=None, lados=9, aneis=5):
    """Pedra quebrada: esfera amassada, com as faces chatas."""
    if k.pequeno(2 * max(tam)):
        return
    n, m = (lados, aneis) if k.nivel == 0 else (6, 4)
    r = np.random.default_rng(semente)
    eixos = r.normal(size=(9, 3))
    eixos /= np.linalg.norm(eixos, axis=1)[:, None]
    corte = r.uniform(0.62, 0.95, 9)

    def ponto(i, j):
        a, p = 2 * math.pi * (i % n) / n, math.pi * (j / m - 0.5)
        d = np.array([math.cos(p) * math.sin(a), math.sin(p), math.cos(p) * math.cos(a)])
        alcance = 1.0                                       # planos que cortam a esfera: lascas de verdade
        for e, c in zip(eixos, corte):
            f = d @ e
            if f > 1e-3:
                alcance = min(alcance, c / f)
        return d * alcance * np.asarray(tam, float)
    G = np.array([[ponto(i, j) for i in range(n)] for j in range(m + 1)])
    tri = []
    for j in range(m):
        for i in range(n):
            a, b, c, d = G[j, i], G[j, (i + 1) % n], G[j + 1, (i + 1) % n], G[j + 1, i]
            tri += [(a, b, c), (a, c, d)]
    P, N = [], []
    for t in tri:
        g = np.cross(t[1] - t[0], t[2] - t[0])
        if np.linalg.norm(g) < 1e-9:
            continue
        g /= np.linalg.norm(g)
        if g @ (t[0] + t[1] + t[2]) < 0:
            g = -g
        P += list(t)
        N += [g] * 3
    with k.em(pos, giro):
        k.add(P, N, np.arange(len(P)).reshape(-1, 3), mat)


def prisma(k, aneis, lados, mat, inicio=0.0, topo=True):
    """Coluna facetada: `aneis` = (altura, raio, giro em graus). Quinas vivas, faces que podem torcer."""
    def canto(a, i):
        y, r, g = a
        t = math.radians(inicio + g + 360 * i / lados)
        return np.array([math.sin(t) * r, y, math.cos(t) * r])
    P, N = [], []

    def tri(a, b, c, fora):
        g = np.cross(b - a, c - a)
        if np.linalg.norm(g) < 1e-9:
            return
        g /= np.linalg.norm(g)
        P.extend((a, b, c))
        N.extend([g if g @ fora > 0 else -g] * 3)
    for a, b in zip(aneis[:-1], aneis[1:]):
        for i in range(lados):
            q = [canto(a, i), canto(a, i + 1), canto(b, i + 1), canto(b, i)]
            fora = sum(q) / 4 - np.array([0, (a[0] + b[0]) / 2, 0])
            if a[0] == b[0]:                                # degrau: a face olha para cima ou para baixo
                fora = np.array([0, 1.0 if b[1] < a[1] else -1.0, 0])
            tri(q[0], q[1], q[2], fora)
            tri(q[0], q[2], q[3], fora)
    if topo:
        y = aneis[-1][0]
        for i in range(lados):
            tri(np.array([0, y, 0]), canto(aneis[-1], i), canto(aneis[-1], i + 1), np.array([0, 1.0, 0]))
    k.add(P, N, np.arange(len(P)).reshape(-1, 3), mat)


def aro(k, raio, larg, z, mat, n=28, de=0.0, ate=360.0):
    """Fita circular chata no plano XY."""
    a = np.radians(np.linspace(de, ate, max(4, int(k.seg(n) * abs(ate - de) / 360)) + 1))
    c = np.stack([np.cos(a), np.sin(a)], 1)
    P = np.concatenate([np.column_stack([c * (raio + larg / 2), np.full(len(a), z)]), np.column_stack([c * (raio - larg / 2), np.full(len(a), z)])])
    m = len(a)
    i = np.arange(m - 1)
    k.add(P, np.tile([0, 0, 1.0], (len(P), 1)), np.concatenate([np.stack([i, i + 1, m + i + 1], 1), np.stack([i, m + i + 1, m + i], 1)]), mat)


def traco(k, pontos, larg, z, mat):
    """Linha quebrada chata no plano XY, com os cantos emendados."""
    p = np.asarray(pontos, float)
    d = np.diff(p, axis=0)
    d /= np.linalg.norm(d, axis=1)[:, None]
    n = np.stack([-d[:, 1], d[:, 0]], 1)
    m = [n[0]] + [(n[i] + n[i + 1]) / (1 + n[i] @ n[i + 1]) for i in range(len(n) - 1)] + [n[-1]]
    m = np.array(m) * larg / 2
    P = np.column_stack([np.concatenate([p + m, p - m]), np.full(2 * len(p), z)])
    q, i = len(p), np.arange(len(p) - 1)
    k.add(P, np.tile([0, 0, 1.0], (len(P), 1)), np.concatenate([np.stack([i, i + 1, q + i + 1], 1), np.stack([i, q + i + 1, q + i], 1)]), mat)


def simbolo(k, qual, r, mat=LUME, z=0.0):
    """Os três símbolos, inscritos num círculo de raio `r`. Traço grosso: leem-se de longe e na poeira."""
    g = r * 0.17
    if qual == 0:                                           # círculo com o miolo cheio
        aro(k, r * 0.86, g, z, mat)
        k.placa([(r * 0.30 * math.cos(t), r * 0.30 * math.sin(t)) for t in np.linspace(0, 2 * math.pi, 15)[:-1]], z, mat)
    elif qual == 1:                                         # triângulo cortado por uma barra
        a = [(r * 0.95 * math.sin(t), r * 0.95 * math.cos(t) - r * 0.12) for t in np.radians([0, 120, 240])]
        meio = [((a[2][0] + a[1][0]) / 2, a[1][1]), a[1], a[0], a[2], ((a[2][0] + a[1][0]) / 2, a[1][1])]
        traco(k, meio, g, z, mat)
        traco(k, [(-r * 0.30, -r * 0.10), (r * 0.30, -r * 0.10)], g, z, mat)
    else:                                                   # três ondas
        for y in (0.52, 0.0, -0.52):
            x = np.linspace(-0.88, 0.88, 13 if k.nivel == 0 else 7)
            traco(k, [(r * t, r * (y + 0.17 * math.sin(t / 0.88 * 2 * math.pi))) for t in x], g, z, mat)


def quatro_faces(k):
    for a in (0, 90, 180, 270):
        with k.em(giro=("y", a)):
            yield a


# --- obelisco -----------------------------------------------------------------------------------------

@modelo("ruin_obelisk", (5000, 1800), 0.18, POEIRA, alcance=1.4)
def obelisco(k):
    """4,8 m. O símbolo sai nas quatro faces; as juntas (`seams`) só acendem quando ele está ativo."""
    raiz2 = math.sqrt(2)
    prisma(k, [(-0.90, 1.10, 0), (0.16, 1.06, 0), (0.24, 0.98, 0)], 4, BASALTO, 45)
    prisma(k, [(0.20, 0.86, 0), (0.42, 0.84, 0), (0.50, 0.76, 0)], 4, LAVRADO, 45)
    # Fuste em três blocos, com a junta recuada entre eles.
    def r(y):
        return (0.50 - 0.052 * y) * raiz2
    blocos = ((0.50, 1.22), (1.30, 2.72), (2.80, 4.05))
    for a, b in blocos:
        prisma(k, [(a, r(a) - 0.05, 0), (a + 0.05, r(a), 0), (b - 0.05, r(b), 0), (b, r(b) - 0.05, 0)], 4, BASALTO, 45)
    prisma(k, [(1.18, r(1.2) - 0.10, 0), (1.34, r(1.3) - 0.10, 0)], 4, FUNDO, 45, False)
    prisma(k, [(2.68, r(2.7) - 0.10, 0), (2.84, r(2.8) - 0.10, 0)], 4, FUNDO, 45, False)
    prisma(k, [(4.05, r(4.05) - 0.06, 0), (4.14, r(4.1) - 0.06, 0), (4.80, 0.05, 0)], 4, LAVRADO, 45)
    inclina = math.degrees(math.atan(0.052))
    for a in quatro_faces(k):
        # Medalhão do símbolo.
        y = 2.02
        with k.em((0, y, 0.50 - 0.052 * y), ("x", -inclina)):
            k.moldura(retangulo(0.66, 0.80, 0.06, 1), retangulo(0.56, 0.70, 0.04, 1), -0.03, 0.035, BRONZE, ch=0.008)
            k.placa(retangulo(0.57, 0.71), 0.004, FUNDO)
            for qual in range(3):
                with k.parte(f"sym{qual}"):
                    simbolo(k, qual, 0.235, z=0.012)
        # Caneluras que descem até a base e nervuras do alto.
        for x in (-0.24, 0.24):
            for y0, y1 in ((0.58, 1.14), (2.90, 3.92)):
                m = (y0 + y1) / 2
                with k.em((x * (1 - 0.10 * m), m, 0.50 - 0.052 * m), ("x", -inclina)):
                    k.placa(retangulo(0.045, y1 - y0), 0.004, FUNDO)
                    with k.parte("seams"):
                        k.placa(retangulo(0.020, y1 - y0 - 0.06), 0.009, LUME)
        with k.em((0, 3.42, 0.50 - 0.052 * 3.42), ("x", -inclina)):
            k.placa([(-0.06, -0.34), (0.06, -0.34), (0.0, 0.40)], 0.006, BRONZE)
    with k.parte("seams"):
        prisma(k, [(1.235, r(1.2) - 0.075, 0), (1.285, r(1.3) - 0.075, 0)], 4, LUME, 45, False)
        prisma(k, [(2.735, r(2.7) - 0.075, 0), (2.785, r(2.8) - 0.075, 0)], 4, LUME, 45, False)
    for i, (x, z, t) in enumerate(((1.05, 0.75, 0.22), (-1.12, 0.30, 0.17), (0.55, -1.10, 0.20), (-0.75, -0.98, 0.26))):
        rocha(k, (t * 1.3, t * 0.8, t), (x, 0.02, z), 60 + i)


# --- mural --------------------------------------------------------------------------------------------

@modelo("ruin_mural", (5500, 2000), 0.20, POEIRA, alcance=1.6)
def mural(k):
    """A ordem dos obeliscos, da esquerda para a direita de quem olha: um, dois e três pontos em cima de cada nicho.
    Partes `s<lugar>_<símbolo>`."""
    # Parede em três lajes, a da direita quebrada no alto.
    lajes = [([(-2.45, -0.8), (-0.83, -0.8), (-0.83, 3.10), (-2.30, 2.95), (-2.45, 2.70)], 0.0),
             ([(-0.79, -0.8), (0.79, -0.8), (0.79, 3.22), (-0.79, 3.12)], 0.04),
             ([(0.83, -0.8), (2.45, -0.8), (2.45, 2.36), (2.12, 2.52), (1.84, 2.44), (1.52, 2.86), (0.83, 3.20)], 0.0)]
    for contorno, sai in lajes:
        k.extrusao(contorno, -0.34 + sai, 0.10 + sai, BASALTO, ch=0.035)
    k.caixa((5.3, 0.62, 1.05), (0, -0.10, -0.08), LAVRADO, ch=0.05)
    k.caixa((4.9, 0.10, 0.80), (0, 0.24, -0.06), BASALTO, ch=0.03)
    for lugar in range(3):
        x = (lugar - 1) * 1.62
        sai = 0.10 + (0.04 if lugar == 1 else 0.0)
        with k.em((x, 1.34, sai)):
            k.moldura(retangulo(1.20, 1.28, 0.10, 2), retangulo(1.02, 1.10, 0.07, 2), -0.05, 0.05, BRONZE, ch=0.010)
            k.placa(retangulo(1.03, 1.11), 0.004, FUNDO)
            for qual in range(3):
                with k.parte(f"s{lugar}_{qual}"):
                    simbolo(k, qual, 0.42, z=0.016)
            # A conta: um, dois, três.
            for i in range(lugar + 1):
                with k.em(((i - lugar / 2) * 0.26, 0.92, 0)):
                    k.torno([(0.100, -0.02), (0.100, 0.03), (0.075, 0.04), (0.075, 0.012), (0, 0.012)], eixo="z", lados=12, mat=BRONZE, ch=0)
                    k.torno([(0.066, 0.016), (0.045, 0.036), (0, 0.044)], eixo="z", lados=10, mat=LUME, ch=0, liso=60)
        # Seta do lado para o próximo.
        if lugar < 2:
            with k.em((x + 0.81, 1.34, 0.15)):
                k.placa([(-0.075, -0.13), (0.085, 0.0), (-0.075, 0.13), (-0.035, 0.0)], 0.004, LUME)
    with k.em((0, 0.60, 0.10)):
        for lugar in range(3):
            traco(k, [((lugar - 1) * 1.62 - 0.55, 0), ((lugar - 1) * 1.62 + 0.55, 0)], 0.03, 0.045, BRONZE)
    for i, (x, z, t) in enumerate(((2.35, 0.75, 0.34), (1.75, 1.00, 0.20), (2.85, 0.20, 0.26), (-2.75, 0.35, 0.22))):
        rocha(k, (t * 1.2, t * 0.8, t), (x, 0.05, z), 80 + i)


# --- altar e Semente ----------------------------------------------------------------------------------

@modelo("ruin_altar", (5000, 1900), 0.14, POEIRA, alcance=0.9)
def altar(k):
    """Pedestal da Semente. Os quatro ganchos (`claw0..3`: +Z, +X, -Z, -X) fecham sobre ela e abrem quando o guarda cai."""
    prisma(k, [(-0.80, 1.18, 0), (0.12, 1.14, 0), (0.18, 1.08, 0)], 8, BASALTO, 22.5)
    prisma(k, [(0.16, 0.92, 0), (0.30, 0.90, 0), (0.36, 0.82, 0)], 8, LAVRADO, 22.5)
    prisma(k, [(0.34, 0.50, 0), (0.62, 0.38, 14), (0.84, 0.44, 28), (0.94, 0.60, 34), (1.02, 0.62, 34), (1.04, 0.56, 34)], 8, BASALTO, 22.5)
    k.torno([(0.42, 1.03), (0.42, 1.07), (0.34, 1.08), (0.28, 1.05), (0, 1.03)], lados=20, mat=BRONZE, ch=0.006)
    k.torno([(0.26, 1.055), (0.20, 1.075), (0, 1.080)], lados=16, mat=LUME, ch=0, liso=60)
    prisma(k, [(0.215, 0.925, 0), (0.255, 0.925, 0)], 8, LUME, 22.5, False)
    for i in range(4):
        with k.em(giro=("y", 90 * i)), k.parte(f"claw{i}", (0, 0.98, 0.52)):
            curva = [(0, 0.96, 0.50), (0, 1.12, 0.60), (0, 1.40, 0.62), (0, 1.66, 0.48), (0, 1.84, 0.26), (0, 1.90, 0.10)]
            k.tubo(curva, 0.085, BASALTO, 6, curva=0.16, r1=0.022, passo=3)
            k.tubo([(0, 1.13, 0.545), (0, 1.40, 0.555), (0, 1.62, 0.43)], 0.018, LUME, 5, curva=0.16, passo=3)
            k.torno([(0.12, -0.05), (0.12, 0.05), (0.09, 0.07), (0, 0.07)], (0, 0.96, 0.50), (0, 1, 0.3), 8, BRONZE, 0.01)


@modelo("seed", (6500, 2400), 0.05, dict(base=0.04, baixo=0.0, altura=0.2, topo=0.05, fresta=0.20), chao=False, alcance=0.20)
def semente(k):
    """A Semente: 0,62 m, casca de nervuras em espiral com a seiva acesa entre elas. Origem no centro."""
    alto, larg = 0.31, 0.185

    def raio(t):                                            # t: 0 = ponta de baixo, 1 = a de cima
        return larg * (math.sin(math.pi * t ** 0.86) ** 0.80) if 0 < t < 1 else 0.0
    k.torno([(raio(t) * 0.86, (t * 2 - 1) * alto * 0.96) for t in np.linspace(0, 1, 13)], lados=20, mat=SEIVA, ch=0, liso=181)
    casca = OURO._replace(cor=(122, 92, 58), sujo=0.05)
    n = 9
    for i in range(n):
        pontos = []
        for t in np.linspace(0.015, 0.985, 13 if k.nivel == 0 else 8):
            a = 2 * math.pi * (i / n + 0.42 * t)
            pontos.append((math.sin(a) * raio(t), (t * 2 - 1) * alto, math.cos(a) * raio(t)))
        k.tubo(pontos, 0.030, casca, 6, curva=0, perfil=[(-0.020, -0.034), (0.022, -0.020), (0.030, 0.0), (0.022, 0.020), (-0.020, 0.034)],
               frente=(math.sin(2 * math.pi * i / n), 0, math.cos(2 * math.pi * i / n)))
    for s in (-1, 1):
        k.torno([(0.0, 0.0), (0.050, 0.02), (0.044, 0.07), (0.018, 0.13), (0, 0.15)], (0, s * (alto - 0.045), 0), (0, s, 0), 9, BRONZE, 0.004)
    for t in (0.33, 0.60):
        k.anel(raio(t) + 0.012, 0.010, (0, (t * 2 - 1) * alto, 0), lados=24, mat=BRONZE, gomos=6)


# --- pilares, portal e lajes --------------------------------------------------------------------------

def fuste(k, alto, r0, r1, giro, blocos, quebrado=False, semente_=0):
    r = np.random.default_rng(semente_)
    passo = alto / blocos
    for i in range(blocos):
        a, b = i * passo, (i + 1) * passo - 0.05
        ra, rb = r0 + (r1 - r0) * a / alto, r0 + (r1 - r0) * b / alto
        g = giro * i / blocos + r.uniform(-1.5, 1.5)
        with k.em((r.uniform(-0.02, 0.02), 0, r.uniform(-0.02, 0.02))):
            if quebrado and i == blocos - 1:                # topo partido em diagonal
                rocha(k, (rb * 0.95, passo * 0.62, rb * 0.95), (0, a + passo * 0.18, 0), 900 + semente_, lados=8)
                continue
            prisma(k, [(a, ra - 0.05, g), (a + 0.05, ra, g), (b - 0.05, rb, g + giro / blocos), (b, rb - 0.05, g + giro / blocos)], 6, BASALTO)
            prisma(k, [(b - 0.02, rb - 0.10, g), (b + 0.07, rb - 0.10, g)], 6, FUNDO, 0, False)


@modelo("ruin_pillar", (3000, 1100), 0.20, POEIRA, alcance=1.4)
def pilar(k):
    """Pilar inteiro, 5,6 m, torcido como um broto."""
    prisma(k, [(-1.00, 0.98, 0), (0.20, 0.94, 0), (0.28, 0.86, 0)], 6, LAVRADO)
    with k.em((0, 0.28, 0)):
        fuste(k, 4.6, 0.66, 0.46, 48, 5, semente_=3)
    prisma(k, [(4.84, 0.50, 48), (5.02, 0.74, 48), (5.20, 0.76, 48), (5.26, 0.70, 48)], 6, LAVRADO)
    prisma(k, [(5.26, 0.40, 48), (5.60, 0.14, 70)], 6, BASALTO)
    for y, t in ((1.9, 0.63), (3.7, 0.57)):
        prisma(k, [(y, t + 0.02, 20), (y + 0.10, t + 0.02, 20)], 6, BRONZE, 0, False)
    for i, (x, z, t) in enumerate(((0.95, 0.60, 0.22), (-1.05, 0.10, 0.16), (-0.35, -1.05, 0.24))):
        rocha(k, (t * 1.2, t * 0.8, t), (x, 0.02, z), 20 + i)


@modelo("ruin_pillar_broken", (3500, 1300), 0.20, POEIRA, alcance=1.4)
def pilar_quebrado(k):
    """O toco, com o resto do fuste caído ao lado (+X)."""
    prisma(k, [(-1.00, 0.98, 0), (0.20, 0.94, 0), (0.28, 0.86, 0)], 6, LAVRADO)
    with k.em((0, 0.28, 0)):
        fuste(k, 2.3, 0.66, 0.58, 24, 3, True, 5)
    with k.em((1.15, 0.34, 0.25), [("y", -24), ("z", -86)]):
        fuste(k, 2.5, 0.56, 0.47, 26, 3, True, 8)
    for i, (x, z, t) in enumerate(((0.85, 1.05, 0.28), (1.9, 1.1, 0.18), (-0.95, 0.5, 0.20), (3.75, 1.0, 0.24), (0.3, -1.1, 0.22))):
        rocha(k, (t * 1.2, t * 0.8, t), (x, 0.03, z), 40 + i)


@modelo("ruin_arch", (6000, 2200), 0.25, POEIRA, alcance=1.8)
def portal(k):
    """Entrada: dois pilares e a verga com o olho aceso. Vão livre de 3,4 m por 4,3 m."""
    for lado in k.espelhados():
        with k.em((2.30, 0, 0)):
            prisma(k, [(-1.00, 1.00, 0), (0.22, 0.96, 0), (0.30, 0.88, 0)], 6, LAVRADO)
            with k.em((0, 0.30, 0)):
                fuste(k, 4.0, 0.68, 0.54, 30, 4, semente_=11 if lado > 0 else 12)
            prisma(k, [(4.24, 0.56, 30), (4.42, 0.78, 30), (4.52, 0.78, 30)], 6, LAVRADO)
    k.extrusao([(-3.25, 4.50), (3.05, 4.50), (3.15, 4.72), (2.60, 5.32), (0.75, 5.62), (0, 5.95), (-0.75, 5.62), (-2.75, 5.28), (-3.30, 4.80)],
               -0.52, 0.52, BASALTO, ch=0.05)
    for s in (0, 180):
        with k.em((0, 5.10, 0), ("y", s)), k.em((0, 0, 0.52)):
            k.torno([(0.46, -0.03), (0.46, 0.05), (0.34, 0.07), (0.32, 0.01), (0, 0.01)], eixo="z", lados=20, mat=BRONZE, ch=0.01)
            aro(k, 0.22, 0.045, 0.030, LUME, 20)
            k.torno([(0.085, 0.015), (0.06, 0.05), (0, 0.06)], eixo="z", lados=10, mat=LUME, ch=0, liso=60)
            for lado in k.espelhados():
                traco(k, [(0.62, 0.0), (1.30, 0.02), (1.62, -0.24), (2.60, -0.24)], 0.05, 0.006, BRONZE)
                traco(k, [(0.62, -0.16), (1.12, -0.16), (1.40, -0.40), (2.60, -0.40)], 0.03, 0.006, BRONZE)
    for i, (x, z, t) in enumerate(((3.35, 0.7, 0.30), (-3.25, 0.8, 0.24), (-1.35, -0.7, 0.18), (3.2, -0.8, 0.24))):
        rocha(k, (t * 1.2, t * 0.8, t), (x, 0.03, z), 100 + i)


@modelo("ruin_slab", (700, 300), 0.20, dict(base=0.20, baixo=0.55, altura=0.25, topo=0.35, fresta=0.40), alcance=0.5)
def laje(k):
    """Laje sextavada de 2 m, quase toda enterrada: o jogo pousa cada uma na altura do chão."""
    prisma(k, [(-0.60, 0.99, 0), (0.030, 0.985, 0), (0.055, 0.94, 0)], 6, LAVRADO)
    prisma(k, [(0.056, 0.60, 0), (0.0565, 0.56, 0)], 6, FUNDO, 0, False)
    with k.em((0, 0.058, 0), ("x", -90)):
        for a in range(0, 360, 60):
            with k.em(giro=("z", a + 30)):
                traco(k, [(0.60, 0), (0.86, 0)], 0.035, 0.0, BRONZE)
