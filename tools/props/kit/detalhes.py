"""O vocabulário comum dos objetos: parafuso, corrimão, escada, respiro, vigia, mangueira, letreiro, lâmpada.

Onde houver `R`, é a base do lugar: X para a direita, Y para cima, Z para fora da parede (ver `parede`)."""

from __future__ import annotations

import math

import numpy as np

from .malha import ACO, AMARELO, BORRACHA_PRETA, BRANCO, ESCURO, FERRO, GRAFITE, JANELA, Peca, retangulo


def parede(k: Peca, pos, normal, cima=(0, 1, 0)):
    """Entra no plano de uma parede: Z sai dela, Y sobe."""
    z = np.asarray(normal, float) / np.linalg.norm(normal)
    y = np.asarray(cima, float) - z * (np.asarray(cima, float) @ z)
    y /= np.linalg.norm(y)
    return k.em(pos, np.stack([np.cross(y, z), y, z], 1))


def na_curva(S, u, v, saida=0.0):
    """Posição e normal de um ponto da superfície S."""
    P, N = S(np.array([float(u)]), np.array([float(v)]))
    return P[0] + N[0] * saida, N[0]


def parafuso(k: Peca, pos, normal=(0, 0, 1), r=0.02, mat=ACO):
    if k.nivel:
        return
    k.torno([(r * 1.35, 0.0), (r * 1.35, r * 0.25), (r, r * 0.3), (r * 0.86, r * 0.95), (0, r * 0.95)], pos, normal, 6, mat, 0,
            liso=20)


def aro_de_parafusos(k: Peca, raio, n, z=0.0, r=0.02, mat=ACO, inicio=0.0):
    """Parafusos em círculo no plano XY, virados para +Z."""
    for i in range(n):
        a = math.radians(inicio + 360 * i / n)
        parafuso(k, (raio * math.cos(a), raio * math.sin(a), z), (0, 0, 1), r, mat)


def corrimao(k: Peca, pontos, altura=1.0, mat=AMARELO, r=0.022, meio=True, passo=1.2):
    """Montantes, barra de cima e barra do meio ao longo de `pontos` (a linha do piso)."""
    P = np.asarray(pontos, float)
    cima = np.array([0, 1.0, 0])
    k.tubo(P + cima * altura, r, mat, 6, curva=0.12)
    if meio:
        k.tubo(P + cima * altura * 0.52, r * 0.7, mat, 5, curva=0.12)
    for a, b in zip(P[:-1], P[1:]):
        n = max(1, int(round(np.linalg.norm(b - a) / passo)))
        for i in range(n):
            p = a + (b - a) * i / n
            k.tubo([p, p + cima * altura], r, mat, 6, tampas=False)
            k.cilindro(r * 2.2, 0, 0.02, p, lados=8, mat=FERRO, ch=0.004)
    k.tubo([P[-1], P[-1] + cima * altura], r, mat, 6, tampas=False)


def escada(k: Peca, altura, largura=0.42, passo=0.28, mat=ACO, afasta=0.16):
    """Marinheiro, encostada no plano XY e virada para +Z."""
    for x in (-largura / 2, largura / 2):
        k.tubo([(x, 0, 0), (x, 0, afasta), (x, altura, afasta), (x, altura, 0)], 0.02, mat, 6, curva=0.08)
    for i in range(1, int(altura / passo) + 1):
        k.tubo([(-largura / 2, i * passo - 0.06, afasta), (largura / 2, i * passo - 0.06, afasta)], 0.014, mat, 6, tampas=False)


def alca(k: Peca, largura, afasta=0.05, r=0.012, mat=FERRO):
    """Pegador em U no plano XY, ao longo de X, saindo em +Z."""
    k.tubo([(-largura / 2, 0, 0), (-largura / 2, 0, afasta), (largura / 2, 0, afasta), (largura / 2, 0, 0)], r, mat, 6,
           curva=afasta * 0.6)


def respiro(k: Peca, w, h, n=5, mat=GRAFITE, fundo=ESCURO, prof=0.05):
    """Grade de lamelas inclinadas dentro de uma moldura."""
    k.moldura(retangulo(w, h), retangulo(w * 0.88, h - w * 0.12), -0.02, prof, mat)
    k.caixa((w * 0.9, h - w * 0.1, 0.01), (0, 0, 0.0), fundo, ch=0)
    dy = (h - w * 0.12) / n
    for i in range(n):
        k.caixa((w * 0.88, dy * 0.82, 0.008), (0, -h / 2 + w * 0.06 + dy * (i + 0.5), prof * 0.45), mat, ch=0.002, giro=("x", -38))


def aletas(k: Peca, w, h, prof, n, mat=ACO, grossura=0.012):
    """Radiador: lâminas verticais lado a lado, com as duas travessas."""
    for i in range(n):
        k.caixa((grossura, h, prof), (-w / 2 + w * (i + 0.5) / n, 0, prof / 2), mat, ch=0.003)
    for y in (-h * 0.42, h * 0.42):
        k.caixa((w, 0.03, prof * 0.5), (0, y, prof * 0.42), FERRO, ch=0.004)


def vigia(k: Peca, raio, mat=GRAFITE, n=20, parafusos=10, prof=0.09, luz=JANELA, cruz=False, saida=0.07):
    """Janela redonda: flange, aro saliente, vidro recuado com espessura e parafusos."""
    k.torno([(raio * 1.42, -0.06), (raio * 1.42, saida * 0.45), (raio * 1.22, saida * 0.55), (raio * 1.18, saida),
             (raio * 1.02, saida), (raio * 0.98, saida - prof), (raio * 0.98, -0.06)], (0, 0, 0), "z", n, mat, 0.012)
    k.torno([(raio, saida - prof - 0.01), (raio * 0.93, saida - prof + 0.014), (0, saida - prof + 0.014)], (0, 0, 0), "z", n, luz, 0,
            liso=40)
    if cruz:
        for g in (0, 90):
            k.caixa((raio * 1.98, raio * 0.09, 0.03), (0, 0, saida - prof + 0.028), mat, ch=0.006, giro=("z", g))
    aro_de_parafusos(k, raio * 1.31, parafusos, saida * 0.5, max(0.014, raio * 0.045))


def janela(k: Peca, w, h, mat=GRAFITE, luz=JANELA, raio=0.08, borda=0.07, prof=0.08, saida=0.05, montantes=0, parafusos=True):
    """Janela retangular de cantos redondos, com o vidro recuado."""
    fora, dentro = retangulo(w + 2 * borda, h + 2 * borda, raio + borda * 0.7, 3), retangulo(w, h, raio, 3)
    k.moldura(fora, dentro, -0.05, saida, mat, ch=0.012)
    k.extrusao(retangulo(w * 1.01, h * 1.01, raio, 3), saida - prof - 0.02, saida - prof, luz, ch=0)
    for i in range(montantes):
        x = -w / 2 + w * (i + 1) / (montantes + 1)
        k.caixa((0.035, h, 0.05), (x, 0, saida - prof + 0.02), mat, ch=0.008)
    if parafusos:
        for sx in (-1, 1):
            for sy in (-1, 1):
                parafuso(k, (sx * (w / 2 + borda * 0.45), sy * (h / 2 + borda * 0.45), saida), r=0.012)


def mangueira(k: Peca, pontos, r=0.03, mat=BORRACHA_PRETA, bocal=ACO, curva=None, lados=8):
    """Mangueira com um bocal em cada ponta."""
    P = np.asarray(pontos, float)
    k.tubo(P, r, mat, lados, curva=4 * r if curva is None else curva, tampas=False)
    for a, b in ((P[0], P[1]), (P[-1], P[-2])):
        d = (b - a) / np.linalg.norm(b - a)
        k.torno([(0, -r * 0.6), (r * 1.7, -r * 0.6), (r * 1.7, r * 0.8), (r * 1.35, r * 1.0), (r * 1.3, r * 2.2), (r * 0.9, r * 2.3)], a, d,
                8, bocal, 0.003)


def cabo_solto(a, b, folga, n=7):
    """Pontos de um cabo pendurado entre a e b."""
    a, b = np.asarray(a, float), np.asarray(b, float)
    t = np.linspace(0, 1, n)[:, None]
    return a + (b - a) * t - np.array([0, folga, 0]) * 4 * t * (1 - t)


def lampada(k: Peca, luz, r=0.05, mat=GRAFITE):
    """Sinaleiro redondo virado para +Z."""
    k.cilindro(r * 1.35, -0.01, r * 0.5, eixo="z", lados=12, mat=mat, ch=r * 0.15)
    k.torno([(r, r * 0.4), (r * 0.86, r * 1.0), (r * 0.45, r * 1.35), (0, r * 1.45)], eixo="z", lados=12, mat=luz, ch=0, liso=60)


def refletor(k: Peca, luz, w=0.30, h=0.16, prof=0.14, mat=GRAFITE):
    """Holofote retangular com aletas atrás, virado para +Z."""
    k.caixa((w, h, prof), (0, 0, -prof / 2), mat, ch=0.018)
    k.moldura(retangulo(w * 1.06, h * 1.1), retangulo(w * 0.86, h * 0.76), -0.012, 0.03, mat)
    k.caixa((w * 0.86, h * 0.76, 0.012), (0, 0, 0.006), luz, ch=0.002)
    if not k.nivel:
        for i in range(5):
            k.caixa((w * 0.05, h * 0.9, 0.04), (-w * 0.38 + w * 0.19 * i, 0, -prof - 0.015), mat, ch=0.003)


def listras(k: Peca, w, h, n, esp=0.006, claro=AMARELO, escuro=ESCURO):
    """Faixa de perigo no plano XY: base escura e barras inclinadas."""
    k.caixa((w, h, esp), (0, 0, esp / 2), escuro, ch=0.001)
    if k.nivel:
        k.caixa((w * 0.98, h * 0.5, esp), (0, 0, esp), claro, ch=0)
        return
    p = w / n
    for i in range(n):
        x = -w / 2 + p * i
        k.extrusao([(x, -h / 2), (x + p * 0.5, -h / 2), (min(x + p * 0.5 + h * 0.6, w / 2), h / 2), (min(x + h * 0.6, w / 2 - 0.001), h / 2)],
                   esp, esp * 2.2, claro, ch=0.0008)


def pe(k: Peca, pos, altura, r=0.05, base=0.18, mat=GRAFITE):
    """Sapata: haste e prato assentado no chão."""
    x, y, z = pos
    k.cilindro(r, 0.03, altura, (x, y, z), lados=10, mat=ACO)
    k.torno([(0, -0.03), (base, -0.03), (base, 0.03), (base * 0.55, 0.07), (r * 1.3, 0.09), (0, 0.09)], (x, y, z), lados=12, mat=mat, ch=0.01)


def parabolica(k: Peca, raio, fundura=0.28, mat=BRANCO, n=28):
    """Antena parabólica olhando para +Z, com o alimentador em tripé. Origem no fundo do prato."""
    t = np.linspace(0, 1, 5)
    frente = [(raio * x, raio * fundura * x * x) for x in t]
    costas = [(raio * x, raio * fundura * x * x - 0.035) for x in t[::-1]]
    k.torno(frente[:1] + costas[::-1] + frente[::-1], eixo="z", lados=n, mat=mat, ch=0.006, liso=40)
    foco = raio * 0.9
    k.cilindro(raio * 0.09, foco - 0.02, foco + 0.12, eixo="z", lados=10, mat=GRAFITE)
    for i in range(3):
        a = math.radians(90 + 120 * i)
        c, s = math.cos(a), math.sin(a)
        k.tubo([(raio * 0.78 * c, raio * 0.78 * s, raio * fundura * 0.6), (raio * 0.06 * c, raio * 0.06 * s, foco)], 0.013, ACO, 5)


# Letras de estêncil em grade 4x6: cada traço é uma coluna, com x, y de baixo e altura (o último zero é só separador).
_LETRAS = {
    "A": "0060 3060 0510 1510 2510 1210 2210", "B": "0060 1010 2010 1210 2210 1510 2510 3110 3310 3410",
    "C": "0060 1010 2010 3010 1510 2510 3510", "D": "0060 1010 2010 1510 2510 3140",
    "E": "0060 1010 2010 3010 1210 2210 1510 2510 3510", "G": "0060 1010 2010 3030 2210 1510 2510 3510",
    "H": "0060 3060 1210 2210", "I": "1060", "L": "0060 1010 2010 3010", "M": "0060 3060 1410 2410 1310",
    "N": "0060 3060 1310 1210 2210", "O": "0060 3060 1010 2010 1510 2510", "P": "0060 1510 2510 3320 1210 2210",
    "R": "0060 1510 2510 3310 3410 1210 2210 3020", "S": "0010 1010 2010 3020 1210 2210 0320 1510 2510 3510",
    "T": "1060 0510 2510 3510", "U": "0060 3060 1010 2010", "V": "0150 3150 1010 2010", "X": "0020 3020 1220 2220 0420 3420",
    "0": "0060 3060 1010 2010 1510 2510", "1": "1060 0410", "2": "0510 1510 2510 3320 1210 2210 0020 1010 2010 3010",
    "3": "0510 1510 2510 3060 1210 2210 0010 1010 2010", "4": "0330 1210 2210 3060", "5": "0510 1510 2510 3510 0320 1210 2210 3020 0010 1010 2010",
    "6": "0060 1010 2010 3020 1210 2210 1510 2510 3510", "7": "0510 1510 2510 3060", "8": "0060 3060 1010 2010 1210 2210 1510 2510",
    "9": "0330 1210 2210 3060 1510 2510 0010 1010 2010", "-": "1210 2210", " ": "",
}


def _barras(letra):
    """Une os quadradinhos da mesma linha ou coluna: menos triângulos."""
    celas = set()
    for c in _LETRAS[letra].split():
        x, y, h = int(c[0]), int(c[1]), int(c[2])
        celas |= {(x, y + j) for j in range(h)}
    barras = []
    while celas:
        x, y = min(celas, key=lambda c: (c[1], c[0]))
        h = 1
        while (x, y + h) in celas:
            h += 1
        w = 1
        while (x + w, y) in celas:
            w += 1
        if h >= w:
            w = 1
        else:
            h = 1
        celas -= {(x + i, y + j) for i in range(w) for j in range(h)}
        barras.append((x, y, w, h))
    return barras


def letreiro(k: Peca, texto, altura, mat=GRAFITE, saida=0.008, curva=None):
    """Texto de estêncil centrado no plano XY. `curva(x, y)` -> (P, N) assenta numa superfície."""
    if k.nivel:
        return
    q = altura / 6
    larg = len(texto) * 5 * q - q
    P, N, F = [], [], []
    for i, letra in enumerate(texto):
        for x, y, w, h in _barras(letra):
            x0, y0 = -larg / 2 + (i * 5 + x) * q, -altura / 2 + y * q
            b = len(P)
            for dx, dy in ((0, 0), (w * q, 0), (w * q, h * q), (0, h * q)):
                if curva is None:
                    P.append((x0 + dx, y0 + dy, saida))
                    N.append((0, 0, 1))
                else:
                    p, n = curva(x0 + dx, y0 + dy)
                    P.append(p + n * saida)
                    N.append(n)
            F += [(b, b + 1, b + 2), (b, b + 2, b + 3)]
    k.add(P, N, F, mat)


def dobradica(k: Peca, comp=0.16, r=0.018, mat=FERRO):
    """Ao longo de Y, no plano XY."""
    for y0 in (-1, 0, 1):
        k.cilindro(r, y0 * comp / 3 - comp / 6.4, y0 * comp / 3 + comp / 6.4, (0, 0, r * 0.6), lados=8, mat=mat, ch=0.002)
    for x in (-1, 1):
        k.caixa((comp * 0.32, comp * 0.9, 0.008), (x * comp * 0.2, 0, 0.004), mat, ch=0.002)


def tela(k: Peca, w, h, luz, mat=ESCURO, prof=0.05, linhas=3):
    """Visor: caixa escura com moldura e barras acesas."""
    k.caixa((w * 1.16, h * 1.2, prof), (0, 0, prof / 2), mat, ch=0.008)
    if k.nivel:
        k.caixa((w * 0.9, h * 0.8, 0.004), (0, 0, prof + 0.002), luz, ch=0)
        return
    for i in range(linhas):
        c = (0.86, 0.55, 0.72, 0.4)[i % 4]
        k.caixa((w * c, h * 0.5 / linhas, 0.004), (-w * (0.9 - c) / 2, h * (0.38 - 0.84 * (i + 0.5) / linhas) + 0.04 * h, prof + 0.003), luz, ch=0)
