"""Astronauta do TERRAFORMA: traje de exploração com mochila a jato.

    python astronauta.py [--saida pasta] [--lod0 28000] [--lod1 6000]

Unidades em metros, Y para cima, personagem olhando para +Z; o lado esquerdo dele é +X. Tudo que
tem par é desenhado só em +X. Ver README.md.
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

import numpy as np

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))

from forja import glb, prioridade_baixa
from forja.esqueleto import Esqueleto, corrente, misturar
from forja.montagem import BORRACHA, EMISSIVO, METAL, PLASTICO, TECIDO, VIDRO, Modelo
from forja.sdf import (Eixo, Esfera, Plano, assentar, banda, base, caixa, chanfrar, cilindro, cone_arredondado,
                       contorno_cilindrico, curva, curva_fechada, dobras, elipsoide, extrusao, faixa, fbm, giro,
                       intersecao, loft, normal, placa, projetar, radial, sanfona, semiespaco, subtracao, uniao,
                       unitario, vec)

RAIZ = Path(__file__).resolve().parents[2]

BRANCO = (222, 219, 212)
PANO = (194, 189, 178)
PANO_ESCURO = (66, 68, 73)
GRAFITE = (40, 42, 46)
CINZA = (118, 121, 125)
LARANJA = (212, 82, 20)
AZUL = (30, 74, 132)
ACO = (182, 184, 187)
TITANIO = (118, 112, 106)
PRETO = (24, 24, 26)
VISOR = (176, 112, 40)
TELA = (16, 50, 58)
CIANO = (90, 215, 235)
AMBAR = (255, 170, 60)
LUZ = (255, 244, 220)

# --- articulações do lado esquerdo ------------------------------------------------------------------
OMBRO = vec(0.192, 1.418, -0.010)
COTOVELO = OMBRO + unitario((0.60, -0.80, 0.02)) * 0.282
PUNHO = COTOVELO + unitario((0.45, -0.855, 0.25)) * 0.250
D_MAO = unitario((0.38, -0.895, 0.235))
PALMA = (-0.90, -0.35, -0.16)
NOS = PUNHO + D_MAO * 0.098
QUADRIL = vec(0.096, 0.925, 0.0)
JOELHO = vec(0.107, 0.510, 0.012)
TORNOZELO = vec(0.113, 0.118, -0.022)
BOLA = vec(0.121, 0.042, 0.108)

BRACO, ANTE = Eixo(OMBRO, COTOVELO), Eixo(COTOVELO, PUNHO)
MAO = Eixo(PUNHO, NOS, PALMA)
COXA, CANELA = Eixo(QUADRIL, JOELHO), Eixo(JOELHO, TORNOZELO)

# --- pontos usados por mais de uma peça -------------------------------------------------------------
N_CAVA, P_CAVA = unitario((0.93, -0.36, 0.0)), vec(0.156, 1.398, -0.008)
N_LANTERNA = unitario((0.888, 0.353, 0.294))
LANTERNA = base((0, -0.06, 1), N_LANTERNA)
P_LANTERNA = vec(0.1232, 1.697, 0.050) + N_LANTERNA * 0.0085
P_BOCAL, D_BOCAL = vec(0.157, 1.068, -0.216), unitario((0.05, -1, -0.10))


def esqueleto() -> Esqueleto:
    e = Esqueleto()
    e.osso("root", None, (0, 0, 0), (0, 0.2, 0))
    e.osso("pelvis", "root", (0, 0.955, 0), (0, 1.045, 0))
    e.osso("spine", "pelvis", (0, 1.045, 0), (0, 1.19, 0))
    e.osso("chest", "spine", (0, 1.19, 0), (0, 1.49, 0))
    e.osso("neck", "chest", (0, 1.49, -0.004), (0, 1.55, -0.002))
    e.osso("head", "neck", (0, 1.55, -0.002), (0, 1.80, -0.002))
    e.osso("clavicle_l", "chest", (0.030, 1.445, 0.0), OMBRO)
    e.osso("upperarm_l", "clavicle_l", OMBRO, COTOVELO)
    e.osso("forearm_l", "upperarm_l", COTOVELO, PUNHO)
    e.osso("hand_l", "forearm_l", PUNHO, NOS, PALMA)
    e.osso("fingers_l", "hand_l", NOS, NOS + D_MAO * 0.085, PALMA)
    e.osso("thumb_l", "hand_l", MAO(0.030, -0.036, 0.010), MAO(0.090, -0.066, 0.034), MAO.R @ vec(0.75, 0, 0.66))
    e.osso("thigh_l", "pelvis", QUADRIL, JOELHO)
    e.osso("shin_l", "thigh_l", JOELHO, TORNOZELO)
    e.osso("foot_l", "shin_l", TORNOZELO, BOLA, (0, 1, 0))
    e.osso("toe_l", "foot_l", BOLA, BOLA + vec(0.008, 0, 0.09), (0, 1, 0))
    e.osso("backpack", "chest", (0, 1.28, -0.145), (0, 1.48, -0.145))

    e.encaixe("socket_headlamp_l", "head", P_LANTERNA + LANTERNA[:, 1] * 0.034, LANTERNA[:, 1])
    e.encaixe("socket_nozzle_l", "backpack", P_BOCAL + D_BOCAL * 0.113, D_BOCAL, (0, 0, 1), radius=0.045)
    e.espelhar()
    e.encaixe("socket_visor", "head", (0, 1.650, 0.155), (0, 0, 1))
    e.encaixe("socket_fuel_gauge", "backpack", (0, 1.300, -0.2655), (0, 0, -1), size=[0.030, 0.150])
    e.encaixe("socket_status_light", "backpack", (0, 1.4165, -0.2695), (0, 0, -1), radius=0.0095)
    mao = Eixo(PUNHO * [-1, 1, 1], NOS * [-1, 1, 1], vec(PALMA) * [-1, 1, 1])
    punho_fechado = mao(0.082, 0.004, 0.036)
    e.encaixe("socket_weapon_r", "hand_r", punho_fechado, mao.R[:, 1], mao.R[:, 0])
    e.encaixe("socket_tool_r", "hand_r", punho_fechado, mao.R[:, 1], mao.R[:, 0])
    return e


# --- desenho 2D -------------------------------------------------------------------------------------

def espelhado(pontos):
    """Contorno simétrico a partir da metade +X, de cima para baixo."""
    return list(pontos) + [(-x, y) for x, y in reversed(pontos) if x > 1e-9]


def circulo(x, y, r, n=14):
    a = np.arange(n) * 2 * np.pi / n
    return [(x + r * np.cos(t), y + r * np.sin(t)) for t in a]


def ret(x0, x1, y0, y1):
    return [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]


def frente(poligono, z=0.2):
    """Máscara de contorno visto de frente, só na metade dianteira."""
    return extrusao(poligono, abs(z) * 2, (0, 0, z))


# --- cabeça -----------------------------------------------------------------------------------------

C_CAPACETE = vec(0, 1.646, 0.0)
CAPACETE = uniao(elipsoide(C_CAPACETE, (0.141, 0.148, 0.156)),
                 loft([(-0.132, 0.094, 0.100, 0, -0.004, 2.1), (-0.100, 0.116, 0.130, 0, 0, 2.2),
                       (-0.050, 0.1335, 0.1495, 0, 0, 2.15), (0.0, 0.1408, 0.1558, 0, 0, 2.0),
                       (0.030, 0.137, 0.152)], origem=C_CAPACETE), k=0.010)


def cabeca(m: Modelo):
    forma = CAPACETE
    lado = [(0.078, 0.075), (0.146, 0.060), (0.188, 0.034), (0.204, 0.0), (0.194, -0.042), (0.152, -0.074), (0.085, -0.092)]
    contorno = [(0, 0.078)] + lado + [(0, -0.097)] + [(-u, v) for u, v in reversed(lado)]
    boca = contorno_cilindrico(curva_fechada(contorno, 44), 0.150, C_CAPACETE)

    c = m.casca("casco", 0.0024, "centro", "head", PLASTICO, BRANCO, peso=4.0, minimo=1500)
    c.peca(forma)
    c.corte(placa(forma, boca, 0.02, 0, 0.015), material=PLASTICO, cor=PRETO)
    crista = intersecao(faixa((0, 0, 0), (1, 0, 0), 0.026), intersecao(
        semiespaco((0, 1.72, 0.070), (0, -0.35, 1)), semiespaco((0, 1.590, 0), (0, -1, 0))))
    c.peca(placa(forma, crista, 0.0055, 0.003), cor=CINZA)
    c.pintar(intersecao(faixa((0, 0, 0), (1, 0, 0), 0.0085), semiespaco((0, 1.70, 0), (0, -1, 0))), cor=LARANJA)
    c.pintar(faixa((0, 1.646, -0.046), (0, 0.10, 1), 0.0014), cor=GRAFITE, pecas=(0,), fina=True)

    m.casca("moldura", 0.002, "centro", "head", PLASTICO, GRAFITE, peso=4.0, minimo=560).peca(
        placa(forma, banda(boca, 0.003, 0.0155), 0.0075, 0.0032, 0.012))
    m.casca("visor", 0.0026, "centro", "head", VIDRO, VISOR, peso=6.0, minimo=480, quina=60).peca(
        placa(forma, boca.inflado(0.002), -0.0025, 0, 0.012))

    o = vec(0.0, 1.640, -0.014)
    c = m.casca("orelha", 0.002, "lado", "head", PLASTICO, GRAFITE)
    c.disco(o + (0.120, 0, 0), o + (0.1500, 0, 0), 0.041, 22, 0.005)
    c.disco(o + (0.1490, 0, 0), o + (0.1535, 0, 0), 0.0315, 22, 0, furo=0.0245, cor=LARANJA)
    c.disco(o + (0.1490, 0, 0), o + (0.1565, 0, 0), 0.0145, 12, 0.002, material=METAL, cor=ACO)

    L, p = LANTERNA, P_LANTERNA
    c = m.casca("lanterna", 0.0016, "lado", "head", PLASTICO, GRAFITE)
    c.peca(caixa(p, (0.017, 0.034, 0.0115), rot=L, chanfro=0.0055))
    c.corte(caixa(p + L[:, 1] * 0.034, (0.0125, 0.005, 0.0072), rot=L), material=METAL, cor=ACO)
    c.peca(caixa(p + L[:, 1] * 0.0295, (0.0125, 0.0025, 0.0072), rot=L), material=EMISSIVO, cor=LUZ)


def pescoco(m: Modelo):
    m.casca("fole_pescoco", 0.002, "centro", corrente(m.esq, ["chest", "neck", "head"], [0.010, 0.010],
            centros=[(0, 1.508, 0), (0, 1.522, 0)]), BORRACHA, PRETO, esconder=None).sanfona(
        [(0, 1.490, -0.003), (0, 1.537, -0.003)], 0.092, 2, 0.006, 20)
    c = m.casca("anel_pescoco", 0.002, "centro", "chest", METAL, ACO)
    c.torno([(0.096, 1.476), (0.129, 1.476), (0.137, 1.484), (0.137, 1.498), (0.130, 1.507), (0.112, 1.514), (0.096, 1.514)],
            (0, 0, -0.004), lados=32)
    c.peca(radial(caixa((0, 1.491, 0.134), (0.013, 0.0075, 0.008), chanfro=0.0025), 8, centro=(0, 0, -0.004)), cor=TITANIO)
    m.casca("anel_capacete", 0.002, "centro", "head", PLASTICO, GRAFITE, quina=100).cos(
        CAPACETE, [(0, 1.50, -0.002), (0, 1.60, -0.002)], 0.0235, 0.0405, 0.006, 28)


# --- tronco -----------------------------------------------------------------------------------------

HUT = loft([(1.075, 0.140, 0.104, 0, 0.002, 2.4), (1.110, 0.152, 0.114, 0, 0.004, 2.6), (1.200, 0.171, 0.130, 0, 0.008, 2.7),
            (1.290, 0.185, 0.138, 0, 0.008, 2.7), (1.370, 0.183, 0.133, 0, 0.002, 2.6), (1.425, 0.163, 0.117, 0, -0.004, 2.4),
            (1.468, 0.134, 0.108, 0, -0.005, 2.1), (1.500, 0.116, 0.104, 0, -0.004, 2.0)], borda=0.006)
P_CONECTOR = projetar(HUT, np.array([[0.113], [1.214], [0.11]]), 12, 0.02)
N_CONECTOR = unitario(normal(HUT, P_CONECTOR, 3e-3)[:, 0] + (0.12, 0, 0))
P_CONECTOR = P_CONECTOR[:, 0]


def tronco(m: Modelo):
    c = m.casca("torso", 0.003, "centro", "chest", PLASTICO, BRANCO, minimo=1000)
    c.peca(HUT)
    peito = chanfrar(espelhado([(0.058, 1.460), (0.114, 1.424), (0.147, 1.362), (0.147, 1.304), (0.120, 1.274)]), 0.006)
    c.peca(placa(HUT, frente(peito), 0.0105, 0.005))
    c.peca(placa(HUT, frente(chanfrar(espelhado([(0.024, 1.470), (0.024, 1.300), (0.015, 1.256)]), 0.004)), 0.0155, 0.004), cor=CINZA)
    c.corte(cilindro(P_CAVA + N_CAVA * 0.004, P_CAVA + N_CAVA * 0.14, 0.092), cor=GRAFITE)
    # Lateral de tecido escuro, onde o braço raspa.
    c.pintar(intersecao(faixa((0, 1.20, -0.012), (0, 0, 1), 0.050), semiespaco((0, 1.335, 0), (0, 1, 0))), material=TECIDO,
             cor=PANO_ESCURO, pecas=(0,))
    c.pintar(faixa((0, 1.262, 0), (0, 1, 0), 0.0013), cor=GRAFITE, pecas=(0,), fina=True)
    c.pintar(frente(ret(0.052, 0.128, 1.288, 1.298)), cor=LARANJA, pecas=(1,))
    c.pintar(frente(ret(0.050, 0.110, 1.382, 1.398)), cor=PANO_ESCURO, pecas=(1,), lado=1)
    c.pintar(frente(circulo(0.080, 1.388, 0.0185)), cor=LARANJA, pecas=(1,), lado=-1)
    c.pintar(frente(circulo(0.080, 1.388, 0.0145)), cor=AZUL, pecas=(1,), lado=-1)
    m.casca("barra_torso", 0.003, "centro", "chest", PLASTICO, GRAFITE, quina=100).cos(
        HUT, [(0, 1.07, 0.003), (0, 1.2, 0.006)], 0.008, 0.030, 0.0065, 28)

    c = m.casca("ventre", 0.0028, "centro", "chest", PLASTICO, CINZA)
    c.peca(placa(HUT, frente(chanfrar(espelhado([(0.080, 1.246), (0.092, 1.186), (0.074, 1.108)]), 0.010)), 0.007, 0.003))

    # Conectores umbilicais: ar de um lado, água do outro.
    p, n = P_CONECTOR, N_CONECTOR
    c = m.casca("conector", 0.002, "lado", "chest", METAL, ACO)
    c.disco(p - n * 0.008, p + n * 0.013, 0.0225, 12, 0.003)
    c.disco(p + n * 0.012, p + n * 0.024, 0.0165, 12, 0.003, material=PLASTICO, cor=LARANJA)
    c.pintar(semiespaco((0, 9, 0), (0, 1, 0)), cor=AZUL, pecas=(1,), lado=-1)

    painel(m)
    corpo = loft([(0.975, 0.147, 0.109, 0, 0, 2.2), (1.020, 0.141, 0.105, 0, 0, 2.2), (1.060, 0.139, 0.104, 0, 0, 2.2),
                  (1.115, 0.144, 0.108, 0, 0.002, 2.3)], relevo=sanfona(0.985, 1.100, 5, 0.011), alcance_relevo=0.012)
    m.casca("cintura", 0.0026, "centro", corrente(m.esq, ["pelvis", "spine", "chest"], [0.028, 0.028], centros=[(0, 1.022, 0), (0, 1.072, 0)]),
            TECIDO, PANO_ESCURO, esconder=None).sanfona([(0, 0.985, 0), (0, 1.100, 0)], 0, 5, 0, 22, corpo=corpo)


def painel(m: Modelo):
    """Unidade de comando no peito: tela, botões giratórios e teclas, entre duas guardas."""
    R = giro((1, 0, 0), -15)
    p0 = vec(0, 1.186, 0.154)

    def q(x, y, z):
        return p0 + R @ vec(x, y, z)
    c = m.casca("painel", 0.0018, "unico", "chest", PLASTICO, GRAFITE, minimo=640)
    c.peca(caixa(p0, (0.068, 0.045, 0.025), rot=R, chanfro=0.007))
    c.corte(caixa(q(-0.018, 0.010, 0.026), (0.040, 0.023, 0.0045), rot=R), cor=PRETO)
    c.peca(caixa(q(-0.018, 0.010, 0.0205), (0.037, 0.020, 0.003), rot=R), material=EMISSIVO, cor=TELA)
    for y, w in ((0.0215, 0.030), (0.0135, 0.018), (0.0055, 0.034), (-0.0025, 0.014)):
        c.pintar(caixa(q(-0.052 + w / 2, y, 0.022), (w / 2, 0.0023, 0.005), rot=R), cor=CIANO, pecas=(1,), fina=True)
    c.pintar(caixa(q(0.004, 0.012, 0.022), (0.0085, 0.0085, 0.005), rot=R), cor=AMBAR, pecas=(1,), fina=True)
    for x in (-0.071, 0.071):
        c.peca(caixa(q(x, 0.0, 0.004), (0.0055, 0.050, 0.030), rot=R, chanfro=0.003), cor=CINZA)
    for y, cor in ((0.022, LARANJA), (0.002, ACO)):
        c.disco(q(0.046, y, 0.020), q(0.046, y, 0.034), 0.0085, 8, 0.0015, cor=cor)
    for x in (-0.046, -0.022, 0.002, 0.026):
        c.peca(caixa(q(x, -0.029, 0.025), (0.0092, 0.0058, 0.0045), rot=R, chanfro=0.0018), cor=CINZA)


# --- quadril e pernas -------------------------------------------------------------------------------

PELVE = loft([(0.835, 0.046, 0.066, 0, 0, 2.0), (0.870, 0.112, 0.104, 0, -0.004, 2.2), (0.915, 0.152, 0.121, 0, -0.008, 2.3),
              (0.955, 0.157, 0.120, 0, -0.005, 2.3), (0.995, 0.148, 0.111, 0, 0, 2.2), (1.020, 0.140, 0.104, 0, 0, 2.2)], borda=0.008)


def perna(relevo=None):
    return loft([(-0.045, 0.066, 0.084), (0.020, 0.086, 0.102, -0.003, 0, 2.1), (0.080, 0.090, 0.104, -0.005, 0, 2.1), (0.150, 0.086, 0.099, -0.004, 0, 2.1),
                 (0.220, 0.080, 0.092, -0.002, 0, 2.1), (0.290, 0.073, 0.081), (0.345, 0.069, 0.074)], COXA.a, COXA.R, borda=0.006, relevo=relevo)


def quadril(m: Modelo):
    # Pelve -> coxa na linha da virilha, que sobe para o osso do quadril.
    dobra = corrente(m.esq, ["pelvis", "thigh_l"], [0.055], normais=[unitario((0.50, -0.86, 0))], centros=[QUADRIL + vec(-0.004, -0.026, 0)])
    pele = misturar(lambda P: {"pelvis": np.ones(P.shape[1])}, dobra, lambda P: P[0] / 0.030)
    # Pregas que irradiam da virilha e se acumulam acima do joelho e no assento.
    vincos = dobras([(0.040, -0.50, 0.075, 0.015, 0.75, 0.0085), (0.075, -0.10, 0.060, 0.013, 0.80, 0.007), (0.115, 0.35, 0.045, 0.012, 0.70, 0.0055),
                     (0.060, 2.60, -0.05, 0.016, 0.80, 0.0075), (0.098, 3.00, -0.04, 0.014, 0.90, 0.006),
                     (0.262, 0.30, 0.035, 0.010, 1.00, 0.0055), (0.282, 2.80, -0.03, 0.010, 1.10, 0.0065), (0.296, -1.20, 0.02, 0.009, 0.9, 0.005)])
    c = m.casca("calca", 0.003, "centro", pele, TECIDO, PANO, eps=0.0015, quina=70, minimo=1500)
    c.peca(intersecao(PELVE, semiespaco((0, 0.990, 0), (0, 1, 0))))
    c.peca(intersecao(perna(vincos), COXA.fatia(-0.06, 0.317)), k=0.026)
    c.pintar(COXA.fatia(0.186, 0.224), cor=LARANJA)
    c.pintar(COXA.fatia(0.231, 0.237), cor=LARANJA)

    c = m.casca("cinto", 0.0022, "centro", "pelvis", TECIDO, GRAFITE, quina=100)
    c.cos(PELVE, [(0, 0.90, -0.004), (0, 1.02, -0.001)], 0.060, 0.098, 0.010, 28)
    c.peca(caixa((0, 0.979, 0.124), (0.032, 0.023, 0.009), chanfro=0.005), material=METAL, cor=ACO)
    c.peca(caixa((0, 0.979, 0.132), (0.018, 0.012, 0.004), chanfro=0.002), material=METAL, cor=TITANIO)
    # A bolsa da frente vai com meia flexão da coxa: presa só à pelve, a perna dobrada a atravessaria.
    meio_termo = misturar(lambda P: {"pelvis": np.ones(P.shape[1])}, lambda P: {"thigh_l": np.ones(P.shape[1])}, lambda P: np.full(P.shape[1], 0.5))
    bolsa(m, "bolsa_frente", "lado", meio_termo, (0.102, 0.948, 0.113), (0.034, 0.041, 0.021), giro((0, 1, 0), 28))
    bolsa(m, "bolsa_lado", "lado", "pelvis", (0.170, 0.944, -0.004), (0.038, 0.045, 0.021), giro((0, 1, 0), 90))

    # Porta-ferramentas só na coxa direita.
    esp = np.array([-1.0, 1.0, 1.0])
    eixo_d = Eixo(COXA.a * esp, COXA.b * esp)
    cima = -eixo_d.R[:, 1]
    p = COXA(0.120) * esp + vec(-0.103, 0, 0.004)
    bolsa(m, "coldre", "unico", "thigh_r", p, (0.040, 0.058, 0.017), base(cima, (-1, 0, 0)), tampa=0.36)
    c = m.casca("cinta_coxa", 0.002, "unico", "thigh_r", TECIDO, GRAFITE, quina=100)
    for t in (0.090, 0.140):
        c.cos(perna(vincos).espelhado(), eixo_d, t, t + 0.019, 0.0070, 18, divisoes=(t + 0.0095,))


def bolsa(m, nome, modo, osso, centro, meia, rot, cor=PANO_ESCURO, tampa=0.52):
    """Bolsa estruturada: corpo, aba que sobra dos lados e fecho."""
    c, h = vec(centro), vec(meia)
    k = m.casca(nome, 0.002, modo, osso, TECIDO, cor, minimo=160 if modo == "unico" else 320)
    k.peca(caixa(c, h, rot=rot, chanfro=0.006))
    ha = h[1] * tampa
    k.peca(caixa(c + rot @ vec(0, h[1] - ha + 0.003, 0.003), (h[0] + 0.003, ha, h[2] + 0.003), rot=rot, chanfro=0.004), cor=GRAFITE)
    k.peca(caixa(c + rot @ vec(0, h[1] - 2 * ha + 0.004, h[2] + 0.006), (0.009, 0.012, 0.004), rot=rot, chanfro=0.002), material=METAL, cor=ACO)


def pernas(m: Modelo):
    e = m.esq
    linha = curva([COXA(0.312), COXA(0.360), JOELHO, CANELA(0.050), CANELA(0.098)], 20)
    m.casca("joelho", 0.0026, "lado", corrente(e, ["thigh_l", "shin_l"], [0.060]), TECIDO, PANO_ESCURO, esconder=None, eps=0.001).sanfona(
        linha, np.linspace(0.0660, 0.0625, 20), 6, 0.0110, 14)
    m.casca("cos_coxa", 0.002, "lado", "thigh_l", PLASTICO, CINZA, quina=100).cos(perna(), COXA, 0.304, 0.324, 0.0085, 14, fundo=0.012)

    P = JOELHO + vec(0, -0.004, 0.012)
    molde = elipsoide(P, (0.066, 0.092, 0.072))
    escudo = chanfrar([(-0.040, 0.062), (0.040, 0.062), (0.057, 0.018), (0.046, -0.048), (0.024, -0.078), (-0.024, -0.078), (-0.046, -0.048), (-0.057, 0.018)], 0.006)
    inserto = chanfrar([(-0.024, 0.040), (0.024, 0.040), (0.036, 0.012), (0.022, -0.050), (-0.022, -0.050), (-0.036, 0.012)], 0.005)
    c = m.casca("joelheira", 0.002, "lado", "shin_l", PLASTICO, GRAFITE, esconder=None)
    c.chapa(molde, escudo, 0.0085, Plano(P), chanfro=0.005, aba=0.016)
    c.chapa(molde, inserto, 0.0145, Plano(P), de=0.0070, chanfro=0.004, cor=CINZA)

    est = [(0.060, 0.0620, 0.068, 0, -0.003), (0.125, 0.0650, 0.077, 0, -0.011, 2.1), (0.185, 0.0610, 0.073, 0, -0.011, 2.1), (0.245, 0.0555, 0.063, 0, -0.005, 2.1), (0.300, 0.0540, 0.059)]
    vincos = dobras([(0.116, 2.6, 0.04, 0.012, 1.0, 0.0055), (0.200, 3.0, 0.03, 0.011, 1.2, 0.006), (0.220, -1.6, -0.03, 0.010, 1.1, 0.0065), (0.234, 1.7, 0.025, 0.010, 1.1, 0.006)])
    c = m.casca("canela", 0.003, "lado", "shin_l", TECIDO, PANO, eps=0.0015, quina=70, esconder=0.008, minimo=600)
    c.peca(intersecao(loft(est, CANELA.a, CANELA.R, relevo=vincos), CANELA.fatia(0.093, 0.262)))
    liso = loft(est, CANELA.a, CANELA.R)
    m.casca("cos_canela", 0.002, "lado", "shin_l", PLASTICO, CINZA, quina=100).cos(liso, CANELA, 0.084, 0.104, 0.0085, 14, fundo=0.012)
    c = m.casca("caneleira", 0.002, "lado", "shin_l", PLASTICO, BRANCO)
    c.chapa(liso, chanfrar([(-0.038, 0.108), (0.038, 0.108), (0.046, 0.150), (0.034, 0.240), (-0.034, 0.240), (-0.046, 0.150)], 0.008), 0.0115,
            CANELA.plano(), chanfro=0.005)
    c.chapa(liso, chanfrar([(-0.013, 0.120), (0.013, 0.120), (0.010, 0.229), (-0.010, 0.229)], 0.004), 0.0155, CANELA.plano(), de=0.0095, passo=0.030,
            cor=CINZA)
    c.pintar(CANELA.fatia(0.204, 0.216), cor=LARANJA)

    c = m.casca("gola_bota", 0.002, "lado", "shin_l", PLASTICO, CINZA, quina=100)
    c.cos(liso, CANELA, 0.246, 0.274, 0.0095, 14, fundo=0.012, divisoes=(0.255, 0.264))
    c.pintar(CANELA.fatia(0.255, 0.264), cor=LARANJA)


def botas(m: Modelo):
    e = m.esq
    giro_pe = giro((0, 1, 0), 5)
    centro = vec(0.117, 0, 0.050)

    def pe(x, y, z):
        return centro + giro_pe @ vec(x, y, z)

    linha = curva([CANELA(0.262), CANELA(0.320), TORNOZELO + vec(0, 0.028, 0.002)], 14)
    m.casca("tornozelo", 0.0024, "lado", corrente(e, ["shin_l", "foot_l"], [0.032], normais=[(0, -1, 0)], centros=[TORNOZELO + vec(0, 0.052, 0)]),
            TECIDO, PANO_ESCURO, esconder=None, eps=0.001).sanfona(linha, np.linspace(0.0570, 0.0550, 14), 3, 0.0090, 14)

    sola = curva_fechada([(-0.044, -0.132), (0.0, -0.146), (0.044, -0.132), (0.051, -0.085), (0.047, -0.020), (0.057, 0.050), (0.060, 0.102),
                          (0.043, 0.152), (0.004, 0.170), (-0.036, 0.160), (-0.057, 0.116), (-0.056, 0.050), (-0.044, -0.020), (-0.049, -0.085)], 32)
    deitado = giro_pe @ np.array([[1.0, 0, 0], [0, 0, 1.0], [0, -1.0, 0]])
    pele_pe = corrente(e, ["foot_l", "toe_l"], [0.024], normais=[(0, 0, 1)], centros=[BOLA])
    dentes = np.where(np.arange(32) % 4 < 2, 0.0, -0.0075)
    c = m.casca("sola", 0.002, "lado", pele_pe, BORRACHA, GRAFITE)
    c.camadas([(x, -z) for x, z in sola], [(0.0, dentes - 0.002), (0.0145, dentes), (0.0165, 0.0005), (0.034, 0.002)],
              pe(0, 0, 0), deitado, tampas=(True, False))

    # O loft corre do calcanhar para o bico: Y local = frente do pé, Z local = cima.
    R = giro_pe @ np.array([[-1.0, 0, 0], [0, 0, 1.0], [0, 1.0, 0]])

    def cano(topo):
        return loft([(-0.062, 0.050, 0.056), (0.0, 0.0560, 0.0590), (topo, 0.0580, 0.0595)], TORNOZELO + vec(0, 0, 0.002), borda=0.006)
    corpo = uniao(
        loft([(-0.136, 0.024, 0.028, 0, 0.070), (-0.120, 0.041, 0.044, 0, 0.077, 2.2), (-0.078, 0.0485, 0.056, 0, 0.084, 2.5), (-0.022, 0.0480, 0.056, 0, 0.084, 2.5),
              (0.030, 0.0500, 0.046, 0, 0.076, 2.6), (0.078, 0.0540, 0.036, 0, 0.067, 2.7), (0.122, 0.0530, 0.032, 0, 0.063, 2.6), (0.150, 0.042, 0.026, 0, 0.058, 2.4), (0.166, 0.024, 0.016, 0, 0.051)],
             pe(0, 0, 0), R, borda=0.010), cano(0.046), k=0.022)
    c = m.casca("bota", 0.0026, "lado", pele_pe, PLASTICO, CINZA, eps=0.001, peso=1.2, minimo=1200)
    c.peca(corpo)
    c.peca(placa(corpo, semiespaco(pe(0, 0.036, 0.100), giro_pe @ vec(0, 0.45, -1)), 0.0055, 0.0035), material=BORRACHA, cor=GRAFITE)
    c.peca(placa(corpo, intersecao(semiespaco(pe(0, 0, -0.084), giro_pe @ vec(0, 0.15, 1)), semiespaco((0, 0.108, 0), (0, 1, 0))), 0.0055, 0.0035), material=BORRACHA, cor=GRAFITE)
    fivela = intersecao(faixa(pe(0, 0.110, 0.018), giro_pe @ vec(0, 0.55, 1), 0.0135), faixa((0, 0.093, 0), (0, 1, 0), 0.057))
    c.peca(placa(corpo, fivela, 0.0055, 0.0025), material=TECIDO, cor=LARANJA)
    m.casca("gola_pe", 0.002, "lado", "foot_l", PLASTICO, GRAFITE, quina=100).cos(
        cano(0.080), Eixo(TORNOZELO + vec(0, -0.010, 0.002), TORNOZELO + vec(0, 0.060, 0.002)), 0.040, 0.058, 0.0070, 14, fundo=0.012)


# --- braços -------------------------------------------------------------------------------------------

def bracos(m: Modelo):
    e = m.esq
    m.casca("ombro_anel", 0.002, "lado", "clavicle_l", METAL, ACO).torno(
        [(0.064, 0), (0.084, 0), (0.084, 0.016), (0.079, 0.021), (0.064, 0.021)], P_CAVA, N_CAVA, 20)
    linha = curva([P_CAVA + N_CAVA * 0.008, P_CAVA + N_CAVA * 0.045, BRACO(0.092)], 16)
    m.casca("fole_ombro", 0.0026, "lado", corrente(e, ["clavicle_l", "upperarm_l"], [0.045], normais=[unitario((0.85, -0.52, 0))], centros=[OMBRO + vec(0.010, -0.012, 0)]),
            TECIDO, PANO_ESCURO, esconder=None, eps=0.001).sanfona(linha, np.linspace(0.0720, 0.0630, 16), 3, 0.0100, 14)

    est = [(0.050, 0.0620, 0.0650), (0.130, 0.0610, 0.0640), (0.180, 0.0570, 0.0600), (0.255, 0.0520, 0.0540)]
    vincos = dobras([(0.108, 1.9, 0.045, 0.011, 1.0, 0.0055), (0.122, -1.0, -0.040, 0.011, 1.0, 0.005), (0.194, 0.2, 0.030, 0.009, 1.2, 0.0055), (0.204, 2.9, -0.02, 0.009, 1.1, 0.005)])
    c = m.casca("braco", 0.0028, "lado", "upperarm_l", TECIDO, PANO, eps=0.0015, quina=70, esconder=0.008, minimo=500)
    c.peca(intersecao(loft(est, BRACO.a, BRACO.R, relevo=vincos), BRACO.fatia(0.084, 0.218)))
    c.pintar(BRACO.fatia(0.140, 0.172), cor=LARANJA)
    c.pintar(BRACO.fatia(0.178, 0.183), cor=LARANJA)
    liso = loft(est, BRACO.a, BRACO.R)
    m.casca("cos_braco", 0.002, "lado", "upperarm_l", PLASTICO, CINZA, quina=100).cos(liso, BRACO, 0.076, 0.093, 0.0085, 12, fundo=0.012).cos(
        liso, BRACO, 0.210, 0.226, 0.0075, 12, fundo=0.012)

    # Ombreira: casco que abraça o ombro por cima e por fora, com um painel em relevo. Contornos em arco.
    molde = elipsoide(OMBRO + vec(0.004, -0.002, 0), (0.080, 0.084, 0.084), BRACO.R)
    ombro = Esfera(OMBRO + vec(0.004, -0.002, 0), 0.084, BRACO.virado(-90))
    c = m.casca("ombreira", 0.002, "lado", misturar(lambda P: {"clavicle_l": np.ones(P.shape[1])}, lambda P: {"upperarm_l": np.ones(P.shape[1])},
                lambda P: 0.35 + 5.0 * (BRACO.R[:, 1] @ (P - OMBRO[:, None]))), PLASTICO, BRANCO, esconder=None)
    c.chapa(molde, chanfrar([(-0.058, -0.074), (0.058, -0.074), (0.084, -0.018), (0.074, 0.046), (0.042, 0.086), (-0.042, 0.086), (-0.074, 0.046), (-0.084, -0.018)], 0.010),
            0.007, ombro, chanfro=0.0045, passo=0.017, aba=0.014)
    c.chapa(molde, chanfrar([(-0.040, -0.046), (0.040, -0.046), (0.058, -0.008), (0.048, 0.038), (0.026, 0.062), (-0.026, 0.062), (-0.048, 0.038), (-0.058, -0.008)], 0.008),
            0.0125, ombro, de=0.0055, chanfro=0.004, passo=0.017)
    c.pintar(ombro.mascara(ret(-0.09, 0.09, 0.028, 0.038)), cor=LARANJA, pecas=(1,))

    linha = curva([BRACO(0.216), BRACO(0.252), COTOVELO, ANTE(0.034), ANTE(0.074)], 18)
    m.casca("cotovelo", 0.0024, "lado", corrente(e, ["upperarm_l", "forearm_l"], [0.045]), TECIDO, PANO_ESCURO, esconder=None, eps=0.001).sanfona(
        linha, np.linspace(0.0510, 0.0490, 18), 5, 0.0090, 12)
    c = m.casca("cotoveleira", 0.002, "lado", "forearm_l", PLASTICO, GRAFITE, esconder=None)
    molde = elipsoide(COTOVELO, (0.051, 0.062, 0.051), ANTE.R)
    c.chapa(molde, chanfrar([(-0.030, -0.036), (0.030, -0.036), (0.036, 0.004), (0.022, 0.050), (-0.022, 0.050), (-0.036, 0.004)], 0.006), 0.011,
            Plano(COTOVELO, ANTE.virado(180)), chanfro=0.005, aba=0.010)

    est = [(0.040, 0.0495, 0.0495), (0.100, 0.0505, 0.0515), (0.160, 0.0465, 0.0475), (0.225, 0.0425, 0.0430)]
    vincos = dobras([(0.094, 2.2, 0.03, 0.010, 1.1, 0.005), (0.150, -0.4, 0.035, 0.010, 1.0, 0.0045), (0.180, 2.4, -0.03, 0.009, 1.2, 0.005)])
    c = m.casca("antebraco", 0.0028, "lado", "forearm_l", TECIDO, PANO, eps=0.0015, quina=70, esconder=0.008, minimo=360)
    c.peca(intersecao(loft(est, ANTE.a, ANTE.R, relevo=vincos), ANTE.fatia(0.070, 0.212)))
    liso = loft(est, ANTE.a, ANTE.R)
    m.casca("cos_antebraco", 0.002, "lado", "forearm_l", PLASTICO, CINZA, quina=100).cos(liso, ANTE, 0.062, 0.078, 0.0070, 12, fundo=0.012)
    c = m.casca("bracadeira", 0.002, "lado", "forearm_l", PLASTICO, BRANCO)
    c.chapa(liso, chanfrar([(-0.028, 0.086), (0.028, 0.086), (0.036, 0.112), (0.028, 0.192), (-0.028, 0.192), (-0.036, 0.112)], 0.006), 0.0105,
            ANTE.plano(-90), chanfro=0.0045)
    c.pintar(ANTE.fatia(0.172, 0.182), cor=LARANJA)

    c = m.casca("anel_punho", 0.0018, "lado", "forearm_l", METAL, ACO)
    c.torno([(0.036, 0), (0.0525, 0), (0.0525, 0.008), (0.0525, 0.016), (0.0525, 0.022), (0.0505, 0.025), (0.036, 0.025)], ANTE(0.202), ANTE.R[:, 1], 14)
    c.pintar(ANTE.fatia(0.210, 0.218), cor=LARANJA, material=PLASTICO)

    # Computador de pulso: só no braço esquerdo.
    R = ANTE.virado(-60)
    p = ANTE(0.136) + R[:, 2] * 0.058
    c = m.casca("pulso", 0.0016, "unico", "forearm_l", PLASTICO, GRAFITE)
    c.peca(caixa(p, (0.030, 0.040, 0.012), rot=R, chanfro=0.005))
    c.peca(caixa(p + R[:, 2] * 0.0110, (0.0225, 0.031, 0.0022), rot=R), material=EMISSIVO, cor=TELA)
    for i, w in enumerate((0.032, 0.020, 0.028)):
        c.pintar(caixa(p + R @ vec(-0.017 + w / 2, 0.018 - 0.013 * i, 0.013), (w / 2, 0.0030, 0.004), rot=R), cor=CIANO, pecas=(1,), fina=True)


def maos(m: Modelo):
    e = m.esq
    punho = loft([(-0.060, 0.0440, 0.0430), (-0.010, 0.0435, 0.0390), (0.014, 0.0430, 0.0320), (0.036, 0.0450, 0.0260)], MAO.a, MAO.R,
                 relevo=sanfona(-0.036, 0.026, 3, 0.0075), alcance_relevo=0.008)
    m.casca("punho", 0.0018, "lado", corrente(e, ["forearm_l", "hand_l"], [0.022], centros=[MAO(-0.004)]), TECIDO, PANO_ESCURO, eps=0.001, esconder=None).sanfona(
        Eixo(MAO(-0.036), MAO(0.026), PALMA), 0, 3, 0, 12, corpo=punho)

    palma = loft([(0.006, 0.037, 0.0205, 0, 0.002, 2.4), (0.030, 0.0435, 0.0220, 0, 0.004, 2.6), (0.070, 0.0480, 0.0205, 0.001, 0.002, 2.8), (0.104, 0.0465, 0.0150, 0.001, 0.0, 2.8)],
                 MAO.a, MAO.R, borda=0.010)
    c = m.casca("palma", 0.0018, "lado", corrente(e, ["hand_l", "fingers_l"], [0.012]), TECIDO, PANO, eps=0.0012, quina=60, minimo=800)
    c.peca(palma)
    c.peca(cone_arredondado(MAO(0.022, -0.024, 0.010), MAO(0.052, -0.042, 0.020), 0.019, 0.0155), k=0.014,
           osso=corrente(e, ["hand_l", "thumb_l"], [0.014], normais=[MAO.R @ vec(-0.6, 0.75, 0.3)], centros=[MAO(0.036, -0.034, 0.012)]))
    c.pintar(semiespaco(MAO(0, 0, 0.012), -MAO.R[:, 2]), material=BORRACHA, cor=GRAFITE)
    c.peca(placa(palma, MAO.janela(chanfrar([(-0.037, 0.044), (0.035, 0.044), (0.040, 0.094), (-0.040, 0.094)], 0.007), 180), 0.0070, 0.0035), material=PLASTICO, cor=GRAFITE)
    c.peca(placa(palma, MAO.janela(chanfrar([(-0.040, 0.080), (0.038, 0.080), (0.040, 0.092), (-0.042, 0.092)], 0.003), 180), 0.0115, 0.0030), material=PLASTICO, cor=CINZA)

    # (posição transversal, começo, falanges, curvatura de cada junta, abertura)
    dados = [(-0.0360, 0.094, (0.036, 0.024, 0.021), (8, 24, 20), -4.0), (-0.0118, 0.099, (0.040, 0.027, 0.022), (10, 28, 22), -1.0),
             (0.0125, 0.096, (0.037, 0.025, 0.021), (13, 31, 24), 2.0), (0.0355, 0.088, (0.029, 0.020, 0.019), (16, 33, 26), 5.5)]
    c = m.casca("dedos", 0.0014, "lado", corrente(e, ["hand_l", "fingers_l"], [0.012]), TECIDO, PANO, esconder=None, eps=0.0008, quina=60)
    for i, (x, t, falanges, curl, abre) in enumerate(dados):
        ang, pts = 0.0, [vec(x, t - 0.016, -0.001)]
        for comp, dobra in zip((falanges[0] + 0.016, *falanges[1:]), curl):
            ang += dobra
            pts.append(pts[-1] + giro((0, 0, 1), -abre) @ giro((1, 0, 0), ang) @ vec(0, comp, 0))
        dedo(c, [MAO(p[1], p[0], p[2]) for p in pts], 0.0113 if i < 3 else 0.0100, PALMA, 0.013)

    c = m.casca("polegar", 0.0014, "lado", "thumb_l", TECIDO, PANO, esconder=None, eps=0.0008, quina=60)
    dedo(c, [MAO(0.046, -0.039, 0.018), MAO(0.078, -0.058, 0.029), MAO(0.103, -0.064, 0.041)], 0.0142, MAO.R @ vec(0.75, 0, 0.66), 0.016)


def dedo(c, pts, r, palma, ponteira):
    """Dedo de luva: falanges que afinam, junta saliente, ponteira de borracha."""
    raios = [r * 0.93 ** i for i in range(len(pts))]
    partes = [cone_arredondado(a, b, ra, rb) for a, b, ra, rb in zip(pts, pts[1:], raios, raios[1:])]
    partes += [elipsoide(p, (q * 1.10, q * 0.70, q * 1.10), base(pts[i + 2] - pts[i], palma)) for i, (p, q) in enumerate(zip(pts[1:-1], raios[1:-1]))]
    s = np.concatenate([[0], np.cumsum([np.linalg.norm(b - a) for a, b in zip(pts, pts[1:])])])
    lacos = [0.0]
    for junta in s[1:-1]:
        lacos += [junta - r * 0.55, junta + r * 0.55]
    lacos += [s[-1] - ponteira + raios[-1], s[-1] + 0.45 * raios[-1], s[-1] + 0.82 * raios[-1]]
    lacos = [v for i, v in enumerate(lacos) if i == 0 or v - lacos[i - 1] > 0.002]
    c.dedo(uniao(*partes, k=0.003), pts, lacos, 8, palma)
    c.pintar(elipsoide(pts[-1], [ponteira] * 3), material=BORRACHA, cor=GRAFITE, pecas=(len(c.pecas) - 1,))


# --- mochila a jato -----------------------------------------------------------------------------------

def mochila(m: Modelo):
    c = m.casca("encosto", 0.0026, "centro", "backpack", PLASTICO, GRAFITE)
    c.peca(extrusao(chanfrar([(-0.110, 1.090), (0.110, 1.090), (0.138, 1.200), (0.128, 1.400), (0.080, 1.465), (-0.080, 1.465), (-0.128, 1.400), (-0.138, 1.200)], 0.015),
                    0.030, (0, 0, -0.142), chanfro=0.006))
    corpo = chanfrar([(-0.082, 1.075), (0.082, 1.075), (0.108, 1.120), (0.112, 1.390), (0.076, 1.452), (-0.076, 1.452), (-0.112, 1.390), (-0.108, 1.120)], 0.010)
    c = m.casca("chassi", 0.0024, "centro", "backpack", PLASTICO, BRANCO, peso=1.2, minimo=800)
    c.peca(extrusao(corpo, 0.104, (0, 0, -0.204), chanfro=0.016))
    c.corte(caixa((0, 1.300, -0.258), (0.026, 0.092, 0.007), chanfro=0.002), cor=PRETO)
    for y in (1.146, 1.168, 1.190, 1.212):
        c.corte(caixa((0.073, y, -0.257), (0.022, 0.0048, 0.008), rot=giro((1, 0, 0), 25)), cor=PRETO)
    c.pintar(intersecao(faixa((0, 1.240, 0), (0, 1, 0), 0.006), semiespaco((0.045, 0, 0), (-1, 0, 0))), cor=LARANJA)
    c.pintar(faixa((0, 0, -0.180), (0, 0, 1), 0.0014), cor=GRAFITE, fina=True)

    c = m.casca("placa_chassi", 0.002, "centro", "backpack", PLASTICO, CINZA)
    c.peca(extrusao(chanfrar([(0.040, 1.262), (0.096, 1.262), (0.098, 1.372), (0.072, 1.418), (0.040, 1.418)], 0.008), 0.012, (0, 0, -0.258), chanfro=0.004))
    c = m.casca("modulo_baixo", 0.002, "centro", "backpack", PLASTICO, CINZA)
    c.peca(caixa((0, 1.114, -0.246), (0.052, 0.034, 0.026), chanfro=0.008))
    c.peca(caixa((0, 1.114, -0.270), (0.034, 0.018, 0.005), chanfro=0.003), cor=GRAFITE)

    c = m.casca("medidor", 0.0014, "unico", "backpack", PLASTICO, GRAFITE)
    c.peca(subtracao(caixa((0, 1.300, -0.258), (0.023, 0.086, 0.010), chanfro=0.003), caixa((0, 1.300, -0.268), (0.0165, 0.078, 0.004))))
    c.peca(caixa((0, 1.300, -0.260), (0.0160, 0.0775, 0.005)), material=EMISSIVO, cor=TELA)
    for i in range(8):
        y = 1.2335 + 0.019 * i
        c.pintar(caixa((0, y, -0.265), (0.0120, 0.0068, 0.004)), cor=CIANO if i < 6 else (24, 74, 82), pecas=(1,))

    c = m.casca("luz_estado", 0.0014, "unico", "backpack", PLASTICO, GRAFITE)
    c.disco((0, 1.4165, -0.250), (0, 1.4165, -0.264), 0.0155, 10, 0.003)
    c.disco((0, 1.4165, -0.262), (0, 1.4165, -0.269), 0.0095, 8, 0.003, material=EMISSIVO, cor=(120, 255, 140))

    alca = curva([(-0.045, 1.440, -0.205), (-0.045, 1.474, -0.205), (-0.028, 1.486, -0.205), (0.028, 1.486, -0.205), (0.045, 1.474, -0.205), (0.045, 1.440, -0.205)], 9)
    m.casca("alca_topo", 0.002, "unico", "backpack", METAL, TITANIO).cano(alca, 0.0075, 6)

    x, z, r = 0.160, -0.212, 0.0510
    c = m.casca("tanque", 0.0024, "lado", "backpack", PLASTICO, BRANCO)
    c.torno([(0, 1.082), (0.030, 1.088), (0.0455, 1.104), (r, 1.128), (r, 1.319), (r, 1.351), (r, 1.372), (0.0455, 1.396), (0.030, 1.412), (0, 1.418)],
            (x, 0, z), lados=16)
    c.pintar(semiespaco((0, 1.128, 0), (0, 1, 0)), material=METAL, cor=ACO)
    c.pintar(semiespaco((0, 1.372, 0), (0, -1, 0)), material=METAL, cor=ACO)
    c.pintar(faixa((0, 1.335, 0), (0, 1, 0), 0.016), cor=LARANJA)
    c = m.casca("cinta_tanque", 0.0018, "lado", "backpack", METAL, TITANIO)
    for y in (1.165, 1.270):
        c.torno([(r - 0.003, y - 0.009), (r + 0.004, y - 0.009), (r + 0.004, y + 0.009), (r - 0.003, y + 0.009)], (x, 0, z), lados=16)
        a = unitario((0.62, 0, -0.78))
        c.peca(caixa(vec(x, y, z) + a * (r + 0.007), (0.012, 0.013, 0.006), rot=base((0, 1, 0), a), chanfro=0.0025), cor=ACO)
        c.peca(caixa((x - 0.050, y, z + 0.006), (0.014, 0.011, 0.020), chanfro=0.003), material=PLASTICO, cor=GRAFITE)
    c = m.casca("valvula", 0.0016, "lado", "backpack", METAL, ACO)
    c.disco((x, 1.408, z), (x, 1.437, z), 0.0130, 8, 0)
    c.torno([(0, 1.436), (0.0215, 1.437), (0.0215, 1.449), (0.017, 1.453), (0, 1.453)], (x, 0, z), lados=10, material=PLASTICO, cor=LARANJA)
    c.disco((x, 1.424, z), (x - 0.036, 1.424, z), 0.0078, 6, 0)
    c.cano(curva([(x - 0.034, 1.424, z), (x - 0.055, 1.421, z), (x - 0.064, 1.400, z), (x - 0.064, 1.370, z + 0.004)], 6), 0.0066, 6, material=BORRACHA, cor=PRETO)

    c = m.casca("bocal", 0.0018, "lado", "backpack", METAL, TITANIO)
    c.torno([(0.0175, 0.020), (0.0295, 0.046), (0.0400, 0.078), (0.0475, 0.112), (0.0445, 0.112), (0.0330, 0.070), (0.0150, 0.036), (0, 0.032), (0, 0.020)],
            P_BOCAL, D_BOCAL, 16, cor=_cor_do_sino)
    c.disco(P_BOCAL + D_BOCAL * -0.004, P_BOCAL + D_BOCAL * 0.024, 0.0245, 12, 0.004, cor=ACO)
    c.torno([(0.030, 0.0575), (0.0385, 0.0575), (0.0410, 0.0665), (0.030, 0.0665)], P_BOCAL, D_BOCAL, 16, cor=ACO)
    c = m.casca("berco_bocal", 0.002, "lado", "backpack", PLASTICO, GRAFITE)
    c.disco((x - 0.004, 1.098, z), (x - 0.005, 1.064, z - 0.002), 0.035, 14, 0.005)
    c.peca(caixa((0.105, 1.088, -0.206), (0.040, 0.016, 0.026), chanfro=0.005))

    c = m.casca("aleta", 0.002, "lado", "backpack", PLASTICO, BRANCO)
    asa = chanfrar([(0.000, 0.090), (0.000, -0.045), (0.054, -0.092), (0.069, -0.082), (0.060, -0.010)], 0.004)
    R = giro((0, 1, 0), 28)
    p = vec(x + 0.046, 1.185, z - 0.012)
    c.peca(extrusao(asa, 0.011, p, R, chanfro=0.0035))
    c.pintar(semiespaco(p + R @ vec(0.040, 0, 0), R @ vec(-1, 0, 0)), cor=LARANJA)


def _cor_do_sino(P):
    """Metal queimado: palha perto da garganta, azulado no meio, fuligem na boca."""
    t = np.clip((D_BOCAL @ (P - P_BOCAL[:, None]) - 0.02) / 0.092, 0, 1)
    a, b, c = np.array([[150.0], [120], [92]]), np.array([[104.0], [100], [112]]), np.array([[58.0], [54], [52]])
    return np.where(t < 0.5, a + (b - a) * (t / 0.5), b + (c - b) * ((t - 0.5) / 0.5))


def alcas(m: Modelo):
    roupa = uniao(HUT, elipsoide(OMBRO + vec(-0.030, -0.020, 0), (0.075, 0.075, 0.080)), k=0.03)
    pele = misturar(lambda P: {"chest": np.ones(P.shape[1])}, lambda P: {"backpack": np.ones(P.shape[1])}, lambda P: (-0.085 - P[2]) / 0.04)
    pts, nrm = assentar(roupa, [(0.114, 1.400, -0.125), (0.154, 1.460, -0.066), (0.166, 1.480, -0.004), (0.150, 1.440, 0.070), (0.121, 1.360, 0.125),
                                (0.130, 1.285, 0.130), (0.164, 1.232, 0.090), (0.180, 1.200, 0.030), (0.170, 1.185, -0.060), (0.130, 1.180, -0.130)], 0.0165, 21)
    c = m.casca("alca", 0.002, "lado", pele, TECIDO, GRAFITE)
    c.tira(pts, nrm, 0.034, 0.008, 0.002)
    for i, w in ((9, 0.0215), (13, 0.0200)):
        c.peca(caixa(pts[i] + nrm[i] * 0.004, (w, 0.013, 0.0065), rot=base(pts[i + 1] - pts[i - 1], nrm[i]), chanfro=0.0025), material=METAL, cor=ACO)

    pele = misturar(lambda P: {"chest": np.ones(P.shape[1])}, lambda P: {"backpack": np.ones(P.shape[1])}, lambda P: (-0.06 - P[2]) / 0.06)
    c = m.casca("mangueira", 0.002, "lado", pele, BORRACHA, PRETO)
    p, n = P_CONECTOR, N_CONECTOR
    rota = curva([p + n * 0.020, p + n * 0.046 + vec(0.004, -0.012, 0), (0.165, 1.158, 0.146), (0.191, 1.138, 0.060), (0.182, 1.138, -0.060), (0.130, 1.140, -0.150), (0.100, 1.140, -0.185)], 15)
    c.cano(rota, 0.0110, 6)
    for i in (2, 11):
        d = unitario(rota[i + 1] - rota[i - 1])
        c.disco(rota[i] - d * 0.008, rota[i] + d * 0.008, 0.0150, 8, 0.002, material=METAL, cor=ACO)


# --- sujeira ------------------------------------------------------------------------------------------

def poeira(P, N, ao):
    """Poeira de Marte: bota coberta, canela suja, joelho e mão com contato, resto só marcado."""
    alt = P[1]
    s = np.interp(alt, [0.0, 0.10, 0.30, 0.55, 0.90, 1.80], [0.85, 0.55, 0.32, 0.18, 0.09, 0.05])
    s = s + 0.16 * np.clip(1.0 - np.linalg.norm((np.abs(P) - JOELHO[:, None] - vec(0, 0, 0.07)[:, None]) * np.array([[1.0], [0.8], [1.0]]), axis=0) / 0.10, 0, 1)
    s = s + 0.14 * (np.abs(P[0]) > 0.36) * (alt < 1.08)
    s = s + 0.12 * np.clip(N[1], 0, 1) * (alt > 1.0) + 0.16 * (1.0 - ao)
    return s * (0.80 + 0.45 * fbm(P.astype(np.float32), 7.0, 3, 4)) + 0.03


def construir() -> Modelo:
    m = Modelo("astronaut", esqueleto(), poeira)
    for parte in (cabeca, pescoco, tronco, quadril, pernas, botas, bracos, maos, mochila, alcas):
        parte(m)
    return m


def main():
    a = argparse.ArgumentParser()
    a.add_argument("--saida", default=str(RAIZ / "assets/models/characters"))
    a.add_argument("--lod0", type=int, default=28000)
    a.add_argument("--lod1", type=int, default=6000)
    op = a.parse_args()
    prioridade_baixa()
    m = construir()
    malhas = m.gerar({"lod0": op.lod0, "lod1": op.lod1} if op.lod1 else {"lod0": op.lod0})
    destino = Path(op.saida) / "astronaut.glb"
    glb.exportar(destino, m.esq, malhas)
    for linha in glb.conferir(destino, altura=1.80, max_triangulos=28000):
        print("  ", *linha)


if __name__ == "__main__":
    main()
