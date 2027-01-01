"""O rover: seis rodas em balancim, dois lugares sob uma gaiola e a caçamba atrás.

3,4 m de comprido por 2,2 m de largo, frente em +Z, esquerda em +X, origem no chão no meio dele. Ossos:

    body > rocker_l, rocker_r (pivô no eixo do balancim) > wheel0/1 (dianteiras), bogie_l, bogie_r > wheel2..5
    body > steer (volante, gira em volta do próprio eixo)

As rodas giram em X com origem no cubo; pares são da esquerda."""

from __future__ import annotations

import math

import numpy as np

from kit.detalhes import (alca, aro_de_parafusos, letreiro, listras, mangueira, parabolica, parafuso, refletor, respiro, tela)
from kit.malha import (ACO, AMARELO, BORRACHA_PRETA, BRANCO, BRANCO_USADO, CELULA, CINZA, COBRE, ESCURO, FERRO, GRAFITE, LARANJA, LONA,
                       LUZ_FRIA, LUZ_QUENTE, LUZ_VERMELHA, OURO, TITANIO, circulo, retangulo)
from kit.saida import modelo

RAIO, LARG = 0.42, 0.30
X_RODA = 0.935                                           # centro da roda; por fora dá 1,10
Z = (1.27, 0.0, -1.24)
PIVO = (0.66, 0.78, 0.42)                                # eixo do balancim
PIVO_BOGIE = (0.70, 0.66, -0.62)
CIANO = LUZ_FRIA._replace(cor=(96, 220, 255))


def roda(k):
    """Roda de malha metálica com garras em V, aro e o motor no cubo. Eixo em X, face de fora em +X."""
    r, w = RAIO, LARG / 2
    n = 22
    # Banda: duas paredes e a pista; as garras saem dela.
    k.torno([(r - 0.105, -w + 0.012), (r - 0.05, -w), (r - 0.022, -w + 0.025), (r - 0.016, 0.0), (r - 0.022, w - 0.025), (r - 0.05, w), (r - 0.105, w - 0.012),
             (r - 0.115, w - 0.05), (r - 0.115, -w + 0.05), (r - 0.105, -w + 0.012)], eixo="x", lados=24, mat=BORRACHA_PRETA, ch=0, liso=46)
    for i in range(n if not k.nivel else 0):
        for s in (-1, 1):
            with k.em(giro=("x", 360 * (i + (0.5 if s > 0 else 0)) / n)), k.em((s * w * 0.47, 0, r - 0.0145), ("z", s * 24)):
                k.caixa((w * 0.98, 0.028, 0.029), (0, 0, 0), BORRACHA_PRETA, ch=0, afina=(0.92, 1.0))
    # Aro de alumínio e raios curvos.
    k.torno([(r - 0.116, -w + 0.03), (r - 0.116, w - 0.03), (r - 0.150, w - 0.035), (r - 0.150, -w + 0.035), (r - 0.116, -w + 0.03)], eixo="x", lados=22, mat=ACO, ch=0)
    for i in range(7):
        a = 360 * i / 7
        with k.em(giro=("x", a)):
            k.tubo([(0.045, 0, 0.085), (0.072, 0.035, 0.16), (0.050, 0.030, 0.235), (0.0, 0.0, r - 0.142)], 0.1, TITANIO, curva=0,
                   perfil=[(-0.013, -0.028), (0.013, -0.028), (0.013, 0.028), (-0.013, 0.028)], frente=(1, 0, 0), tampas=False, aberto=True)
    # Cubo.
    k.torno([(0.0, -0.15), (0.085, -0.15), (0.10, -0.12), (0.10, 0.02), (0.115, 0.03), (0.115, 0.055), (0.080, 0.075), (0.050, 0.10), (0, 0.105)], eixo="x", lados=16, mat=GRAFITE, ch=0)
    k.torno([(0.0785, 0.077), (0.052, 0.0995)], eixo="x", lados=16, mat=LARANJA, ch=0)
    with k.em((0.055, 0, 0), ("y", 90)):
        aro_de_parafusos(k, 0.098, 7, 0.0, 0.010, ACO)


def braco(k, pontos, larg=0.085, alt=0.13, mat=BRANCO):
    """Viga caixão que liga os eixos, com a tampa mais clara e os reforços."""
    k.tubo(pontos, 0.1, mat, curva=0.14, passo=3, perfil=[(-alt / 2, -larg / 2), (alt / 2, -larg / 2), (alt / 2, larg / 2), (-alt / 2, larg / 2)], frente=(0, 1, 0))


def suspensao(k, lado, espelhada):
    """O balancim de um lado, com as três rodas. No bloco refletido, X local é sempre para fora."""
    sufixo = "l" if lado > 0 else "r"
    base = 0 if lado > 0 else 1
    px, py, pz = PIVO
    bx, by, bz = PIVO_BOGIE
    with k.parte(f"rocker_{sufixo}", PIVO):
        braco(k, [(px + 0.02, py, pz), (px + 0.02, py + 0.02, 0.84), (px + 0.02, 0.76, Z[0])])
        braco(k, [(px + 0.02, py, pz), (px + 0.02, py + 0.02, 0.0), (px + 0.03, by, bz)])
        k.cilindro(0.115, px - 0.10, px + 0.095, (0, py, pz), "x", 20, GRAFITE, 0.010)
        with k.em((px + 0.095, py, pz), ("y", 90)):
            k.torno([(0.085, 0.0), (0.085, 0.022), (0.05, 0.035), (0, 0.035)], eixo="z", lados=16, mat=LARANJA, ch=0.003)
            aro_de_parafusos(k, 0.066, 6, 0.026, 0.009, ACO)
        for z in (0.80, 0.12):
            k.caixa((0.10, 0.145, 0.05), (px + 0.02, py + (0.012 if z > 0.5 else 0.015), z), GRAFITE, ch=0.006)
        k.tubo([(px + 0.075, py + 0.05, pz + 0.10), (px + 0.080, py + 0.07, 0.86), (px + 0.09, 0.80, Z[0] - 0.12), (px + 0.12, 0.56, Z[0] - 0.06)], 0.013, BORRACHA_PRETA, 6, curva=0.10, passo=2)
        _manga(k, px, Z[0], 0.78)
        with k.parte(f"wheel{base}", (X_RODA, RAIO, Z[0]), f"rocker_{sufixo}"), k.em((X_RODA, RAIO, Z[0])):
            roda(k)
    with k.parte(f"bogie_{sufixo}", PIVO_BOGIE, f"rocker_{sufixo}"):
        x = bx + 0.075 - 0.05
        braco(k, [(x, 0.70, Z[1]), (x, 0.68, -0.36), (x, by, bz), (x, 0.68, -0.90), (x, 0.70, Z[2])], 0.075, 0.105, CINZA)
        k.cilindro(0.082, x - 0.075, x + 0.085, (0, by, bz), "x", 16, GRAFITE, 0.008)
        k.cilindro(0.050, x + 0.085, x + 0.100, (0, by, bz), "x", 12, LARANJA, 0.003)
        for i, z in ((2, Z[1]), (4, Z[2])):
            _manga(k, x - 0.02, z, 0.72)
            with k.parte(f"wheel{base + i}", (X_RODA, RAIO, z), f"bogie_{sufixo}"), k.em((X_RODA, RAIO, z)):
                roda(k)


def _manga(k, x, z, y):
    """A manga que desce do braço ao cubo por dentro da roda, com a mola."""
    k.torno([(0.055, y - 0.06), (0.066, y - 0.05), (0.066, y + 0.06), (0.040, y + 0.085), (0, y + 0.085)], (x + 0.02, 0, z), lados=14, mat=GRAFITE, ch=0.005)
    k.cilindro(0.030, RAIO - 0.02, y - 0.04, (x + 0.02, 0, z), lados=10, mat=ACO, ch=0)
    if not k.nivel:
        for i in range(4):
            k.anel(0.044, 0.0085, (x + 0.02, 0.540 + 0.046 * i, z), lados=8, mat=LARANJA, gomos=4)
    k.caixa((0.12, 0.13, 0.12), (x + 0.045, RAIO, z), TITANIO, ch=0.012)
    k.cilindro(0.052, x + 0.08, X_RODA - 0.14, (0, RAIO, z), "x", 14, FERRO, 0)


def banco(k, x):
    """Banco com encosto, apoio de cabeça e cinto de quatro pontos."""
    with k.em((x, 0.92, -0.10)):
        k.caixa((0.46, 0.06, 0.46), (0, 0.0, 0.0), GRAFITE, ch=0.012)
        k.caixa((0.42, 0.10, 0.44), (0, 0.075, 0.01), LONA, ch=0.030)
        for s in (-1, 1):
            k.caixa((0.065, 0.13, 0.42), (s * 0.205, 0.095, 0.01), LONA, ch=0.022)
        with k.em((0, 0.08, -0.21), ("x", -11)):
            k.caixa((0.44, 0.62, 0.05), (0, 0.33, -0.045), BRANCO_USADO, ch=0.018)
            k.caixa((0.36, 0.56, 0.08), (0, 0.32, 0.005), LONA, ch=0.028)
            for s in (-1, 1):
                k.caixa((0.06, 0.48, 0.11), (s * 0.185, 0.30, 0.015), LONA, ch=0.022)
                k.caixa((0.038, 0.52, 0.008), (s * 0.085, 0.33, 0.050), LARANJA, ch=0)
            k.caixa((0.26, 0.17, 0.09), (0, 0.72, -0.005), LONA, ch=0.030)
            for s in (-1, 1):
                k.cilindro(0.010, 0.60, 0.68, (s * 0.07, 0, -0.02), lados=6, mat=ACO, ch=0)
        for s in (-1, 1):
            k.caixa((0.036, 0.008, 0.26), (s * 0.10, 0.130, 0.02), LARANJA, ch=0, giro=("y", s * 14))
        k.cilindro(0.030, 0.128, 0.145, (0, 0, 0.10), lados=10, mat=ACO, ch=0.003)


@modelo("rover", (27000, 9500), 0.18, dict(base=0.12, baixo=0.62, altura=0.42, topo=0.12, fresta=0.30), alcance=0.9, fino=0.006)
def rover(k):
    # --- chassi --------------------------------------------------------------------------------------
    k.extrusao([(-1.52, 0.80), (-1.52, 0.66), (-1.36, 0.56), (0.98, 0.56), (1.40, 0.68), (1.46, 0.80)], -0.50, 0.50, GRAFITE, giro=("y", -90), ch=0.018)
    k.caixa((1.04, 0.05, 2.70), (0, 0.825, -0.16), TITANIO, ch=0.010)
    for s in (-1, 1):                                    # longarinas e estribo
        k.caixa((0.07, 0.10, 2.86), (s * 0.535, 0.79, -0.06), BRANCO, ch=0.014)
        k.caixa((0.02, 0.035, 2.60), (s * 0.574, 0.79, -0.06), LARANJA, ch=0)
        for z in (1.0, 0.72, 0.08, -0.36, -0.90, -1.22):
            parafuso(k, (s * 0.571, 0.822, z), (s, 0, 0), 0.011)
        k.cilindro(0.055, 0.42, 0.66, (0, PIVO[1], PIVO[2]), "x", 14, FERRO, 0) if s > 0 else k.cilindro(0.055, -0.66, -0.42, (0, PIVO[1], PIVO[2]), "x", 14, FERRO, 0)
    # Fundo: proteção, baterias e o diferencial dos balancins.
    k.caixa((0.76, 0.12, 1.10), (0, 0.51, -0.52), OURO, ch=0.02)
    k.caixa((0.60, 0.10, 0.70), (0, 0.52, 0.52), FERRO, ch=0.02)
    for z in (-0.90, -0.52, -0.14):
        k.caixa((0.79, 0.035, 0.05), (0, 0.50, z), GRAFITE, ch=0.006)
    k.torno([(0, -0.13), (0.09, -0.11), (0.13, -0.04), (0.13, 0.04), (0.09, 0.11), (0, 0.13)], (0, PIVO[1] - 0.16, PIVO[2]), "x", 16, ACO, 0)

    # --- frente --------------------------------------------------------------------------------------
    k.extrusao([(0.72, 0.84), (1.50, 0.80), (1.56, 0.88), (1.50, 1.00), (1.06, 1.16), (0.72, 1.18)], -0.46, 0.46, BRANCO, giro=("y", -90), ch=0.022)
    with k.em((0, 0.905, 1.535), ("x", 3)):
        respiro(k, 0.40, 0.11, 3, prof=0.022)
    with k.em((0, 1.093, 1.283), ("x", -70)):              # tampa do capô
        k.caixa((0.62, 0.36, 0.022), (0, 0, 0.004), BRANCO_USADO, ch=0.006)
        k.caixa((0.10, 0.36, 0.024), (0, 0, 0.0045), LARANJA, ch=0)
        for s in (-1, 1):
            with k.em((s * 0.24, -0.11, 0.015)):
                alca(k, 0.09, 0.025, 0.007)
        with k.em((-0.20, 0.09, 0.0152)):
            letreiro(k, "07", 0.12, GRAFITE, 0.002)
    k.tubo([(-0.48, 0.70, 1.42), (-0.48, 0.74, 1.62), (0.48, 0.74, 1.62), (0.48, 0.70, 1.42)], 0.034, FERRO, 10, curva=0.12, passo=3)      # para-choque
    k.tubo([(-0.30, 0.74, 1.62), (-0.30, 0.98, 1.64), (0.30, 0.98, 1.64), (0.30, 0.74, 1.62)], 0.022, FERRO, 8, curva=0.08, passo=3)
    k.cilindro(0.055, -0.13, 0.13, (0, 0.70, 1.54), "x", 14, ACO, 0.004)                                                                   # guincho
    for i in range(5):
        k.anel(0.056, 0.009, (-0.054 + 0.036 * i, 0.70, 1.54), "x", 14, COBRE, 4)
    for s in (-1, 1):
        k.caixa((0.03, 0.15, 0.15), (s * 0.15, 0.70, 1.54), LARANJA, ch=0.008)
        # Farol: caixa redonda de dois refletores.
        with k.em((s * 0.36, 0.93, 1.50), ("x", 2)):
            k.torno([(0.085, -0.10), (0.105, -0.02), (0.105, 0.045), (0.096, 0.055), (0.088, 0.055), (0.080, 0.030), (0.050, 0.004), (0, 0.0)], eixo="z", lados=20, mat=GRAFITE, ch=0.002, liso=40)
            k.placa(circulo(0.078, 18), 0.034, LUZ_QUENTE)
            for g in (0, 90):
                k.caixa((0.18, 0.007, 0.010), (0, 0, 0.050), GRAFITE, ch=0, giro=("z", g))
        nome = "l" if s > 0 else "r"
        k.encaixe(f"headlight_{nome}", (s * 0.36, 0.93, 1.56), (0, -0.05, 1), (0, 1, 0))
        # Para-lamas: seguem a roda e ficam no corpo, com folga para o balancim.
        for z in Z:
            _paralama(k, s, z)

    # --- cabine --------------------------------------------------------------------------------------
    k.extrusao([(0.72, 1.16), (0.80, 1.17), (0.70, 1.36), (0.52, 1.36), (0.46, 1.26), (0.58, 1.10), (0.62, 0.85), (0.72, 0.85)], -0.46, 0.46, GRAFITE, giro=("y", -90), ch=0.012)
    with k.em((0, 1.285, 0.485), [("y", 180), ("x", -30)]):  # painel, virado para os bancos
        for x, w, m in ((-0.26, 0.22, CIANO), (0.02, 0.18, CIANO), (0.30, 0.16, LUZ_QUENTE._replace(cor=(255, 180, 84)))):
            with k.em((x, 0.015, 0.006)):
                tela(k, w, 0.10, m, prof=0.018)
        for i in range(8):
            k.cilindro(0.010, 0.0, 0.016, (-0.36 + 0.055 * i, -0.075, 0.004), "z", 8, (LARANJA, ACO, AMARELO, ACO)[i % 4], 0)
    with k.parte("steer", (0.25, 1.20, 0.40)):                # volante em meia-lua, do lado esquerdo
        with k.em((0.25, 1.20, 0.40), ("x", 32)):
            aro = [(0.145 * math.sin(a), 0.145 * math.cos(a), -0.02) for a in np.radians(np.linspace(50, 310, 14))]
            k.tubo(aro, 0.015, BORRACHA_PRETA, 8, curva=0)
            k.tubo([aro[0], aro[-1]], 0.012, FERRO, 8)
            k.cilindro(0.035, -0.045, 0.02, eixo="z", lados=12, mat=GRAFITE, ch=0.004)
            for s in (-1, 1):
                k.caixa((0.12, 0.024, 0.012), (s * 0.075, 0, -0.015), FERRO, ch=0.003)
            k.placa(circulo(0.016, 10), 0.046, LARANJA, giro=("y", 180))
    k.cilindro(0.020, 0.0, 0.22, (0.25, 1.20, 0.40), (0, 0.53, 0.848), 10, FERRO, 0)
    for x in (-0.25, 0.25):
        banco(k, x)
        k.encaixe("seat_l" if x > 0 else "seat_r", (x, 1.045, -0.10), (0, 0, 1), (0, 1, 0))
    k.caixa((0.10, 0.20, 0.50), (0, 0.96, -0.02), GRAFITE, ch=0.015)                                   # console entre os bancos
    k.tubo([(0, 1.05, 0.12), (0, 1.17, 0.15)], 0.010, ACO, 6)
    k.esfera(0.026, (0, 1.185, 0.153), LARANJA, 10)
    k.caixa((0.92, 0.012, 0.52), (0, 0.856, 0.42), FERRO, ch=0)                                       # tapete
    for i in range(6):
        k.caixa((0.86, 0.008, 0.018), (0, 0.865, 0.22 + 0.075 * i), TITANIO, ch=0)
    # Gaiola.
    for s in (-1, 1):
        x = s * 0.49
        k.tubo([(x, 0.84, 0.74), (x, 1.22, 0.70), (x * 0.93, 1.92, 0.34), (x * 0.93, 1.96, -0.34), (x, 1.10, -0.56), (x, 0.84, -0.58)], 0.026, LARANJA, 10, curva=0.12, passo=3)
        k.tubo([(x * 0.98, 1.24, 0.69), (x, 1.12, -0.10), (x, 1.12, -0.555)], 0.018, LARANJA, 8, curva=0.2, passo=3)
        with k.em((x, 0.83, 0.70)):
            k.caixa((0.09, 0.03, 0.12), (0, 0.01, 0.03), FERRO, ch=0.005)
        # Degrau e pegador para subir.
        k.tubo([(s * 0.52, 0.72, 0.30), (s * 0.60, 0.56, 0.30), (s * 0.60, 0.56, -0.02), (s * 0.52, 0.72, -0.02)], 0.014, ACO, 6, curva=0.05, passo=2)
    for z, y in ((0.34, 1.905), (-0.34, 1.945)):
        k.tubo([(-0.455, y, z), (0.455, y, z)], 0.024, LARANJA, 10, tampas=False)
    k.tubo([(-0.485, 1.22, 0.70), (0.485, 1.22, 0.70)], 0.018, LARANJA, 8, tampas=False)
    k.tubo([(-0.47, 1.16, -0.545), (0.45, 1.90, -0.355)], 0.016, LARANJA, 8, tampas=False)
    k.tubo([(0.47, 1.16, -0.545), (-0.45, 1.90, -0.355)], 0.016, LARANJA, 8, tampas=False)
    # Teto: painel solar e a barra de luzes.
    with k.em((0, 1.968, 0.0), ("x", 3.4)):
        k.caixa((0.98, 0.022, 0.78), (0, 0.0, 0), GRAFITE, ch=0.007)
        for i in range(4):
            for j in range(3):
                k.caixa((0.222, 0.006, 0.236), (-0.351 + 0.234 * i, 0.0135, -0.25 + 0.25 * j), CELULA, ch=0)
        for s in (-1, 1):
            k.caixa((0.020, 0.034, 0.80), (s * 0.49, 0.002, 0), ACO, ch=0.004)
    k.caixa((0.74, 0.05, 0.05), (0, 1.955, 0.42), GRAFITE, ch=0.008)
    for x in (-0.27, -0.09, 0.09, 0.27):
        with k.em((x, 1.955, 0.455), ("x", 9)):
            refletor(k, LUZ_QUENTE, 0.13, 0.075, 0.05)

    # --- caçamba -------------------------------------------------------------------------------------
    y0, y1, z0, z1 = 0.85, 1.12, -1.50, -0.66
    k.caixa((0.98, 0.03, z1 - z0), (0, y0 + 0.015, (z0 + z1) / 2), FERRO, ch=0)
    for i in range(7):
        k.caixa((0.022, 0.012, z1 - z0 - 0.06), (-0.39 + 0.13 * i, y0 + 0.035, (z0 + z1) / 2), TITANIO, ch=0)
    for s in (-1, 1):
        k.caixa((0.035, y1 - y0, z1 - z0), (s * 0.49, (y0 + y1) / 2, (z0 + z1) / 2), BRANCO, ch=0.010)
        for z in (-1.32, -1.08, -0.84):
            k.caixa((0.018, y1 - y0 - 0.03, 0.045), (s * 0.512, (y0 + y1) / 2, z), CINZA, ch=0.004)
        k.tubo([(s * 0.49, y1 - 0.02, z1), (s * 0.49, y1 + 0.10, z1 - 0.04), (s * 0.49, y1 + 0.10, z0 + 0.05), (s * 0.49, y1 - 0.02, z0 + 0.01)], 0.015, FERRO, 8, curva=0.05, passo=2)
    k.caixa((0.96, y1 - y0, 0.03), (0, (y0 + y1) / 2, z1), BRANCO_USADO, ch=0.008)
    k.caixa((0.96, y1 - y0, 0.035), (0, (y0 + y1) / 2, z0), BRANCO, ch=0.010)
    with k.em((0, (y0 + y1) / 2 + 0.02, z0 - 0.018), ("y", 180)):
        letreiro(k, "AURORA", 0.11, GRAFITE, 0.002)
        with k.em((0, -0.105, 0.0)):
            listras(k, 0.88, 0.045, 14)
    k.encaixe("cargo", (0, y0 + 0.045, (z0 + z1) / 2), (0, 0, 1), (0, 1, 0))
    for s in (-1, 1):                                    # lanternas
        with k.em((s * 0.40, 0.755, z0 - 0.015), ("y", 180)):
            k.caixa((0.15, 0.065, 0.04), (0, 0, 0.0), GRAFITE, ch=0.008)
            k.placa(retangulo(0.12, 0.040, 0.01, 2), 0.0212, LUZ_VERMELHA)
    # Escapamento de calor da célula de combustível, um de cada lado.
    for s in (-1, 1):
        x = s * 0.30
        k.tubo([(x, 0.62, -1.20), (x, 0.62, -1.56)], 0.050, FERRO, 12, tampas=False)
        k.torno([(0.050, 0.0), (0.066, 0.02), (0.066, 0.10), (0.050, 0.10), (0.046, 0.03)], (x, 0.62, -1.54), (0, 0, -1), 16, ACO, 0.003)
        k.placa(circulo(0.050, 12), 1.565, ESCURO, (x, 0.62, 0), ("y", 180))
        k.encaixe("exhaust_l" if s > 0 else "exhaust_r", (x, 0.62, -1.64), (0, 0, -1), (0, 1, 0))
    k.caixa((0.86, 0.10, 0.08), (0, 0.70, -1.56), FERRO, ch=0.014)                                      # para-choque de trás
    k.torno([(0.030, 0.0), (0.030, 0.09), (0.048, 0.11), (0.030, 0.145), (0, 0.15)], (0, 0.66, -1.58), (0, 0, -1), 12, ACO, 0)
    # Encosto da cabine: suporte de vida entre os bancos e a caçamba.
    for x in (-0.24, 0.0, 0.24):
        k.torno([(0, 0.88), (0.075, 0.89), (0.095, 0.94), (0.095, 1.36), (0.06, 1.44), (0.03, 1.46), (0.03, 1.50), (0, 1.50)], (x, 0, -0.60), lados=14, mat=BRANCO if x else LARANJA, ch=0)
    for y in (1.00, 1.28):
        k.caixa((0.74, 0.035, 0.03), (0, y, -0.50), GRAFITE, ch=0.005)
        k.caixa((0.74, 0.035, 0.03), (0, y, -0.70), GRAFITE, ch=0.005)
    mangueira(k, [(0.0, 1.50, -0.60), (0.0, 1.60, -0.58), (0.22, 1.60, -0.52), (0.24, 1.50, -0.60)], 0.014)
    # Antenas.
    k.cilindro(0.016, 1.10, 1.24, (-0.49, 0, -1.40), lados=8, mat=GRAFITE, ch=0)
    k.tubo([(-0.49, 1.22, -1.40), (-0.49, 1.70, -1.41), (-0.49, 2.12, -1.46)], 0.006, ACO, 5, r1=0.003, curva=0.3)
    k.esfera(0.014, (-0.49, 2.12, -1.46), LARANJA, 8)
    k.cilindro(0.018, 1.10, 1.34, (0.49, 0, -0.74), lados=8, mat=ACO, ch=0)
    with k.em((0.49, 1.37, -0.74), [("y", 150), ("x", -38)]):
        parabolica(k, 0.15, n=16)
    for x, z, w, h, m in ((0.545, -0.98, 0.09, 0.20, LARANJA), (-0.545, -1.10, 0.09, 0.22, CINZA)):    # caixas de ferramentas do lado de fora
        k.caixa((w, h, 0.36), (x, 0.98, z), m, ch=0.014)
        k.caixa((w + 0.012, 0.022, 0.37), (x, 1.03, z), GRAFITE, ch=0)

    # --- rodas ---------------------------------------------------------------------------------------
    for lado in k.espelhados():
        suspensao(k, lado, lado < 0)


def _paralama(k, s, z):
    """Arco fino sobre a roda, preso ao chassi por duas hastes."""
    r = RAIO + 0.135
    a = np.radians(np.linspace(-41, 41, 9 if not k.nivel else 5))
    for aa, bb in zip(a, a[1:]):
        P, N = [], []
        for t in (aa, bb):
            n = np.array([0, math.cos(t), math.sin(t)])
            for x, dr in ((X_RODA - 0.17, 0.0), (X_RODA + 0.15, 0.0)):
                P.append(np.array([s * x, RAIO, z]) + n * (r + dr))
                N.append(n)
        P, N = np.array(P), np.array(N)
        F = [(0, 1, 3), (0, 3, 2)]
        k.add(P, N, F, LARANJA if z else BRANCO)
        k.add(P - N * 0.014, -N, F, GRAFITE)
        for i, j, lado in ((0, 2, -s), (1, 3, s)):
            Q = np.array([P[i], P[j], P[j] - N[j] * 0.014, P[i] - N[i] * 0.014])
            k.add(Q, [(lado, 0, 0)] * 4, [(0, 1, 2), (0, 2, 3)], GRAFITE)
    for t, d in ((a[0], -1), (a[-1], 1)):
        n = np.array([0, math.cos(t), math.sin(t)])
        p = np.array([s * (X_RODA - 0.01), RAIO, z]) + n * (r - 0.007)
        k.caixa((0.32, 0.026, 0.016), p, GRAFITE, ch=0.004, giro=("x", math.degrees(t)))
    for dz in (-0.10, 0.10):
        k.tubo([(s * 0.55, 0.82, z * 0.94 + dz), (s * 0.62, 0.955, z + dz), (s * 0.80, 0.965, z + dz)], 0.012, FERRO, 6, curva=0.05, passo=2)
