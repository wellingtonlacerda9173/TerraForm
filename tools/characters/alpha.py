"""Alfa: predador de caçada, esguio e alto de ombro, com vela de espinhos, caveira comprida e marcas de luta.

    python alpha.py [--saida pasta] [--rascunho]

Desenhado em metade do tamanho real (FATOR). Frente em +Z. É o único assimétrico: o corno direito está
quebrado e cada omoplata tem as suas cicatrizes.
"""

from __future__ import annotations

import math
import sys
from pathlib import Path

import numpy as np

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))

from forja.bicho import (ANEIS_CALHA, BRASA, BRASA_FUNDA, CASCA_MEMBRO, CASCO, CASCO_CLARO, CASCO_FUNDO, GARRA, LAMINA, MUSCULO,
                         MUSCULO_FUNDO, OSSO_CLARO, OSSO_VELHO, Bicho, Volta, aduelas, ao_longo, ao_redor, calha, executar, feixes,
                         fundir, irradiar, laminado, manchado, par, poeira, pousar, quilha, rampa, raso, redonda, somar, varrer)
from forja.esqueleto import Esqueleto, corrente
from forja.montagem import CARNE, EMISSIVO, OSSO, QUITINA
from forja.sdf import Eixo, base, chanfrar, curva, elipsoide, intersecao, loft, tubo, unitario, vec

FATOR = 2.0
ALTURA = 3.0

# Quadril, joelho, calcanhar, bola do pé e ponta: anda na ponta dos dedos.
DIANTEIRA = (vec(0.165, 0.905, 0.270), vec(0.238, 0.610, 0.120), vec(0.225, 0.235, 0.235), vec(0.232, 0.048, 0.285), vec(0.236, 0.0, 0.440))
TRASEIRA = (vec(0.125, 0.865, -0.420), vec(0.212, 0.625, -0.225), vec(0.200, 0.325, -0.560), vec(0.206, 0.048, -0.465), vec(0.210, 0.0, -0.320))

DORSO = curva([(0, 0.905, -0.585), (0, 0.915, -0.420), (0, 0.945, -0.160), (0, 0.930, 0.100), (0, 0.945, 0.300), (0, 1.000, 0.430)], 23)
TRONCO = fundir(varrer(DORSO, redonda(28), [0.065, 0.130, 0.100, 0.155, 0.165, 0.105], (0, 1, 0), espessura=[0.075, 0.140, 0.112, 0.215, 0.215, 0.120])[0],
                elipsoide((0.115, 0.960, 0.270), (0.085, 0.165, 0.140)).simetrico(), elipsoide((0.095, 0.880, -0.425), (0.080, 0.135, 0.140)).simetrico(), k=0.06)

CRANIO0 = vec(0, 1.075, 0.660)
OLHAR = unitario((0, -0.30, 1))
R_CRANIO = base(OLHAR, (0, 1, 0))
CRANIO = loft([(-0.050, 0.058, 0.062), (0.040, 0.086, 0.082, 0, 0.0, 2.3), (0.130, 0.078, 0.068, 0, -0.002, 2.5), (0.240, 0.050, 0.050, 0, -0.012, 2.6), (0.360, 0.040, 0.040, 0, -0.022, 2.5),
               (0.440, 0.024, 0.026, 0, -0.032, 2.2)], CRANIO0, R_CRANIO, borda=0.012)
PEITO = vec(0, 0.900, 0.470)


def no_cranio(t, x, y):
    return CRANIO0 + OLHAR * t + R_CRANIO[:, 2] * y + vec(x, 0, 0)


def esqueleto() -> Esqueleto:
    e = Esqueleto()
    e.osso("root", None, (0, 0, 0), (0, 0.2, 0))
    e.osso("pelvis", "root", (0, 0.905, -0.400), (0, 0.945, -0.180), (0, 1, 0))
    e.osso("spine0", "pelvis", (0, 0.945, -0.180), (0, 0.945, 0.060), (0, 1, 0))
    e.osso("spine1", "spine0", (0, 0.945, 0.060), (0, 0.985, 0.370), (0, 1, 0))
    e.osso("neck", "spine1", (0, 0.985, 0.370), (0, 1.095, 0.520), (0, 1, 0))
    e.osso("neck1", "neck", (0, 1.095, 0.520), CRANIO0, (0, 1, 0))
    e.osso("head", "neck1", CRANIO0, no_cranio(0.44, 0, 0), (0, 1, 0))
    e.osso("jaw_l", "head", no_cranio(0.020, 0.062, -0.055), no_cranio(0.420, 0.012, -0.085), (0, 1, 0))
    cauda = [(0, 0.905, -0.560), (0, 0.845, -0.780), (0, 0.815, -1.010), (0, 0.860, -1.230), (0, 0.980, -1.410)]
    for i in range(4):
        e.osso(f"tail{i}", f"tail{i - 1}" if i else "pelvis", cauda[i], cauda[i + 1], (0, 1, 0))
    for n, (a, b, c, d, f), pai, raiz in (("leg0", DIANTEIRA, "spine1", (0.070, 0.985, 0.260)), ("leg2", TRASEIRA, "pelvis", (0.050, 0.900, -0.410))):
        e.osso(n + "_hip", pai, raiz, a, (0, 0, 1))
        e.osso(n + "_upper", n + "_hip", a, b)
        e.osso(n + "_lower", n + "_upper", b, c)
        e.osso(n + "_foot", n + "_lower", c, d)
        e.osso(n + "_toe", n + "_foot", d, f, (0, 1, 0))
    e.encaixe("socket_eye_l", "head", no_cranio(0.150, 0.074, 0.014), (0.75, 0.05, 0.65))
    e.espelhar()
    e.encaixe("socket_muzzle", "head", no_cranio(0.400, 0, -0.070), OLHAR)
    e.encaixe("socket_core", "spine1", PEITO, (0, -0.15, 1), radius=0.090)
    e.encaixe("socket_hit", "spine1", (0, 0.930, 0.120), (0, 0, 1), radius=0.300)
    return e


def tronco(m: Bicho):
    e = m.esq
    pele = corrente(e, ["tail0", "pelvis", "spine0", "spine1", "neck"], [0.05, 0.08, 0.08, 0.05], normais=[(0, 0, 1)] * 4)
    c = m.casca("tronco", 0.007, "centro", pele, CARNE, manchado(MUSCULO_FUNDO), peso=0.8, minimo=2300, quina=62, esconder=0.012)
    c.peca(TRONCO)
    # Brasa entre as costelas, do ombro à cintura.
    for i, z in enumerate((0.105, 0.040, -0.025, -0.085)):
        pts, _ = ao_redor(TRONCO, (0, 0.935, z), (0, 0, 1), 62, 128, 0.0, 11, -0.045, 0.30)
        c.corte(intersecao(tubo(pts, 0.0105 * np.array([0.2, 0.6, 0.85, 1, 1, 1, 1, 1, 0.85, 0.6, 0.2])), raso(TRONCO, 0.014)).simetrico(), material=EMISSIVO,
                cor=irradiar(pts[3], 0.15, [BRASA, BRASA, BRASA_FUNDA]))
    for i, z in enumerate((0.150, 0.072, 0.008, -0.055, -0.112)):
        pts, _ = ao_redor(TRONCO, (0, 0.935, z), (0, 0, 1), 30, 158, 0.006, 13, -0.055, 0.30)
        m.varrida(f"costela{i}", "spine1" if z > 0.06 else "spine0", pts, redonda(7), [0.008, 0.015, 0.017, 0.017, 0.014, 0.004], (0, 0, 1), OSSO, manchado(OSSO_VELHO), quina=60, esconder=None)
    # Peito: a brasa atrás de uma grade de costelas soltas.
    frente = elipsoide(PEITO + vec(0, 0.005, -0.055), (0.070, 0.120, 0.055))
    m.casca("nucleo", 0.006, "centro", "spine1", EMISSIVO, irradiar(PEITO, 0.16, [(255, 170, 84), BRASA, (170, 66, 20), BRASA_FUNDA]), peso=1.0, minimo=220, quina=80, esconder=None).peca(frente)
    for i, y in enumerate((0.105, 0.055, 0.005, -0.045, -0.092)):
        w = 0.135 - 0.012 * abs(i - 1.5)
        pts = curva([PEITO + vec(w, y + 0.030, -0.125), PEITO + vec(w * 0.80, y + 0.018, -0.040), PEITO + vec(w * 0.42, y, 0.016), PEITO + vec(0.012, y - 0.022, 0.034)], 9)
        m.varrida(f"grade{i}", "spine1", pts, CASCA_MEMBRO, [0.018, 0.017, 0.013, 0.004], (0, 0.2, 1), OSSO, ao_longo(pts, [CASCO_FUNDO, OSSO_VELHO, OSSO_CLARO]), quina=45, esconder=None)
    quilha_ = curva([(0, 0.985, 0.485), (0, 0.900, 0.512), (0, 0.790, 0.440), (0, 0.735, 0.300), (0, 0.735, 0.120)], 13)
    em, raios = aduelas(5, 0.022)
    m.varrida("esterno", "spine1", quilha_, CASCA_MEMBRO, raios, (0, -0.3, 1), OSSO, manchado(OSSO_VELHO), "unico", quina=42, esconder=None, em=em)
    # Cintura: anéis de quitina que deixam o corpo dobrar.
    v = Volta((0, 0.930, 0), (0, 0, 1), 0.12, lado=(1, 0, 0))
    for i, z in enumerate((-0.120, -0.185, -0.250)):
        m.blindagem(f"cinta{i}", "spine0" if i == 0 else "pelvis", TRONCO, v.mascara(par([(0.0, z + 0.030), (0.090, z + 0.045), (0.200, z + 0.030), (0.245, z - 0.020), (0.150, z - 0.045), (0.060, z - 0.040), (0.0, z - 0.070)])),
                    somar(rampa((0, 0, z + 0.03), (0, 0, -1), 0.09, 0.004, 0.024), quilha((0, 0, 0), (1, 0, 0), 0.03, 0.014)), 0.016, 0.005, voxel=0.006, modo="centro", peso=1.0, minimo=260, esconder=None)


def gume(p, d, comprimento, abertura):
    """Rasgo de garra: reto, fundo no meio, com as pontas finas."""
    p, d, w = vec(p), unitario(d), unitario(abertura)
    return [[p + w * k * 0.036 + d * comprimento * t * (1 - 0.12 * abs(k)) for t in (-0.5, -0.2, 0.15, 0.5)] for k in (-1, 0, 1)]


def omoplatas(m: Bicho):
    """Placa alta do ombro, uma casca por lado: a esquerda foi rasgada, a direita perdeu a ponta."""
    for s in (1, -1):
        lado = "l" if s > 0 else "r"
        v = Volta((0, 0.930, 0), (0, 0, 1), 0.17, lado=(s, 0, 0))
        contorno = [(0.050, 0.385), (0.150, 0.420), (0.265, 0.370), (0.330, 0.285), (0.300, 0.190), (0.225, 0.120), (0.120, 0.075), (0.050, 0.030)]
        if s < 0:
            contorno = [(0.050, 0.385), (0.150, 0.420), (0.265, 0.370), (0.330, 0.285), (0.300, 0.190), (0.240, 0.195), (0.205, 0.150), (0.150, 0.175), (0.110, 0.130), (0.050, 0.125)]
        relevo = somar(rampa((0, 0, 0.42), (0, 0.15, -1), 0.38, 0.012, 0.062), quilha((s * 0.13, 1.06, 0), (s, -0.75, 0), 0.035, 0.024), laminado((0, 1.0, 0.42), (0, 0.25, -1), 0.125, 0.012, 0.35))
        c = m.blindagem(f"omoplata_{lado}", "spine1", TRONCO, v.mascara(chanfrar(contorno, 0.010)), relevo, 0.026, 0.008, voxel=0.0055, modo="unico", peso=1.7, minimo=640, lascas=0.25, esconder=None,
                        cor=manchado(CASCO, topo=(0.90, 1.20, CASCO_CLARO)))
        placa = c.pecas[0].campo
        rasgos = gume((s * 0.6, 1.000, 0.265), (0, -0.62, -0.78), 0.215, (0, 0.78, -0.62)) if s > 0 else gume((s * 0.6, 1.020, 0.300), (0, -0.90, 0.35), 0.150, (0, 0.35, 0.90))[1:2]
        for r in rasgos:
            pts = pousar(placa, r, (-s, 0, 0))
            c.corte(tubo(pts, [0.001, 0.0080, 0.0095, 0.001]), material=CARNE, cor=(118, 62, 44))


def vela(m: Bicho):
    """Espinhos ósseos sobre o ombro: a silhueta do Alfa. O quarto foi partido."""
    topo = [(0.395, 0.150), (0.330, 0.270), (0.255, 0.375), (0.180, 0.235), (0.105, 0.395), (0.025, 0.320), (-0.055, 0.245), (-0.135, 0.175), (-0.215, 0.120), (-0.300, 0.080)]
    ys = pousar(TRONCO, [(0, 1.6, z) for z, _ in topo], (0, -1, 0))[:, 1]
    pele = corrente(m.esq, ["pelvis", "spine0", "spine1"], [0.05, 0.05], normais=[(0, 0, 1)] * 2)
    linha = [(0, y + 0.004, z) for y, (z, _) in zip(ys, topo)]
    m.varrida("espinha", pele, [(0, linha[0][1] - 0.05, 0.450)] + linha + [(0, linha[-1][1] - 0.030, -0.400)], CASCA_MEMBRO, [0.015, 0.032, 0.038, 0.036, 0.030, 0.026, 0.014], (0, 1, 0), QUITINA, manchado(CASCO_FUNDO), "unico", n=23,
              quina=45, esconder=None)
    for i, ((z, h), y) in enumerate(zip(topo, ys)):
        tomba = 0.30 + 0.05 * i
        esp = curva([(0, y - 0.012, z), (0, y + h * 0.40, z - h * tomba * 0.22), (0, y + h * 0.75, z - h * tomba * 0.65), (0, y + h, z - h * tomba * 1.25)], 9)
        r = 0.022 + 0.055 * h
        partido = i == 3
        m.varrida(f"espinho{i}", "spine1" if z > 0.06 else "spine0" if z > -0.18 else "pelvis", esp, LAMINA, [(0, r * 1.2), (0.25, r), (0.7, r * 0.62), (1, r * 0.50 if partido else 0)], (0, 0.25, 1), OSSO,
                  ao_longo(esp, [CASCO_FUNDO, CASCO_FUNDO, OSSO_VELHO, OSSO_VELHO if partido else OSSO_CLARO]), "unico", quina=36, esconder=None, peso=1.4, espessura=[(0, r * 1.5), (0.25, r * 1.2), (0.7, r * 0.75), (1, r * 0.45 if partido else 0)])


def cabeca(m: Bicho):
    e = m.esq
    pele = corrente(e, ["spine1", "neck", "neck1", "head"], [0.05, 0.05, 0.035])
    pescoco = curva([(0, 0.950, 0.330), (0, 1.030, 0.440), (0, 1.095, 0.540), (0, 1.080, 0.640), no_cranio(0.020, 0, 0)], 13)
    m.varrida("pescoco", pele, pescoco, feixes(16, 5, 0.10), [0.150, 0.110, 0.080, 0.068, 0.056], (0, 1, 0), CARNE, manchado(MUSCULO), "unico", quina=75, esconder=None, espessura=[0.170, 0.130, 0.096, 0.076, 0.058])
    gola = varrer(pescoco, redonda(20), [0.156, 0.116, 0.086, 0.074, 0.062], (0, 1, 0), espessura=[0.176, 0.136, 0.102, 0.082, 0.064])[0]
    for i, (k, osso, w) in enumerate(((2.0, "spine1", 0.150), (4.6, "neck", 0.120), (6.8, "neck", 0.100), (8.8, "neck1", 0.088))):
        p = np.array([np.interp(k, np.arange(13), pescoco[:, j]) for j in range(3)])
        d = unitario(pescoco[min(int(k) + 1, 12)] - pescoco[int(k)])
        v = Volta(p, d, 0.10, cima=(0, 1, 0), lado=(1, 0, 0))
        m.blindagem(f"nuca{i}", osso, gola, v.mascara(par([(0.0, 0.060), (w * 0.6, 0.050), (w, 0.010), (w * 0.8, -0.045), (w * 0.35, -0.035), (0.0, -0.075)])),
                    somar(rampa(p + d * 0.06, -d, 0.13, 0.002, 0.026), quilha((0, 0, 0), (1, 0, 0), 0.028, 0.016)), 0.018, 0.006, voxel=0.0055, modo="centro", peso=1.1, minimo=240, esconder=None)
    # Caveira: `unico`, porque a cicatriz só corta o lado direito.
    c = m.casca("cranio", 0.0045, "unico", "head", OSSO, manchado(OSSO_VELHO, 0.28), peso=1.9, minimo=1700, quina=45, esconder=None)
    c.peca(CRANIO)
    for t, y, L in ((0.165, 0.004, 0.027), (0.115, 0.012, 0.024), (0.070, 0.018, 0.019)):
        pts = pousar(CRANIO, [no_cranio(t + L, 0.30, y - 0.013), no_cranio(t, 0.30, y), no_cranio(t - L, 0.30, y + 0.010)], (-1, 0, 0))
        c.corte(intersecao(tubo(pts, [0.0035, 0.0080, 0.0040]), raso(CRANIO, 0.014)).simetrico(), material=EMISSIVO, cor=BRASA)
    for x, t0, t1 in ((0.016, 0.395, 0.340), (0.030, 0.290, 0.215)):
        pts = pousar(CRANIO, [no_cranio(t0, x, 0.30), no_cranio((t0 + t1) / 2, x * 1.15, 0.30), no_cranio(t1, x, 0.30)], -R_CRANIO[:, 2])
        c.corte(tubo(pts, [0.003, 0.0075, 0.002]).simetrico(), material=CARNE, cor=(34, 22, 20))
    corte = pousar(CRANIO, [no_cranio(0.060, -0.018, 0.30), no_cranio(0.130, -0.040, 0.30), no_cranio(0.215, -0.046, 0.30)], -R_CRANIO[:, 2])
    c.corte(tubo(np.vstack([corte, pousar(CRANIO, [no_cranio(0.265, -0.30, 0.005)], (1, 0, 0))]), [0.001, 0.0075, 0.0085, 0.001]), material=CARNE, cor=(112, 60, 44))
    for nome, linha, r in (("sobrolho", [(0.255, 0.030, 0.034), (0.185, 0.064, 0.042), (0.100, 0.088, 0.048), (0.000, 0.080, 0.052)], [0.006, 0.013, 0.017, 0.013]),
                           ("zigoma", [(0.270, 0.050, -0.022), (0.180, 0.082, -0.030), (0.085, 0.100, -0.024), (-0.010, 0.082, -0.010)], [0.006, 0.012, 0.015, 0.011])):
        m.varrida(nome, "head", curva([no_cranio(*q) for q in linha], 10), CASCA_MEMBRO, r, (0.4, 1, 0), OSSO, manchado(OSSO_VELHO), quina=48, esconder=None, peso=1.4)
    nariz = [no_cranio(t, 0, y) for t, y in ((0.385, 0.012), (0.300, 0.030), (0.200, 0.046), (0.100, 0.076), (0.000, 0.080), (-0.060, 0.058))]
    m.varrida("cumeeira", "head", nariz, CASCA_MEMBRO, [0.006, 0.012, 0.016, 0.024, 0.028, 0.012], R_CRANIO[:, 2], QUITINA, manchado(CASCO), "unico", quina=42, esconder=None, peso=1.3)
    # Cornos varridos para trás; o direito parou no meio.
    for s in (1, -1):
        pts = curva([no_cranio(*q) * [s, 1, 1] for q in ((0.055, 0.050, 0.050), (0.000, 0.105, 0.110), (-0.120, 0.150, 0.185), (-0.270, 0.150, 0.290), (-0.400, 0.105, 0.430))], 17)
        if s < 0:
            pts = pts[:8]
        r = np.interp(np.linspace(0, 1, len(pts)) * (1 if s > 0 else 7 / 16), [0, 0.15, 0.5, 0.85, 1], [0.030, 0.034, 0.025, 0.012, 0.0])
        if s < 0:
            r[-1] *= 0.42  # lascado, não serrado
        m.varrida(f"corno_{'l' if s > 0 else 'r'}", "head", pts, CORNO, r, (0, 1, 0.3), OSSO, ao_longo(pts, [CASCO_FUNDO, CASCO_FUNDO, OSSO_VELHO, OSSO_CLARO] if s > 0 else [CASCO_FUNDO, CASCO_FUNDO, OSSO_VELHO]), "unico",
                  quina=40, esconder=None, peso=1.5)
    for i, (t, x, y, L) in enumerate(((0.020, 0.080, 0.020, 0.170), (0.010, 0.082, -0.020, 0.120))):
        p = no_cranio(t, x, y)
        pts = curva([p, p + vec(0.045, 0.014, -L * 0.45), p + vec(0.045, 0.040, -L)], 7)
        m.varrida(f"farpa{i}", "head", pts, GARRA, [0.018, 0.014, 0.0], (0, 1, 0), cor=ao_longo(pts, [CASCO_FUNDO, OSSO_VELHO, OSSO_CLARO]), esconder=None)
    # Mandíbula partida ao meio: cada metade abre para o seu lado.
    linha = curva([no_cranio(0.000, 0.066, -0.040), no_cranio(0.090, 0.080, -0.082), no_cranio(0.220, 0.056, -0.094), no_cranio(0.340, 0.036, -0.092), no_cranio(0.430, 0.012, -0.082)], 12)
    c = m.varrida("mandibula", "jaw_l", linha, CASCA_MEMBRO, [0.018, 0.026, 0.019, 0.014, 0.006], (0.5, -1, 0), OSSO, ao_longo(linha, [CASCO_FUNDO, OSSO_VELHO, OSSO_VELHO, OSSO_CLARO]), quina=42, esconder=None, peso=1.5)
    for i, t in ((5, 0.026), (6, 0.034), (7, 0.028), (8, 0.036), (9, 0.028), (10, 0.050)):
        p = linha[i]
        m.varrida("", "jaw_l", [p, p + R_CRANIO[:, 2] * t * 0.55 + vec(0.005, 0, 0), p + R_CRANIO[:, 2] * t - OLHAR * 0.007], redonda(5), [0.0085, 0.0062, 0], (0, 0, 1), casca=c, cor=OSSO_CLARO)
    for i, (t, x, L) in enumerate(((0.425, 0.016, 0.062), (0.385, 0.030, 0.034), (0.345, 0.036, 0.046), (0.305, 0.041, 0.030), (0.265, 0.046, 0.038), (0.225, 0.051, 0.026))):
        p = no_cranio(t, x, -0.046 + 0.02 * t)
        m.varrida(f"presa{i}", "head", [p, p - R_CRANIO[:, 2] * L * 0.5 + OLHAR * 0.006, p - R_CRANIO[:, 2] * L - OLHAR * 0.004], redonda(5), [0.0095, 0.0070, 0], (0, 0, 1), cor=OSSO_CLARO, esconder=None)
    m.casca("goela", 0.006, "centro", "head", CARNE, manchado(MUSCULO), peso=0.8, minimo=260, quina=70, esconder=None).peca(
        fundir(elipsoide(no_cranio(0.120, 0, -0.058), (0.056, 0.030, 0.150), base(R_CRANIO[:, 2], OLHAR)), elipsoide(no_cranio(0.010, 0, -0.030), (0.070, 0.055, 0.060)), k=0.03))
    brasa = [no_cranio(t, 0, -0.092 + 0.010 * (t > 0.2)) for t in (0.030, 0.090, 0.160, 0.230)]
    m.varrida("brasa_goela", "head", brasa, redonda(6), [0.002, 0.012, 0.010, 0.0], (0, 1, 0), EMISSIVO, irradiar(brasa[1], 0.14, [BRASA, BRASA, BRASA_FUNDA]), "unico", quina=70, esconder=None)


CORNO = np.array([(0, 1.0), (0.60, 0.72), (0.92, 0.12), (0.62, -0.62), (0, -0.86), (-0.62, -0.62), (-0.92, 0.12), (-0.60, 0.72)])


def cauda(m: Bicho):
    e = m.esq
    pele = corrente(e, ["pelvis", "tail0", "tail1", "tail2", "tail3"], [0.05, 0.05, 0.045, 0.04], normais=[(0, 0, -1), None, None, None])
    linha = curva([(0, 0.915, -0.500), (0, 0.895, -0.620), (0, 0.845, -0.780), (0, 0.815, -1.010), (0, 0.860, -1.230), (0, 0.975, -1.400)], 21)
    m.varrida("cauda", pele, linha, feixes(10, 2, 0.08), [0.090, 0.066, 0.050, 0.038, 0.030, 0.018], (0, 1, 0), CARNE, manchado(MUSCULO_FUNDO), "unico", quina=75, esconder=None)
    ossos = [e[f"tail{i}"] for i in range(4)]
    for i, u in enumerate(np.linspace(0.12, 0.93, 12)):
        k = u * 20
        p, q = (np.array([np.interp(j, np.arange(21), linha[:, a]) for a in range(3)]) for j in (k, min(k + 0.6, 20)))
        d = unitario(q - p)
        cima = unitario(np.cross(d, (1, 0, 0)))
        cima = cima if cima[1] > 0 else -cima
        r = float(np.interp(u, [0, 0.3, 0.7, 1], [0.088, 0.066, 0.042, 0.026]))
        dono = max((o for o in ossos if o.cabeca[2] >= p[2] - 1e-6), key=lambda o: -o.cabeca[2], default=None)
        telha = curva([p - d * 0.028, p + d * 0.014 + cima * 0.004, p + d * 0.052 + cima * 0.016, p + d * 0.082 + cima * (0.030 + 0.20 * r)], 5)
        m.varrida(f"telha{i}", dono.nome if dono else "pelvis", telha, CASCA_MEMBRO, [r * 0.72, r * 1.02, r * 1.02, r * 0.35], cima, QUITINA, manchado(CASCO), "unico", quina=42, esconder=None)
    foice = curva([(0, 0.945, -1.365), (0, 1.010, -1.440), (0, 1.140, -1.500), (0, 1.300, -1.470)], 10)
    m.varrida("foice", "tail3", foice, LAMINA, [0.020, 0.040, 0.030, 0.0], (0, -0.2, 1), OSSO, ao_longo(foice, [CASCO_FUNDO, OSSO_VELHO, OSSO_CLARO]), "unico", quina=36, esconder=None, peso=1.4, espessura=[0.024, 0.055, 0.036, 0.0])


def perna(m: Bicho, n, pontos, raiz, raios, coxa, dedos):
    """Carne contínua da raiz ao pé; calhas rígidas, esporão e dedos em garra."""
    e = m.esq
    a, b, c, d, f = pontos
    pele = corrente(e, [n + "_hip", n + "_upper", n + "_lower", n + "_foot", n + "_toe"], [0.06, 0.05, 0.035, 0.022])
    linha = curva([raiz, a, a + (b - a) * 0.5, b - (b - a) * 0.08, b + (c - b) * 0.08, b + (c - b) * 0.5, c, c + (d - c) * 0.5, d, d + (f - d) * 0.35], 24)
    m.varrida(f"{n}_carne", pele, linha, feixes(12, 3, 0.09, 0.6), raios, (0, 0, 1), CARNE, manchado(MUSCULO), quina=75, esconder=None)
    # Coxa: gota de quitina, laminada para trás.
    cx = Eixo(a, b, (1, 0, 0.15))
    molde = varrer([cx(-0.07), cx(0.05), cx(cx.L * 0.6), cx(cx.L * 1.02)], redonda(20), coxa, cx.R[:, 2])[0]
    r = coxa[1]
    v = Volta(cx.a, cx.R[:, 1], r, cima=cx.R[:, 2])
    m.blindagem(f"{n}_coxa", n + "_upper", molde, v.mascara(chanfrar([(-0.95 * r, -0.050), (0.0, -0.095), (0.95 * r, -0.050), (1.25 * r, 0.050), (0.85 * r, cx.L * 0.55), (0.15 * r, cx.L * 0.98), (-0.60 * r, cx.L * 0.60), (-1.20 * r, 0.060)], 0.010)),
                somar(rampa(cx(-0.09), cx.R[:, 1], cx.L + 0.08, 0.004, 0.030), quilha(cx.a, cx.R[:, 0], 0.030, 0.018), laminado(cx.a, cx.R[:, 1], 0.090, 0.009)), 0.020, 0.006, voxel=0.0055, peso=1.4, minimo=460, lascas=0.2, esconder=None)
    # Canela e metatarso.
    for nome, p, q, osso, k in (("canela", b, c, "_lower", (0.050, 0.056, 0.040, 0.037)), ("metatarso", c, d, "_foot", (0.036, 0.037, 0.031, 0.037))):
        x = Eixo(p, q, (0.15 * np.sign(b[0]), 0, 1))
        trilho = [x(0.012, 0, 0.004), x(x.L * 0.35, 0, 0.011), x(x.L * 0.65, 0, 0.008), x(x.L * 0.98, 0, 0.004)]
        m.varrida(f"{n}_{nome}", n + osso, trilho, CASCA_MEMBRO, calha(*k), x.R[:, 2], QUITINA, ao_longo(trilho, [CASCO_FUNDO, CASCO, CASCO, CASCO_CLARO]), quina=42, esconder=None, em=ANEIS_CALHA, peso=1.3)
    # Tendão atrás da canela, esporão no cotovelo ou jarrete.
    x = Eixo(b, c, (0, 0, -1))
    tendao = curva([x(0.030, 0, 0.020), x(x.L * 0.30, 0, 0.056), x(x.L * 0.75, 0, 0.044), x(x.L * 0.99, 0, 0.018)], 8)
    m.varrida(f"{n}_tendao", n + "_lower", tendao, redonda(6), [0.018, 0.012, 0.010, 0.014], (1, 0, 0), CARNE, manchado(MUSCULO), quina=75, esconder=None)
    frente = n == "leg0"
    p, tras = (b, unitario((0.20, 0.30, -1))) if frente else (c, unitario((0.05, 0.55, -1)))
    esporao = curva([p - tras * 0.010, p + tras * 0.070, p + tras * 0.135 + vec(0, 0.030, 0), p + tras * 0.185 + vec(0, 0.085, 0)], 8)
    m.varrida(f"{n}_esporao", n + ("_lower" if frente else "_foot"), esporao, GARRA, [0.030, 0.026, 0.016, 0.0], (0, 1, 0), cor=ao_longo(esporao, [CASCO_FUNDO, OSSO_VELHO, OSSO_CLARO]), esconder=None, peso=1.2)
    patela = [b + vec(0, 0.050, 0.030), b + vec(0, 0.010, 0.056), b + vec(0, -0.050, 0.042)] if not frente else [b + vec(0.020, 0.040, -0.030), b + vec(0.026, 0.0, -0.045), b + vec(0.020, -0.050, -0.034)]
    m.varrida(f"{n}_patela", n + "_lower", patela, CASCA_MEMBRO, [0.018, 0.036, 0.014], (0, 0, 1) if not frente else (0.3, 0, -1), OSSO, manchado(OSSO_VELHO), n=6, quina=45, esconder=None)
    m.casca(f"{n}_anel", 0.006, "lado", n + "_foot", OSSO, manchado(OSSO_VELHO), quina=42, esconder=None).torno([(0.024, -0.016), (0.042, -0.014), (0.046, 0.0), (0.041, 0.014), (0.024, 0.016)], c + (d - c) * 0.10, d - c, 12)
    for i, (g, L, k) in enumerate(dedos):
        g = math.radians(g)
        rumo = vec(math.sin(g), 0, math.cos(g))
        o = vec(d[0], 0, d[2])
        dedo = curva([o + rumo * 0.004 + vec(0, 0.052, 0), o + rumo * L * 0.42 + vec(0, 0.060, 0), o + rumo * L * 0.78 + vec(0, 0.034, 0), o + rumo * L + vec(0, 0.002, 0)], 8)
        m.varrida(f"{n}_dedo{i}", n + "_toe", dedo, GARRA, [(0, 0.024 * k), (0.35, 0.029 * k), (0.70, 0.019 * k), (1, 0.0)], (0, 1, 0), cor=ao_longo(dedo, [CASCO_FUNDO, OSSO_VELHO, OSSO_CLARO]), esconder=None)
    if frente:  # polegar em foice, erguido do chão: a arma do bote
        p = d + vec(-0.026, 0.045, 0.0)
        foice = curva([p, p + vec(-0.030, 0.045, 0.050), p + vec(-0.036, 0.040, 0.125), p + vec(-0.026, -0.020, 0.175)], 9)
        m.varrida(f"{n}_foice", n + "_foot", foice, LAMINA, [0.018, 0.026, 0.020, 0.0], (0, 1, 0), cor=ao_longo(foice, [CASCO_FUNDO, OSSO_VELHO, OSSO_CLARO]), esconder=None, peso=1.2)


def pernas(m: Bicho):
    perna(m, "leg0", DIANTEIRA, vec(0.105, 0.985, 0.265), [(0, 0.085), (0.12, 0.092), (0.24, 0.078), (0.34, 0.052), (0.42, 0.048), (0.55, 0.042), (0.70, 0.030), (0.85, 0.028), (1, 0.030)], [0.075, 0.098, 0.074, 0.046],
          ((-24, 0.155, 1.0), (4, 0.175, 1.1), (34, 0.150, 1.0), (172, 0.070, 0.7)))
    perna(m, "leg2", TRASEIRA, vec(0.075, 0.905, -0.420), [(0, 0.085), (0.10, 0.098), (0.22, 0.080), (0.32, 0.054), (0.40, 0.048), (0.55, 0.040), (0.70, 0.028), (0.85, 0.026), (1, 0.028)], [0.080, 0.104, 0.078, 0.048],
          ((-20, 0.140, 0.95), (8, 0.158, 1.05), (36, 0.136, 0.95), (180, 0.060, 0.7)))
    # Garupa: placa que cobre a raiz da coxa.
    v = Volta((0, 0.900, 0), (0, 0, 1), 0.14, lado=(1, 0, 0))
    m.blindagem("garupa", "pelvis", TRONCO, v.mascara(chanfrar([(0.030, -0.290), (0.120, -0.270), (0.215, -0.330), (0.235, -0.430), (0.160, -0.540), (0.060, -0.600), (0.030, -0.560)], 0.010)),
                somar(rampa((0, 0, -0.27), (0, 0, -1), 0.32, 0.008, 0.042), quilha((0.09, 1.0, 0), (1, -0.7, 0), 0.030, 0.018), laminado((0, 0.95, -0.27), (0, 0, -1), 0.105, 0.010, 0.4)), 0.022, 0.007, voxel=0.0055, peso=1.3, minimo=520, lascas=0.2, esconder=None)


def construir(grosseiro=1.0) -> Bicho:
    m = Bicho("alpha", esqueleto(), poeira(1.5), grosseiro)
    for parte in (tronco, omoplatas, vela, cabeca, cauda, pernas):
        parte(m)
    return m


if __name__ == "__main__":
    executar("alpha", construir, FATOR, ALTURA, 26000, 6000)
