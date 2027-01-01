"""O que o astronauta leva na mão: a pistola nos três níveis e a ferramenta de mineração.

Referencial da mão: +Z é o cano, +Y aponta para cima, a origem fica na palma. A ponta do cano (kPistolMuzzle) e a da
broca (kToolTip) são de src/player_gear.h; a barra de energia, o brilho do bocal e o pulso do cano são desenhados lá."""

from __future__ import annotations

import math

from kit.detalhes import aro_de_parafusos, parafuso
from kit.malha import (ACO, AMARELO, BORRACHA_PRETA, BRANCO, COBRE, ESCURO, FERRO, GRAFITE, LARANJA, LUZ_FRIA, LUZ_QUENTE, Material, OURO,
                       PLASTICO, TITANIO, circulo)
from kit.saida import modelo

POEIRA = dict(base=0.10, baixo=0.0, altura=0.3, topo=0.06, fresta=0.30)
CIANO = LUZ_FRIA._replace(cor=(96, 220, 255))
AZUL_CLARO = Material(PLASTICO, (112, 176, 196))
GELO = Material(PLASTICO, (196, 222, 230))
CANO = 0.075                                             # altura do eixo do cano
BOCAL = 0.368


def perfil_z(k, contorno, meia, mat, ch=0.003, x=0.0):
    """Chapa recortada de lado: `contorno` em (z, y), com `meia` largura para cada lado de x."""
    with k.em((x, 0, 0), ("y", -90)):
        k.extrusao(contorno, -meia, meia, mat, ch=ch)


def cabo(k, textura=6):
    """Cabo inclinado para trás, com frisos de borracha, guarda-mato e gatilho."""
    perfil_z(k, [(0.030, 0.052), (-0.034, 0.052), (-0.040, 0.030), (-0.034, 0.010), (-0.046, -0.050), (-0.050, -0.078), (0.002, -0.078), (0.012, -0.050), (0.024, 0.0)],
             0.0185, GRAFITE, 0.006)
    perfil_z(k, [(-0.052, -0.074), (0.004, -0.074), (0.002, -0.088), (-0.050, -0.088)], 0.021, FERRO, 0.004)
    for s in (-1, 1):
        for i in range(textura):
            y = -0.058 + 0.013 * i
            k.caixa((0.004, 0.0065, 0.040), (s * 0.0195, y, -0.018 + 0.14 * y), BORRACHA_PRETA, ch=0.0012)
    k.tubo([(0, 0.004, 0.022), (0, -0.026, 0.040), (0, -0.028, 0.078), (0, -0.002, 0.098), (0, 0.030, 0.100)], 0.0050, FERRO, 6, curva=0.016, passo=3)
    perfil_z(k, [(0.044, 0.026), (0.054, 0.026), (0.050, 0.004), (0.056, -0.012), (0.050, -0.013), (0.042, 0.002)], 0.0045, LARANJA, 0.001)


def corpo(k, placa, frente=0.172):
    """Caixa principal, com as placas laterais, o berço da célula e a culatra."""
    perfil_z(k, [(-0.026, 0.038), (-0.036, 0.060), (-0.030, 0.100), (-0.012, 0.110), (frente - 0.020, 0.110), (frente, 0.098), (frente, 0.044), (frente - 0.030, 0.030),
                 (0.030, 0.030)], 0.0315, GRAFITE, 0.005)
    for s in (-1, 1):
        with k.em(espelho=s < 0):
            perfil_z(k, [(-0.004, 0.052), (0.002, 0.092), (0.126, 0.092), (0.140, 0.080), (0.140, 0.056), (0.122, 0.046), (0.006, 0.046)], 0.0035, placa, 0.0025, 0.0335)
            k.caixa((0.004, 0.006, 0.090), (0.0365, 0.070, 0.066), ESCURO, ch=0.001)
            for z in (0.012, 0.124):
                parafuso(k, (0.037, 0.082 if z > 0.1 else 0.056, z), (1, 0, 0), 0.0032)
            for i in range(4):
                k.caixa((0.004, 0.030, 0.0042), (0.0320, 0.080, -0.024 + 0.0075 * i), FERRO, ch=0.001)
    # Berço da célula: a barra acesa do jogo assenta aqui.
    for s in (-1, 1):
        k.caixa((0.005, 0.020, 0.098), (s * 0.0225, 0.116, 0.015), FERRO, ch=0.0015)
    for z in (-0.034, 0.064):
        k.caixa((0.050, 0.020, 0.006), (0, 0.116, z), FERRO, ch=0.0015)


def mira(k, atras=0.040, frente=0.140):
    k.caixa((0.022, 0.008, frente - atras + 0.03), (0, 0.113, (atras + frente) / 2 + 0.018), GRAFITE, ch=0.002)
    for s in (-1, 1):
        k.caixa((0.0060, 0.020, 0.010), (s * 0.0085, 0.128, atras + 0.034), FERRO, ch=0.0012)
    k.caixa((0.0050, 0.018, 0.010), (0, 0.125, frente + 0.006), FERRO, ch=0.0012)
    k.caixa((0.0030, 0.0040, 0.003), (0, 0.131, frente + 0.0005), LARANJA, ch=0)


def cano(k, raio, z0, z1, mat=FERRO):
    k.torno([(raio, z0), (raio, z1)], (0, CANO, 0), "z", 20, mat, 0)


def bocal(k, z0, raio, mat=GRAFITE, dentes=0):
    """Boca oca: o núcleo aceso do jogo aparece no fundo dela."""
    k.torno([(raio * 0.86, z0), (raio, z0 + 0.006), (raio, BOCAL - 0.004), (raio - 0.003, BOCAL), (0.0275, BOCAL), (0.0270, 0.343), (0, 0.343)], (0, CANO, 0), "z", 24, mat, 0.0015)
    for i in range(dentes):
        a = 2 * math.pi * (i + 0.5) / dentes
        k.caixa((0.0075, 0.004, 0.020), (math.cos(a) * raio, CANO + math.sin(a) * raio, BOCAL - 0.016), FERRO, ch=0.001, giro=("z", math.degrees(a) - 90))


def aletas_do_cano(k, z0, z1, n, raio, mat=ACO, grossura=0.0045):
    for i in range(n):
        z = z0 + (z1 - z0) * i / max(n - 1, 1)
        k.torno([(0.022, z - grossura / 2), (raio, z - grossura / 2), (raio, z + grossura / 2), (0.022, z + grossura / 2)], (0, CANO, 0), "z", 20, mat, 0)


def dourado(k):
    """Placas do legado completo; o jogo esconde esta parte até lá."""
    with k.parte("gold"):
        for s in (-1, 1):
            with k.em(espelho=s < 0):
                perfil_z(k, [(0.000, 0.050), (0.005, 0.0935), (0.127, 0.0935), (0.142, 0.081), (0.142, 0.055), (0.123, 0.0445), (0.008, 0.0445)], 0.0018, OURO, 0.0015, 0.0390)
                k.caixa((0.0030, 0.007, 0.092), (0.0412, 0.070, 0.066), ESCURO, ch=0)
        k.caixa((0.026, 0.0022, 0.060), (0, 0.1178, 0.118), OURO, ch=0)


@modelo("pistol_mk1", (6000, 1500), 0.030, POEIRA, chao=False)
def pistola_1(k):
    """Ferramenta de colono: cano exposto com dois anéis e parafusos à vista."""
    cabo(k)
    corpo(k, BRANCO)
    mira(k)
    cano(k, 0.0215, 0.165, 0.335)
    aletas_do_cano(k, 0.186, 0.226, 4, 0.0310)
    k.torno([(0.0215, 0.250), (0.029, 0.253), (0.029, 0.276), (0.0215, 0.279)], (0, CANO, 0), "z", 20, LARANJA, 0.001)
    bocal(k, 0.312, 0.0335)
    k.tubo([(0, 0.040, 0.165), (0, 0.036, 0.200), (0, 0.042, 0.250), (0, 0.054, 0.262)], 0.0060, COBRE, 8, curva=0.014, passo=3)
    k.caixa((0.026, 0.016, 0.050), (0, 0.040, 0.168), FERRO, ch=0.003)
    with k.em((0, CANO, 0.171)):
        aro_de_parafusos(k, 0.0265, 6, 0.0005, 0.0026, ACO)
    dourado(k)


@modelo("pistol_mk2", (6000, 1500), 0.030, POEIRA, chao=False)
def pistola_2(k):
    """Cano com camisa de refrigeração vazada, trilho em cima e capacitor embaixo."""
    cabo(k)
    corpo(k, AZUL_CLARO)
    mira(k, 0.040, 0.150)
    cano(k, 0.0215, 0.165, 0.335, COBRE)
    for i in range(6):                                   # camisa: seis barras entre dois aros
        a = math.radians(60 * i + 30)
        k.caixa((0.013, 0.0055, 0.118), (math.cos(a) * 0.0315, CANO + math.sin(a) * 0.0315, 0.242), GRAFITE, ch=0.0015, giro=("z", math.degrees(a) - 90))
    for z in (0.180, 0.242, 0.300):
        k.torno([(0.0280, z - 0.006), (0.0355, z - 0.006), (0.0355, z + 0.006), (0.0280, z + 0.006)], (0, CANO, 0), "z", 24, ACO, 0.001)
    bocal(k, 0.306, 0.0360, GRAFITE, 6)
    k.caixa((0.026, 0.007, 0.120), (0, 0.1145, 0.222), GRAFITE, ch=0.002)
    for i in range(7):
        k.caixa((0.028, 0.004, 0.007), (0, 0.119, 0.172 + 0.0165 * i), FERRO, ch=0.001)
    k.cilindro(0.0125, 0.150, 0.250, (0, 0.030, 0), "z", 14, TITANIO, 0.002)
    for z in (0.170, 0.200, 0.230):
        k.torno([(0.0124, z - 0.004), (0.0145, z - 0.004), (0.0145, z + 0.004), (0.0124, z + 0.004)], (0, 0.030, 0), "z", 14, LARANJA, 0)
    for s in (-1, 1):
        k.tubo([(s * 0.020, 0.044, 0.160), (s * 0.030, 0.042, 0.190), (s * 0.030, 0.046, 0.262), (s * 0.024, 0.058, 0.296)], 0.0038, BORRACHA_PRETA, 6, curva=0.012, passo=2)
        k.caixa((0.002, 0.005, 0.050), (s * 0.0375, 0.070, 0.070), CIANO, ch=0)
    dourado(k)


@modelo("pistol_mk3", (6000, 1500), 0.030, POEIRA, chao=False)
def pistola_3(k):
    """Trilhos partidos em volta de um tubo aceso, bobinas e a câmara de energia por baixo."""
    cabo(k, 7)
    corpo(k, GELO)
    mira(k, 0.040, 0.150)
    k.torno([(0.0235, 0.165), (0.0235, 0.345)], (0, CANO, 0), "z", 20, TITANIO, 0)
    for s in (-1, 1):                                    # trilhos: a fresta entre eles mostra o pulso correndo
        for lado in (-1, 1):
            with k.em((0, CANO, 0), ("z", 0 if s > 0 else 180)):
                k.extrusao([(lado * 0.007, 0.030), (lado * 0.026, 0.021), (lado * 0.033, 0.009), (lado * 0.038, 0.012), (lado * 0.030, 0.029), (lado * 0.009, 0.0385)],
                           0.168, 0.350, GELO if s > 0 else GRAFITE, ch=0.0018)
    for z in (0.188, 0.222, 0.256, 0.290):
        k.torno([(0.0270, z - 0.0065), (0.0340, z - 0.0065), (0.0340, z + 0.0065), (0.0270, z + 0.0065)], (0, CANO, 0), "z", 22, COBRE, 0)
    bocal(k, 0.322, 0.0375, GRAFITE, 8)
    k.torno([(0.0378, 0.334), (0.0388, 0.335), (0.0388, 0.339), (0.0378, 0.340)], (0, CANO, 0), "z", 24, CIANO, 0)
    # Câmara de energia por baixo do cano; a tira acesa dela é do jogo.
    perfil_z(k, [(0.128, 0.036), (0.146, 0.014), (0.158, 0.014), (0.158, 0.020), (0.242, 0.020), (0.242, 0.014), (0.262, 0.014), (0.282, 0.036), (0.276, 0.042), (0.134, 0.042)],
             0.0215, GRAFITE, 0.003)
    for s in (-1, 1):
        k.caixa((0.004, 0.012, 0.120), (s * 0.0225, 0.032, 0.206), FERRO, ch=0.001)
        k.caixa((0.002, 0.005, 0.080), (s * 0.0375, 0.070, 0.066), CIANO, ch=0)
        for z in (0.150, 0.262):
            parafuso(k, (s * 0.0215, 0.022, z), (s, 0, 0), 0.0028)
    k.caixa((0.030, 0.012, 0.050), (0, 0.118, 0.090), FERRO, ch=0.003)
    k.cilindro(0.0105, 0.066, 0.116, (0, 0.134, 0), "z", 14, GRAFITE, 0.002)
    k.placa(circulo(0.008, 12), 0.1163, CIANO, (0, 0.134, 0))
    dourado(k)


@modelo("drill", (6000, 1900), 0.030, dict(POEIRA, base=0.18), chao=False)
def ferramenta(k):
    """Perfuratriz de mão: motor laranja, punho da frente e a broca de três coroas."""
    eixo = 0.030
    perfil_z(k, [(0.026, 0.044), (-0.028, 0.044), (-0.034, -0.060), (0.018, -0.060), (0.026, -0.010)], 0.0190, GRAFITE, 0.006)
    perfil_z(k, [(-0.036, -0.056), (0.020, -0.056), (0.022, -0.070), (-0.038, -0.070)], 0.0225, FERRO, 0.004)
    for s in (-1, 1):
        for i in range(6):
            k.caixa((0.004, 0.0075, 0.044), (s * 0.0200, -0.046 + 0.015 * i, -0.004), BORRACHA_PRETA, ch=0.0012)
    perfil_z(k, [(0.030, 0.020), (0.040, 0.020), (0.037, 0.000), (0.043, -0.014), (0.036, -0.014), (0.028, 0.0)], 0.005, ESCURO, 0.001)
    k.tubo([(0, -0.054, 0.016), (0, -0.056, 0.060), (0, -0.040, 0.078), (0, 0.014, 0.080)], 0.0055, FERRO, 6, curva=0.018, passo=3)
    # Motor.
    perfil_z(k, [(-0.108, 0.046), (-0.112, 0.070), (-0.100, 0.104), (-0.080, 0.112), (0.060, 0.112), (0.080, 0.098), (0.080, 0.046), (0.060, 0.038), (-0.090, 0.038)], 0.0370, LARANJA, 0.007)
    for s in (-1, 1):
        with k.em(espelho=s < 0):
            k.caixa((0.006, 0.040, 0.076), (0.0375, 0.074, -0.030), GRAFITE, ch=0.002)
            for i in range(6):
                k.caixa((0.006, 0.034, 0.005), (0.0400, 0.074, -0.060 + 0.012 * i), FERRO, ch=0.001)
            k.caixa((0.003, 0.012, 0.050), (0.0378, 0.090, 0.044), BRANCO, ch=0.001)
            for z, y in ((-0.084, 0.052), (0.066, 0.056), (-0.084, 0.094)):
                parafuso(k, (0.0370, y, z), (1, 0, 0), 0.0042)
    k.torno([(0.030, -0.140), (0.034, -0.134), (0.034, -0.108)], (0, 0.075, 0), "z", 18, FERRO, 0.002)
    k.placa(circulo(0.030, 16), 0.140, ESCURO, (0, 0.075, 0), ("y", 180))
    for i in range(4):
        k.caixa((0.052, 0.004, 0.004), (0, 0.075, -0.141), ACO, ch=0, giro=("z", 45 * i))
    # Alça de cima com a luz de serviço que o jogo acende.
    k.tubo([(0, 0.108, -0.080), (0, 0.134, -0.066), (0, 0.134, 0.034), (0, 0.108, 0.050)], 0.0070, GRAFITE, 8, curva=0.018, passo=3)
    k.caixa((0.054, 0.014, 0.030), (0, 0.090, 0.084), FERRO, ch=0.003)
    # Corpo da frente, redutor e o segundo punho.
    k.torno([(0.030, 0.060), (0.0385, 0.070), (0.0385, 0.150), (0.034, 0.158), (0.034, 0.212), (0.043, 0.220), (0.043, 0.252), (0.037, 0.262), (0.030, 0.264), (0, 0.264)],
            (0, eixo, 0), "z", 24, TITANIO, 0.002)
    for z in (0.086, 0.110, 0.134):
        k.torno([(0.0380, z - 0.004), (0.0410, z - 0.004), (0.0410, z + 0.004), (0.0380, z + 0.004)], (0, eixo, 0), "z", 24, GRAFITE, 0)
    k.torno([(0.0432, 0.228), (0.0445, 0.229), (0.0445, 0.243), (0.0432, 0.244)], (0, eixo, 0), "z", 24, AMARELO, 0)
    with k.em((0, eixo, 0.2525)):
        aro_de_parafusos(k, 0.0375, 8, 0.0, 0.0032, ACO)
    k.cilindro(0.0150, -0.052, 0.002, (0, 0, 0.190), lados=14, mat=BORRACHA_PRETA, ch=0.003)
    for i in range(4):
        k.torno([(0.0148, -0.044 + 0.011 * i), (0.0170, -0.042 + 0.011 * i), (0.0170, -0.038 + 0.011 * i), (0.0148, -0.036 + 0.011 * i)], (0, 0, 0.190), lados=14, mat=GRAFITE, ch=0)
    for s in (-1, 1):                                    # mangueira hidráulica e haste
        k.tubo([(s * 0.026, 0.096, 0.072), (s * 0.036, 0.092, 0.110), (s * 0.034, 0.070, 0.180), (s * 0.026, 0.056, 0.216)], 0.0058, BORRACHA_PRETA if s > 0 else ACO, 8,
               curva=0.03, passo=3)
    k.caixa((0.012, 0.010, 0.024), (0, 0.074, 0.180), GRAFITE, ch=0.002)
    k.placa(circulo(0.006, 10), 0.1925, LUZ_QUENTE, (0, 0.074, 0))
    # Broca: cada coroa é um osso no próprio eixo.
    k.torno([(0.018, 0.262), (0.013, 0.310), (0.007, 0.360), (0.002, 0.386), (0, 0.386)], (0, eixo, 0), "z", 12, FERRO, 0)
    z, r = (0.268, 0.314, 0.355, 0.395), (0.036, 0.0275, 0.0185, 0.0)
    for i in range(3):
        with k.parte(f"bit{i}", (0, eixo, 0)), k.em((0, eixo, 0)):
            fim = max(r[i + 1] + 0.004, 0.0) if i < 2 else 0.0
            a0, a1 = z[i], z[i + 1] - (0.006 if i < 2 else 0.0)
            k.torno([(r[i] * 0.55, a0), (r[i] * 0.84, a0 + 0.004), (fim * 0.84, a1), (fim * 0.4, a1)] if i < 2 else [(r[i] * 0.55, a0), (r[i] * 0.84, a0 + 0.004), (0, a1)],
                    (0, 0, 0), "z", 14, TITANIO, 0)
            n = (8, 6, 4)[i]
            for j in range(n):                           # dentes de carboneto, em espiral
                b = 2 * math.pi * j / n
                c, s = math.cos(b), math.sin(b)
                m = 0.5
                raio = r[i] * 0.84 * (1 - m) + fim * 0.84 * m
                with k.em((c * raio, s * raio, a0 * (1 - m) + a1 * m), [("z", math.degrees(b)), ("x", 24)]):
                    k.caixa((0.0085 - 0.0018 * i, 0.0062 - 0.001 * i, (a1 - a0) * (0.86 if i < 2 else 0.62)), (0, 0, 0), ACO, ch=0.0012,
                            giro=("y", -math.degrees(math.atan2(r[i] * 0.84 - fim * 0.84, a1 - a0))))
