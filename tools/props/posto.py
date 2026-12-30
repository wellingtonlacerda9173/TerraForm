"""Objetos do Ato II feitos por gente: antena retransmissora, Posto Vésper, bancada de dados, carga, detonador e a fenda.

+Z é a frente (o lado de quem chega) e +X é o `right` de src/campaign/campaign_props.cpp."""

from __future__ import annotations

import math

import numpy as np

from kit.detalhes import (alca, aletas, aro_de_parafusos, cabo_solto, corrimao, dobradica, escada, janela, lampada, letreiro, listras, mangueira,
                          na_curva, parabolica, parafuso, pe, refletor, respiro, tela, vigia)
from kit.malha import (ACO, AMARELO, BORRACHA_PRETA, BRANCO, BRANCO_USADO, CELULA, CINZA, ESCURO, FERRO, GRAFITE, JANELA, LARANJA, LONA,
                       LUZ_FRIA, LUZ_QUENTE, LUZ_VERDE, LUZ_VERMELHA, OURO, PANO, TITANIO, VISOR, cilindro_y, domo, retangulo)
from kit.saida import modelo
from ruinas import BASALTO, FUNDO, rocha

AMBAR = LUZ_QUENTE._replace(cor=(255, 158, 52))
BRASA = LUZ_QUENTE._replace(cor=(255, 104, 30))
VERMELHO = LARANJA._replace(cor=(150, 40, 30))
AMOSTRA = LUZ_FRIA._replace(cor=(120, 226, 214))


def deitado(raio, centro):
    """Cilindro ao longo de X: u = ângulo em volta do eixo (0 = topo, 90 = +Z), v = posição em X."""
    c = np.asarray(centro, float)

    def S(u, v):
        a = np.radians(u)
        N = np.stack([np.zeros_like(a), np.cos(a), np.sin(a)], 1)
        return c + N * raio + np.stack([v, np.zeros_like(a), np.zeros_like(a)], 1), N
    return S


# --- antena retransmissora ----------------------------------------------------------------------------

@modelo("relay_antenna", (9000, 2800), 0.12, dict(base=0.12, baixo=0.55, altura=0.40, topo=0.16, fresta=0.30), alcance=1.2, fino=0.006)
def antena(k):
    """Torre de treliça de 4,4 m com o prato em cima. `dish` gira em Y e X; `light_red`/`light_green` dizem se está alinhada."""
    pes = [np.array([math.sin(math.radians(a)) * 1.05, 0.0, math.cos(math.radians(a)) * 1.05]) for a in (60, 180, 300)]
    topo = [p * 0.22 + np.array([0, 4.10, 0]) for p in pes]
    for p, t in zip(pes, topo):
        pe(k, p, 0.24, 0.045, 0.24, GRAFITE)
        k.tubo([p + np.array([0, 0.18, 0]), t], 0.045, TITANIO, 8)
    niveis = np.linspace(0.06, 1.0, 8)
    for i, f in enumerate(niveis):
        anel_ = [p + (t - p) * f + np.array([0, 0.18 * (1 - f), 0]) for p, t in zip(pes, topo)]
        for a in range(3):
            k.tubo([anel_[a], anel_[(a + 1) % 3]], 0.016, ACO, 5, tampas=False)
            if i + 1 < len(niveis):
                g = niveis[i + 1]
                acima = pes[(a + 1) % 3] + (topo[(a + 1) % 3] - pes[(a + 1) % 3]) * g + np.array([0, 0.18 * (1 - g), 0])
                k.tubo([anel_[a], acima], 0.013, ACO, 5, tampas=False)
    k.torno([(0.34, 4.06), (0.34, 4.16), (0.22, 4.20), (0.20, 4.34), (0, 4.34)], lados=16, mat=GRAFITE, ch=0.012)
    aro_de = [(0.27 * math.cos(t), 4.17, 0.27 * math.sin(t)) for t in np.linspace(0, 2 * math.pi, 9)[:-1]]
    for p in aro_de:
        parafuso(k, p, (0, 1, 0), 0.018)
    with k.parte("dish", (0, 4.62, 0)):
        k.torno([(0.17, 4.34), (0.17, 4.50), (0.13, 4.54), (0, 4.54)], lados=14, mat=LARANJA, ch=0.01)
        for s in (-1, 1):
            k.caixa((0.06, 0.42, 0.20), (s * 0.19, 4.62, 0), GRAFITE, ch=0.012)
        k.cilindro(0.055, -0.27, 0.27, (0, 4.66, 0), "x", 12, ACO, 0.006)
        with k.em((0, 4.66, 0.20), ("x", -12)):
            parabolica(k, 1.18, 0.26, BRANCO, 28)
            k.anel(1.18, 0.022, (0, 0, 1.18 * 0.26 - 0.012), "z", 28, LARANJA, 6)
            for a in range(0, 360, 45):                     # nervuras nas costas
                with k.em(giro=("z", a)):
                    k.tubo([(0.10, 0, -0.10), (0.55, 0, 0.00), (1.10, 0, 0.20)], 0.018, CINZA, 5, curva=0.3, passo=3)
            k.caixa((0.34, 0.30, 0.16), (0, 0, -0.12), GRAFITE, ch=0.02)
            with k.em((0, 0, -0.20), ("y", 180)):
                aletas(k, 0.26, 0.22, 0.05, 6)
        k.caixa((0.10, 0.10, 0.44), (0, 4.60, -0.36), TITANIO, ch=0.012)
        k.caixa((0.26, 0.20, 0.16), (0, 4.60, -0.60), FERRO, ch=0.02)
    # Caixa de comando, na altura da mão, virada para quem chega.
    with k.em((0, 0, 0.62)):
        k.caixa((0.12, 1.0, 0.10), (0, 0.45, -0.06), FERRO, ch=0.01)
        k.caixa((0.56, 0.62, 0.24), (0, 1.18, 0), BRANCO_USADO, ch=0.03)
        k.caixa((0.60, 0.05, 0.32), (0, 1.52, 0.02), GRAFITE, ch=0.012)
        with k.em((-0.09, 1.24, 0.12)):
            tela(k, 0.26, 0.20, AMBAR, linhas=3)
        with k.em((0.17, 1.24, 0.135)):                     # volante do ajuste
            k.anel(0.075, 0.012, (0, 0, 0.03), "z", 16, AMARELO, 6)
            k.cilindro(0.016, -0.02, 0.04, eixo="z", lados=8, mat=ACO)
            k.caixa((0.14, 0.014, 0.012), (0, 0, 0.03), ACO, ch=0)
        with k.em((0, 0.97, 0.122)):
            listras(k, 0.46, 0.07, 9)
        for nome, luz in (("light_red", LUZ_VERMELHA), ("light_green", LUZ_VERDE)):
            with k.parte(nome):
                k.torno([(0.05, 1.545), (0.05, 1.60), (0.03, 1.64), (0, 1.645)], (0.20, 0, 0), lados=12, mat=luz, ch=0, liso=60)
    mangueira(k, [(0.12, 0.90, 0.58), (0.14, 0.60, 0.40), (0.10, 0.20, 0.20), (0.02, 1.2, 0.02), (0.02, 4.0, 0.0)], 0.022)
    for a in (0, 120, 240):                                 # estais até o chão
        p = np.array([math.sin(math.radians(a)), 0, math.cos(math.radians(a))])
        k.tubo([p * 0.22 + np.array([0, 3.2, 0]), p * 2.35], 0.008, ACO, 4, tampas=False)
        k.caixa((0.10, 0.34, 0.10), p * 2.35 + np.array([0, -0.06, 0]), AMARELO, ch=0.01, giro=("y", a))
    k.caixa((0.70, 0.46, 0.50), (-0.05, 0.16, -0.10), GRAFITE, ch=0.03)          # bateria
    with k.em((-0.05, 0.40, -0.10), ("x", -90)):
        respiro(k, 0.40, 0.26, 5, prof=0.02)


# --- Posto Vésper -------------------------------------------------------------------------------------

@modelo("vesper_post", (24000, 7500), 0.32, dict(base=0.16, baixo=0.70, altura=0.65, topo=0.20, fresta=0.34), alcance=1.8, fino=0.010)
def posto(k):
    """O abrigo de Helena: módulo deitado de 9 m com eclusa na frente, laboratório redondo à direita (-X), tanques e painéis.
    A porta fica em (0, 0, -1,7); o jogador nunca passa dela. `lamp` é a luz da porta."""
    R, eixo = 1.95, (0.0, 1.55, -4.4)
    S = deitado(R, eixo)
    L = 4.2
    # Casco: chapas entre cavernas, duas arrancadas pelas criaturas.
    k.superficie(deitado(R - 0.05, eixo), (0, 360), (-L, L), GRAFITE, 28, 1)
    faixas = np.linspace(-L, L, 8)
    gomos = np.linspace(-126, 126, 10)
    for i in range(7):
        for j in range(9):
            a = (gomos[j] + gomos[j + 1]) / 2
            if i == 3 and a > 45:                           # a eclusa entra aqui
                continue
            if (i, j) in ((5, 7), (1, 2)):                  # arrancadas: manta térmica à mostra
                k.chapa(S, (gomos[j], gomos[j + 1]), (faixas[i], faixas[i + 1]), 0.012, OURO, 3, 1, folga=0.05)
                continue
            cor = LARANJA if j == 6 and i not in (2, 4) else BRANCO_USADO if (i * 5 + j * 3) % 7 == 0 else BRANCO
            k.chapa(S, (gomos[j], gomos[j + 1]), (faixas[i], faixas[i + 1]), 0.055, cor, 3, 1, folga=0.022)
    for x in faixas:
        k.torno([(R + 0.03, -0.05), (R + 0.10, -0.04), (R + 0.10, 0.04), (R + 0.03, 0.05)], (x, eixo[1], eixo[2]), "x", 32, TITANIO, 0.008, liso=20)
    # Tampas das pontas.
    for s in (-1, 1):
        k.torno([(R + 0.02, 0.0), (R * 0.97, 0.18), (R * 0.72, 0.46), (R * 0.34, 0.60), (0, 0.62)], (s * L, eixo[1], eixo[2]), (s, 0, 0), 28, BRANCO, 0.01, liso=40)
        k.torno([(0.52, 0.52), (0.52, 0.68), (0.42, 0.72), (0, 0.72)], (s * L, eixo[1], eixo[2]), (s, 0, 0), 18, GRAFITE, 0.012)
        with k.em((s * (L + 0.74), eixo[1], eixo[2]), ("y", 90 * s)):
            aro_de_parafusos(k, 0.46, 10, 0.0, 0.026)
    # Janelas acesas.
    for x in (-2.95, 2.95):
        p, n = na_curva(S, 74, x, 0.055)
        with k.em(p, ("x", -16)):
            janela(k, 0.92, 0.46, raio=0.12, borda=0.09, saida=0.10, prof=0.06, montantes=1, parafusos=True, raiz=-0.08)
    p, n = na_curva(S, 74, 1.75, 0.055)
    with k.em(p, ("x", -16)):
        vigia(k, 0.17, GRAFITE, 18, 8, 0.05, saida=0.08)
    with k.em(na_curva(S, 56, -2.75, 0.062)[0], ("x", -34)):
        letreiro(k, "VESPER", 0.36, BRANCO)
    # Skids.
    for x in (-3.0, -1.0, 1.0, 3.0):
        for z in (-1.25, 1.25):
            k.caixa((0.30, 1.9, 0.30), (x, -0.35, eixo[2] + z), GRAFITE, ch=0.02, afina=(0.8, 0.8))
            k.caixa((0.62, 0.12, 0.62), (x, 0.04, eixo[2] + z), CINZA, ch=0.02)
    k.caixa((7.6, 0.20, 0.24), (0, 0.42, eixo[2] - 1.1), TITANIO, ch=0.02)
    k.caixa((7.6, 0.20, 0.24), (0, 0.42, eixo[2] + 1.1), TITANIO, ch=0.02)
    # Eclusa: caixa com a porta de fora arranhada.
    with k.em((0, 0, -2.60)):
        k.extrusao(retangulo(2.30, 2.70, 0.32, 3, y=1.62), -0.9, 0.62, BRANCO_USADO, ch=0.05, fundo=False)
        k.moldura(retangulo(2.36, 2.76, 0.34, 3, y=1.62), retangulo(1.70, 2.24, 0.26, 3, y=1.50), 0.56, 0.78, GRAFITE, ch=0.02)
        k.extrusao(retangulo(1.72, 2.26, 0.26, 3, y=1.50), 0.50, 0.66, LARANJA, ch=0.015, fundo=False)
        with k.em((0, 0, 0.66)):
            k.moldura(retangulo(1.30, 0.86, 0.10, 2, y=0.98), retangulo(1.16, 0.72, 0.08, 2, y=0.98), -0.01, 0.03, GRAFITE, ch=0.006)
            with k.em((0, 2.04, 0.0)):
                vigia(k, 0.22, GRAFITE, 18, 8, 0.05, saida=0.06)
            r = np.random.default_rng(5)
            for g in range(3):                              # as garras: três riscos por golpe
                bx, by = ((-0.52, 1.46), (0.10, 1.62), (0.30, 0.98))[g]
                for i in range(3):
                    x = bx + i * 0.11
                    k.placa([(x, by), (x + 0.035, by - 0.03), (x + 0.20, by - 0.60 - r.uniform(0, 0.1)), (x + 0.19, by - 0.60)], 0.034, ESCURO)
        k.caixa((2.6, 0.10, 0.55), (0, 3.04, 0.60), GRAFITE, ch=0.02)
        with k.parte("lamp"), k.em((0, 2.975, 0.72), ("x", 90)):
            k.placa(retangulo(0.90, 0.14, 0.03, 2), 0.0, LUZ_QUENTE)
        with k.em((1.38, 1.55, 0.50)):                      # botoeira
            k.caixa((0.26, 0.40, 0.16), (0, 0, 0), GRAFITE, ch=0.015)
            with k.em((0, 0.05, 0.08)):
                tela(k, 0.15, 0.14, AMBAR, linhas=2)
    # Rampa com corrimão.
    with k.em((0, 0.17, -1.35), ("x", 13)):
        k.caixa((1.70, 0.07, 1.30), (0, 0, 0), FERRO, ch=0.01)
        for i in range(7):
            k.caixa((1.60, 0.02, 0.05), (0, 0.045, -0.55 + 0.18 * i), ACO, ch=0)
    for s in (-1, 1):
        corrimao(k, [(s * 0.98, 0.32, -1.95), (s * 0.98, 0.02, -0.80)], 0.95)
    # Laboratório redondo, ligado por um colar.
    cx, cz = -6.7, -4.5
    lab = cilindro_y(1.75, (cx, 0, cz))
    k.cilindro(1.62, -1.2, 2.35, (cx, 0, cz), lados=28, mat=GRAFITE, ch=0.02)
    for i in range(12):
        a0, a1 = 30 * i, 30 * (i + 1)
        if 60 <= a0 < 120:                                  # colar
            continue
        k.chapa(lab, (a0, a1), (0.10, 1.10), 0.055, BRANCO if i % 4 else BRANCO_USADO, 3, 1, folga=0.02)
        k.chapa(lab, (a0, a1), (1.12, 2.30), 0.055, BRANCO, 3, 1, folga=0.02)
    for a in (-30, 15):
        p, n = na_curva(lab, a, 1.70, 0.055)
        with k.em(p, ("y", a)):
            janela(k, 0.62, 0.52, raio=0.10, borda=0.08, saida=0.10, prof=0.05, parafusos=True, raiz=-0.08)
    k.torno([(1.82, 2.28), (1.88, 2.32), (1.88, 2.44), (1.78, 2.48)], (cx, 0, cz), lados=28, mat=LARANJA, ch=0.01)
    teto = domo(1.76, 0.72, 2.46)
    for i in range(8):
        k.chapa(lambda u, v: (teto(u, v)[0] + np.array([cx, 0, cz]), teto(u, v)[1]), (45 * i, 45 * i + 45), (2, 78), 0.05,
                VISOR if i in (0, 7) else BRANCO, 3, 3, folga=0.025)
    k.cilindro(0.40, 3.10, 3.30, (cx, 0, cz), lados=16, mat=GRAFITE, ch=0.02)
    k.cilindro(1.02, -5.05, -4.1, (0, 1.45, cz), "x", 22, GRAFITE, 0.02)
    for x in (-4.95, -4.65, -4.35):
        k.anel(1.03, 0.05, (x, 1.45, cz), "x", 22, BORRACHA_PRETA, 6)
    # Tanques à esquerda (+X), em berço.
    for z in (-5.3, -4.1):
        with k.em((5.95, 0.92, z)):
            k.torno([(0, -0.95), (0.30, -0.90), (0.50, -0.68), (0.50, 0.68), (0.30, 0.90), (0, 0.95)], eixo="y", lados=20, mat=BRANCO, ch=0.01, liso=50)
            for y in (-0.42, 0.42):
                k.torno([(0.505, y - 0.05), (0.525, y - 0.04), (0.525, y + 0.04), (0.505, y + 0.05)], lados=20, mat=LARANJA, ch=0)
            k.cilindro(0.09, 0.92, 1.06, lados=10, mat=ACO)
    k.caixa((1.30, 0.70, 2.6), (5.95, -0.22, -4.7), GRAFITE, ch=0.03)
    mangueira(k, [(5.95, 2.0, -4.1), (5.95, 2.2, -4.25), (5.3, 2.2, -4.4), (4.72, 1.9, -4.4)], 0.04, LARANJA)
    mangueira(k, [(5.95, 2.0, -5.3), (5.95, 2.32, -5.2), (5.2, 2.32, -4.8), (4.72, 1.7, -4.7)], 0.04)
    # Teto: painéis, mastro com luz e respiro.
    for x in (-2.55, 2.55):
        with k.em((x, 3.60, -4.45), ("x", 24)):
            k.caixa((2.30, 0.05, 1.50), (0, 0, 0), GRAFITE, ch=0.01)
            for i in range(4):
                for j in range(2):
                    k.caixa((0.52, 0.012, 0.68), (-0.84 + 0.56 * i, 0.03, -0.36 + 0.72 * j), CELULA, ch=0)
        for z in (-0.45, 0.45):
            k.tubo([(x, 3.30, -4.4 + z), (x, 3.58 - 0.18 * z / 0.45, -4.45 + z)], 0.035, ACO, 6)
    k.torno([(0.10, 3.45), (0.07, 3.7), (0.035, 6.3), (0, 6.32)], (0.30, 0, -4.9), lados=10, mat=TITANIO, ch=0)
    for y, w in ((5.2, 0.9), (5.6, 0.62), (6.0, 0.38)):
        k.tubo([(0.30 - w / 2, y, -4.9), (0.30 + w / 2, y, -4.9)], 0.014, ACO, 5)
    k.torno([(0.05, 6.30), (0.05, 6.38), (0.03, 6.43), (0, 6.44)], (0.30, 0, -4.9), lados=10, mat=LUZ_VERMELHA, ch=0, liso=60)
    for p in ((-1.6, 3.45, -5.2), (1.9, 3.45, -3.9)):
        k.tubo([(0.30, 5.0, -4.9), p], 0.008, ACO, 4, tampas=False)
    k.caixa((0.85, 0.36, 0.7), (-0.55, 3.60, -4.1), CINZA, ch=0.03)
    with k.em((-0.55, 3.60, -3.75)):
        respiro(k, 0.62, 0.26, 4, prof=0.03)
    # Escada para o teto, atrás, e o entulho do cerco na frente.
    with k.em((1.9, 0.1, -6.46), ("y", 180)):
        escada(k, 3.1, afasta=0.22)
    for i, (x, z, g, t) in enumerate(((2.75, -1.35, 12, 0.72), (3.35, -1.95, -20, 0.60), (-2.65, -1.55, 34, 0.66))):
        with k.em((x, t * 0.42, z), ("y", g)):
            k.caixa((t * 1.25, t * 0.86, t), (0, 0, 0), (ACO, LARANJA, GRAFITE)[i], ch=0.03)
            for s in (-1, 1):
                k.caixa((0.08, t * 0.90, t * 1.05), (s * t * 0.45, 0, 0), FERRO, ch=0.01)
    with k.em((2.75, 0.92, -1.35), [("y", -14), ("z", 6)]):
        k.caixa((0.55, 0.34, 0.42), (0, 0, 0), BRANCO_USADO, ch=0.025)
    with k.em((-3.6, 0.06, -1.1), [("y", 40), ("x", 6)]):   # chapa arrancada, no chão
        k.caixa((1.15, 0.05, 0.80), (0, 0, 0), BRANCO_USADO, ch=0.01)


@modelo("vesper_bench", (4500, 1500), 0.09, dict(base=0.12, baixo=0.50, altura=0.30, topo=0.16, fresta=0.30), fino=0.005)
def bancada(k):
    """Os dados do laboratório: bancada de campo com o servidor, a tela e as amostras. `screen` apaga e `core` some quando levados."""
    k.caixa((1.60, 0.06, 0.70), (0, 0.92, 0), BRANCO_USADO, ch=0.012)
    for x in (-0.68, 0.68):
        for z in (-0.26, 0.26):
            k.tubo([(x, 0.90, z), (x * 1.06, -0.25, z * 1.10)], 0.028, TITANIO, 6)
        k.tubo([(x * 1.03, 0.36, -0.27), (x * 1.03, 0.36, 0.27)], 0.016, ACO, 5)
    k.tubo([(-0.70, 0.36, -0.27), (0.70, 0.36, -0.27)], 0.016, ACO, 5)
    k.caixa((0.56, 0.44, 0.46), (-0.44, 0.58, -0.02), GRAFITE, ch=0.02)
    with k.em((-0.44, 0.58, 0.21)):
        respiro(k, 0.42, 0.28, 5, prof=0.02)
    with k.em((-0.36, 1.24, -0.10), ("x", -10)):
        k.caixa((0.62, 0.42, 0.06), (0, 0, 0), GRAFITE, ch=0.014)
        k.placa(retangulo(0.54, 0.34, 0.02, 2), 0.032, ESCURO)
        with k.parte("screen"):
            for i, w in enumerate((0.40, 0.26, 0.34, 0.18, 0.30)):
                k.placa(retangulo(w, 0.024, x=-0.23 + w / 2, y=0.12 - 0.058 * i), 0.036, AMBAR)
            for i, h in enumerate((0.06, 0.11, 0.08, 0.15)):
                k.placa(retangulo(0.022, h, x=0.12 + 0.036 * i, y=-0.13 + h / 2), 0.036, AMBAR)
    k.caixa((0.05, 0.20, 0.05), (-0.36, 1.02, -0.13), FERRO, ch=0.006)
    k.caixa((0.44, 0.025, 0.17), (-0.36, 0.965, 0.18), ESCURO, ch=0.006)
    k.caixa((0.62, 0.10, 0.26), (0.40, 0.99, -0.10), CINZA, ch=0.012)            # estante de amostras
    for i in range(5):
        x = 0.16 + 0.12 * i
        k.cilindro(0.040, 1.03, 1.22, (x, 0, -0.10), lados=10, mat=AMOSTRA if i in (1, 3) else VISOR, ch=0.004)
        k.cilindro(0.044, 1.22, 1.26, (x, 0, -0.10), lados=10, mat=LARANJA, ch=0.004)
    with k.parte("core"):                                   # o cartucho de dados
        k.caixa((0.26, 0.12, 0.18), (0.42, 1.01, 0.18), LARANJA, ch=0.014)
        k.caixa((0.20, 0.014, 0.12), (0.42, 1.075, 0.18), BRANCO, ch=0.003)
        with k.em((0.42, 1.00, 0.272)):
            alca(k, 0.12, 0.03, 0.007)
        k.caixa((0.05, 0.02, 0.004), (0.50, 1.02, 0.272), AMBAR, ch=0)
    mangueira(k, [(-0.44, 0.60, -0.26), (-0.44, 0.55, -0.42), (-0.55, 0.10, -0.50), (-0.60, -0.10, -0.60)], 0.022)
    with k.em((0, 0.92, 0.352)):
        listras(k, 1.30, 0.04, 16)


# --- carga e detonador --------------------------------------------------------------------------------

@modelo("blast_charge", (4500, 1500), 0.07, dict(base=0.10, baixo=0.55, altura=0.25, topo=0.12, fresta=0.30), fino=0.004)
def carga(k):
    """Carga de perfuração em tripé, 1,35 m, com a broca na fenda. `light` pisca."""
    for a in (30, 150, 270):
        p = np.array([math.sin(math.radians(a)), 0, math.cos(math.radians(a))])
        k.tubo([p * 0.13 + np.array([0, 0.86, 0]), p * 0.30 + np.array([0, 0.62, 0]), p * 0.62], 0.022, TITANIO, 6, curva=0.08, passo=3)
        k.torno([(0.09, -0.06), (0.09, 0.02), (0.05, 0.05), (0, 0.05)], p * 0.62, lados=10, mat=GRAFITE, ch=0.008)
    k.torno([(0, -0.60), (0.035, -0.40), (0.055, 0.10), (0.055, 0.42), (0, 0.42)], lados=10, mat=ACO, ch=0.004)
    for i in range(9):
        k.anel(0.062, 0.012, (0, -0.32 + 0.085 * i, 0), lados=12, mat=FERRO, gomos=5)
    k.torno([(0.14, 0.40), (0.17, 0.44), (0.17, 1.02), (0.14, 1.07), (0, 1.07)], lados=20, mat=VERMELHO, ch=0.012)
    for y in (0.50, 0.96):
        k.torno([(0.172, y - 0.03), (0.188, y - 0.025), (0.188, y + 0.025), (0.172, y + 0.03)], lados=20, mat=GRAFITE, ch=0)
    S = cilindro_y(0.17)
    k.chapa(S, (-46, 46), (0.62, 0.84), 0.006, BRANCO, 6, 1, folga=0.004)
    for y in (0.67, 0.71, 0.75):
        k.chapa(S, (-30, 4 if y < 0.74 else -10), (y, y + 0.018), 0.009, ESCURO, 4, 1, folga=0)
    k.chapa(S, (14, 34), (0.665, 0.80), 0.009, VERMELHO, 3, 1, folga=0)
    k.torno([(0.10, 1.06), (0.10, 1.14), (0.07, 1.17), (0, 1.17)], lados=16, mat=GRAFITE, ch=0.008)
    with k.parte("light"):
        k.torno([(0.035, 1.17), (0.035, 1.21), (0.02, 1.235), (0, 1.24)], lados=10, mat=LUZ_VERMELHA, ch=0, liso=60)
    k.tubo([(0.07, 1.10, 0), (0.09, 1.35, 0)], 0.006, ACO, 5)
    for a in (90, 210, 330):                                # cartuchos em volta
        with k.em(giro=("y", a)), k.em((0, 0.73, 0.215)):
            k.cilindro(0.045, -0.17, 0.17, lados=10, mat=AMARELO, ch=0.008)
            k.caixa((0.11, 0.03, 0.05), (0, 0.08, -0.03), FERRO, ch=0.004)
            k.caixa((0.11, 0.03, 0.05), (0, -0.08, -0.03), FERRO, ch=0.004)
    mangueira(k, [(0.05, 1.12, 0.07), (0.10, 1.14, 0.16), (0.12, 0.98, 0.22), (0.10, 0.90, 0.20)], 0.010, bocal=ACO)


@modelo("detonator", (3500, 1200), 0.07, dict(base=0.10, baixo=0.50, altura=0.25, topo=0.14, fresta=0.30), fino=0.004)
def detonador(k):
    """Console de disparo em tripé. `lever` baixa (pivô atrás); `light_amber`/`light_green`: armado e disparado."""
    for a in (0, 120, 240):
        p = np.array([math.sin(math.radians(a)), 0, math.cos(math.radians(a))])
        k.tubo([p * 0.08 + np.array([0, 0.80, 0]), p * 0.48 + np.array([0, -0.10, 0])], 0.026, TITANIO, 6)
        k.caixa((0.13, 0.05, 0.13), p * 0.46 + np.array([0, 0.02, 0]), GRAFITE, ch=0.01, giro=("y", a))
    k.cilindro(0.05, 0.10, 0.86, lados=10, mat=ACO)
    with k.em((0, 0.98, 0), ("x", 16)):
        k.caixa((0.72, 0.22, 0.46), (0, 0, 0), AMARELO, ch=0.03)
        k.caixa((0.66, 0.02, 0.40), (0, 0.115, 0), GRAFITE, ch=0.006)
        with k.em((-0.18, 0.126, 0.03), ("x", -90)):
            tela(k, 0.22, 0.20, AMBAR, prof=0.02, linhas=3)
        with k.em((0, -0.01, 0.232)):
            listras(k, 0.62, 0.10, 9)
        k.caixa((0.20, 0.05, 0.16), (0.18, 0.14, -0.02), FERRO, ch=0.01)
        for i in range(3):
            with k.em((-0.28 + 0.10 * i, 0.126, -0.15), ("x", -90)):
                k.cilindro(0.022, 0, 0.02, eixo="z", lados=10, mat=(LARANJA, CINZA, CINZA)[i], ch=0.003)
        with k.parte("lever", (0.18, 0.15, -0.10)):
            k.tubo([(0.12, 0.15, -0.10), (0.12, 0.40, 0.02)], 0.013, ACO, 6)
            k.tubo([(0.24, 0.15, -0.10), (0.24, 0.40, 0.02)], 0.013, ACO, 6)
            k.cilindro(0.028, 0.08, 0.28, (0, 0.40, 0.02), "x", 12, VERMELHO, 0.006)
        for nome, luz in (("light_amber", AMBAR), ("light_green", LUZ_VERDE)):
            with k.parte(nome):
                k.torno([(0.024, 0.125), (0.024, 0.145), (0.012, 0.16), (0, 0.162)], (0.30, 0, -0.17), lados=10, mat=luz, ch=0, liso=60)
    k.tubo([(-0.30, 1.04, -0.20), (-0.32, 1.72, -0.24)], 0.008, ACO, 5)
    k.esfera(0.018, (-0.32, 1.73, -0.24), LARANJA, 8)
    k.caixa((0.46, 0.30, 0.34), (0.30, 0.13, -0.46), GRAFITE, ch=0.025, giro=("y", 22))
    mangueira(k, [(0.10, 0.90, -0.20), (0.14, 0.60, -0.36), (0.24, 0.30, -0.46)], 0.018)


# --- a fenda ------------------------------------------------------------------------------------------

ESCORIA = BASALTO._replace(cor=(52, 45, 43), sujo=0.02)


@modelo("fissure", (9000, 3000), 0.30, dict(base=0.02, baixo=0.20, altura=0.25, topo=0.06, fresta=0.10), alcance=1.2)
def fenda(k):
    """Rachadura de 8 m ao longo de X, com o basalto levantado nas beiras e a brasa no fundo. `cap` são as pedras que a
    entopem (somem na explosão) e `burst` os blocos que ela joga em volta."""
    r = np.random.default_rng(17)
    x = np.linspace(-4.0, 4.0, 15)
    meio = 0.42 * np.sin(x * 1.1) + 0.16 * np.sin(x * 3.1 + 1)
    vao = 0.10 + 0.30 * np.sqrt(np.clip(1 - (x / 4.0) ** 2, 0, 1))
    # Fundo escuro e a brasa: fitas que seguem a rachadura.
    for largura, y, mat in ((1.0, 0.030, FUNDO), (0.42, 0.045, BRASA)):
        P = np.array([(a, y, m + s * v * largura) for s in (-1, 1) for a, m, v in zip(x, meio, vao)])
        n, i = len(x), np.arange(len(x) - 1)
        k.add(P, np.tile([0, 1.0, 0], (len(P), 1)), np.concatenate([np.stack([i, i + 1, n + i + 1], 1), np.stack([i, n + i + 1, n + i], 1)]), mat)
    # Beiras: lascas inclinadas para fora, altas no meio.
    for lado in (-1, 1):
        for i in range(len(x)):
            alto = (0.24 + 0.52 * (1 - abs(x[i]) / 4.4)) * r.uniform(0.75, 1.25)
            t = (r.uniform(0.34, 0.50), alto, r.uniform(0.26, 0.38))
            z = meio[i] + lado * (vao[i] + t[2] * 0.80)
            rocha(k, t, (x[i] + r.uniform(-0.1, 0.1), 0.02, z), 200 + i * 2 + (lado > 0), ESCORIA, [("y", r.uniform(-25, 25)), ("x", lado * r.uniform(14, 30))], 8, 4)
        for i in range(7):
            t = r.uniform(0.14, 0.30)
            rocha(k, (t * 1.3, t * 0.8, t), (r.uniform(-3.6, 3.6), 0.0, lado * r.uniform(1.15, 2.1)), 260 + i * 2 + (lado > 0), ESCORIA, ("y", r.uniform(0, 360)), 7, 4)
    with k.parte("cap"):
        for i, a in enumerate((-1.3, -0.45, 0.55, 1.45)):
            j = int(np.argmin(np.abs(x - a)))
            rocha(k, (0.42, 0.30, 0.36), (a, 0.12, meio[j]), 300 + i, ESCORIA, ("y", 40 * i), 8, 4)
    with k.parte("burst"):
        for i in range(13):
            a, d = r.uniform(0, 360), r.uniform(2.6, 5.4)
            t = r.uniform(0.18, 0.46)
            rocha(k, (t * 1.2, t * 0.85, t), (d * math.sin(math.radians(a)), t * 0.25, d * math.cos(math.radians(a))), 320 + i, FUNDO._replace(sujo=0.02), ("y", a), 8, 4)
