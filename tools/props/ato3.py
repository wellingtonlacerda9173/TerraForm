"""Objetos do Ato III: sonda térmica, ninho vivo e ninho queimado, núcleo térmico, o berço dele e a placa de gelo.

+Z é a frente (o lado de quem chega) e +X é o `right` de src/campaign/campaign_act3_draw.cpp."""

from __future__ import annotations

import math

import numpy as np

from kit.detalhes import aletas, aro_de_parafusos, listras, mangueira, parafuso, respiro, tela
from kit.malha import (ACO, AMARELO, BRANCO, BRANCO_USADO, COBRE, ESCURO, FERRO, FULIGEM, GRAFITE, LUZ_FRIA, LUZ_QUENTE, LUZ_VERDE, LUZ_VERMELHA,
                       OURO, QUITINA, TITANIO, Material, cilindro_y)
from kit.saida import modelo
from ruinas import BASALTO, BRONZE, FUNDO, LUME, prisma, rocha

AMBAR = LUZ_QUENTE._replace(cor=(255, 158, 52))
BRASA = LUZ_QUENTE._replace(cor=(255, 104, 30))
OVO = LUZ_QUENTE._replace(cor=(255, 118, 40))
CASCA = Material(QUITINA, (92, 54, 44), 0.04)
CASCA_CLARA = Material(QUITINA, (142, 88, 64), 0.04)
RESINA = Material(QUITINA, (58, 34, 32), 0.03)
CINZAS = Material(QUITINA, (44, 40, 39), 0.02)
GELO = Material(QUITINA, (176, 206, 220))
GELO_FUNDO = Material(QUITINA, (112, 160, 186))


def direcao(a):
    return np.array([math.sin(math.radians(a)), 0.0, math.cos(math.radians(a))])


# --- sonda térmica ------------------------------------------------------------------------------------

@modelo("thermal_probe", (11000, 3600), 0.10, dict(base=0.06, baixo=0.30, altura=0.30, topo=0.10, fresta=0.26), alcance=1.0, fino=0.005)
def sonda(k):
    """Sonda de 3,4 m em tripé, com a lança no gelo. `drill` gira em Y; `heat` são as resistências acesas;
    `light_green`/`light_red`: inteira ou em perigo."""
    for a in (60, 180, 300):
        p = direcao(a)
        k.tubo([p * 0.30 + np.array([0, 2.05, 0]), p * 0.72 + np.array([0, 1.30, 0]), p * 1.42 + np.array([0, 0.06, 0])], 0.050, TITANIO, 8, curva=0.15, passo=3)
        k.tubo([p * 0.26 + np.array([0, 1.12, 0]), p * 0.86 + np.array([0, 1.06, 0])], 0.028, ACO, 6)
        k.torno([(0.24, -0.10), (0.26, 0.00), (0.22, 0.06), (0.09, 0.12), (0, 0.12)], p * 1.42, lados=14, mat=GRAFITE, ch=0.012)
        for g in range(4):                                  # garras no gelo
            q = p * 1.42 + direcao(a + 45 + 90 * g) * 0.20
            k.torno([(0, -0.22), (0.022, -0.08), (0.028, 0.05), (0, 0.06)], q, lados=6, mat=ACO, ch=0)
    # Corpo: tanque de calor entre dois colares.
    k.torno([(0.20, 0.96), (0.33, 1.02), (0.36, 1.10), (0.36, 1.20), (0.30, 1.24)], lados=26, mat=GRAFITE, ch=0.014)
    k.torno([(0.30, 1.22), (0.30, 2.00)], lados=26, mat=OURO, ch=0)
    k.torno([(0.30, 1.98), (0.37, 2.02), (0.37, 2.14), (0.31, 2.20), (0.16, 2.30), (0, 2.30)], lados=26, mat=BRANCO, ch=0.014)
    S = cilindro_y(0.31)
    for i in range(6):
        if i == 0:                                          # a frente é do painel
            continue
        k.chapa(S, (60 * i - 27, 60 * i + 27), (1.27, 1.95), 0.045, BRANCO if i % 2 else BRANCO_USADO, 4, 1, folga=0.012)
    aro_ = [(0.372 * math.sin(t), 2.08, 0.372 * math.cos(t)) for t in np.linspace(0, 2 * math.pi, 13)[:-1]]
    for p in aro_:
        parafuso(k, p, (p[0], 0, p[2]), 0.016)
    with k.em((0, 1.60, 0.34)):                             # painel
        k.caixa((0.36, 0.60, 0.12), (0, 0, 0), GRAFITE, ch=0.02)
        with k.em((0, 0.13, 0.062)):
            tela(k, 0.26, 0.20, AMBAR, linhas=3)
        with k.em((0, -0.14, 0.062)):
            listras(k, 0.28, 0.07, 7)
    for a in (90, 270):                                     # radiadores
        with k.em(giro=("y", a)), k.em((0, 1.60, 0.36)):
            aletas(k, 0.34, 0.52, 0.12, 9)
    # Resistências acesas em volta da lança.
    with k.parte("heat"):
        for y, r in ((0.80, 0.15), (0.64, 0.14), (0.48, 0.13), (0.32, 0.12), (0.16, 0.11)):
            k.anel(r, 0.022, (0, y, 0), lados=22, mat=BRASA, gomos=6)
    with k.parte("drill", (0, 0.5, 0)):
        k.torno([(0, -0.90), (0.03, -0.70), (0.085, -0.10), (0.085, 1.00), (0, 1.00)], lados=14, mat=COBRE, ch=0.004)
        for i in range(26):                                 # rosca da broca
            t = i / 25
            with k.em((0, -0.45 + 1.35 * t, 0), ("y", 1000 * t)):
                k.caixa((0.06, 0.016, 0.10), (0.095, 0, 0), ACO, ch=0.003)
    # Mastro: a luz de estado, visível de longe.
    k.cilindro(0.030, 2.28, 3.10, lados=10, mat=TITANIO)
    k.torno([(0.11, 3.08), (0.13, 3.12), (0.13, 3.18), (0.09, 3.20)], lados=16, mat=GRAFITE, ch=0.006)
    for nome, luz in (("light_red", LUZ_VERMELHA), ("light_green", LUZ_VERDE)):
        with k.parte(nome):
            k.torno([(0.085, 3.19), (0.085, 3.30), (0.05, 3.37), (0, 3.39)], lados=14, mat=luz, ch=0, liso=60)
    for a in (30, 210):
        with k.em(giro=("y", a)):
            k.tubo([(0, 2.24, 0.22), (0, 2.62, 0.26), (0, 2.70, 0.05), (0, 2.66, 0)], 0.018, LUZ_FRIA._replace(cor=(196, 84, 40)), 6, curva=0.08, passo=3)
    # Alimentação: caixa de bateria ao lado e o cabo.
    with k.em((-1.05, 0.22, -0.55), ("y", 28)):
        k.caixa((0.78, 0.46, 0.50), (0, 0, 0), AMARELO, ch=0.03)
        for s in (-1, 1):
            k.caixa((0.08, 0.52, 0.56), (s * 0.28, 0, 0), GRAFITE, ch=0.012)
        with k.em((0, 0.02, 0.252)):
            respiro(k, 0.34, 0.26, 4, prof=0.02)
    mangueira(k, [(-0.80, 0.40, -0.42), (-0.62, 0.55, -0.36), (-0.44, 0.95, -0.30), (-0.24, 1.10, -0.22)], 0.030)


# --- ninhos -------------------------------------------------------------------------------------------

def raizes(k, mat, semente, n, alcance):
    """Cordões de resina que saem do monte e entram no chão."""
    r = np.random.default_rng(semente)
    for i in range(n):
        a = 360 * i / n + r.uniform(-12, 12)
        p, q = direcao(a), direcao(a + r.uniform(-24, 24))
        longe = alcance * r.uniform(0.8, 1.15)
        k.tubo([p * 0.55 + np.array([0, r.uniform(0.75, 1.15), 0]), p * 1.05 + np.array([0, r.uniform(0.34, 0.50), 0]),
                q * (0.75 * longe) + np.array([0, 0.12, 0]), q * longe + np.array([0, -0.18, 0])],
               r.uniform(0.09, 0.15), mat, 6, curva=0.35, passo=3, r1=0.035)


def monte(k, mat, alto, semente):
    r = np.random.default_rng(semente)
    k.torno([(1.72, -0.40), (1.62, 0.02), (1.34, 0.24 * alto), (1.02, 0.58 * alto), (0.80, 0.90 * alto), (0.66, 1.12 * alto), (0.50, 1.06 * alto),
             (0.36, 0.72 * alto), (0, 0.62 * alto)], lados=22, mat=mat, ch=0.03, liso=50)
    for i in range(12):                                     # calombos: nada de torno à vista
        a, h = r.uniform(0, 360), r.uniform(0.05, 0.85)
        raio = 1.52 - 0.86 * h
        t = r.uniform(0.18, 0.34)
        with k.em(direcao(a) * raio + np.array([0, h * alto, 0])):
            k.esfera(t * 1.1, (0, 0, 0), mat, 8, achata=r.uniform(0.55, 0.85))


@modelo("creature_nest", (10000, 5000), 0.16, dict(base=0.10, baixo=0.55, altura=0.35, topo=0.10, fresta=0.30), alcance=0.9, fino=0.010)
def ninho(k):
    """Monte de quitina de 3,4 m de largura com a boca aberta em cima e cinco ovos. `egg0`..`egg4` sobem e descem uns
    centímetros; `maw` é o fundo aceso da boca."""
    monte(k, CASCA, 1.35, 3)
    raizes(k, RESINA, 5, 11, 2.25)
    # Boca: costelas curvas que se fecham sobre a luz.
    for i in range(9):
        a = 40 * i
        p = direcao(a)
        k.tubo([p * 0.80 + np.array([0, 1.10, 0]), p * 0.86 + np.array([0, 1.52, 0]), p * 0.62 + np.array([0, 1.92, 0]), p * 0.26 + np.array([0, 2.12 + 0.05 * (i % 2), 0])],
               0.105, CASCA_CLARA, 7, curva=0.30, passo=4, r1=0.018)
    with k.parte("maw"):
        k.torno([(0.46, 1.16), (0.30, 1.22), (0, 1.25)], lados=16, mat=BRASA, ch=0, liso=60)
    # Ovos em volta, cada um no seu copo.
    for i, (a, d, t) in enumerate(((18, 1.46, 0.40), (92, 1.52, 0.34), (160, 1.42, 0.42), (232, 1.54, 0.32), (304, 1.46, 0.37))):
        p = direcao(a) * d
        with k.parte(f"egg{i}", tuple(p)):
            with k.em((p[0], t * 1.02, p[2])):
                k.esfera(t, (0, 0, 0), OVO, 14, achata=1.32)
                for g in range(4):                          # veias escuras por cima da luz
                    s = direcao(90 * g + 13 * i)
                    k.tubo([s * (t * 0.99) + np.array([0, -0.30 * t, 0]), s * (t * 0.90) + np.array([0, 0.62 * t, 0]), s * (t * 0.42) + np.array([0, 1.22 * t, 0]),
                            np.array([0, 1.36 * t, 0])], 0.032, RESINA, 4, curva=0.10, passo=3, r1=0.018)
        for g in range(5):
            s = direcao(72 * g + 20 * i)
            k.tubo([p + s * (t * 0.60) + np.array([0, -0.10, 0]), p + s * (t * 1.22) + np.array([0, t * 0.55, 0]), p + s * (t * 0.98) + np.array([0, t * 1.15, 0])],
                   0.075, CASCA, 5, curva=0.15, passo=3, r1=0.02)
    for i in range(9):                                      # ossadas e pedras ao redor
        a = 40 * i + 17
        rocha(k, (0.15, 0.10, 0.13), direcao(a) * (2.0 + 0.14 * (i % 3)), 60 + i, BASALTO, ("y", 50 * i), 7, 4)


@modelo("creature_nest_burnt", (5500, 2700), 0.16, dict(base=0.10, baixo=0.55, altura=0.35, topo=0.18, fresta=0.30), alcance=0.9, fino=0.010)
def ninho_queimado(k):
    """O que sobra: casca aberta, costelas quebradas e cinza. Fica no mundo para sempre."""
    k.torno([(1.95, -0.30), (1.78, 0.04), (1.42, 0.20), (1.10, 0.42), (0.92, 0.38), (0.60, 0.10), (0, 0.04)], lados=20, mat=CINZAS, ch=0.03, liso=50)
    raizes(k, CINZAS, 5, 9, 2.1)
    r = np.random.default_rng(9)
    for i in range(9):
        p, alto = direcao(40 * i), r.uniform(0.55, 1.05)
        q = direcao(40 * i + r.uniform(-20, 20))
        k.tubo([p * 1.10 + np.array([0, 0.20, 0]), p * 1.24 + np.array([0, alto * 0.6, 0]), q * 1.12 + np.array([0, alto, 0])], 0.11, FUNDO, 7, curva=0.20, passo=4, r1=0.05)
    for i, (a, d, t) in enumerate(((18, 1.62, 0.34), (92, 1.74, 0.28), (160, 1.58, 0.36), (232, 1.72, 0.27), (304, 1.66, 0.32))):
        p = direcao(a) * d
        for g in range(5):                                  # cascas de ovo abertas
            s = direcao(72 * g + 20 * i)
            k.tubo([p + s * (t * 0.55) + np.array([0, -0.06, 0]), p + s * (t * 1.05) + np.array([0, t * 0.40, 0]), p + s * (t * 1.25) + np.array([0, t * r.uniform(0.6, 0.95), 0])],
                   0.07, CINZAS, 6, curva=0.12, passo=3, r1=0.03)
    for i in range(14):
        t = r.uniform(0.10, 0.24)
        rocha(k, (t * 1.2, t * 0.7, t), direcao(r.uniform(0, 360)) * r.uniform(0.2, 2.6) + np.array([0, 0.06, 0]), 80 + i, CINZAS, ("y", 47 * i), 7, 4)


# --- núcleo térmico -----------------------------------------------------------------------------------

@modelo("thermal_core", (5000, 2600), 0.05, dict(base=0.02, baixo=0.05, altura=0.1, topo=0.02, fresta=0.10), chao=False, fino=0.004)
def nucleo(k):
    """O núcleo, 0,55 m, com o centro na origem: coração aceso numa gaiola de bronze. Gira solto no berço."""
    k.esfera(0.165, (0, 0, 0), BRASA, 18)
    with k.parte("rings"):
        for giro in (None, ("x", 90), ("z", 90)):
            with k.em(giro=giro):
                k.torno([(0.225, -0.022), (0.262, -0.016), (0.262, 0.016), (0.225, 0.022)], lados=30, mat=BRONZE, ch=0.004)
        for x in (-1, 1):
            for y in (-1, 1):
                for z in (-1, 1):
                    k.esfera(0.040, np.array([x, y, z]) * 0.150, BRONZE, 8)
    for s in (-1, 1):
        k.torno([(0.060, 0.150), (0.075, 0.18), (0.055, 0.26), (0.022, 0.285), (0, 0.285)], (0, 0, 0), (0, s, 0), 12, FERRO, 0.004)


@modelo("core_cradle", (6000, 3000), 0.12, dict(base=0.08, baixo=0.40, altura=0.45, topo=0.22, fresta=0.34), alcance=1.0, fino=0.006)
def berco(k):
    """Berço de pedra lavrada na borda da cratera, 1,1 m; o núcleo flutua a 1,45 m. `veins` são os canais que alimentam a
    pedra: apagam quando ele sai."""
    prisma(k, [(-0.80, 1.35, 0), (0.10, 1.30, 0), (0.18, 1.20, 0)], 6, BASALTO)
    prisma(k, [(0.18, 0.78, 15), (0.55, 0.52, 30), (0.86, 0.56, 45), (0.98, 0.66, 45), (1.05, 0.60, 45)], 6, BASALTO)
    k.torno([(0.44, 1.03), (0.44, 1.08), (0.34, 1.10), (0.26, 1.05), (0, 1.02)], lados=22, mat=BRONZE, ch=0.008)
    for i in range(4):                                      # garras abertas em volta do núcleo
        p = direcao(45 + 90 * i)
        k.tubo([p * 0.40 + np.array([0, 1.04, 0]), p * 0.62 + np.array([0, 1.30, 0]), p * 0.58 + np.array([0, 1.66, 0]), p * 0.40 + np.array([0, 1.88, 0])],
               0.050, BRONZE, 8, curva=0.18, passo=4, r1=0.014)
    with k.parte("veins"):
        for i in range(6):
            p = direcao(60 * i + 30)
            k.tubo([p * 1.18 + np.array([0, 0.185, 0]), p * 0.84 + np.array([0, 0.195, 0])], 0.022, BRASA, 6)
        k.anel(0.50, 0.018, (0, 1.045, 0), lados=24, mat=LUME._replace(cor=(255, 132, 48)), gomos=6)
    for i in range(6):
        p = direcao(60 * i)
        rocha(k, (0.26, 0.20, 0.22), p * (1.45 + 0.10 * (i % 2)), 120 + i, FULIGEM._replace(cor=(52, 46, 44)), ("y", 60 * i), 7, 4)


# --- gelo solto ---------------------------------------------------------------------------------------

@modelo("ice_floe", (500, 220), 0.20, dict(base=0.0, baixo=0.02, altura=0.1, topo=0.02, fresta=0.04), chao=False, alcance=0.5)
def placa_de_gelo(k):
    """Pedaço de gelo de 2 m que boia: o topo fica 0,12 m acima da origem, que é a linha d'água."""
    r = np.random.default_rng(31)
    lados = 7
    raios = r.uniform(0.78, 1.10, lados)
    cantos = [direcao(360 * i / lados + r.uniform(-14, 14)) * raios[i] for i in range(lados)]
    P, N = [], []

    def tri(a, b, c, fora):
        g = np.cross(b - a, c - a)
        g = g / np.linalg.norm(g)
        P.extend((a, b, c))
        N.extend([g if g @ fora > 0 else -g] * 3)
    topo, baixo = np.array([0, 0.12, 0]), np.array([0, -0.30, 0])
    for i in range(lados):
        a, b = cantos[i], cantos[(i + 1) % lados]
        tri(topo, a * 0.93 + topo, b * 0.93 + topo, np.array([0, 1.0, 0]))
        meio = (a + b) / 2
        for y0, y1, r0, r1 in ((0.12, 0.05, 0.93, 1.0), (0.05, -0.30, 1.0, 0.78)):
            q = [a * r0 + np.array([0, y0, 0]), b * r0 + np.array([0, y0, 0]), b * r1 + np.array([0, y1, 0]), a * r1 + np.array([0, y1, 0])]
            tri(q[0], q[1], q[2], meio)
            tri(q[0], q[2], q[3], meio)
        tri(baixo, a * 0.78 + baixo, b * 0.78 + baixo, np.array([0, -1.0, 0]))
    k.add(P, N, np.arange(len(P)).reshape(-1, 3), GELO)
    for i in range(3):                                      # neve presa em cima
        rocha(k, (0.22, 0.05, 0.16), direcao(120 * i + 20) * 0.42 + np.array([0, 0.12, 0]), 140 + i, GELO_FUNDO._replace(cor=(222, 230, 234)), ("y", 70 * i), 7, 4)
