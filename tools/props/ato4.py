"""Objetos do Ato IV: o suporte do núcleo com os faróis dobrados, o farol terraformador e a pedra onde ele assenta, a
entrada da Sementeira e as pétalas de pedra que servem de abrigo na luta.

+Z é a frente (o lado de quem chega). O farol é obra de gente (branco, grafite, âmbar); a pedra embaixo dele, as pétalas e a
entrada são de quem fez as ruínas do Ato II, com os mesmos três símbolos."""

from __future__ import annotations

import math

import numpy as np

from kit.detalhes import aletas, aro_de_parafusos, listras, mangueira, parafuso, respiro, tela
from kit.malha import (ACO, AMARELO, BRANCO, BRANCO_USADO, ESCURO, FERRO, GRAFITE, LUZ_QUENTE, OURO, TITANIO, cilindro_y, retangulo)
from kit.saida import modelo
from ruinas import BASALTO, BRONZE, FUNDO, LAVRADO, LUME, POEIRA, SEIVA, prisma, rocha, simbolo, traco, aro

AMBAR = LUZ_QUENTE._replace(cor=(255, 158, 52))
BRASA = LUZ_QUENTE._replace(cor=(255, 104, 30))
VERDE_LUZ = SEIVA._replace(cor=(168, 255, 176))


def direcao(a):
    return np.array([math.sin(math.radians(a)), 0.0, math.cos(math.radians(a))])


def alto(y):
    return np.array([0.0, y, 0.0])


# --- farol terraformador ------------------------------------------------------------------------------

@modelo("terraform_beacon", (9000, 3000), 0.12, dict(base=0.05, baixo=0.30, altura=0.40, topo=0.10, fresta=0.24), alcance=0.8, fino=0.006)
def farol(k):
    """8,4 m aberto. Fechado, `mast1`, `mast2` e `mast3` descem 1,55 m cada um (um leva o outro) e as pernas `leg0..2` sobem.
    `ring` gira em volta da lâmpada."""
    # Corpo: o cilindro que o jogador carrega.
    k.torno([(0.30, 0.10), (0.46, 0.16), (0.50, 0.24), (0.50, 0.36), (0.42, 0.42)], lados=24, mat=GRAFITE, ch=0.014)
    k.torno([(0.41, 0.40), (0.41, 1.34)], lados=24, mat=BRANCO, ch=0)
    k.torno([(0.40, 1.32), (0.49, 1.38), (0.49, 1.50), (0.40, 1.58), (0.26, 1.64), (0.26, 1.70), (0, 1.70)], lados=24, mat=GRAFITE, ch=0.014)
    S = cilindro_y(0.415)
    for i in range(6):
        if i % 2:
            k.chapa(S, (60 * i - 26, 60 * i + 26), (0.47, 1.28), 0.040, BRANCO_USADO, 4, 1, folga=0.012)
    with k.em((0, 0.86, 0.40)):                             # janela do calor: por ela se vê o núcleo alimentando
        k.moldura(retangulo(0.34, 0.62, 0.08, 2), retangulo(0.24, 0.52, 0.06, 2), -0.05, 0.07, ESCURO, ch=0.008)
        k.placa(retangulo(0.25, 0.53), 0.020, BRASA)
        for y in (-0.16, 0.0, 0.16):
            k.caixa((0.25, 0.022, 0.02), (0, y, 0.040), GRAFITE, ch=0.003)
    for a in (120, 240):
        with k.em(giro=("y", a)):
            with k.em((0, 0.86, 0.45)):
                respiro(k, 0.28, 0.52, 5, prof=0.03)
            with k.em((0, 1.205, 0.452)):
                listras(k, 0.30, 0.06, 7)
    # Pernas: abrem do corpo até a pedra.
    for i, a in enumerate((60, 180, 300)):
        with k.em(giro=("y", a)), k.parte(f"leg{i}", (0, 1.28, 0.46)):
            k.tubo([(0, 1.28, 0.46), (0, 1.16, 0.80), (0, 0.10, 1.52)], 0.046, TITANIO, 8, curva=0.18, passo=3)
            k.tubo([(0, 0.98, 0.52), (0, 0.80, 1.02)], 0.026, ACO, 6)
            k.torno([(0.20, -0.02), (0.22, 0.05), (0.17, 0.10), (0.07, 0.15), (0, 0.15)], (0, 0, 1.52), lados=14, mat=GRAFITE, ch=0.010)
            k.caixa((0.12, 0.16, 0.12), (0, 1.27, 0.47), AMARELO, ch=0.014)
    # Mastro telescópico.
    antes = "body"
    for nome, y0, y1, r in (("mast1", 1.60, 3.55, 0.215), ("mast2", 3.40, 5.25, 0.170), ("mast3", 5.10, 6.95, 0.128)):
        with k.parte(nome, (0, y0, 0), antes):
            k.cilindro(r, y0 - 0.10, y1, lados=18, mat=BRANCO if nome != "mast2" else TITANIO, ch=0.01)
            k.torno([(r, y1 - 0.20), (r + 0.045, y1 - 0.16), (r + 0.045, y1 - 0.03), (r - 0.01, y1)], lados=18, mat=GRAFITE, ch=0.008)
            for g in (0, 120, 240):                         # calhas por fora
                p = direcao(g + 60) * (r + 0.008)
                k.caixa((0.035, y1 - y0 - 0.42, 0.030), p + alto((y0 + y1) / 2), ACO, ch=0.004, giro=("y", g + 60))
        antes = nome
    # Cabeça: a lâmpada numa flor de três emissores.
    with k.parte("head", (0, 6.95, 0), "mast3"):
        k.torno([(0.13, 6.86), (0.30, 6.98), (0.34, 7.08), (0.34, 7.16), (0.26, 7.22)], lados=22, mat=GRAFITE, ch=0.012)
        k.torno([(0.24, 7.20), (0.36, 7.40), (0.40, 7.62), (0.36, 7.84), (0.24, 8.02), (0, 8.04)], lados=22, mat=VERDE_LUZ, ch=0, liso=60)
        for g in range(6):
            p = direcao(60 * g)
            k.tubo([p * 0.33 + alto(7.16), p * 0.45 + alto(7.62), p * 0.30 + alto(8.06)], 0.022, GRAFITE, 6, curva=0.25, passo=3)
        k.torno([(0.30, 8.02), (0.33, 8.07), (0.26, 8.15), (0.10, 8.20), (0.05, 8.40), (0, 8.42)], lados=20, mat=BRANCO, ch=0.010)
    with k.parte("ring", (0, 7.62, 0), "head"):
        k.torno([(0.86, 7.55), (0.94, 7.57), (0.94, 7.67), (0.86, 7.69), (0.86, 7.55)], lados=36, mat=BRANCO, ch=0.008)
        k.torno([(0.945, 7.60), (0.955, 7.62), (0.945, 7.64)], lados=36, mat=VERDE_LUZ, ch=0)
        for g in range(3):
            with k.em(giro=("y", 120 * g)):
                k.caixa((0.06, 0.05, 0.42), (0, 7.62, 0.66), TITANIO, ch=0.008)
                k.caixa((0.30, 0.34, 0.12), (0, 7.62, 0.98), OURO, ch=0.020)
                with k.em((0, 7.62, 1.043)):
                    k.placa(retangulo(0.22, 0.25, 0.03, 1), 0.0, VERDE_LUZ)


# --- suporte do núcleo, na base -----------------------------------------------------------------------

@modelo("core_stand", (7000, 2600), 0.08, dict(base=0.05, baixo=0.40, altura=0.22, topo=0.10, fresta=0.24), alcance=0.6, fino=0.004)
def suporte(k):
    """Bancada ao lado do painel: o núcleo flutua a 1,35 m sobre o berço da esquerda (-X), e os faróis dobrados `pack0..2`
    esperam na grade da direita."""
    for x in (-1.12, 1.12):
        for z in (-0.34, 0.34):
            k.tubo([(x, 0.0, z), (x, 0.42, z)], 0.035, FERRO, 8)
            k.cilindro(0.075, -0.06, 0.03, (x, 0, z), lados=12, mat=GRAFITE)
    k.caixa((2.40, 0.07, 0.84), (0, 0.42, 0), GRAFITE, ch=0.014)
    k.caixa((2.30, 0.03, 0.74), (0, 0.465, 0), ACO, ch=0.006)
    with k.em((0, 0.40, 0.425)):
        listras(k, 2.30, 0.055, 23)
    # Berço do núcleo: quatro garras de aço e um aro refrigerado.
    with k.em((-0.72, 0.48, 0)):
        k.torno([(0.36, 0), (0.38, 0.05), (0.32, 0.12), (0.20, 0.18), (0.20, 0.30), (0.28, 0.34), (0.28, 0.40), (0.18, 0.40), (0.14, 0.34), (0, 0.34)],
                lados=24, mat=BRANCO, ch=0.008)
        aro_ = [(0.36 * math.sin(t), 0.055, 0.36 * math.cos(t)) for t in np.linspace(0, 2 * math.pi, 13)[:-1]]
        for p in aro_:
            parafuso(k, p, (0, 1, 0), 0.014)
        for a in (45, 135, 225, 315):
            p = direcao(a)
            k.tubo([p * 0.24 + alto(0.36), p * 0.42 + alto(0.56), p * 0.44 + alto(0.90), p * 0.34 + alto(1.14)], 0.026, TITANIO, 8, curva=0.14, passo=4, r1=0.014)
            k.esfera(0.034, p * 0.34 + alto(1.14), ACO, 10)
        k.anel(0.235, 0.014, (0, 0.415, 0), lados=24, mat=AMBAR, gomos=6)
    # Painel de estado, virado para quem chega.
    with k.em((-0.10, 0.62, 0.26), ("x", -32)):
        k.caixa((0.34, 0.26, 0.05), (0, 0, 0), GRAFITE, ch=0.010)
        with k.em((0, 0.01, 0.028)):
            tela(k, 0.26, 0.17, AMBAR, linhas=3)
    mangueira(k, [(-0.42, 0.62, -0.10), (-0.24, 0.66, -0.14), (-0.10, 0.56, -0.05)], 0.020)
    # Grade dos faróis dobrados.
    for x in (0.20, 0.52, 0.84, 1.10):
        k.caixa((0.028, 0.62, 0.50), (x - 0.02, 0.78, -0.02), TITANIO, ch=0.006) if x in (0.20, 1.10) else None
    k.tubo([(0.18, 1.08, -0.26), (1.08, 1.08, -0.26)], 0.020, TITANIO, 8)
    k.tubo([(0.18, 0.80, 0.23), (1.08, 0.80, 0.23)], 0.014, AMARELO, 8)
    for i in range(3):
        x = 0.33 + 0.30 * i
        with k.parte(f"pack{i}", (x, 0.48, -0.02)), k.em((x, 0.48, -0.02)):
            k.torno([(0.10, 0.0), (0.130, 0.03), (0.130, 0.16), (0.115, 0.19), (0.115, 0.62), (0.130, 0.65), (0.130, 0.76), (0.09, 0.82), (0, 0.82)], lados=18, mat=BRANCO, ch=0.006)
            k.torno([(0.118, 0.26), (0.122, 0.27), (0.122, 0.34), (0.118, 0.35)], lados=18, mat=GRAFITE, ch=0)
            k.torno([(0.070, 0.815), (0.062, 0.90), (0.030, 0.95), (0, 0.955)], lados=14, mat=VERDE_LUZ, ch=0, liso=60)
            with k.em((0, 0.48, 0.118)):
                k.caixa((0.09, 0.15, 0.012), (0, 0, 0), AMARELO, ch=0.003)


# --- a pedra do farol ---------------------------------------------------------------------------------

def petala(k, altura, largura, grossura, inclina, vinco=0.55, nervura=LUME, parte="seams"):
    """Lâmina de pedra em forma de pétala, de pé: côncava para trás (-Z), com a nervura acesa na face da frente. Nasce em
    y = -0,9 e tomba `inclina` metros para fora (+Z) no alto."""
    n = 9 if k.nivel == 0 else 5

    def meia(t):                                            # largura ao longo da altura: cresce, segura e fecha em ponta
        return largura / 2 * (0.62 + 0.38 * math.sin(math.pi * min(t / 0.62, 1.0) * 0.5)) * (1.0 if t < 0.62 else math.cos((t - 0.62) / 0.38 * math.pi / 2 * 0.93))

    def eixo(t):
        return np.array([0.0, -0.9 + (altura + 0.9) * t, inclina * max(0.0, (t - 0.12)) ** 1.6])
    P, N = [], []

    def tri(a, b, c, fora):
        g = np.cross(b - a, c - a)
        if np.linalg.norm(g) < 1e-9:
            return
        g /= np.linalg.norm(g)
        P.extend((a, b, c))
        N.extend([g if g @ fora > 0 else -g] * 3)

    def secao(t):
        """Seis cantos: a quina da frente, as duas pontas, e as costas com a mesma dobra."""
        w, c = meia(t), eixo(t)
        g = grossura * (1.0 - 0.45 * t)
        f = vinco * w * 0.42
        return [c + np.array([0, 0, f + g * 0.5]), c + np.array([w * 0.62, 0, f * 0.45 + g * 0.5]), c + np.array([w, 0, -f * 0.7]),
                c + np.array([w * 0.55, 0, f * 0.2 - g * 0.5]), c + np.array([0, 0, f * 0.55 - g * 0.5]), c + np.array([-w * 0.55, 0, f * 0.2 - g * 0.5]),
                c + np.array([-w, 0, -f * 0.7]), c + np.array([-w * 0.62, 0, f * 0.45 + g * 0.5])]
    aneis = [secao(t) for t in np.linspace(0, 1, n)]
    for A, B in zip(aneis[:-1], aneis[1:]):
        meio = sum(A) / 8
        for i in range(8):
            j = (i + 1) % 8
            fora = (A[i] + A[j]) / 2 - meio
            tri(A[i], A[j], B[j], fora)
            tri(A[i], B[j], B[i], fora)
    topo = sum(aneis[-1]) / 8
    for i in range(8):
        tri(topo, aneis[-1][i], aneis[-1][(i + 1) % 8], np.array([0, 1.0, 0]))
    k.add(P, N, np.arange(len(P)).reshape(-1, 3), BASALTO)
    # Nervura: um cordão de luz na quina da frente, dentro de um friso de bronze.
    ts = np.linspace(0.24, 0.93, 8 if k.nivel == 0 else 5)
    frente = [secao(t)[0] for t in ts]
    k.tubo([p + np.array([0, 0, 0.005]) for p in frente], 0.030 * altura / 2.6 + 0.012, BRONZE, 6, curva=0)
    with k.parte(parte):
        k.tubo([p + np.array([0, 0, 0.034 + 0.012 * altura]) for p in frente], 0.014 * altura / 2.6 + 0.006, nervura, 5, curva=0)


@modelo("beacon_base", (4200, 1700), 0.18, POEIRA, alcance=1.0)
def pedra_do_farol(k):
    """Sapata sextavada de 3 m com três pétalas em volta e o símbolo do farol (`sym0..2`) no piso e nas pétalas. `seams`
    acende quando o farol liga."""
    prisma(k, [(-0.90, 1.62, 0), (0.05, 1.58, 0), (0.11, 1.50, 0)], 6, BASALTO)
    prisma(k, [(0.10, 1.22, 0), (0.15, 1.20, 0), (0.19, 1.14, 0)], 6, LAVRADO)
    prisma(k, [(0.185, 0.72, 0), (0.194, 0.70, 0)], 6, FUNDO)
    with k.parte("seams"):
        prisma(k, [(0.125, 1.36, 0), (0.128, 1.30, 0)], 6, LUME, 0, False)
    for i in range(3):
        with k.em(giro=("y", 120 * i)):
            with k.em((0, 0, -1.92), ("y", 180)):           # atrás e dos lados: a frente (+Z) fica livre para quem monta
                petala(k, 2.7, 1.25, 0.42, 0.75)
                with k.em((0, 1.02, 0.52), ("x", 14)):
                    k.torno([(0.33, -0.10), (0.33, 0.04), (0.27, 0.06), (0.26, 0.02), (0, 0.02)], eixo="z", lados=18, mat=BRONZE, ch=0.008)
                    for q in range(3):
                        with k.parte(f"sym{q}"):
                            simbolo(k, q, 0.20, z=0.030)
    for i, (x, z, t) in enumerate(((1.55, 1.05, 0.20), (-1.75, 0.80, 0.26), (0.55, 1.95, 0.14), (-0.9, -2.6, 0.24))):
        rocha(k, (t * 1.2, t * 0.8, t), (x, 0.02, z), 160 + i)


# --- abrigo da arena ----------------------------------------------------------------------------------

@modelo("seeder_petal", (1500, 600), 0.30, POEIRA, alcance=1.6)
def petala_da_arena(k):
    """4,6 m de altura por 3,6 m: tapa o raio do Guardião. A face côncava (+Z) olha para quem se esconde."""
    with k.em(giro=("y", 180)):
        petala(k, 4.6, 3.6, 0.95, -0.55)
    prisma(k, [(-0.90, 1.50, 0), (0.10, 1.44, 0), (0.22, 1.24, 0)], 6, LAVRADO)
    for i, (x, z, t) in enumerate(((1.55, 0.75, 0.34), (-1.45, -0.85, 0.42), (0.75, -1.45, 0.26))):
        rocha(k, (t * 1.2, t * 0.8, t), (x, 0.03, z), 190 + i)


# --- entrada da Sementeira ----------------------------------------------------------------------------

def cotiledone(k, base, joelho, alto_, ponta, grosso, fino_, mat=BASALTO):
    """Chifre de pedra que nasce no chão, abre para fora e fecha sobre a porta, como a folha de uma semente brotando."""
    p = [np.asarray(q, float) for q in (base, joelho, alto_, ponta)]
    n = 13 if k.nivel == 0 else 8
    pontos = []
    for t in np.linspace(0, 1, n):                          # curva de Bézier cúbica
        s = 1 - t
        pontos.append(s ** 3 * p[0] + 3 * s * s * t * p[1] + 3 * s * t * t * p[2] + t ** 3 * p[3])
    lados = 6
    P, N = [], []

    def tri(a, b, c, fora):
        g = np.cross(b - a, c - a)
        if np.linalg.norm(g) < 1e-9:
            return
        g /= np.linalg.norm(g)
        P.extend((a, b, c))
        N.extend([g if g @ fora > 0 else -g] * 3)
    aneis = []
    for i, c in enumerate(pontos):
        t = i / (n - 1)
        d = pontos[min(i + 1, n - 1)] - pontos[max(i - 1, 0)]
        d /= np.linalg.norm(d)
        u = np.array([0.0, 0.0, 1.0])
        v = np.cross(d, u)
        v /= np.linalg.norm(v)
        r = grosso + (fino_ - grosso) * t ** 0.85
        # Seção de folha: quina para fora e para dentro, faces largas para a frente e para trás.
        cantos = [(1.15, 0.0), (0.42, 0.62), (-0.55, 0.52), (-1.0, 0.0), (-0.55, -0.52), (0.42, -0.62)]
        aneis.append([c + v * (x * r) + u * (y * r) for x, y in cantos])
    for A, B in zip(aneis[:-1], aneis[1:]):
        meio = sum(A) / lados
        for i in range(lados):
            j = (i + 1) % lados
            fora = (A[i] + A[j]) / 2 - meio
            tri(A[i], A[j], B[j], fora)
            tri(A[i], B[j], B[i], fora)
    k.add(P, N, np.arange(len(P)).reshape(-1, 3), mat)
    return aneis


@modelo("seeder_gate", (14000, 5600), 0.45, dict(base=0.14, baixo=0.62, altura=1.6, topo=0.40, fresta=0.40), alcance=3.2, fino=0.012)
def entrada(k):
    """A porta da usina: 24 m de altura por 27 de largura. Um maciço em degraus com a porta de duas folhas (`door_l`, `door_r`
    correm para os lados), os três símbolos dos faróis (`sym0..2`), o olho de aros que giram em Z (`ring0..2`) e quatro
    cotilédones que fecham sobre ele. `veins` é a seiva, que só corre com a usina ligada."""
    # Maciço: dois blocos que fecham para cima e a verga.
    for lado in k.espelhados():
        for y0, y1, x0a, x1a, x0b, x1b, z0, z1, mat in (
                (-1.6, 1.0, 3.10, 9.90, 3.10, 9.70, -8.6, 0.55, LAVRADO),
                (1.0, 5.4, 3.10, 9.20, 3.10, 8.35, -8.1, 0.0, BASALTO),
                (5.4, 9.2, 3.10, 8.10, 3.10, 7.10, -7.6, -0.35, BASALTO)):
            k.extrusao([(x0a, y0), (x1a, y0), (x1b, y1 - 0.12), (x0b, y1 - 0.12)], z0, z1, mat, ch=0.10)
        for y in (0.95, 5.34):                              # juntas de bronze entre os degraus
            k.caixa((5.9 if y < 2 else 4.9, 0.16, 0.25), (6.15 if y < 2 else 5.65, y, 0.0 if y < 2 else -0.16), BRONZE, ch=0.03)
        # Friso do batente.
        k.extrusao([(2.86, 0), (3.34, 0), (3.34, 7.9), (2.86, 7.5)], -0.30, 0.34, BRONZE, ch=0.04)
        # Painéis lavrados nos blocos.
        for y0, y1, x, z in ((1.7, 4.7, 5.9, 0.02), (6.0, 8.4, 5.5, -0.33)):
            m = (y0 + y1) / 2
            with k.em((x, m, z)):
                k.moldura(retangulo(2.9, y1 - y0, 0.12, 1), retangulo(2.5, y1 - y0 - 0.4, 0.10, 1), -0.05, 0.10, LAVRADO, ch=0.02)
                k.placa(retangulo(2.52, y1 - y0 - 0.38), 0.012, FUNDO)
                with k.parte("seams"):
                    traco(k, [(-0.9, -0.40 * (y1 - y0) + 0.4), (-0.9, 0.0), (0.0, 0.34 * (y1 - y0) - 0.1), (0.9, 0.0), (0.9, -0.40 * (y1 - y0) + 0.4)], 0.07, 0.03, LUME)
                with k.parte("veins"):
                    traco(k, [(0, -0.42 * (y1 - y0) + 0.3), (0, 0.28 * (y1 - y0) - 0.1)], 0.16, 0.034, SEIVA)
    k.extrusao([(-7.1, 9.1), (7.1, 9.1), (6.2, 11.2), (3.4, 12.6), (-3.4, 12.6), (-6.2, 11.2)], -7.0, -0.55, BASALTO, ch=0.12)
    k.extrusao([(-3.3, 7.5), (3.3, 7.5), (3.3, 9.2), (-3.3, 9.2)], -7.6, -0.10, BASALTO, ch=0.08)
    k.caixa((13.2, 0.30, 0.50), (0, 9.12, -0.42), BRONZE, ch=0.05)
    # O coração: a câmara rasa atrás da porta, com o piso, o teto e a parede do fundo raiada.
    k.caixa((6.3, 0.10, 6.6), (0, -0.01, -3.6), LAVRADO, ch=0.02)
    k.caixa((6.4, 9.2, 0.8), (0, 3.8, -7.6), FUNDO, ch=0.05)
    with k.em((0, 3.3, -7.18)):
        for i in range(12):
            a = math.radians(30 * i)
            c, s = math.cos(a), math.sin(a)
            with k.parte("veins"):
                traco(k, [(0.95 * c, 0.95 * s), (2.75 * c, 2.75 * s)], 0.10, 0.02, SEIVA)
            traco(k, [(1.0 * math.cos(a + 0.26), 1.0 * math.sin(a + 0.26)), (2.6 * math.cos(a + 0.26), 2.6 * math.sin(a + 0.26))], 0.07, 0.015, BRONZE)
        aro(k, 0.80, 0.14, 0.02, LUME, 30)
        aro(k, 2.90, 0.12, 0.02, BRONZE, 36)
    # Folhas da porta.
    for nome, lado in (("door_l", 1), ("door_r", -1)):
        with k.parte(nome):
            k.extrusao([(0.02 * lado, 0.0), (3.05 * lado, 0.0), (3.05 * lado, 7.55), (0.02 * lado, 7.55)], -1.15, -0.45, LAVRADO, ch=0.05)
            for y in (0.9, 6.7):
                k.caixa((2.8, 0.22, 0.12), (1.52 * lado, y, -0.42), BRONZE, ch=0.02)
            k.caixa((0.16, 7.4, 0.14), (0.12 * lado, 3.78, -0.42), BRONZE, ch=0.02)
    # Os três símbolos num triângulo sobre as folhas: um para cada farol. Ficam num disco que sobe com a folha esquerda.
    for q, (x, y) in enumerate(((0.0, 5.45), (-1.52, 2.75), (1.52, 2.75))):
        with k.parte("door_r" if x < 0 else "door_l"):
            with k.em((x if x else 0.0, y, -0.45)):
                k.torno([(0.98, -0.10), (0.98, 0.10), (0.84, 0.14), (0.80, 0.05), (0, 0.05)], eixo="z", lados=28, mat=BRONZE, ch=0.02)
                k.torno([(0.79, 0.052), (0, 0.054)], eixo="z", lados=24, mat=FUNDO, ch=0)
        with k.parte(f"sym{q}", (0, 0, 0), "door_r" if x < 0 else "door_l"):
            with k.em((x, y, -0.45)):
                simbolo(k, q, 0.66, z=0.075)
    # O olho.
    with k.em((0, 13.9, -2.6)):
        k.torno([(2.95, -1.2), (3.10, -0.6), (3.10, 0.6), (2.70, 0.95), (2.52, 0.70), (2.52, -1.2)], eixo="z", lados=40, mat=BASALTO, ch=0.06)
        for i, (r, l) in enumerate(((2.22, 0.34), (1.66, 0.30), (1.12, 0.26))):
            with k.parte(f"ring{i}", (0, 0, 0)):
                k.torno([(r - l / 2, 0.05), (r + l / 2, 0.05), (r + l / 2, 0.42), (r - l / 2, 0.42), (r - l / 2, 0.05)], eixo="z", lados=36, mat=BRONZE, ch=0.03)
                for g in range(3 + i):
                    a = math.radians(360 * g / (3 + i) + 90)
                    with k.em((r * math.cos(a), r * math.sin(a), 0.42), ("z", math.degrees(a))):
                        k.caixa((l * 1.25, 0.34, 0.16), (0, 0, 0.04), LAVRADO, ch=0.03)
                        k.placa(retangulo(l * 0.7, 0.13), 0.125, LUME)
        with k.parte("eye", (0, 0, 0)):
            k.torno([(0.82, 0.12), (0.62, 0.44), (0.30, 0.58), (0, 0.62)], eixo="z", lados=28, mat=SEIVA, ch=0, liso=60)
        k.torno([(2.5, -0.9), (0, -0.9)], eixo="z", lados=30, mat=FUNDO, ch=0)
    # Cotilédones: dois na frente, dois atrás, mais altos.
    for lado in k.espelhados():
        frente = cotiledone(k, (10.9, -1.5, 0.6), (15.6, 9.0, 0.4), (10.2, 19.0, -1.4), (2.1, 21.6, -2.2), 1.55, 0.26)
        cotiledone(k, (9.6, -1.5, -6.8), (13.4, 11.0, -7.0), (8.4, 22.4, -6.0), (0.55, 24.0, -4.6), 1.50, 0.22)
        cotiledone(k, (12.9, -1.3, 3.6), (15.9, 4.6, 3.9), (14.2, 9.6, 3.4), (11.3, 11.4, 2.6), 0.95, 0.12)
        linha = [(a[1] + a[2]) / 2 + np.array([0, 0, 0.03]) for a in frente[1:-1]]
        k.tubo(linha, 0.16, BRONZE, 6, curva=0)
        with k.parte("veins"):
            k.tubo([p + np.array([0, 0, 0.13]) for p in linha], 0.085, SEIVA, 5, curva=0)
        with k.parte("seams"):
            k.tubo([p + np.array([0, 0, 0.115]) for p in linha[::3] + linha[-1:]], 0.045, LUME, 4, curva=0)
        for x, z, t, s in ((9.2, 1.9, 0.85, 1), (12.4, -2.6, 1.05, 2), (7.3, 1.35, 0.50, 3), (14.6, 1.4, 0.70, 4), (11.2, 5.2, 0.55, 5)):
            rocha(k, (t * 1.25, t * 0.75, t), (x, 0.05, z), 230 + s + (10 if lado < 0 else 0))
