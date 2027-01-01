"""Os nove módulos que o jogador constrói, e o andaime da obra.

Cada um ocupa um tile: nada passa de 0,80 m do centro. +Z é a frente (o jogo a vira para a base). As luzes acesas
ficam onde src/module_models.cpp desenha o halo, e as partes móveis têm o nome que ele gira."""

from __future__ import annotations

import math

import numpy as np

from kit.detalhes import (alca, aletas, aro_de_parafusos, janela, letreiro, listras, mangueira, parabolica, parafuso, respiro, tela, vigia)
from kit.malha import (ACO, AMARELO, AZUL, BORRACHA_PRETA, BRANCO, BRANCO_USADO, CELULA, CINZA, COBRE, ESCURO, FERRO, FOLHA, FOLHA_CLARA,
                       GRAFITE, JANELA, LARANJA, LUZ_FRIA, LUZ_QUENTE, LUZ_VERDE, TERRA, TITANIO, VERDE, VIDRACA, VISOR, circulo,
                       retangulo)
from kit.saida import modelo

POEIRA = dict(base=0.10, baixo=0.55, altura=0.28, topo=0.16, fresta=0.30)
CIANO = LUZ_FRIA._replace(cor=(96, 214, 255))
ROXO = LUZ_FRIA._replace(cor=(206, 120, 255))
ROSA = LUZ_FRIA._replace(cor=(255, 120, 214))
AGUA = LUZ_FRIA._replace(cor=(70, 160, 255))


def patim(k, w=1.26, d=1.26, faixa=True):
    """Base de aço com quatro pés, que entram no chão para a peça não boiar em terreno torto."""
    k.caixa((w, 0.09, d), (0, 0.115, 0), GRAFITE, ch=0.015)
    k.caixa((w - 0.10, 0.02, d - 0.10), (0, 0.168, 0), FERRO, ch=0.006)
    for sx in (-1, 1):
        for sz in (-1, 1):
            x, z = sx * (w / 2 - 0.13), sz * (d / 2 - 0.13)
            k.cilindro(0.05, -0.30, 0.08, (x, 0, z), lados=8, mat=ACO, ch=0)
            k.cilindro(0.12, -0.34, 0.03, (x, 0, z), lados=10, mat=CINZA, ch=0.012)
    if faixa:
        with k.em((0, 0.115, d / 2)):
            listras(k, w * 0.80, 0.075, 12)


def umbilical(k, x=0.30, z=-0.60):
    """Cabos que saem de trás e entram no chão."""
    mangueira(k, [(x, 0.30, z + 0.02), (x, 0.30, z - 0.12), (x + 0.02, -0.20, z - 0.16)], 0.026)
    mangueira(k, [(x - 0.10, 0.26, z + 0.02), (x - 0.10, 0.26, z - 0.08), (x - 0.11, -0.20, z - 0.11)], 0.018, LARANJA)


def quadro(k, luz=LUZ_VERDE):
    """Quadro de comando no plano XY: porta, visor, botões e puxador."""
    k.caixa((0.26, 0.36, 0.10), (0, 0, 0.03), BRANCO_USADO, ch=0.012)
    k.caixa((0.22, 0.32, 0.012), (0, 0, 0.084), CINZA, ch=0.004)
    with k.em((0, 0.07, 0.088)):
        tela(k, 0.13, 0.09, luz, prof=0.014)
    for i, m in enumerate((LARANJA, AMARELO, ACO)):
        k.cilindro(0.012, 0, 0.014, (-0.055 + 0.04 * i, -0.04, 0.088), "z", 8, m, 0)
    with k.em((0.07, -0.10, 0.088), ("z", 90)):
        alca(k, 0.07, 0.022, 0.006)


def vaso(k, raio, y0, y1, mat, bojo=0.4, lados=20, eixo="y", pos=(0, 0, 0), ch=0.0):
    """Tanque com as duas pontas abauladas."""
    b = raio * bojo
    t = [math.radians(a) for a in (0, 25, 50, 72, 90)]
    perfil = [(raio * math.cos(a), y0 + b - b * math.sin(a)) for a in t[::-1]] + [(raio * math.cos(a), y1 - b + b * math.sin(a)) for a in t]
    k.torno(perfil, pos, eixo, lados, mat, ch, liso=40)


def cinta(k, raio, y, larg=0.03, mat=GRAFITE, lados=20, eixo="y", pos=(0, 0, 0), alto=0.012):
    if k.nivel and larg < 0.06:
        return
    k.torno([(raio - 0.004, y - larg / 2), (raio + alto, y - larg / 2 + 0.003), (raio + alto, y + larg / 2 - 0.003), (raio - 0.004, y + larg / 2)],
            pos, eixo, lados, mat, 0)


# --- energia ------------------------------------------------------------------------------------------

@modelo("mod_solar", (5000, 1500), 0.10, POEIRA, fino=0.004)
def painel_solar(k):
    """Duas asas de células inclinadas para o sol, sobre um pedestal com a bateria."""
    patim(k, 1.10, 1.10)
    umbilical(k, 0.25, -0.50)
    k.torno([(0.20, 0.17), (0.20, 0.22), (0.11, 0.30), (0.085, 0.34), (0.085, 0.80), (0.12, 0.83), (0.12, 0.90), (0, 0.90)], lados=16, mat=BRANCO_USADO, ch=0.008)
    aro = [(0.165 * math.cos(a), 0.165 * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 7)[:-1]]
    for x, z in aro:
        parafuso(k, (x, 0.255, z), (0, 1, 0), 0.014)
    k.caixa((0.34, 0.30, 0.26), (-0.30, 0.33, 0.20), BRANCO, ch=0.02)                       # bateria
    with k.em((-0.30, 0.34, 0.33)):
        respiro(k, 0.24, 0.16, 4, prof=0.02)
    with k.em((0.30, 0.38, 0.22)):
        quadro(k)
    k.caixa((0.10, 0.10, 0.10), (0.30, 0.22, 0.24), FERRO, ch=0.008)
    k.tubo([(-0.30, 0.48, 0.12), (-0.30, 0.60, 0.05), (-0.05, 0.62, -0.02), (0, 0.80, -0.06)], 0.016, BORRACHA_PRETA, 6, curva=0.06, passo=3)
    k.cilindro(0.055, -0.20, 0.20, (0, 0.97, 0), "x", 12, FERRO, 0.006)
    for s in (-1, 1):
        k.caixa((0.03, 0.16, 0.13), (s * 0.13, 0.95, 0), GRAFITE, ch=0.006)
    with k.em((0, 1.00, 0), ("x", 38)):
        k.caixa((1.30, 0.045, 0.06), (0, 0.02, 0), ACO, ch=0.008)
        for s in (-1, 1):
            with k.em((s * 0.385, 0.065, 0)):
                w, d = 0.70, 1.12
                for z in (-0.32, 0.32):
                    k.caixa((w * 0.94, 0.03, 0.03), (0, -0.018, z), FERRO, ch=0.004)
                k.caixa((w, 0.012, d), (0, 0.0, 0), GRAFITE, ch=0)
                for z in (-d / 2, d / 2):
                    k.caixa((w + 0.02, 0.036, 0.024), (0, 0.004, z), ACO, ch=0.005)
                for x in (-w / 2, w / 2):
                    k.caixa((0.024, 0.036, d), (x, 0.004, 0), ACO, ch=0.005)
                for i in range(3):
                    for j in range(5):
                        cx, cz = (i - 1) * (w - 0.03) / 3, (j - 2) * (d - 0.03) / 5
                        k.caixa((w / 3 - 0.026, 0.008, d / 5 - 0.022), (cx, 0.010, cz), CELULA, ch=0)
                        if not k.nivel:
                            for fx in (-0.055, 0.055):
                                k.placa(retangulo(0.004, d / 5 - 0.03), 0.0146, ACO, (cx + fx, 0, cz), ("x", -90))
                            k.placa(retangulo(w / 3 - 0.04, 0.0035), 0.0147, ACO, (cx, 0, cz), ("x", -90))
        k.caixa((0.07, 0.05, 0.10), (0, 0.055, 0.40), LARANJA, ch=0.008)                     # sensor do sol
        k.esfera(0.022, (0, 0.085, 0.40), VISOR, 8)
    k.tubo([(0.0, 0.52, -0.09), (0.0, 0.92, -0.36)], 0.020, ACO, 8, r1=0.020)                 # braço que inclina
    k.tubo([(0.0, 0.52, -0.09), (0.0, 0.70, -0.21)], 0.030, GRAFITE, 8)


@modelo("mod_generator", (6000, 2300), 0.17, POEIRA, fino=0.004)
def gerador(k):
    """Reator baixo cercado de aletas, com a ventoinha em cima e o núcleo aceso na vigia."""
    patim(k)
    umbilical(k)
    k.torno([(0.44, 0.17), (0.46, 0.20), (0.46, 0.26), (0.36, 0.30), (0.36, 0.86), (0.46, 0.90), (0.46, 0.97), (0.40, 1.00)], lados=28, mat=CINZA, ch=0.01)
    for i in range(20):                                                                      # aletas do radiador
        a = 18 * i + 9
        if abs((a + 180) % 360 - 180) < 32:
            continue
        with k.em(giro=("y", a)):
            k.caixa((0.016, 0.54, 0.14), (0, 0.58, 0.42), TITANIO if i % 2 else ACO, ch=0.004)
    # Vigia do núcleo.
    with k.em((0, 0.56, 0.36)):
        k.caixa((0.42, 0.52, 0.12), (0, 0, 0.04), BRANCO, ch=0.03)
        with k.em((0, 0, 0.10)):
            vigia(k, 0.125, GRAFITE, 20, 8, 0.05, CIANO, saida=0.045)
            for x in (-0.05, 0.0, 0.05):
                k.caixa((0.012, 0.24, 0.012), (x, 0, 0.035), GRAFITE, ch=0)
        for s in (-1, 1):
            with k.em((s * 0.165, -0.20, 0.10)):
                k.placa(retangulo(0.05, 0.05), 0.002, AMARELO)
    # Ventoinha.
    k.torno([(0.44, 0.99), (0.44, 1.13), (0.41, 1.15), (0.385, 1.13), (0.385, 1.00)], lados=28, mat=BRANCO, ch=0.008)
    k.torno([(0.385, 1.005), (0, 1.005)], lados=20, mat=ESCURO, ch=0)
    with k.parte("fan", (0, 1.07, 0)):
        k.torno([(0.075, 1.02), (0.075, 1.09), (0.05, 1.115), (0, 1.12)], lados=14, mat=GRAFITE, ch=0.006)
        for i in range(7):
            with k.em((0, 1.065, 0), [("y", 360 * i / 7), ("z", 0)]), k.em((0, 0, 0.215), ("z", 28)):
                k.caixa((0.115, 0.010, 0.31), (0, 0, 0), ACO, ch=0.002)
    for r in (0.13, 0.22, 0.31):
        k.anel(r, 0.006, (0, 1.145, 0), lados=24, mat=FERRO, gomos=4)
    for i in range(4):
        k.caixa((0.80, 0.012, 0.012), (0, 1.142, 0), FERRO, ch=0, giro=("y", 45 * i))
    # Canos de refrigeração, bomba e quadro.
    for s in (-1, 1):
        k.tubo([(s * 0.50, 0.18, 0.38), (s * 0.50, 0.40, 0.38), (s * 0.34, 0.46, 0.34)], 0.032, COBRE, 8, curva=0.08, passo=3)
        k.tubo([(s * 0.52, 0.18, -0.36), (s * 0.52, 0.98, -0.36), (s * 0.32, 0.94, -0.26)], 0.026, COBRE if s > 0 else ACO, 8, curva=0.08, passo=3)
        for y in (0.42, 0.78):
            k.caixa((0.07, 0.03, 0.08), (s * 0.52, y, -0.36), FERRO, ch=0.004)
    with k.em((0.62, 0.42, 0.02), ("y", 90)):
        quadro(k, CIANO)
    k.caixa((0.18, 0.44, 0.30), (0.52, 0.38, 0.02), CINZA, ch=0.015)
    vaso(k, 0.085, 0.18, 0.58, LARANJA, pos=(-0.52, 0, 0.0), lados=14)
    cinta(k, 0.085, 0.40, pos=(-0.52, 0, 0.0), lados=14)
    letreiro_em(k, "E1", 0.055, (-0.12, 0.765, 0.461))


def letreiro_em(k, texto, altura, pos, giro=None, mat=GRAFITE):
    with k.em(pos, giro):
        letreiro(k, texto, altura, mat, 0.003)


# --- água e ar ----------------------------------------------------------------------------------------

@modelo("mod_water", (6000, 1800), 0.17, POEIRA, fino=0.004)
def extrator(k):
    """Torre de perfuração de três pernas com a haste no meio e o tanque de água ao lado."""
    patim(k)
    umbilical(k, 0.42)
    c = np.array([0.20, 0.0, 0.0])
    pernas = [c + np.array([math.sin(math.radians(a)) * 0.42, 0.17, math.cos(math.radians(a)) * 0.42]) for a in (30, 150, 270)]
    topo = [c + np.array([math.sin(math.radians(a)) * 0.10, 1.52, math.cos(math.radians(a)) * 0.10]) for a in (30, 150, 270)]
    for p, q in zip(pernas, topo):
        k.tubo([p, q], 0.024, AMARELO, 8)
        k.cilindro(0.05, -0.01, 0.03, p, lados=10, mat=FERRO, ch=0.004)
    for t in (0.36, 0.66):
        n = [p + (q - p) * t for p, q in zip(pernas, topo)]
        for i in range(3):
            k.tubo([n[i], n[(i + 1) % 3]], 0.012, AMARELO, 6, tampas=False)
    for i in range(3):
        a, b = pernas[i], pernas[(i + 1) % 3] + (topo[(i + 1) % 3] - pernas[(i + 1) % 3]) * 0.36
        k.tubo([a, b], 0.010, ACO, 5, tampas=False)
    k.torno([(0.14, 1.49), (0.15, 1.51), (0.15, 1.56), (0.10, 1.59), (0.10, 1.66), (0.06, 1.70), (0, 1.70)], c, lados=16, mat=GRAFITE, ch=0.006)
    # Boca do poço, broca e a haste que trabalha.
    k.torno([(0.17, 0.17), (0.19, 0.19), (0.19, 0.28), (0.13, 0.32), (0.07, 0.34), (0.055, 0.34)], c, lados=18, mat=ACO, ch=0.006)
    with k.em(c):
        for i in k.em_volta(8, 0, 0.155):
            parafuso(k, (0, 0.30, 0), (0, 1, 0), 0.012)
    k.cilindro(0.045, -0.35, 0.40, c, lados=12, mat=FERRO, ch=0)
    with k.parte("pump"):
        k.cilindro(0.030, 0.36, 1.42, c, lados=10, mat=ACO, ch=0.004)
        k.torno([(0.065, 0.78), (0.095, 0.80), (0.095, 1.06), (0.065, 1.08)], c, lados=14, mat=LARANJA, ch=0.006)
        k.torno([(0.05, 0.62), (0.07, 0.64), (0.07, 0.70), (0.05, 0.72)], c, lados=12, mat=GRAFITE, ch=0)
        k.tubo([c + (0.09, 0.92, 0), c + (0.20, 0.96, 0.02), c + (0.24, 0.72, 0.06), c + (0.16, 0.55, 0.12)], 0.013, BORRACHA_PRETA, 6, curva=0.08, passo=3)
    # Tanque, com o nível de água aceso no visor.
    t = (-0.36, 0, 0.0)
    vaso(k, 0.225, 0.18, 0.98, BRANCO, 0.5, 22, pos=t)
    for y in (0.36, 0.84):
        cinta(k, 0.225, y, pos=t, lados=22)
    k.torno([(0.05, 0.96), (0.05, 1.02), (0.035, 1.04), (0, 1.04)], t, lados=10, mat=ACO, ch=0.004)
    with k.em((-0.36, 0.60, 0), ("y", -90)):
        k.moldura(retangulo(0.13, 0.36, 0.03, 2), retangulo(0.075, 0.30, 0.02, 2), 0.20, 0.250, GRAFITE, ch=0.006)
        k.placa(retangulo(0.075, 0.30, 0.02, 2), 0.236, AGUA)
        for i in range(4):
            k.caixa((0.03, 0.006, 0.006), (-0.022, -0.09 + 0.06 * i, 0.238), GRAFITE, ch=0)
    with k.em((-0.36, 0.60, 0)):
        k.moldura(retangulo(0.12, 0.34, 0.03, 2), retangulo(0.07, 0.28, 0.02, 2), 0.20, 0.248, GRAFITE, ch=0.006)
        k.placa(retangulo(0.07, 0.28, 0.02, 2), 0.234, AGUA)
    k.tubo([c + (-0.06, 0.26, -0.14), (-0.02, 0.26, -0.34), (-0.36, 0.26, -0.36), (-0.36, 0.40, -0.21)], 0.028, COBRE, 8, curva=0.08, passo=3)
    k.tubo([(-0.36, 1.02, 0), (-0.36, 1.12, 0), (-0.10, 1.12, -0.06), (0.02, 0.86, -0.16)], 0.014, BORRACHA_PRETA, 6, curva=0.08, passo=3)
    with k.em((0.34, 0.42, 0.46)):
        quadro(k, AGUA)
        k.caixa((0.06, 0.28, 0.05), (0, -0.16, 0.0), FERRO, ch=0.004)
    with k.em((-0.36, 0.28, 0.30)):                                                         # registro
        k.cilindro(0.035, -0.10, 0.06, eixo="z", lados=10, mat=FERRO, ch=0.004)
        k.anel(0.055, 0.009, (0, 0, 0.07), "z", 14, LARANJA, 5)
        for g in (0, 90):
            k.caixa((0.10, 0.010, 0.010), (0, 0, 0.07), LARANJA, ch=0, giro=("z", g))


@modelo("mod_oxygen", (6000, 1800), 0.17, POEIRA, fino=0.004)
def oxigenio(k):
    """Dois vasos brancos em pé e a caixa do eletrolisador com a ventoinha na frente."""
    patim(k)
    umbilical(k)
    for x in (-0.34, 0.34):
        p = (x, 0, -0.26)
        vaso(k, 0.235, 0.18, 1.36, BRANCO, 0.75, 24, pos=p)
        for y, m in ((0.40, GRAFITE), (1.10, GRAFITE)):
            cinta(k, 0.235, y, pos=p, lados=24, mat=m)
        cinta(k, 0.235, 0.76, 0.13, VERDE, 24, pos=p, alto=0.006)
        k.torno([(0.05, 1.34), (0.05, 1.42), (0.03, 1.45), (0, 1.45)], p, lados=10, mat=ACO, ch=0.004)
    k.tubo([(-0.34, 1.40, -0.26), (-0.34, 1.52, -0.26), (0.34, 1.52, -0.26), (0.34, 1.40, -0.26)], 0.022, ACO, 8, curva=0.07, passo=3)
    k.cilindro(0.035, 1.46, 1.58, (0, 0, -0.26), lados=10, mat=LARANJA, ch=0.004)
    k.tubo([(0, 1.50, -0.26), (0, 1.30, -0.08), (0, 1.00, 0.02)], 0.022, ACO, 8, curva=0.08, passo=3)
    # Eletrolisador.
    k.caixa((0.94, 0.72, 0.46), (0, 0.55, 0.26), BRANCO_USADO, ch=0.028)
    k.caixa((0.98, 0.07, 0.50), (0, 0.24, 0.26), GRAFITE, ch=0.012)
    k.caixa((0.98, 0.06, 0.50), (0, 0.925, 0.26), CINZA, ch=0.012)
    with k.em((0.13, 0.58, 0.49)):
        k.moldura(circulo(0.255, 24), circulo(0.205, 24), -0.01, 0.055, GRAFITE, ch=0.008)
        k.placa(circulo(0.205, 20), 0.003, ESCURO)
        with k.parte("fan", (0, 0, 0.03)):
            k.torno([(0.05, 0.005), (0.05, 0.035), (0.03, 0.045), (0, 0.047)], eixo="z", lados=12, mat=LARANJA, ch=0.003)
            for i in range(6):
                with k.em(giro=("z", 60 * i)), k.em((0, 0.115, 0.022), ("y", 26)):
                    k.caixa((0.075, 0.155, 0.007), (0, 0, 0), ACO, ch=0.0)
        for r in (0.075, 0.14):
            k.anel(r, 0.005, (0, 0, 0.056), "z", 20, FERRO, 4)
        for g in (0, 90):
            k.caixa((0.42, 0.010, 0.008), (0, 0, 0.056), FERRO, ch=0, giro=("z", g))
    with k.em((-0.30, 0.66, 0.49)):
        tela(k, 0.17, 0.12, LUZ_VERDE, prof=0.02)
    with k.em((-0.30, 0.42, 0.49)):
        respiro(k, 0.24, 0.20, 5, prof=0.02)
    # Baliza verde: "está dando ar".
    k.cilindro(0.045, 0.95, 0.985, (-0.30, 0, 0.42), lados=12, mat=GRAFITE, ch=0.004)
    k.torno([(0.034, 0.985), (0.034, 1.04), (0.02, 1.07), (0, 1.075)], (-0.30, 0, 0.42), lados=12, mat=LUZ_VERDE, ch=0, liso=60)
    for s in (-1, 1):
        k.tubo([(s * 0.47, 0.40, 0.22), (s * 0.57, 0.40, 0.22), (s * 0.57, 0.34, -0.22), (s * 0.50, 0.34, -0.26)], 0.020, COBRE if s > 0 else ACO, 8, curva=0.05, passo=3)
    with k.em((-0.471, 0.62, 0.26), ("y", -90)):
        letreiro(k, "O2", 0.17, GRAFITE, 0.003)
    with k.em((0.471, 0.62, 0.26), ("y", 90)):
        letreiro(k, "O2", 0.17, GRAFITE, 0.003)


# --- vida ---------------------------------------------------------------------------------------------

def _folha(k, base, ang, sobe, comp, larg, mat):
    """Folha dobrada no meio, com as duas faces."""
    d = np.array([math.sin(ang) * math.cos(sobe), math.sin(sobe), math.cos(ang) * math.cos(sobe)])
    lado = np.array([math.cos(ang), 0, -math.sin(ang)])
    base = np.asarray(base, float)
    meio, ponta = base + d * comp * 0.5, base + d * comp * 0.92 - np.array([0, comp * 0.18, 0])
    cima = np.cross(d, lado)
    cima = cima if cima[1] > 0 else -cima
    P = [base, meio + lado * larg / 2 + cima * larg * 0.18, meio - lado * larg / 2 + cima * larg * 0.18, ponta]
    F = [(0, 1, 3), (0, 3, 2)]
    n = cima + 0.0
    k.add(P, [n] * 4, F, mat)
    k.add(P, [-n] * 4, F, mat._replace(cor=tuple(c * 0.75 for c in mat.cor)))


def planta(k, x, y, z, alt, semente):
    r = np.random.default_rng(semente)
    if k.nivel:
        k.esfera(alt * 0.45, (x, y + alt * 0.45, z), FOLHA, 6)
        return
    k.tubo([(x, y, z), (x, y + alt * 0.7, z)], 0.006, FOLHA, 4, tampas=False)
    for i in range(8):
        a = i * 2.4 + r.uniform(-0.3, 0.3)
        _folha(k, (x, y + alt * (0.12 + 0.075 * i), z), a, 0.35 + 0.09 * i, alt * r.uniform(0.55, 0.75), alt * 0.30, FOLHA_CLARA if i > 5 else FOLHA)


def _arco(r, y0, n=12):
    """Metade de cima do túnel, no plano XY, da direita para a esquerda."""
    return [(r, y0 - 0.30)] + [(r * math.cos(math.pi * i / n), y0 + r * math.sin(math.pi * i / n)) for i in range(n + 1)] + [(-r, y0 - 0.30)]


@modelo("mod_greenhouse", (7000, 2300), 0.17, POEIRA, fino=0.004)
def estufa(k):
    """Túnel de vidro com os canteiros e a luz de cultivo acesa por dentro."""
    patim(k)
    umbilical(k)
    k.caixa((1.18, 0.20, 1.20), (0, 0.27, 0), BRANCO, ch=0.02)
    k.caixa((1.22, 0.035, 1.24), (0, 0.385, 0), CINZA, ch=0.008)
    r, y0 = 0.545, 0.72
    for z in (-0.58, -0.19, 0.19, 0.58):
        P = _arco(r, y0)
        k.tubo([(x, y, z) for x, y in P], 0.1, BRANCO, curva=0, perfil=[(-0.016, -0.018), (0.016, -0.018), (0.016, 0.018), (-0.016, 0.018)], frente=(1, 0, 0),
               tampas=False)
    for a in (0, 45, 90, 135, 180):
        x, y = r * math.cos(math.radians(a)), y0 + r * math.sin(math.radians(a))
        k.caixa((0.026, 0.026, 1.16), (x, y, 0), BRANCO, ch=0.004, giro=("z", a))
    # Fundo fechado, com a porta na frente.
    fundo = [(x, y) for x, y in _arco(r - 0.02, y0, 10)]
    with k.em((0, 0, -0.585)):
        k.extrusao(fundo, -0.02, 0.01, BRANCO_USADO, ch=0.004)
    k.moldura([(0.23, 0.40), (0.23, 0.98), (0.12, 1.08), (-0.12, 1.08), (-0.23, 0.98), (-0.23, 0.40)],
              [(0.18, 0.43), (0.18, 0.96), (0.10, 1.03), (-0.10, 1.03), (-0.18, 0.96), (-0.18, 0.43)], 0.565, 0.605, GRAFITE, ch=0.006)
    with k.em((0.13, 0.70, 0.60), ("z", 90)):
        alca(k, 0.10, 0.025, 0.007)
    # Canteiros em dois lados e a calha do meio.
    s = 0
    for x in (-0.33, 0.33):
        k.caixa((0.34, 0.12, 1.06), (x, 0.46, 0), GRAFITE, ch=0.01)
        k.caixa((0.30, 0.03, 1.02), (x, 0.515, 0), TERRA, ch=0)
        for j in range(5):
            s += 1
            planta(k, x + (0.05 if j % 2 else -0.05), 0.52, -0.40 + 0.20 * j, 0.30 if x < 0 else 0.24, s)
    for j in range(6):
        k.esfera(0.022, (0.33 + (0.07 if j % 2 else -0.07), 0.60 + 0.02 * (j % 3), -0.42 + 0.17 * j), LARANJA._replace(cor=(200, 44, 26)), 6)
    # Barra de luz de cultivo.
    k.caixa((0.10, 0.035, 1.04), (0, 1.165, 0), GRAFITE, ch=0.006)
    k.caixa((0.07, 0.012, 1.00), (0, 1.142, 0), ROSA, ch=0)
    for x in (-0.30, 0.30):
        k.caixa((0.05, 0.02, 1.00), (x, 1.045, 0), GRAFITE, ch=0)
        k.caixa((0.035, 0.010, 0.96), (x, 1.031, 0), ROSA, ch=0)
    # Máquina de ar atrás.
    k.caixa((0.44, 0.34, 0.14), (0, 0.72, -0.66), CINZA, ch=0.015)
    with k.em((0, 0.74, -0.73), ("y", 180)):
        respiro(k, 0.34, 0.22, 5, prof=0.02)
    vaso(k, 0.07, 0.40, 0.78, AZUL, pos=(0.40, 0, -0.66), lados=12)
    k.tubo([(0.40, 0.77, -0.66), (0.40, 0.90, -0.66), (0.22, 0.90, -0.66), (0.16, 0.80, -0.66)], 0.012, BORRACHA_PRETA, 6, curva=0.05, passo=3)


@modelo("mod_greenhouse_glass", (1500, 700), 0.05, dict(base=0.02, baixo=0.0, altura=0.4, topo=0.10, fresta=0.0), fino=0.004)
def estufa_vidro(k):
    r, y0 = 0.545, 0.72
    P = _arco(r, y0, 16)
    A = np.array([(x, y, z) for z in (-0.57, 0.57) for x, y in P])
    N = np.array([(0, 0, 0)] * len(A), float)
    n = len(P)
    for i, (x, y) in enumerate(P):
        v = np.array([x, max(y - y0, 0.0), 0.0])
        N[i] = N[i + n] = v / np.linalg.norm(v)
    F = [t for i in range(n - 1) for t in ((i, i + 1, n + i + 1), (i, n + i + 1, n + i))]
    k.add(A, N, F, VIDRACA)
    k.placa(P, 0.575, VIDRACA)
    # O alto da porta e a parede da frente são a mesma placa; o caixilho dela é do modelo opaco.


# --- trabalho -----------------------------------------------------------------------------------------

@modelo("mod_workshop", (6000, 1800), 0.17, dict(POEIRA, base=0.16), fino=0.004)
def oficina(k):
    """Galpão de uma água, aberto na frente: bancada, ferramentas e o braço que solda."""
    patim(k)
    umbilical(k)
    e = 0.035
    for s in (-1, 1):                                        # paredes laterais, com nervuras
        with k.em((s * 0.60, 0, 0), ("y", 90)):
            k.extrusao([(0.60, 0.17), (-0.36, 0.17), (-0.50, 1.26), (0.60, 1.02)], -e / 2, e / 2, BRANCO if s < 0 else BRANCO_USADO, ch=0.006)
            for x in (0.40, 0.14, -0.12):
                k.caixa((0.035, 0.80, 0.02), (x, 0.60, s * (e / 2 + 0.006)), CINZA, ch=0.004)
    k.caixa((1.17, 0.86, e), (0, 0.60, -0.585), CINZA, ch=0.006)
    with k.em((0, 1.16, 0.0), ("x", -12.3)):                  # telhado
        k.caixa((1.36, 0.045, 1.30), (0, 0, 0), GRAFITE, ch=0.012)
        for x in (-0.52, -0.26, 0, 0.26, 0.52):
            k.caixa((0.03, 0.022, 1.26), (x, 0.03, 0), TITANIO, ch=0)
        with k.em((0.0, -0.024, 0.65)):
            k.caixa((1.36, 0.09, 0.03), (0, 0.02, 0), AMARELO, ch=0.006)
        k.caixa((0.70, 0.02, 0.05), (0, -0.032, 0.38), LUZ_QUENTE, ch=0)
    # Chaminé e exaustor em cima.
    k.torno([(0.065, 1.02), (0.065, 1.48), (0.095, 1.50), (0.095, 1.58), (0.06, 1.62), (0, 1.62)], (-0.40, 0, -0.34), lados=14, mat=FERRO, ch=0.005)
    # Bancada.
    k.caixa((1.10, 0.05, 0.42), (0, 0.55, -0.32), LARANJA, ch=0.010)
    k.caixa((1.06, 0.30, 0.36), (0, 0.36, -0.34), CINZA, ch=0.010)
    for i in range(4):
        with k.em((-0.39 + 0.26 * i, 0, -0.158)):
            for y in (0.29, 0.43):
                k.caixa((0.235, 0.115, 0.014), (0, y, 0), BRANCO_USADO, ch=0.004)
                k.caixa((0.10, 0.014, 0.02), (0, y + 0.03, 0.014), FERRO, ch=0)
    k.caixa((1.00, 0.36, 0.015), (0, 0.82, -0.56), ESCURO, ch=0)                                # painel de ferramentas
    for i, (x, h, m) in enumerate(((-0.42, 0.20, ACO), (-0.32, 0.16, LARANJA), (-0.22, 0.22, ACO), (-0.10, 0.14, AMARELO), (0.04, 0.24, ACO), (0.16, 0.17, LARANJA))):
        k.caixa((0.028, h, 0.02), (x, 0.82, -0.545), m, ch=0.003)
        k.caixa((0.060, 0.035, 0.022), (x, 0.82 + h / 2, -0.545), FERRO, ch=0.003)
    k.cilindro(0.055, 0.575, 0.70, (-0.40, 0, -0.30), lados=12, mat=ACO, ch=0.006)
    k.caixa((0.20, 0.10, 0.14), (-0.14, 0.625, -0.32), FERRO, ch=0.010)
    k.caixa((0.06, 0.09, 0.05), (-0.14, 0.70, -0.32), ACO, ch=0.006)
    # Braço de solda: termina na peça que o jogo faz faiscar.
    ombro, cotovelo, punho = np.array([0.40, 0.62, -0.20]), np.array([0.40, 0.96, 0.10]), np.array([0.42, 0.78, 0.42])
    k.cilindro(0.075, 0.57, 0.64, (0.40, 0, -0.20), lados=14, mat=GRAFITE, ch=0.006)
    k.tubo([ombro, cotovelo], 0.040, AMARELO, 8)
    k.tubo([cotovelo, punho], 0.030, AMARELO, 8)
    for p, r in ((ombro, 0.052), (cotovelo, 0.050), (punho, 0.036)):
        k.cilindro(r, -0.055, 0.055, p, "x", 12, GRAFITE, 0.005)
    k.torno([(0.022, 0), (0.022, 0.07), (0.008, 0.14), (0, 0.14)], punho, (0, -1, 0.35), 10, COBRE, 0)
    k.tubo([ombro + (0.05, 0.04, 0), cotovelo + (0.06, 0.03, 0), punho + (0.045, 0.04, 0)], 0.010, BORRACHA_PRETA, 5, curva=0.08, passo=3)
    k.caixa((0.30, 0.38, 0.22), (0.42, 0.36, 0.46), FERRO, ch=0.012)                            # bigorna com a peça
    k.caixa((0.26, 0.030, 0.20), (0.42, 0.565, 0.46), TITANIO, ch=0.006)
    k.caixa((0.14, 0.025, 0.08), (0.42, 0.59, 0.48), COBRE, ch=0.004)
    # Cilindros de gás do lado esquerdo.
    for x, m in ((-0.47, LARANJA), (-0.33, AZUL)):
        vaso(k, 0.06, 0.17, 0.66, m, 0.7, 12, pos=(x, 0, 0.44))
        k.cilindro(0.016, 0.65, 0.71, (x, 0, 0.44), lados=8, mat=ACO, ch=0)
    k.caixa((0.32, 0.03, 0.03), (-0.40, 0.46, 0.505), GRAFITE, ch=0.004)
    with k.em((0.622, 0.72, -0.02), ("y", 90)):
        letreiro(k, "OF", 0.18, GRAFITE, 0.012)


@modelo("mod_co2", (6000, 2300), 0.17, dict(POEIRA, base=0.15), fino=0.004)
def fabrica_co2(k):
    """Duas chaminés atrás de um vaso deitado: a silhueta de fábrica."""
    patim(k)
    umbilical(k, 0.10, -0.62)
    for x in (-0.28, 0.28):
        p = (x, 0, -0.30)
        k.torno([(0.20, 0.17), (0.20, 0.30), (0.155, 0.40), (0.125, 0.80), (0.115, 1.30), (0.12, 1.62), (0.155, 1.65), (0.155, 1.74), (0.12, 1.76), (0.10, 1.70),
                 (0.10, 1.50)], p, lados=16, mat=BRANCO_USADO, ch=0.006, liso=24)
        k.torno([(0.105, 1.60), (0, 1.60)], p, lados=14, mat=ESCURO, ch=0)
        for y, m in ((1.36, LARANJA), (1.50, LARANJA)):
            cinta(k, 0.118, y, 0.075, m, 16, pos=p, alto=0.006)
        for y in (0.56, 1.02):
            cinta(k, 0.145 if y < 0.8 else 0.122, y, 0.03, GRAFITE, 16, pos=p)
    k.caixa((0.42, 0.05, 0.05), (0, 1.02, -0.30), FERRO, ch=0.006)
    k.tubo([(-0.16, 0.60, -0.30), (0.16, 0.98, -0.30)], 0.012, FERRO, 5, tampas=False)
    k.tubo([(0.16, 0.60, -0.30), (-0.16, 0.98, -0.30)], 0.012, FERRO, 5, tampas=False)
    # Vaso deitado, com berços e flanges.
    p = (0, 0.52, 0.20)
    vaso(k, 0.235, -0.58, 0.58, CINZA, 0.45, 24, "x", p)
    for x in (-0.36, 0.0, 0.36):
        cinta(k, 0.235, x, 0.05, GRAFITE if x else LARANJA, 20, "x", p)
    for x in (-0.36, 0.36):
        k.caixa((0.09, 0.26, 0.40), (x, 0.28, 0.20), FERRO, ch=0.010)
    with k.em((0.0, 0.52, 0.20), ("x", -28)):
        k.torno([(0.10, 0.20), (0.10, 0.265), (0.125, 0.27), (0.125, 0.30), (0.05, 0.31), (0.05, 0.33), (0, 0.33)], eixo="z", lados=16, mat=ACO, ch=0.004)
        aro_de_parafusos(k, 0.105, 8, 0.30, 0.009, FERRO)
    for x in (-0.28, 0.28):                                  # dutos do vaso às chaminés
        k.tubo([(x, 0.74, 0.16), (x, 0.92, 0.10), (x, 0.92, -0.10), (x, 0.88, -0.20)], 0.050, ACO, 10, curva=0.10, passo=3)
        cinta(k, 0.050, 0.0, 0.03, GRAFITE, 10, "z", (x, 0.92, 0.0))
    # Compressor.
    k.caixa((0.34, 0.24, 0.20), (-0.40, 0.30, 0.52), LARANJA, ch=0.018)
    with k.em((-0.40, 0.30, 0.62)):
        respiro(k, 0.26, 0.16, 4, prof=0.015)
    k.cilindro(0.075, -0.12, 0.14, (-0.05, 0.28, 0.52), "x", 14, GRAFITE, 0.008)
    for i in range(5):
        k.torno([(0.074, 0), (0.092, 0.002), (0.092, 0.010), (0.074, 0.012)], (-0.12 + 0.045 * i, 0.28, 0.52), "x", 14, ACO, 0)
    with k.em((0.42, 0.42, 0.50)):
        quadro(k, LUZ_QUENTE._replace(cor=(255, 170, 70)))
    k.caixa((0.07, 0.10, 0.07), (0.42, 0.21, 0.52), FERRO, ch=0.006)
    k.tubo([(0.09, 0.28, 0.52), (0.20, 0.28, 0.52), (0.20, 0.44, 0.42), (0.20, 0.52, 0.40)], 0.022, COBRE, 8, curva=0.05, passo=3)
    for x in (-0.61, 0.61):
        k.anel(0.05, 0.008, (x * 0.99, 0.52, 0.20), "x", 14, LARANJA, 5)


@modelo("mod_habitat", (6000, 2300), 0.17, POEIRA, fino=0.004)
def habitat(k):
    """Cápsula de dormir sobre pés, com porta redonda iluminada e escadinha."""
    patim(k)
    umbilical(k)
    p = (0, 0.76, -0.02)
    vaso(k, 0.50, -0.70, 0.70, BRANCO, 0.42, 32, "x", p)
    for x, m in ((-0.44, GRAFITE), (-0.36, LARANJA), (0.36, LARANJA), (0.44, GRAFITE)):
        cinta(k, 0.50, x, 0.05 if m is GRAFITE else 0.07, m, 32, "x", p, alto=0.016 if m is GRAFITE else 0.006)
    for x in (-0.40, 0.40):                                  # berços
        k.caixa((0.12, 0.30, 0.74), (x, 0.28, -0.02), CINZA, ch=0.015, afina=(0.8, 0.9))
    # Porta: a luz de dentro sai por ela.
    with k.em((0, 0.68, 0.0)):
        k.torno([(0.315, 0.38), (0.315, 0.555), (0.29, 0.575), (0.255, 0.575), (0.245, 0.53)], eixo="z", lados=28, mat=GRAFITE, ch=0.006)
        k.placa(circulo(0.25, 24), 0.532, BRANCO_USADO)
        aro_de_parafusos(k, 0.285, 12, 0.575, 0.010, ACO)
        with k.em((0, 0.045, 0.532)):
            janela(k, 0.24, 0.17, CINZA, JANELA, 0.05, 0.025, 0.015, 0.018)
        k.anel(0.045, 0.008, (0.0, -0.125, 0.556), "z", 14, LARANJA, 5)
        for g in (0, 90):
            k.caixa((0.08, 0.009, 0.009), (0, -0.125, 0.556), LARANJA, ch=0, giro=("z", g))
        k.cilindro(0.014, 0.53, 0.556, (0, -0.125, 0), "z", 8, FERRO, 0)
    for i in range(3):                                       # escadinha
        k.caixa((0.34, 0.022, 0.09), (0, 0.10 + 0.10 * i, 0.72 - 0.045 * i), ACO, ch=0.004)
    for s in (-1, 1):
        k.tubo([(s * 0.18, 0.0, 0.78), (s * 0.18, 0.36, 0.61)], 0.012, FERRO, 6)
        k.tubo([(s * 0.36, 0.46, 0.44), (s * 0.36, 0.48, 0.53), (s * 0.36, 0.90, 0.53), (s * 0.36, 0.92, 0.46)], 0.012, AMARELO, 6, curva=0.03, passo=2)
    # Vigias nas pontas e nas costas.
    for s in (-1, 1):
        with k.em((s * 0.675, 0.80, -0.02), ("y", s * 90)):
            vigia(k, 0.13, CINZA, 20, 8, 0.02, saida=0.05)
    for x in (-0.18, 0.18):
        with k.em((x, 0.90, -0.02), [("y", 180), ("x", -16)]), k.em((0, 0, 0.485)):
            vigia(k, 0.09, CINZA, 16, 6, 0.04, saida=0.04)
    # Em cima: ar, antena e escotilha.
    k.caixa((0.34, 0.12, 0.26), (-0.20, 1.29, -0.02), CINZA, ch=0.015)
    with k.em((-0.20, 1.352, -0.02), ("x", -90)):
        respiro(k, 0.26, 0.18, 4, prof=0.012)
    k.cilindro(0.012, 1.24, 1.62, (0.30, 0, -0.10), lados=6, mat=ACO, ch=0)
    with k.em((0.16, 1.32, -0.06), [("y", 160), ("x", -40)]):
        parabolica(k, 0.13, n=14)
    k.cilindro(0.018, 1.22, 1.32, (0.16, 0, -0.06), lados=6, mat=FERRO, ch=0)
    with k.em((0, 1.05, 0), ("x", 0)):
        letreiro_em(k, "HAB", 0.10, (0, 0.03, 0.425), ("x", -40))


# --- terraformador ------------------------------------------------------------------------------------

@modelo("mod_terraformer", (7000, 3300), 0.17, POEIRA, fino=0.004)
def terraformador(k):
    """Quatro garras em volta de um núcleo aceso, com três anéis que orbitam: não se parece com máquina de colono."""
    patim(k, 1.26, 1.26, faixa=False)
    umbilical(k)
    k.torno([(0.56, 0.17), (0.56, 0.24), (0.46, 0.30), (0.40, 0.44), (0.30, 0.50), (0.30, 0.56), (0.20, 0.60), (0.14, 0.62)], lados=24, mat=GRAFITE, ch=0.010)
    k.torno([(0.415, 0.395), (0.43, 0.40), (0.42, 0.425), (0.405, 0.43)], lados=24, mat=ROXO, ch=0)
    # Coluna de energia, com espiras de cobre.
    k.torno([(0.14, 0.60), (0.10, 0.70), (0.10, 1.22), (0.15, 1.32), (0.15, 1.38), (0.09, 1.42), (0, 1.42)], lados=18, mat=TITANIO, ch=0.006)
    for i in range(7):
        k.anel(0.115, 0.016, (0, 0.74 + 0.07 * i, 0), lados=14, mat=COBRE, gomos=4)
    for i in k.em_volta(4, 45, 0):                           # garras
        P = [(0, 0.20, 0.52), (0, 0.55, 0.63), (0, 1.05, 0.66), (0, 1.50, 0.56), (0, 1.80, 0.40)]
        k.tubo(P, 0.1, BRANCO, curva=0.30, passo=2, perfil=[(-0.045, -0.055), (0.045, -0.055), (0.045, 0.055), (-0.045, 0.055)], frente=(0, 0, 1))
        k.tubo([(0, 0.60, 0.59), (0, 1.05, 0.612), (0, 1.44, 0.53)], 0.1, ROXO, curva=0.30, passo=2, perfil=[(-0.012, -0.012), (0.012, -0.012), (0.012, 0.012), (-0.012, 0.012)],
               frente=(0, 0, 1))
        k.caixa((0.15, 0.20, 0.15), (0, 0.27, 0.53), CINZA, ch=0.015)
        k.caixa((0.14, 0.07, 0.115), (0, 1.05, 0.66), GRAFITE, ch=0.008)
        with k.em((0, 1.82, 0.385), ("x", -42)):
            k.torno([(0.05, -0.05), (0.055, 0.0), (0.035, 0.05), (0.012, 0.11), (0, 0.11)], lados=12, mat=COBRE, ch=0.004)
        k.tubo([(0.045, 0.30, 0.60), (0.07, 0.60, 0.69), (0.07, 1.00, 0.72)], 0.012, BORRACHA_PRETA, 5, curva=0.1, passo=2)
    centro = (0, 1.92, 0)
    k.esfera(0.17, centro, ROXO, 20)
    for g in (0, 90):                                        # gaiola do núcleo
        k.anel(0.185, 0.008, centro, "z", 24, FERRO, 4, giro=("y", g + 45))
    for i, (r, m, n) in enumerate(((0.27, ACO, 3), (0.345, TITANIO, 4), (0.42, ACO, 3))):
        with k.parte(f"ring{i}", centro):
            k.torno([(r - 0.012, -0.022), (r + 0.012, -0.022), (r + 0.012, 0.022), (r - 0.012, 0.022), (r - 0.012, -0.022)], centro, lados=30, mat=m, ch=0)
            with k.em(centro):
                for j in k.em_volta(n, 0, r):
                    k.caixa((0.075, 0.075, 0.040), (0, 0, 0), GRAFITE, ch=0.006)
                    k.caixa((0.040, 0.030, 0.006), (0, 0, 0.021), ROXO, ch=0)
    for a in (0, 180):
        with k.em(giro=("y", a)), k.em((0, 0.40, 0.50)):
            with k.em((0, 0, 0), ("x", -30)):
                tela(k, 0.20, 0.13, ROXO, prof=0.03)
            k.caixa((0.10, 0.18, 0.06), (0, -0.12, -0.02), FERRO, ch=0.006)


# --- obra ---------------------------------------------------------------------------------------------

@modelo("mod_scaffold", (3500, 1200), 0.08, POEIRA, fino=0.004)
def andaime(k):
    """Andaime em volta da obra; `deck` é o piso que sobe com ela (0,30 a 1,35 m)."""
    a = 0.70
    for sx in (-1, 1):
        for sz in (-1, 1):
            k.tubo([(sx * a, -0.25, sz * a), (sx * a, 1.72, sz * a)], 0.022, AMARELO, 8)
            k.cilindro(0.06, -0.02, 0.02, (sx * a, 0, sz * a), lados=10, mat=FERRO, ch=0.004)
            for y in (0.16, 1.66):
                k.cilindro(0.032, y - 0.025, y + 0.025, (sx * a, 0, sz * a), lados=10, mat=FERRO, ch=0.004)
    for y in (0.16, 1.66):
        for s in (-1, 1):
            k.tubo([(-a, y, s * a), (a, y, s * a)], 0.016, ACO, 6, tampas=False)
            k.tubo([(s * a, y, -a), (s * a, y, a)], 0.016, ACO, 6, tampas=False)
    k.tubo([(-a, 0.16, -a), (a, 1.66, -a)], 0.013, ACO, 5, tampas=False)
    k.tubo([(-a, 0.16, a), (-a, 1.66, -a)], 0.013, ACO, 5, tampas=False)
    k.tubo([(a, 0.16, -a), (a, 1.66, a)], 0.013, ACO, 5, tampas=False)
    # Material no chão.
    for i in range(3):
        k.caixa((0.09, 0.05, 0.80), (0.34 - 0.10 * i, 0.03 + 0.0 * i, 0.02), CINZA if i % 2 else BRANCO_USADO, ch=0.006, giro=("y", 4 * i))
    k.caixa((0.30, 0.24, 0.24), (-0.36, 0.12, 0.28), LARANJA, ch=0.015)
    k.caixa((0.31, 0.04, 0.25), (-0.36, 0.16, 0.28), GRAFITE, ch=0.006)
    with k.parte("deck"):
        for s in (-1, 1):                                    # passarela em volta, com o meio livre para a peça
            k.caixa((1.36, 0.03, 0.22), (0, 0.30, s * 0.58), TITANIO, ch=0.005)
            k.caixa((0.22, 0.03, 0.94), (s * 0.58, 0.30, 0), TITANIO, ch=0.005)
            k.caixa((1.44, 0.05, 0.025), (0, 0.31, s * 0.70), AMARELO, ch=0.004)
            k.caixa((0.025, 0.05, 1.44), (s * 0.70, 0.31, 0), AMARELO, ch=0.004)
        for sx in (-1, 1):
            for sz in (-1, 1):
                k.cilindro(0.034, 0.26, 0.36, (sx * a, 0, sz * a), lados=10, mat=LARANJA, ch=0.004)
        k.cilindro(0.035, 0.315, 0.38, (0.60, 0, 0.60), lados=10, mat=GRAFITE, ch=0.004)      # sinaleiro da obra
        k.torno([(0.030, 0.38), (0.030, 0.43), (0.015, 0.455), (0, 0.46)], (0.60, 0, 0.60), lados=10, mat=LUZ_QUENTE._replace(cor=(255, 150, 40)), ch=0, liso=60)
        k.caixa((0.22, 0.10, 0.12), (-0.56, 0.365, -0.50), LARANJA, ch=0.008)
        with k.em((-0.56, 0.415, -0.50), ("x", -90)):
            alca(k, 0.12, 0.04, 0.006)
