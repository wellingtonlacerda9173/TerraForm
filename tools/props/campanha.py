"""Objetos da campanha: o casco partido da Aurora, a caixa-preta, a cápsula de pouso, caixas, carga, painel e poste.

+Z é a frente (o lado de quem chega) e +X é o `right` de src/campaign/campaign_props.cpp, que põe os halos e os discos
de colisão nestas mesmas medidas."""

from __future__ import annotations

import math

import numpy as np

from kit.detalhes import (alca, aro_de_parafusos, cabo_solto, dobradica, letreiro, listras, mangueira, na_curva, parafuso, respiro, vigia)
from kit.malha import (ACO, AMARELO, BORRACHA_PRETA, BRANCO, BRANCO_USADO, CINZA, COBRE, ESCURO, FERRO, FULIGEM, GRAFITE, LARANJA, LONA,
                       LUZ_FRIA, LUZ_QUENTE, LUZ_VERMELHA, OURO, PANO, TITANIO, VISOR, circulo, retangulo)
from kit.saida import modelo

AMBAR = LUZ_QUENTE._replace(cor=(255, 158, 52))
FRIA = LUZ_FRIA._replace(cor=(158, 228, 255))
QUEIMADO = BRANCO._replace(cor=(96, 84, 76), sujo=0.12)
CHAMUSCADO = BRANCO._replace(cor=(158, 146, 132), sujo=0.08)
QUEIMADO_LARANJA = LARANJA._replace(cor=(122, 62, 34), sujo=0.12)


def cilindro_x(raio, centro):
    """Deitado ao longo de X: u = ângulo em volta do eixo (0 = topo, 90 = +Z), v = posição em X."""
    c = np.asarray(centro, float)

    def S(u, v):
        a = np.radians(u)
        N = np.stack([np.zeros_like(a), np.cos(a), np.sin(a)], 1)
        return c + N * raio + np.stack([v, np.zeros_like(a), np.zeros_like(a)], 1), N
    return S


def cone(r0, y0, r1, y1):
    """Tronco de cone em pé: u = azimute (0 = +Z, 90 = +X), v = altura."""
    k = (r0 - r1) / (y1 - y0)
    n = 1 / math.hypot(1, k)

    def S(u, v):
        a = np.radians(u)
        r = r0 + (r1 - r0) * (v - y0) / (y1 - y0)
        return np.stack([np.sin(a) * r, v, np.cos(a) * r], 1), np.stack([np.sin(a) * n, np.full_like(a, k * n), np.cos(a) * n], 1)
    return S


def torta(S, giro_u, giro_v, sai, u0, v0, larg):
    """Chapa arrancada: abre a partir de um dos lados, como tampa de lata."""
    def T(u, v):
        P, N = S(u, v)
        t = np.clip(((u - u0) * giro_u + (v - v0) * giro_v) / larg, 0, 1)
        return P + N * (sai * t ** 1.6)[:, None], N
    return T


# --- o casco ------------------------------------------------------------------------------------------

@modelo("aurora_hull", (22000, 7000), 0.5, dict(base=0.24, baixo=0.70, altura=0.75, topo=0.18, fresta=0.36), alcance=2.2, fino=0.012)
def casco(k):
    """Doze metros da ala C, meio enterrados: chapa rasgada, cavernas à mostra, o piso e os berços das cápsulas."""
    R, eixo = 2.75, (0.0, -0.18, -4.6)
    fora, dentro = cilindro_x(R, eixo), cilindro_x(R - 0.24, eixo)
    r = np.random.default_rng(41)
    colunas = np.linspace(-5.4, 5.4, 10)                 # cavernas
    gomos = np.linspace(-112, 112, 15)
    # Buracos: a ponta esquerda perdeu as costas, a direita a frente, e um rombo na frente mostra a ala por dentro.
    def falta(i, a):
        if i == 0:
            return a < -20 or 40 < a < 60
        if i == 1:
            return a < -68
        if i in (3, 4):
            return 26 < a < 92
        if i == 5:
            return 42 < a < 76
        if i == 7:
            return 8 < a < 40
        if i == 8:
            return a > 4
        return False

    centros = [(a0 + a1) / 2 for a0, a1 in zip(gomos, gomos[1:])]
    buracos = [(i, a) for i in range(3, 9) for a in centros if falta(i, a)]

    def fuligem(i, a):
        """0..1: o fogo saiu dos rombos e correu para trás (+X) e para cima."""
        perto = min(math.hypot((i - ii) * (0.62 if i > ii else 1.25), (a - aa) / 16 * (0.7 if abs(a) < abs(aa) else 1.1)) for ii, aa in buracos)
        return math.exp(-max(perto - 0.55, 0) / 0.85)

    for i, (x0, x1) in enumerate(zip(colunas, colunas[1:])):
        for j, (a0, a1) in enumerate(zip(gomos, gomos[1:])):
            a = (a0 + a1) / 2
            if falta(i, a):
                continue
            borda = any(falta(ii, aa) for ii, aa in ((i - 1, a), (i + 1, a), (i, a - 16), (i, a + 16)) if 0 <= ii < 9)
            ponta = i in (0, 8)
            f = fuligem(i, a) + r.uniform(-0.10, 0.10)
            fogo = f > 0.34
            faixa = 40 < a < 72 or -72 < a < -40
            mat = (QUEIMADO_LARANJA if fogo else LARANJA) if faixa and i in (2, 6) else FULIGEM if f > 0.80 else QUEIMADO if fogo else CHAMUSCADO if f > 0.18 else \
                BRANCO_USADO if r.random() < 0.30 else BRANCO
            u, v = [a0, a1], [x0 + 0.02, x1 - 0.02]
            S = fora
            if ponta:                                    # fim rasgado: cada tira acaba num ponto
                corta = r.uniform(0.05, 0.75)
                v = [x0 + corta, x1 - 0.02] if i == 0 else [x0 + 0.02, x1 - corta]
                S = torta(fora, 0, 1 if i == 8 else -1, r.uniform(-0.10, 0.34), 0, v[0] if i == 8 else v[1], v[1] - v[0])
            elif borda and r.random() < 0.6:
                lado = 1 if falta(i, a + 16) else -1
                S = torta(fora, lado, 0, r.uniform(0.10, 0.34), a0 if lado > 0 else a1, 0, a1 - a0)
            k.chapa(S, u, v, 0.035, mat, 3 if ponta or borda else 2, 2, ch=0.014, folga=0.010, fundo=True, sujo=0.12 * min(max(f, 0.0), 1.0))
            # Forro de dentro, com a manta aparecendo onde a chapa saiu.
            if not ponta and not (borda and r.random() < 0.5):
                P, N = dentro(np.array([a0, a1, a1, a0]), np.array([x0, x0, x1, x1]))
                k.add(P, -N, [(0, 1, 2), (0, 2, 3)], OURO if borda else CINZA if j % 3 else BRANCO_USADO, 0.15)
    # Cavernas: vigas em I que passam da chapa nas duas pontas.
    for i, x in enumerate(colunas):
        de, ate = -112.0, 112.0
        if i == 0:
            de, ate = -34.0, 96.0
        if i == 9:
            de, ate = -112.0, 38.0
        torto = r.uniform(-0.06, 0.06) if i in (0, 9) else 0.0
        with k.em((x + torto, eixo[1], eixo[2]), ("z", 5.0 if i == 0 else -6.0 if i == 9 else 0.0)):
            k.torno([(R - 0.26, -0.018), (R - 0.03, -0.018), (R - 0.03, 0.018), (R - 0.26, 0.018), (R - 0.26, -0.018)], eixo="x", lados=36, mat=FERRO, ch=0,
                    de=de - 90, ate=ate - 90)
            k.torno([(R - 0.29, -0.06), (R - 0.26, -0.06), (R - 0.26, 0.06), (R - 0.29, 0.06), (R - 0.29, -0.06)], eixo="x", lados=36,
                    mat=FULIGEM if i in (0, 4, 5, 9) else CINZA, ch=0, de=de - 90, ate=ate - 90)
    # Longarinas, que ficam onde a chapa se foi.
    for a in (-96, -64, -32, 0, 32, 64, 96):
        x0 = -5.6 if a > -20 else -4.1
        x1 = 5.7 if a < 10 else 4.4
        b = math.radians(a)
        y, z = eixo[1] + math.cos(b) * (R - 0.10), eixo[2] + math.sin(b) * (R - 0.10)
        k.tubo([(x0 - 0.2, y - 0.10, z), (x0 + 0.6, y, z), (x1 - 0.6, y, z), (x1 + 0.15, y + 0.12, z)], 0.035, FERRO, 5, curva=0.3, passo=2)
    # Piso da ala e a terra que entrou.
    k.caixa((9.7, 0.16, 4.3), (-0.1, 0.02, eixo[2]), GRAFITE, ch=0.02, sujo=0.25)
    for i in range(8):
        k.caixa((1.10, 0.03, 1.05), (-4.35 + 1.21 * i, 0.112, eixo[2] + 0.75), TITANIO if i % 3 else FERRO, ch=0, sujo=0.30, giro=("y", (0, 0, 3, 0, 0, -4, 0, 0)[i]))
    for z in (-0.35, 0.35):
        k.caixa((9.4, 0.05, 0.07), (-0.1, 0.12, eixo[2] - 0.05 + z), AMARELO, ch=0, sujo=0.3)
    # Berços das cápsulas, vazios: foi daqui que a tripulação saiu.
    for i in range(4):
        with k.em((-3.1 + 2.1 * i, 0.10, eixo[2] - 0.95), [("y", (0, 0, 14, 0)[i]), ("z", (0, 0, -6, 0)[i])]):
            k.caixa((0.95, 0.42, 1.70), (0, 0.21, 0), CINZA, ch=0.04, afina=(0.86, 0.94))
            k.extrusao([(-0.42, 0.42), (-0.42, 0.74), (-0.34, 0.80), (-0.30, 0.58), (-0.16, 0.48), (0.16, 0.48), (0.30, 0.58), (0.34, 0.80), (0.42, 0.74), (0.42, 0.42)],
                       -0.80, 0.80, BRANCO_USADO, ch=0.015)
            k.caixa((0.50, 0.05, 1.45), (0, 0.50, 0), LONA, ch=0.015)
            k.caixa((0.42, 0.10, 0.28), (0, 0.55, -0.56), PANO, ch=0.03)
            k.caixa((0.60, 0.40, 0.08), (0, 0.72, -0.88), GRAFITE, ch=0.015)
            k.caixa((0.34, 0.16, 0.01), (0, 0.78, -0.835), VISOR, ch=0)
            k.placa(retangulo(0.18, 0.03), 0.852, FERRO, (0, 0.24, 0))
            mangueira(k, [(0.38, 0.30, -0.80), (0.60, 0.40, -0.98), (0.55, 1.30, -1.10)], 0.030)
    # Anteparas e armários do fundo.
    for x, h in ((-4.6, 1.5), (4.7, 1.2)):
        k.caixa((0.60, h, 0.55), (x, 0.10 + h / 2, eixo[2] - 1.35), BRANCO_USADO, ch=0.02, sujo=0.15)
        k.caixa((0.50, h * 0.86, 0.02), (x, 0.10 + h / 2, eixo[2] - 1.065), CINZA, ch=0.004, sujo=0.2)
    k.caixa((0.08, 0.90, 0.90), (1.2, 0.52, eixo[2] + 0.9), QUEIMADO, ch=0.01, giro=[("y", 20), ("z", 12)])
    # Conduítes no teto, e os cabos que caíram deles.
    for z, rr, m in ((-0.35, 0.07, ACO), (-0.12, 0.045, COBRE), (0.10, 0.05, LARANJA)):
        y = eixo[1] + math.sqrt((R - 0.42) ** 2 - z * z)
        k.tubo([(-4.9, y - 0.25, eixo[2] + z + 0.1), (-4.0, y, eixo[2] + z), (1.4, y, eixo[2] + z), (2.6, y, eixo[2] + z), (5.0, y - 0.3, eixo[2] + z)], rr, m, 7, curva=0.4, passo=2)
    alto = eixo[1] + R - 0.42
    for x0, x1, dy, z, m in ((-2.4, -1.2, 0.75, 0.5, BORRACHA_PRETA), (-1.0, 0.7, 1.15, 0.9, LARANJA), (-0.4, 0.9, 0.60, 0.3, BORRACHA_PRETA), (2.2, 3.4, 0.7, 0.4, BORRACHA_PRETA)):
        k.tubo(cabo_solto((x0, alto - 0.05, eixo[2] + z * 0.4), (x1, alto - 0.10, eixo[2] + z), dy * 0.55, 8), 0.020, m, 5, curva=0)
    for x, y, z, m in ((-0.8, 0.55, 1.15, BORRACHA_PRETA), (0.1, 0.80, 1.45, LARANJA), (0.6, 0.35, 1.25, BORRACHA_PRETA), (4.7, 0.9, 0.5, BORRACHA_PRETA), (5.0, 0.6, 0.1, COBRE),
                       (-5.1, 0.7, 0.4, BORRACHA_PRETA), (-5.2, 1.0, -0.1, LARANJA)):
        y0 = eixo[1] + math.sqrt(max((R - 0.32) ** 2 - z * z, 0.1))
        k.tubo([(x, y0, eixo[2] + z), (x + 0.05, (y0 + y) / 2, eixo[2] + z + 0.10), (x - 0.04, y + 0.15, eixo[2] + z + 0.04), (x + 0.08, y, eixo[2] + z + 0.14)], 0.018, m, 5, curva=0.2, passo=2)
        k.torno([(0.024, 0), (0.024, 0.05), (0, 0.05)], (x + 0.08, y - 0.03, eixo[2] + z + 0.14), lados=6, mat=COBRE, ch=0)
    # Tiras de chapa dobradas na beira do rombo.
    for x, a, comp, ab in ((-1.7, 27, 0.7, 50), (-0.9, 26, 0.5, 70), (0.6, 28, 0.8, 38), (-1.4, 93, 0.45, 60), (0.4, 93, 0.6, 45), (4.45, 6, 0.8, 55), (3.6, 7, 0.5, 80)):
        p, n = na_curva(fora, a, x)
        sinal = 1 if a < 60 else -1
        t = np.array([0, -math.sin(math.radians(a)), math.cos(math.radians(a))]) * sinal
        d = t * math.cos(math.radians(ab)) + n * math.sin(math.radians(ab))
        w = r.uniform(0.16, 0.34)
        q = np.array([w / 2, 0, 0])
        P = [p - q, p + q, p + d * comp * 0.6 + q * 0.7 + n * 0.04, p + d * comp * 0.6 - q * 0.8 + n * 0.04, p + d * comp + q * 0.2]
        nn = np.cross(q, d)
        for s in (1, -1):
            k.add(P, [nn * s] * 5, [(0, 1, 2), (0, 2, 3), (3, 2, 4)], FULIGEM if s > 0 else TITANIO, 0.05)
    # Vigias da ala, no meio das chapas.
    for x in (-3.6, 3.6):
        p, n = na_curva(fora, 56, x)
        with k.em(p, ("x", -34)):
            vigia(k, 0.26, GRAFITE, 18, 8, 0.045, VISOR, saida=0.10)
    for x in (-2.4, -1.2, 0.0, 1.2, 2.4):
        p, n = na_curva(fora, -56, x)
        with k.em(p, [("y", 180), ("x", -34)]):
            vigia(k, 0.26, GRAFITE, 16, 8, 0.045, VISOR, saida=0.10)
    # O nome da nave, comido pelo fogo na ponta.
    letreiro(k, "AUROR", 1.05, GRAFITE, 0.042, lambda x, y: na_curva(fora, 16 - math.degrees(y / R), x - 2.55))
    letreiro(k, "A-C 07", 0.42, LARANJA, 0.042, lambda x, y: na_curva(fora, -30 + math.degrees(y / R), 2.0 - x))
    # Resto da deriva: dá a silhueta de nave.
    with k.em((-2.7, 2.35, eixo[2] - 0.55), [("y", 180), ("x", 14)]):
        k.extrusao([(-1.35, -0.25), (1.05, -0.25), (0.55, 0.62), (0.32, 0.55), (0.18, 0.92), (-0.05, 0.70), (-0.20, 0.96), (-0.42, 0.60)], -0.06, 0.06, BRANCO_USADO, ch=0.02, sujo=0.1)
        k.extrusao([(-1.15, -0.10), (-0.30, -0.10), (-0.42, 0.42), (-0.62, 0.36)], 0.055, 0.075, LARANJA, ch=0.006, fundo=False)
        k.extrusao([(-1.15, -0.10), (-0.30, -0.10), (-0.42, 0.42), (-0.62, 0.36)], -0.075, -0.055, LARANJA, ch=0.006)
        for x, y0, y1 in ((0.05, 0.55, 1.05), (-0.25, 0.50, 1.10), (0.42, 0.40, 0.78)):
            k.tubo([(x, y0, 0), (x + 0.06, y1, 0.05)], 0.018, FERRO, 5)
    # Lascas no chão em volta.
    for x, z, w, d, g, m, inc in ((5.6, -2.2, 1.6, 0.9, 40, BRANCO_USADO, 8), (-5.9, -3.6, 1.1, 1.4, 115, QUEIMADO, -10), (2.3, -1.35, 0.7, 0.45, 20, FULIGEM, 14),
                                  (-2.2, -1.25, 0.5, 0.35, 70, LARANJA, -9), (4.0, -1.5, 0.35, 0.5, 10, CINZA, 6), (-4.4, -1.4, 0.4, 0.3, 50, QUEIMADO, 12)):
        with k.em((x, 0.06, z), [("y", g), ("x", inc)]):
            k.extrusao([(-w / 2, -d / 2), (w * 0.30, -d / 2), (w / 2, -d * 0.12), (w * 0.34, d * 0.30), (w * 0.10, d / 2), (-w * 0.28, d * 0.34), (-w / 2, d * 0.10)], -0.03, 0.03, m,
                       ch=0.012, giro=("x", -90), sujo=0.15)
            if w > 1:
                k.caixa((w * 0.6, 0.07, 0.06), (0, 0.05, 0), FERRO, ch=0, giro=("y", 8))
    k.tubo([(4.6, 0.10, -2.0), (5.4, 0.16, -1.7), (6.1, 0.05, -2.3)], 0.045, ACO, 6, curva=0.4, passo=2)


@modelo("aurora_recorder", (2500, 900), 0.10, dict(base=0.14, baixo=0.55, altura=0.25, topo=0.16, fresta=0.30), fino=0.006)
def gravador(k):
    """A caixa-preta, laranja como as de verdade, presa ao suporte arrancado do casco."""
    k.caixa((1.06, 0.62, 0.68), (0, 0.13, 0), FULIGEM, ch=0.03, afina=(0.92, 0.9))
    k.caixa((0.96, 0.05, 0.60), (0, 0.455, 0), TITANIO, ch=0.010, sujo=0.1)
    with k.em((-0.62, 0.55, -0.10), [("y", 11), ("z", 5)]):                       # chapa do casco que veio junto
        k.extrusao([(-0.30, -0.80), (0.28, -0.80), (0.30, 0.10), (0.16, 0.34), (0.05, 0.22), (-0.08, 0.52), (-0.24, 0.30)], -0.03, 0.03, BRANCO_USADO, giro=("y", 90), ch=0.010)
        k.caixa((0.06, 1.05, 0.06), (0.06, -0.20, 0.10), FERRO, ch=0.008)
        k.caixa((0.06, 0.90, 0.06), (0.06, -0.25, -0.14), FERRO, ch=0.008)
    k.tubo([(-0.52, 0.80, 0.10), (-0.46, 0.92, 0.22), (-0.38, 0.60, 0.36), (-0.44, 0.16, 0.42)], 0.016, BORRACHA_PRETA, 6, curva=0.10, passo=3)
    k.tubo([(0.46, 0.44, -0.20), (0.62, 0.36, -0.26), (0.66, 0.02, -0.18)], 0.020, COBRE, 6, curva=0.08, passo=3)
    for x in (-0.40, 0.40):
        for z in (-0.24, 0.24):
            parafuso(k, (x, 0.48, z), (0, 1, 0), 0.020)
    k.caixa((0.60, 0.012, 0.40), (0, 0.484, 0), ESCURO, ch=0)                       # o vão, que aparece quando ela sai
    with k.parte("recorder"):
        k.caixa((0.62, 0.30, 0.40), (0, 0.66, 0), LARANJA, ch=0.022)
        for x in (-0.23, 0.23):
            k.caixa((0.055, 0.312, 0.412), (x, 0.66, 0), BRANCO, ch=0.006)
        k.cilindro(0.135, -0.20, 0.20, (0.02, 0.86, -0.04), "x", 20, LARANJA, 0.018)
        for x in (-0.14, 0.18):
            k.torno([(0.134, x - 0.015), (0.146, x - 0.013), (0.146, x + 0.013), (0.134, x + 0.015)], (0, 0.86, -0.04), "x", 20, GRAFITE, 0)
        with k.em((-0.02, 0.62, 0.201)):
            letreiro(k, "VOO 07", 0.075, GRAFITE, 0.002)
        k.caixa((0.18, 0.075, 0.05), (0, 0.905, 0.205), GRAFITE, ch=0.010)
        k.caixa((0.15, 0.045, 0.012), (0, 0.905, 0.235), LUZ_VERMELHA, ch=0)
        k.caixa((0.10, 0.10, 0.10), (0, 0.84, 0.15), GRAFITE, ch=0.010)
        for s in (-1, 1):
            with k.em((s * 0.311, 0.68, 0), ("y", 90 * s)):
                alca(k, 0.20, 0.045, 0.010)


# --- cápsula de pouso ---------------------------------------------------------------------------------

@modelo("camp_lander", (9000, 3000), 0.30, dict(base=0.16, baixo=0.60, altura=0.40, topo=0.12, fresta=0.32), fino=0.010)
def capsula(k):
    """Cone de reentrada chamuscado, com a escotilha aberta para trás e a porta caída no chão."""
    S, dentro = cone(1.70, 0.42, 0.62, 2.55), cone(1.58, 0.42, 0.50, 2.55)
    # Escudo térmico.
    k.torno([(1.05, -0.35), (1.45, -0.05), (1.72, 0.22), (1.78, 0.34), (1.76, 0.42), (1.68, 0.46)], lados=32, mat=FULIGEM, ch=0.010, liso=34)
    k.torno([(1.60, 0.42), (0, 0.42)], lados=24, mat=GRAFITE, ch=0)
    alturas = (0.44, 1.06, 1.80, 2.52)
    for j, (y0, y1) in enumerate(zip(alturas, alturas[1:])):
        n = (16, 16, 12)[j]
        for i in range(n):
            a = 360 * i / n
            m = a + 180 / n
            if abs(m - 180) < 24 and j < 2:
                continue
            queimado = (i * 5 + j * 3) % 7 == 0
            mat = LARANJA if j == 2 and i % 4 == 1 else QUEIMADO if queimado or j == 0 and i % 3 == 1 else BRANCO_USADO if (i + j) % 3 == 0 else BRANCO
            k.chapa(S, (a, a + 360 / n), (y0, y1), 0.045, mat, 2, 1, folga=0.010, ch=0.016, sujo=0.16 if j == 0 else 0.0)
        k.superficie(S, (157.5 - 315, 157.5), (y0, y1), FERRO, 20, 1) if j < 2 else k.superficie(S, (0, 360), (y0, y1), FERRO, 20, 1)
    # Dentro: forro, banco e um painel morto.
    u = np.linspace(202.5, 517.5, 19)
    for y0, y1 in ((0.44, 1.80),):
        P = np.concatenate([dentro(u, np.full(len(u), y))[0] for y in (y0, y1)])
        N = -np.concatenate([dentro(u, np.full(len(u), y))[1] for y in (y0, y1)])
        n = len(u)
        k.add(P, N, [t for i in range(n - 1) for t in ((i, i + 1, n + i + 1), (i, n + i + 1, n + i))], CINZA, 0.1)
    k.torno([(0, 1.80), (0.95, 1.80)], lados=20, mat=GRAFITE, ch=0)
    with k.em((0, 0.44, 0.25)):
        k.caixa((0.62, 0.30, 0.60), (0, 0.15, 0), GRAFITE, ch=0.03)
        k.caixa((0.58, 0.12, 0.56), (0, 0.35, 0), LONA, ch=0.04)
        k.caixa((0.58, 0.86, 0.14), (0, 0.72, 0.32), LONA, ch=0.05, giro=("x", 14))
        for x in (-0.14, 0.14):
            k.caixa((0.05, 0.80, 0.02), (x, 0.74, 0.225), LARANJA, ch=0, giro=("x", 14))
    k.caixa((0.9, 0.35, 0.10), (0, 1.55, 0.72), ESCURO, ch=0.02, giro=("x", 18))
    # Batente da escotilha, e a porta no chão.
    with k.em((0, 1.12, -1.36), [("y", 180), ("x", -26.9)]):
        k.moldura(retangulo(1.22, 1.50, 0.20, 3), retangulo(0.98, 1.26, 0.15, 3), -0.12, 0.09, GRAFITE, ch=0.014)
        k.moldura(retangulo(1.02, 1.30, 0.16, 3), retangulo(0.94, 1.22, 0.13, 3), 0.02, 0.11, LARANJA, ch=0)
        for s in (-1, 1):
            with k.em((0.56, s * 0.42, 0.10)):
                dobradica(k, 0.18, 0.024)
    with k.em((-1.35, 0.07, -2.15), [("y", 29), ("x", -82), ("z", 8)]):
        k.extrusao(retangulo(0.96, 1.24, 0.15, 3), -0.05, 0.05, BRANCO_USADO, ch=0.015)
        k.moldura(retangulo(0.80, 1.06, 0.10, 2), retangulo(0.70, 0.96, 0.08, 2), 0.04, 0.075, GRAFITE, ch=0)
        with k.em((0, 0.22, 0.06)):
            vigia(k, 0.15, CINZA, 16, 8, 0.05, VISOR, saida=0.05)
        with k.em((0, -0.25, 0.05)):
            alca(k, 0.34, 0.07, 0.014, AMARELO)
    # Vigias da frente.
    for a in (-42, 42):
        p, n = na_curva(S, a, 1.42, 0.065)
        with k.em(p, [("y", a), ("x", -26.9)]):
            vigia(k, 0.21, CINZA, 18, 8, 0.07, VISOR, saida=0.07)
    # Pescoço, paraquedas ejetado e a baliza.
    k.torno([(0.66, 2.46), (0.70, 2.50), (0.70, 2.62), (0.56, 2.70), (0.50, 2.70), (0.46, 2.58), (0, 2.58)], lados=20, mat=GRAFITE, ch=0.012)
    k.cilindro(0.09, 2.56, 2.90, lados=12, mat=CINZA, ch=0.01)
    for i in range(5):
        a = math.radians(72 * i + 10)
        k.tubo([(math.cos(a) * 0.42, 2.60, math.sin(a) * 0.42), (math.cos(a) * 0.62, 2.76, math.sin(a) * 0.62), (math.cos(a) * 0.98, 2.10, math.sin(a) * 0.98), (math.cos(a + 0.2) * 1.35, 1.35, math.sin(a + 0.2) * 1.35)],
               0.012, PANO, 4, curva=0.15, passo=2)
    k.torno([(0.13, 2.88), (0.13, 2.93), (0.10, 2.95), (0, 2.95)], lados=14, mat=GRAFITE, ch=0.006)
    # Painel do alarme do lado de fora.
    with k.em((1.25, 1.20, -1.42), ("y", 180)):
        k.caixa((0.54, 0.74, 0.16), (0, 0, 0), GRAFITE, ch=0.02)
        k.caixa((0.16, 0.16, 0.62), (0.02, -0.10, -0.32), FERRO, ch=0.015)
        k.moldura(retangulo(0.44, 0.48, 0.04, 2), retangulo(0.36, 0.40, 0.03, 2), 0.06, 0.110, CINZA, (0, 0.06, 0), ch=0.004)
        for i, m in enumerate((LARANJA, AMARELO, CINZA)):
            k.cilindro(0.022, 0.07, 0.10, (-0.12 + 0.12 * i, -0.28, 0), "z", 10, m, 0.003)
        mangueira(k, [(-0.12, -0.34, 0), (-0.12, -0.62, 0.02), (0.10, -0.86, -0.20)], 0.024)
    for nome, luz in (("light_cool", FRIA), ("light_red", LUZ_VERMELHA)):
        with k.parte(nome):
            k.torno([(0.095, 2.95), (0.095, 3.05), (0.055, 3.11), (0, 3.12)], lados=14, mat=luz, ch=0, liso=60)
            with k.em((1.25, 1.26, -1.42), ("y", 180)):
                k.placa(retangulo(0.36, 0.40, 0.03, 2), 0.088, ESCURO)
                if k.nivel:
                    k.placa(retangulo(0.30, 0.32), 0.092, luz)
                else:
                    for i, w in enumerate((0.28, 0.20, 0.25, 0.14)):
                        k.placa(retangulo(w, 0.035, x=-(0.28 - w) / 2, y=0.13 - 0.06 * i), 0.092, luz)
                    k.placa([(-0.05, -0.155), (0.05, -0.155), (0, -0.09)], 0.092, luz)
    # Propulsores de atitude e pernas abertas pelo impacto.
    for a in (60, 120, 240, 300):
        p, n = na_curva(S, a, 2.05, 0.02)
        with k.em(p, [("y", a), ("x", -26.9)]):
            k.caixa((0.30, 0.24, 0.12), (0, 0, 0.05), CINZA, ch=0.015)
            for x in (-0.08, 0.08):
                k.torno([(0.030, 0.10), (0.046, 0.17), (0.036, 0.17), (0.02, 0.11)], (x, 0, 0), "z", 10, FERRO, 0)
    for i in range(3):
        a = 120 * i + 28.6
        with k.em(giro=("y", a)):
            k.tubo([(0, 0.62, 1.55), (0, 0.10, 2.33)], 0.055, ACO, 10)
            k.tubo([(0, 0.62, 1.55), (0, 0.34, 1.96)], 0.080, GRAFITE, 10)
            for s in (-1, 1):
                k.tubo([(s * 0.30, 0.42, 1.62), (0, 0.18, 2.22)], 0.026, FERRO, 6)
            with k.em((0, 0.05, 2.35), ("x", 7)):
                k.torno([(0, -0.12), (0.24, -0.12), (0.30, 0.00), (0.28, 0.04), (0.10, 0.08), (0, 0.08)], lados=16, mat=CINZA, ch=0.01)
    letreiro(k, "07", 0.40, GRAFITE, 0.054, lambda x, y: na_curva(S, math.degrees(x / 1.0), 2.12 + y))
    letreiro(k, "AURORA", 0.24, GRAFITE, 0.054, lambda x, y: na_curva(S, math.degrees(x / 1.3), 1.42 + y))
    with k.em((2.70, 0.06, 1.10), [("y", 52), ("x", 8)]):                          # lascas em volta
        k.extrusao([(-0.45, -0.25), (0.35, -0.25), (0.45, 0.02), (0.10, 0.25), (-0.40, 0.12)], -0.025, 0.025, QUEIMADO, giro=("x", -90), ch=0.010)
    with k.em((-2.60, 0.05, 0.70), [("y", 120), ("x", -9)]):
        k.extrusao([(-0.30, -0.40), (0.24, -0.40), (0.30, 0.16), (0.0, 0.40), (-0.26, 0.20)], -0.025, 0.025, BRANCO_USADO, giro=("x", -90), ch=0.010)


# --- caixas -------------------------------------------------------------------------------------------

@modelo("camp_crate", (2500, 900), 0.12, dict(base=0.14, baixo=0.55, altura=0.22, topo=0.20, fresta=0.30), fino=0.006)
def caixa(k):
    """Caixa de voo com tampa articulada; aberta, mostra a espuma recortada."""
    w, d, y0, y1 = 1.10, 0.66, 0.06, 0.60
    e = 0.045
    for s in (-1, 1):
        k.caixa((w, y1 - y0, e), (0, (y0 + y1) / 2, s * (d - e) / 2), TITANIO, ch=0.008)
        k.caixa((e, y1 - y0, d), (s * (w - e) / 2, (y0 + y1) / 2, 0), TITANIO, ch=0.008)
    k.caixa((w - 0.04, 0.05, d - 0.04), (0, y0 + 0.02, 0), GRAFITE, ch=0)
    k.caixa((w - 2 * e, 0.03, d - 2 * e), (0, 0.50, 0), ESCURO, ch=0)               # espuma
    for x, ww, m in ((-0.30, 0.26, ACO), (0.02, 0.22, LARANJA), (0.32, 0.24, CINZA)):
        k.caixa((ww, 0.05, 0.34), (x, 0.525, 0), m, ch=0.012)
    for s in (-1, 1):                                                                # cintas laranja e pés
        k.caixa((0.11, 0.50, d + 0.03), (s * 0.40, 0.33, 0), LARANJA, ch=0.010)
        for z in (-0.22, 0.22):
            k.caixa((0.16, 0.24, 0.14), (s * 0.40, 0.0, z), GRAFITE, ch=0.012)
        with k.em((s * (w / 2 + 0.002), 0.38, 0), ("y", 90 * s)):
            alca(k, 0.24, 0.05, 0.012)
            k.caixa((0.30, 0.07, 0.012), (0, 0, 0.004), GRAFITE, ch=0.003)
    with k.em((0, 0.27, d / 2 + 0.001)):
        letreiro(k, "AURORA", 0.085, GRAFITE, 0.002)
    k.caixa((0.60, 0.075, 0.03), (0, 0.44, d / 2 + 0.008), GRAFITE, ch=0.006)        # a faixa acesa
    k.caixa((0.54, 0.035, 0.008), (0, 0.44, d / 2 + 0.026), AMBAR, ch=0)
    with k.parte("lid", (0, 0.61, -d / 2)):
        k.caixa((w + 0.01, 0.10, d + 0.01), (0, 0.665, 0), TITANIO, ch=0.018)
        k.caixa((w - 0.12, 0.012, d - 0.12), (0, 0.612, 0), ESCURO, ch=0)
        for s in (-1, 1):
            k.caixa((0.11, 0.115, d + 0.034), (s * 0.40, 0.665, 0), LARANJA, ch=0.010)
            k.caixa((0.075, 0.12, 0.022), (s * 0.23, 0.60, d / 2 + 0.018), ACO, ch=0.005)
        for x in (-0.24, 0.0, 0.24):
            k.caixa((0.14, 0.012, d * 0.72), (x, 0.719, 0), CINZA, ch=0.003)


@modelo("camp_cargo", (6000, 2200), 0.20, dict(base=0.16, baixo=0.55, altura=0.35, topo=0.18, fresta=0.30), fino=0.008)
def carga(k):
    """Cápsula de carga deitada, com o paraquedas murcho atrás."""
    p, r = (0, 0.78, 0), 0.70
    k.torno([(r - 0.06, -0.95), (r, -0.90), (r, 0.94), (r - 0.05, 0.98), (r - 0.08, 0.98), (r - 0.10, -0.80), (0, -0.80)], p, "z", 28, BRANCO, 0.012)
    k.torno([(0, -1.18), (0.22, -1.16), (0.44, -1.08), (0.60, -0.98), (0.64, -0.94)], p, "z", 28, QUEIMADO, 0, liso=60)
    for z in (-0.80, 0.0, 0.80):
        k.torno([(r - 0.01, z - 0.085), (r + 0.045, z - 0.075), (r + 0.045, z + 0.075), (r - 0.01, z + 0.085)], p, "z", 28, LARANJA, 0.008)
    for i in range(12):                                                              # reforços ao comprido
        a = math.radians(30 * i + 15)
        for z in (-0.40, 0.40):
            k.caixa((0.05, 0.022, 0.62), (math.sin(a) * (r + 0.008), 0.78 + math.cos(a) * (r + 0.008), z), CINZA, ch=0.0, giro=("z", -math.degrees(a)))
    with k.em((0, 0.78, -0.79)):
        k.placa(circulo(r - 0.10, 24), 0.0, GRAFITE)
    for x, y, w, h, z, m in ((-0.22, 0.44, 0.44, 0.34, 0.20, LARANJA), (0.25, 0.42, 0.40, 0.30, 0.34, TITANIO), (-0.16, 0.76, 0.46, 0.26, 0.05, CINZA), (0.26, 0.74, 0.34, 0.30, 0.10, BRANCO_USADO)):
        k.caixa((w, h, 0.9), (x, y + 0.10, z), m, ch=0.02)
    for s in (-1, 1):                                                                # patins
        k.caixa((0.12, 0.09, 1.90), (s * 0.46, 0.04, 0), GRAFITE, ch=0.015)
        for z in (-0.60, 0.60):
            k.caixa((0.09, 0.34, 0.12), (s * 0.48, 0.18, z), FERRO, ch=0.010, giro=("z", -s * 14))
            k.cilindro(0.05, -0.35, 0.05, (s * 0.46, 0, z), lados=8, mat=FERRO, ch=0)
    with k.parte("door", (0.62, 0.78, 1.00)):
        k.torno([(r - 0.10, 0.985), (r - 0.02, 0.985), (r - 0.02, 1.03), (0.50, 1.07), (0, 1.07)], p, "z", 28, TITANIO, 0.010)
        k.torno([(0, 0.986), (r - 0.10, 0.986)], p, "z", 20, CINZA, 0)
        with k.em((0, 0.78, 1.045)):
            aro_de_parafusos(k, 0.60, 12, 0.0, 0.020, FERRO)
        with k.em((0, 0.95, 1.07)):
            k.caixa((0.52, 0.15, 0.03), (0, 0, 0.008), GRAFITE, ch=0.006)
            k.caixa((0.44, 0.075, 0.008), (0, 0, 0.026), AMBAR, ch=0)
        with k.em((0, 0.62, 1.07)):
            k.anel(0.12, 0.014, (0, 0, 0.07), "z", 18, LARANJA, 6)
            k.cilindro(0.03, 0.0, 0.08, eixo="z", lados=10, mat=FERRO, ch=0.003)
            for g in (0, 60, 120):
                k.caixa((0.24, 0.016, 0.014), (0, 0, 0.07), FERRO, ch=0, giro=("z", g))
    for y in (0.55, 1.01):
        k.caixa((0.10, 0.12, 0.16), (0.66, y, 0.98), FERRO, ch=0.010)
    for s in (-1, 1):
        with k.em((s * (r + 0.012), 0.80, -0.40), ("y", s * 90)):
            letreiro(k, "C-04", 0.20, GRAFITE, 0.004)
    # Paraquedas: pano amassado, em gomos alternados, e os tirantes.
    for cx, cz, raio, alto, m, fase in ((-0.62, -2.35, 1.05, 0.34, LARANJA, 0.4), (0.72, -2.85, 0.88, 0.28, PANO, 2.1)):
        _pano(k, cx, cz, raio, alto, m._replace(id=PANO.id), fase)
    for i in range(6):
        x = -0.40 + 0.16 * i
        fim = (-1.0 + 0.42 * i, 0.10, -1.75 - 0.10 * (i % 3))
        k.tubo(cabo_solto((x * 0.5, 0.80, -1.14), fim, 0.10, 6), 0.010, PANO, 4, curva=0)


def _pano(k, cx, cz, raio, alto, mat, fase):
    """Tecido caído: montinho de borda ondulada, com pregas que correm para o centro."""
    n, m = (40, 7) if k.nivel == 0 else (20, 4)
    def ponto(i, j):
        a, t = 2 * math.pi * i / n, min(j / m, 1.0)
        prega = math.sin(a * 9 + fase) * 0.5 + math.sin(a * 5 - fase * 2) * 0.5
        r = raio * t * (1 + 0.16 * math.sin(a * 3 + fase) + 0.07 * prega * t)
        y = alto * (1 - t) ** 0.8 * (0.8 + 0.35 * math.sin(a * 2 + fase)) + 0.055 * prega * t * (1.15 - t) * 3.2 + 0.03 - 0.12 * max(t - 0.8, 0) * 5
        return np.array([cx + r * math.cos(a), y, cz + r * math.sin(a)])
    P = np.array([ponto(i, j) for j in range(m + 1) for i in range(n + 1)])
    N = []
    for j in range(m + 1):
        for i in range(n + 1):
            e = 0.02
            jj = min(max(j, 0.4), m - 0.1)
            du, dv = ponto(i + e, jj) - ponto(i - e, jj), ponto(i, jj + e) - ponto(i, jj - e)
            v = np.cross(du, dv)
            v = v / max(np.linalg.norm(v), 1e-9)
            N.append(v if v[1] > 0 else -v)
    F = []
    for j in range(m):
        for i in range(n):
            a = j * (n + 1) + i
            F += [(a, a + 1, a + n + 2), (a, a + n + 2, a + n + 1)]
    k.add(P, N, F, mat)


# --- painel e poste -----------------------------------------------------------------------------------

@modelo("camp_panel", (2500, 900), 0.10, dict(base=0.10, baixo=0.55, altura=0.25, topo=0.16, fresta=0.30), fino=0.005)
def painel(k):
    """Console da eclusa: pedestal, tela grande e a chave geral."""
    k.caixa((0.86, 0.50, 0.60), (0, -0.06, 0), GRAFITE, ch=0.03)
    k.extrusao([(-0.21, 0.18), (0.16, 0.18), (0.12, 1.04), (-0.21, 1.10)], -0.28, 0.28, TITANIO, giro=("y", -90), ch=0.015)
    with k.em((0, 0.56, 0.146), ("x", -2.7)):
        k.caixa((0.42, 0.60, 0.014), (0, 0, 0), CINZA, ch=0.004)
        with k.em((-0.04, -0.12, 0.008)):
            respiro(k, 0.26, 0.20, 5, prof=0.018)
        for x in (-0.18, 0.18):
            for y in (-0.27, 0.27):
                parafuso(k, (x, y, 0.007), (0, 0, 1), 0.010)
    k.caixa((0.86, 0.56, 0.16), (0, 1.22, 0.02), BRANCO_USADO, ch=0.03)
    k.moldura(retangulo(0.78, 0.46, 0.05, 2), retangulo(0.66, 0.36, 0.03, 2), 0.09, 0.135, GRAFITE, (0, 1.24, 0), ch=0.005)
    k.placa(retangulo(0.66, 0.36, 0.03, 2), 0.106, ESCURO, (0, 1.24, 0))
    for nome, luz in (("screen_cool", FRIA), ("screen_amber", AMBAR)):
        with k.parte(nome), k.em((0, 1.24, 0.110)):
            if k.nivel:
                k.placa(retangulo(0.56, 0.24), 0, luz)
                continue
            for i, w in enumerate((0.26, 0.20, 0.23, 0.12, 0.18)):
                k.placa(retangulo(w, 0.022, x=-0.29 + w / 2, y=0.125 - 0.052 * i), 0, luz)
            k.placa([(0.02 + 0.0, -0.10), (0.29, -0.10), (0.29, -0.092), (0.02, -0.092)], 0, luz)
            for i, h in enumerate((0.07, 0.13, 0.10, 0.17, 0.21, 0.15)):
                k.placa(retangulo(0.026, h, x=0.045 + 0.046 * i, y=-0.085 + h / 2), 0, luz)
            k.placa(retangulo(0.58, 0.012, y=-0.150), 0, luz)
    with k.em((0.30, 0.80, 0.02)):                                                    # chave geral
        k.caixa((0.13, 0.32, 0.20), (0, 0, 0.0), LARANJA, ch=0.014)
        k.caixa((0.03, 0.16, 0.03), (0, 0.03, 0.12), ACO, ch=0.005, giro=("x", 24))
        k.cilindro(0.022, -0.035, 0.035, (0, 0.10, 0.155), "x", 10, ESCURO, 0.004)
    for s in (-1, 1):
        k.tubo([(s * 0.40, 1.02, 0.10), (s * 0.40, 1.00, 0.17), (s * 0.40, 1.44, 0.17), (s * 0.40, 1.42, 0.10)], 0.010, AMARELO, 6, curva=0.03, passo=2)
    k.caixa((0.90, 0.035, 0.26), (0, 1.52, 0.05), GRAFITE, ch=0.010)
    mangueira(k, [(-0.16, 0.70, -0.20), (-0.16, 0.68, -0.34), (-0.18, 0.20, -0.34), (-0.18, -0.15, -0.30)], 0.030)
    mangueira(k, [(-0.05, 0.60, -0.20), (-0.05, 0.58, -0.30), (-0.05, -0.15, -0.29)], 0.020, LARANJA)
    with k.em((0, 0.10, 0.301)):
        listras(k, 0.74, 0.08, 10)


@modelo("camp_post", (2500, 900), 0.12, dict(base=0.12, baixo=0.55, altura=0.35, topo=0.16, fresta=0.30), fino=0.006)
def poste(k):
    """Poste de perímetro com o projetor virado para baixo."""
    k.caixa((0.78, 0.70, 0.78), (0, -0.03, 0), CINZA, ch=0.03, afina=(0.86, 0.86))
    k.caixa((0.34, 0.04, 0.34), (0, 0.34, 0), FERRO, ch=0.006)
    for x in (-0.13, 0.13):
        for z in (-0.13, 0.13):
            parafuso(k, (x, 0.36, z), (0, 1, 0), 0.022)
    k.torno([(0.105, 0.34), (0.085, 0.50), (0.060, 4.36), (0, 4.38)], lados=10, mat=TITANIO, ch=0)
    for y, m in ((1.72, LARANJA), (1.92, LARANJA), (3.60, GRAFITE)):
        k.torno([(0.070, y - 0.05), (0.086, y - 0.045), (0.086, y + 0.045), (0.068, y + 0.05)], lados=10, mat=m, ch=0)
    with k.em((0, 1.20, 0.15)):                                                       # caixa de força
        k.caixa((0.34, 0.48, 0.17), (0, 0, 0), LARANJA, ch=0.018)
        k.caixa((0.28, 0.40, 0.012), (0, 0, 0.088), BRANCO_USADO, ch=0.003)
        with k.em((0.08, -0.02, 0.094), ("z", 90)):
            alca(k, 0.12, 0.03, 0.007)
        with k.em((-0.02, 0.12, 0.095)):
            k.placa([(-0.05, -0.045), (0.05, -0.045), (0, 0.045)], 0.002, AMARELO)
    k.tubo([(0.06, 0.98, 0.12), (0.06, 0.66, 0.13), (0.10, 0.36, 0.16)], 0.018, BORRACHA_PRETA, 6, curva=0.1, passo=3)
    k.tubo([(-0.05, 1.44, 0.12), (-0.05, 1.60, 0.08), (-0.05, 4.20, 0.065), (-0.03, 4.36, 0.14)], 0.013, BORRACHA_PRETA, 5, curva=0.1, passo=2)
    # Braço e projetor.
    k.tubo([(0, 4.10, 0.05), (0, 4.30, 0.30), (0, 4.42, 0.42)], 0.030, FERRO, 6, curva=0.1, passo=2)
    k.caixa((0.12, 0.09, 0.62), (0, 4.42, 0.22), TITANIO, ch=0.012)
    k.caixa((0.80, 0.10, 0.36), (0, 4.42, 0.46), GRAFITE, ch=0.020, afina=(0.9, 0.8))
    for i in range(9):
        k.caixa((0.012, 0.07, 0.30), (-0.32 + 0.08 * i, 4.49, 0.46), FERRO, ch=0)
    with k.em((0, 4.37, 0.46), ("x", 90)):
        k.moldura(retangulo(0.78, 0.34, 0.03, 2), retangulo(0.68, 0.26, 0.02, 2), -0.02, 0.055, GRAFITE, ch=0.004)
        k.placa(retangulo(0.68, 0.26, 0.02, 2), 0.030, LUZ_QUENTE)
        for x in (-0.17, 0.0, 0.17):
            k.caixa((0.012, 0.26, 0.02), (x, 0, 0.034), GRAFITE, ch=0)
    k.cilindro(0.010, 4.46, 4.92, (0, 0, 0.0), lados=6, mat=ACO, ch=0)
