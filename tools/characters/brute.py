"""Bruto: quadrúpede blindado, massa na frente, com o morteiro vivo (glândula) nas costas.

    python brute.py [--saida pasta] [--rascunho]

Desenhado em 2/3 do tamanho real (FATOR). Frente em +Z; o que tem par é desenhado só em +X.
"""

from __future__ import annotations

import math
import sys
from pathlib import Path

import numpy as np

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))

from forja.bicho import (BRASA, BRASA_FUNDA, CASCA_MEMBRO, CASCO, CASCO_CLARO, CASCO_FUNDO, GARRA, GASTO, MUSCULO,
                         MUSCULO_FUNDO, OSSO_CLARO, OSSO_VELHO, Bicho, Volta, ao_longo, ao_redor, executar, feixes, fundir, irradiar,
                         janela, manchado, par, poeira, pousar, quilha, rampa, raso, redonda, somar, varrer)
from forja.esqueleto import Esqueleto, corrente
from forja.montagem import CARNE, EMISSIVO, OSSO, QUITINA
from forja.sdf import (Eixo, base, chanfrar, curva, elipsoide, intersecao, loft, semiespaco, tubo, unitario, vec)

FATOR = 1.52
ALTURA = 2.0

# Quadril, joelho, tornozelo e centro da sola: dianteira e traseira.
DIANTEIRA = (vec(0.330, 0.800, 0.270), vec(0.440, 0.490, 0.150), vec(0.440, 0.170, 0.270), vec(0.445, 0.0, 0.300))
TRASEIRA = (vec(0.205, 0.690, -0.560), vec(0.290, 0.430, -0.420), vec(0.280, 0.185, -0.610), vec(0.285, 0.0, -0.570))
LINHA = curva([(0, 0.700, -0.780), (0, 0.735, -0.560), (0, 0.790, -0.200), (0, 0.835, 0.180), (0, 0.815, 0.420), (0, 0.750, 0.600)], 25)
TRONCO = fundir(varrer(LINHA, redonda(30), [0.10, 0.205, 0.265, 0.335, 0.270, 0.170], (0, 1, 0), espessura=[0.10, 0.185, 0.240, 0.320, 0.265, 0.165])[0],
               elipsoide((0.235, 0.800, 0.250), (0.165, 0.230, 0.220)).simetrico(), elipsoide((0.150, 0.680, -0.540), (0.130, 0.170, 0.170)).simetrico(), k=0.09)
CABECA = vec(0, 0.775, 0.560)
FRENTE = unitario((0, -0.46, 1))
R_CABECA = base(FRENTE, (0, 1, 0))
CRANIO = loft([(-0.04, 0.120, 0.120), (0.08, 0.180, 0.155, 0, 0.0, 2.4), (0.22, 0.185, 0.145, 0, -0.010, 2.7), (0.34, 0.145, 0.110, 0, -0.030, 2.8), (0.42, 0.090, 0.070, 0, -0.050, 2.5)],
              CABECA, R_CABECA, borda=0.02)
GLANDULA = vec(0, 1.045, -0.165)
D_TIRO = unitario((0, 0.88, 0.48))
R_TIRO = base(D_TIRO, (0, 0, 1))


CORNO = np.array([(0, 1.0), (0.55, 0.86), (0.92, 0.36), (0.86, -0.30), (0.45, -0.78), (-0.45, -0.78), (-0.86, -0.30), (-0.92, 0.36), (-0.55, 0.86)])


def na_cabeca(t, x, y):
    return CABECA + FRENTE * t + R_CABECA[:, 2] * y + vec(x, 0, 0)


def esqueleto() -> Esqueleto:
    e = Esqueleto()
    e.osso("root", None, (0, 0, 0), (0, 0.2, 0))
    e.osso("pelvis", "root", (0, 0.735, -0.520), (0, 0.775, -0.280), (0, 1, 0))
    e.osso("spine0", "pelvis", (0, 0.775, -0.280), (0, 0.810, -0.020), (0, 1, 0))
    e.osso("spine1", "spine0", (0, 0.810, -0.020), (0, 0.820, 0.380), (0, 1, 0))
    e.osso("neck", "spine1", (0, 0.820, 0.400), CABECA, (0, 1, 0))
    e.osso("head", "neck", CABECA, na_cabeca(0.42, 0, 0), (0, 1, 0))
    e.osso("jaw_l", "head", na_cabeca(0.14, 0.135, -0.085), na_cabeca(0.46, 0.120, -0.120), (0, 1, 0))
    e.osso("tail0", "pelvis", (0, 0.710, -0.720), (0, 0.560, -0.980), (0, 1, 0))
    e.osso("gland", "spine0", GLANDULA - D_TIRO * 0.06, GLANDULA + D_TIRO * 0.12, (0, 0, 1))
    for n, (a, b, c, d), pai, raiz in (("leg0", DIANTEIRA, "spine1", (0.180, 0.900, 0.230)), ("leg2", TRASEIRA, "pelvis", (0.080, 0.720, -0.540))):
        e.osso(n + "_hip", pai, raiz, a, (0, 1, 0))
        e.osso(n + "_upper", n + "_hip", a, b)
        e.osso(n + "_lower", n + "_upper", b, c)
        e.osso(n + "_foot", n + "_lower", c, d)
    e.encaixe("socket_eye_l", "head", na_cabeca(0.300, 0.190, -0.035), (0.8, 0.0, 0.6))
    e.espelhar()
    e.encaixe("socket_muzzle", "gland", GLANDULA + D_TIRO * 0.13, D_TIRO, (0, 0, -1))
    e.encaixe("socket_core", "gland", GLANDULA + D_TIRO * 0.02, D_TIRO, (0, 0, -1), radius=0.14)
    e.encaixe("socket_hit", "spine1", (0, 0.800, 0.100), (0, 0, 1), radius=0.42)
    return e


VOLTA = Volta((0, 0.790, 0), (0, 0, 1), 0.32, lado=(1, 0, 0))


def tronco(m: Bicho):
    e = m.esq
    # A garupa fica com a bacia: se seguisse a cauda, abriria um vão atrás da coxa.
    pele = corrente(e, ["pelvis", "spine0", "spine1", "neck"], [0.10, 0.10, 0.06], normais=[(0, 0, 1)] * 3)
    da_cauda = corrente(e, ["pelvis", "tail0"], [0.06], normais=[(0, -0.3, -1)])
    c = m.casca("tronco", 0.010, "centro", pele, CARNE, manchado(MUSCULO_FUNDO), peso=0.7, minimo=1400, quina=65, esconder=0.010)
    c.peca(TRONCO)
    # Guelras de calor no flanco, atrás do ombro: três frestas inclinadas.
    for i, z in enumerate((-0.010, -0.085, -0.160)):
        pts = curva([(0.40, 0.905 - 0.010 * i, z + 0.030), (0.40, 0.815, z), (0.40, 0.700, z - 0.012), (0.36, 0.620, z - 0.010)], 8)
        pts = pousar(TRONCO, pts, (-1, 0, 0))
        c.corte(intersecao(tubo(pts, [0.002, 0.006, 0.009, 0.011, 0.011, 0.009, 0.006, 0.002]), raso(TRONCO, 0.012)).simetrico(), material=EMISSIVO,
                cor=irradiar(pts[4], 0.14, [BRASA, (190, 66, 18), BRASA_FUNDA]))
    # Cintas do dorso: a da frente cobre a de trás; atrás do ombro elas se abrem para a glândula.
    fita = [("dorso0", "spine1", par([(0.0, 0.500), (0.140, 0.520), (0.330, 0.480), (0.440, 0.400), (0.420, 0.250), (0.250, 0.190), (0.090, 0.200), (0.0, 0.150)]), 0.46, 0.34, 0.050, 0.105, 0.060),
            ("dorso1", "spine1", par([(0.0, 0.270), (0.300, 0.310), (0.470, 0.260), (0.505, 0.120), (0.360, 0.020), (0.215, -0.010), (0.130, 0.055), (0.0, 0.075)]), 0.29, 0.32, 0.020, 0.080, 0.050),
            ("dorso4", "pelvis", par([(0.0, -0.350), (0.110, -0.330), (0.300, -0.360), (0.380, -0.420), (0.360, -0.570), (0.200, -0.610), (0.0, -0.660)]), -0.34, 0.32, 0.016, 0.066, 0.042),
            ("dorso5", "pelvis", par([(0.0, -0.560), (0.240, -0.540), (0.290, -0.620), (0.230, -0.740), (0.110, -0.760), (0.0, -0.830)]), -0.56, 0.28, 0.010, 0.050, 0.038)]
    for nome, osso, contorno, z0, L, h0, h1, esp in fita:
        cristas = [quilha((0, 0, 0), (1, 0, 0), 0.055, 0.030)] + [quilha((s * 0.200, 0.9, 0), (1, -s * 0.8, 0), 0.040, 0.018) for s in (1, -1)]
        m.blindagem(nome, osso, TRONCO, VOLTA.mascara(chanfrar(contorno, 0.018)), somar(rampa((0, 0, z0), (0, 0, -1), L, h0, h1), *cristas), esp, 0.011, voxel=0.0085, modo="centro",
                    peso=1.5, minimo=420, lascas=0.12, alto=0.17, esconder=None, cor=manchado(CASCO, topo=(0.8, 1.3, CASCO_CLARO)))
    for i, (z0, z1, a0, a1) in enumerate(((0.050, -0.210, 0.235, 0.560), (-0.130, -0.390, 0.225, 0.520))):
        m.blindagem(f"flanco{i}", "spine0", TRONCO, VOLTA.mascara(chanfrar([(a0, z0 - 0.02), (a1 - 0.08, z0), (a1, z0 - 0.09), (a1 - 0.07, z1 + 0.05), (a0 + 0.09, z1), (a0, z1 + 0.07)], 0.018)),
                    somar(rampa((0, 0, z0), (0, 0, -1), z0 - z1, 0.004, 0.050), quilha((0.30, 0.95, 0), (1, -0.9, 0), 0.05, 0.022)), 0.038, 0.010, voxel=0.0085, peso=1.2, minimo=300, esconder=None)
    # Ventre: esternitos largos.
    baixo = Volta((0, 0.790, 0), (0, 0, 1), 0.28, cima=(0, -1, 0), lado=(1, 0, 0))
    for i, (z0, z1, w, osso) in enumerate(((0.400, 0.130, 0.20, "spine1"), (0.170, -0.090, 0.23, "spine1"), (-0.050, -0.300, 0.20, "spine0"), (-0.260, -0.480, 0.15, "pelvis"))):
        m.blindagem(f"ventre{i}", osso, TRONCO, baixo.mascara(par([(0.0, z0), (w * 0.8, z0 - 0.02), (w, (z0 + z1) / 2), (w * 0.7, z1 + 0.02), (0.0, z1 - 0.03)])),
                    rampa((0, 0, z0), (0, 0, -1), z0 - z1, 0.004, 0.036), 0.026, 0.008, voxel=0.010, modo="centro", cor=manchado(CASCO_FUNDO), gasto=None, peso=0.5, minimo=60)
    # Cauda curta.
    linha = curva([(0, 0.715, -0.700), (0, 0.660, -0.860), (0, 0.560, -0.985)], 7)
    m.varrida("cauda", da_cauda, linha, redonda(10), [0.105, 0.075, 0.030], (0, 1, 0), CARNE, manchado(MUSCULO_FUNDO), "unico", quina=75)
    for i, (p, r) in enumerate(((linha[2], 0.090), (linha[4], 0.066))):
        t = unitario(linha[-1] - linha[0])
        telha = curva([p - t * 0.055, p + t * 0.02, p + t * 0.110], 5)
        m.varrida(f"telha{i}", "tail0", telha, CASCA_MEMBRO, [r * 0.8, r * 1.1, r * 1.12, r * 1.05, r * 0.5], (0, 1, 0), QUITINA, manchado(CASCO), "unico", esconder=None)


def glandula(m: Bicho):
    """O morteiro: cratera de osso, saco aceso e dedos que seguram a carga."""
    g = GLANDULA
    # Membrana quente: quase toda em brasa funda, só clareia junto da cratera.
    saco = elipsoide(g + vec(0, -0.075, -0.085), (0.170, 0.125, 0.225))
    calor = irradiar(g + vec(0, 0.02, -0.02), 0.34, [(236, 104, 30), (168, 60, 16), BRASA_FUNDA, (52, 17, 8), (38, 14, 10)])
    m.casca("saco", 0.007, "centro", "gland", EMISSIVO, calor, peso=1.0, minimo=420, quina=80, esconder=None).peca(saco)
    # Grade de carne e osso que segura a membrana.
    for i, (dz, r) in enumerate(((0.070, 0.022), (-0.010, 0.020), (-0.085, 0.021), (-0.160, 0.020), (-0.225, 0.018))):
        pts, _ = ao_redor(saco, g + vec(0, -0.075, -0.085 + dz * 0.85 + 0.06), (0, 0, 1), 78, 282, 0.004, 15)
        m.varrida(f"grade{i}", "gland", pts, redonda(7), [r * 1.3, r, r * 0.8, r, r * 1.3], (0, 1, 0), CARNE, manchado(MUSCULO), "unico", quina=75, esconder=None)
    pts = [(0, float(g[1] - 0.075 + 0.125 * math.sqrt(max(0.0, 1 - ((z + 0.085) / 0.225) ** 2)) + 0.006), g[2] + z) for z in (-0.095, -0.140, -0.190, -0.240, -0.285, -0.306)]
    m.varrida("espinhaco", "gland", pts, CASCA_MEMBRO, [0.016, 0.028, 0.030, 0.028, 0.022, 0.012], (0, 1, 0), QUITINA, manchado(CASCO), "unico", quina=45, esconder=None)
    m.casca("cratera", 0.006, "unico", "gland", OSSO, manchado(OSSO_VELHO), quina=45, esconder=None, peso=1.5).torno(
        [(0.0, 0.0), (0.082, 0.0), (0.112, -0.030), (0.122, 0.010), (0.106, 0.056), (0.088, 0.070), (0.072, 0.064), (0.066, 0.034), (0.0, 0.034)], g - D_TIRO * 0.010, D_TIRO, 20)
    m.casca("carga", 0.006, "unico", "gland", EMISSIVO, irradiar(g + D_TIRO * 0.09, 0.10, [(255, 168, 80), BRASA, BRASA_FUNDA]), quina=80, esconder=None).torno(
        [(0.0, 0.0), (0.064, 0.0), (0.060, 0.030), (0.044, 0.052), (0.022, 0.064), (0.0, 0.068)], g + D_TIRO * 0.022, D_TIRO, 14)
    for i, a in enumerate((32, 90, 148)):
        a = math.radians(a)
        fora = R_TIRO[:, 0] * math.sin(a) + R_TIRO[:, 2] * math.cos(a)
        fora = fora * np.sign(fora[0] or 1)
        p = g + fora * 0.112
        dedo = curva([p - D_TIRO * 0.050 + fora * 0.010, p + D_TIRO * 0.030 + fora * 0.028, p + D_TIRO * 0.105 + fora * 0.008, p + D_TIRO * 0.150 - fora * 0.050], 8)
        m.varrida(f"dedo{i}", "gland", dedo, GARRA, [0.030, 0.027, 0.019, 0.0], fora, cor=ao_longo(dedo, [CASCO_FUNDO, OSSO_VELHO, OSSO_CLARO]), esconder=None, peso=1.3)


def cabeca(m: Bicho):
    e = m.esq
    c = m.casca("cabeca", 0.007, "centro", "head", QUITINA, manchado(CASCO_FUNDO), peso=1.3, minimo=600, quina=42, esconder=None)
    c.peca(CRANIO)
    # Órbitas fundas sob a testa.
    for y, t, L in ((0.030, 0.262, 0.052), (0.000, 0.205, 0.034)):
        a, b = na_cabeca(t - L, 0.10, y + 0.012), na_cabeca(t + L, 0.10, y - 0.010)
        corte = loft([(-0.001, 0.010, 0.20), (float(np.linalg.norm(b - a)) + 0.001, 0.005, 0.20)], a, base(b - a, (1, 0, 0)))
        c.corte(intersecao(corte, raso(CRANIO, 0.014)).simetrico(), material=EMISSIVO, cor=BRASA)
    # Aríete: testa espessa, em cunha, com a coroa que cobre a nuca.
    topo = R_CABECA @ np.array([[1.0, 0, 0], [0, 1, 0], [0, 0, 1]])
    testa = janela(CABECA, topo[:, 2], FRENTE, chanfrar(par([(0.0, 0.485), (0.034, 0.425), (0.066, 0.462), (0.096, 0.385), (0.135, 0.405), (0.158, 0.310), (0.205, 0.300), (0.215, 0.160), (0.250, 0.010), (0.190, -0.090), (0.090, -0.060), (0.0, -0.110)]), 0.010), 0.5)
    m.blindagem("ariete", "head", CRANIO, testa, somar(rampa(na_cabeca(0.44, 0, 0), -FRENTE, 0.52, 0.030, 0.082), quilha((0, 0, 0), (1, 0, 0), 0.050, 0.034), quilha(na_cabeca(0, 0.115, 0), (1, 0, 0.16), 0.032, 0.022),
                quilha(na_cabeca(0, -0.115, 0), (-1, 0, 0.16), 0.032, 0.022)), 0.052, 0.012, voxel=0.007, modo="centro", peso=2.0, minimo=700, lascas=0.25, esconder=None)
    # Cornos de boi-almiscarado: nascem no alto, descem colados à face e viram para a frente.
    corno = curva([na_cabeca(0.070, 0.070, 0.165), na_cabeca(0.085, 0.175, 0.170), na_cabeca(0.110, 0.262, 0.080), na_cabeca(0.190, 0.292, -0.030), na_cabeca(0.330, 0.285, -0.060), na_cabeca(0.450, 0.262, 0.020)], 13)
    m.varrida("corno", "head", corno, CORNO, [(0, 0.070), (0.18, 0.088), (0.45, 0.074), (0.75, 0.046), (0.95, 0.018), (1, 0.006)], FRENTE, cor=ao_longo([corno[0], corno[-1]], [CASCO_FUNDO, CASCO_FUNDO, OSSO_VELHO, OSSO_CLARO]),
              quina=50, esconder=None, peso=1.5)
    # Bico: a cunha de baixo, que fecha contra o aríete.
    frontal = janela(na_cabeca(0.15, 0, -0.030), FRENTE, (0, 1, 0), chanfrar(par([(0.0, -0.165), (0.034, -0.120), (0.092, -0.085), (0.118, -0.015), (0.085, 0.040), (0.0, 0.060)]), 0.008), 0.5)
    m.blindagem("bico", "head", CRANIO, frontal, somar(rampa(na_cabeca(0.40, 0, 0.05), -R_CABECA[:, 2], 0.22, 0.012, 0.030), quilha((0, 0, 0), (1, 0, 0), 0.045, 0.036)), 0.030, 0.008, voxel=0.006, modo="centro",
                material=OSSO, cor=manchado(OSSO_VELHO), gasto=OSSO_CLARO, peso=1.5, minimo=260, esconder=None)
    face = janela(na_cabeca(0.20, 0.0, -0.045), unitario((1, -0.10, 0.25)), (0, 1, 0), chanfrar([(-0.200, 0.020), (-0.070, 0.036), (0.060, 0.010), (0.160, -0.035), (0.080, -0.095), (-0.080, -0.105), (-0.190, -0.060)], 0.010), 0.5)
    c = m.blindagem("face", "head", CRANIO, face, rampa(na_cabeca(0.40, 0, 0), -FRENTE, 0.36, 0.006, 0.030), 0.024, 0.007, voxel=0.006, peso=1.4, minimo=320, esconder=None)
    # Olhos: três frestas oblíquas logo abaixo da beira do aríete.
    placa = c.pecas[0].campo
    for t in (0.345, 0.295, 0.245):
        pts = pousar(placa, [na_cabeca(t + 0.034, 0.40, -0.052), na_cabeca(t + 0.004, 0.40, -0.034), na_cabeca(t - 0.026, 0.40, -0.022)], (-1, 0, 0))
        c.corte(intersecao(tubo(pts, [0.0045, 0.0085, 0.0055]), raso(placa, 0.009)), material=EMISSIVO, cor=BRASA)
    # Mandíbula de baixo e presas laterais que fecham em pinça.
    boca = loft([(0.02, 0.100, 0.055), (0.16, 0.130, 0.062, 0, 0.0, 2.4), (0.30, 0.110, 0.048, 0, 0.0, 2.6), (0.385, 0.060, 0.030, 0, 0.010)], na_cabeca(0, 0, -0.135), R_CABECA, borda=0.012)
    m.casca("queixo", 0.008, "centro", "head", CARNE, manchado(MUSCULO), peso=0.8, minimo=160, quina=60, esconder=None).peca(boca)
    for i, t in enumerate((0.24, 0.30, 0.355)):
        p = na_cabeca(t, 0.105 - 0.028 * i, -0.110)
        m.varrida(f"dente{i}", "head", [p, p - R_CABECA[:, 2] * 0.030, p - R_CABECA[:, 2] * 0.062 + FRENTE * 0.008], redonda(5), [0.017, 0.012, 0], (0, 0, 1), cor=OSSO_CLARO, esconder=None)
    presa = curva([na_cabeca(0.110, 0.140, -0.080), na_cabeca(0.230, 0.215, -0.120), na_cabeca(0.350, 0.205, -0.150), na_cabeca(0.450, 0.130, -0.140), na_cabeca(0.480, 0.055, -0.115)], 11)
    m.varrida("presa", "jaw_l", presa, GARRA, [(0, 0.046), (0.20, 0.055), (0.55, 0.043), (0.85, 0.022), (1, 0)], (0, 1, 0), cor=ao_longo(presa, [CASCO_FUNDO, CASCO_FUNDO, OSSO_VELHO, OSSO_CLARO]), peso=1.5, esconder=None)
    m.casca("bochecha", 0.008, "lado", "jaw_l", CARNE, manchado(MUSCULO), quina=70, esconder=None, peso=0.7, minimo=70).peca(elipsoide(na_cabeca(0.120, 0.135, -0.075), (0.066, 0.070, 0.085)))


def paves(m: Bicho):
    """Placas de cerco do ombro: três telhas grossas, com nervuras e cravos de osso."""
    a, b = DIANTEIRA[0], DIANTEIRA[1]
    molde = elipsoide(a + vec(-0.150, -0.020, -0.075), (0.350, 0.420, 0.400))
    n = unitario((0.80, 0.34, 0.50))
    cima = (0, 1, -0.15)
    escudo = chanfrar([(-0.215, 0.235), (-0.110, 0.345), (0.120, 0.325), (0.235, 0.205), (0.225, -0.060), (0.110, -0.170), (0.0, -0.215), (-0.115, -0.165), (-0.225, -0.030)], 0.016)
    R = base(cima, n)
    eixo_x = R[:, 0]
    nervuras = [quilha(a + eixo_x * s, unitario(eixo_x), 0.030, 0.026) for s in (-0.090, 0.010, 0.110)]
    m.blindagem("paves", "leg0_hip", molde, janela(a - n * 0.16, n, cima, escudo, 0.6), somar(rampa(a + vec(0, 0.28, 0), (0, -1, 0), 0.46, 0.040, 0.092), *nervuras), 0.050, 0.013, voxel=0.008, peso=1.8, minimo=760,
                lascas=0.25, esconder=None, cor=manchado(CASCO, topo=(0.7, 1.2, CASCO_CLARO)))
    # Gira com a coxa por baixo do pavês: a diferença de altura é a folga da passada.
    baixa = chanfrar([(-0.150, -0.060), (0.170, -0.060), (0.190, -0.180), (0.110, -0.285), (0.0, -0.325), (-0.110, -0.275), (-0.170, -0.180)], 0.018)
    molde2 = elipsoide(a + vec(-0.120, -0.060, -0.060), (0.310, 0.480, 0.330))
    m.blindagem("paves_baixo", "leg0_upper", molde2, janela(a - n * 0.16, n, cima, baixa, 0.6), somar(rampa(a + vec(0, -0.06, 0), (0, -1, 0), 0.30, -0.020, 0.026), *nervuras[:2]), 0.030, 0.011, voxel=0.008, peso=1.4, minimo=380,
                lascas=0.15, esconder=None)
    # Cravos: o que prende a placa ao bicho.
    for i, (x, y) in enumerate(((-0.155, 0.195), (-0.060, 0.265), (0.070, 0.255), (0.175, 0.165))):
        q = pousar(molde, a + eixo_x * x + R[:, 1] * y + R[:, 2] * 0.4, -R[:, 2])[0]
        m.casca(f"cravo{i}", 0.006, "lado", "leg0_hip", OSSO, manchado(OSSO_VELHO), quina=40, esconder=None).disco(q + R[:, 2] * 0.030, q + R[:, 2] * 0.086, 0.024, 8, 0.010)


def pata(m, n, pontos, pele_raiz, raios, frente_calha, dedos, larga):
    """Perna completa: carne contínua do quadril à sola, calhas rígidas, joelheira, punho e dedos."""
    e = m.esq
    a, b, c, d = pontos
    u, v, w = b - a, c - b, d - c
    pele = corrente(e, [n + "_hip", n + "_upper", n + "_lower", n + "_foot"], [0.15, 0.085, 0.055])
    linha = curva([pele_raiz, a, a + u * 0.45, b - u * 0.10, b + v * 0.08, b + v * 0.50, c, c + w * 0.35], 21)
    m.varrida(f"{n}_carne", pele, linha, feixes(14, 4, 0.07, 0.5), raios, (0, 0, 1), CARNE, manchado(MUSCULO), quina=75, esconder=None)
    lo = Eixo(b, c, frente_calha)
    r = larga
    antebraco = varrer([lo(-0.02), lo(lo.L * 0.45), lo(lo.L * 1.02)], redonda(20), [r * 0.98, r * 1.0, r * 0.92], lo.R[:, 2])[0]
    vt = Volta(lo.a, lo.R[:, 1], r, cima=lo.R[:, 2])
    k = r / 0.12
    m.blindagem(f"{n}_grevas", n + "_lower", antebraco, vt.mascara(chanfrar([(-0.060 * k, 0.010), (0.060 * k, 0.010), (0.150 * k, 0.060), (0.170 * k, lo.L * 0.62), (0.110 * k, lo.L * 0.94), (0.0, lo.L * 1.04), (-0.110 * k, lo.L * 0.94), (-0.170 * k, lo.L * 0.62), (-0.150 * k, 0.060)], 0.015)),
                somar(rampa(lo(0), lo.R[:, 1], lo.L, 0.012, 0.040 * k), quilha(lo.a, lo.R[:, 0], 0.035 * k, 0.024 * k), quilha(lo(0, 0.09 * k), unitario(lo.R[:, 0] * 0.8 - lo.R[:, 2] * 0.6), 0.03 * k, 0.014 * k),
                      quilha(lo(0, -0.09 * k), unitario(lo.R[:, 0] * 0.8 + lo.R[:, 2] * 0.6), 0.03 * k, 0.014 * k)), 0.030 * k, 0.009, voxel=0.007, peso=1.4, minimo=440, lascas=0.2, esconder=None)
    vj = Volta(b, lo.R[:, 1], r * 1.02, cima=lo.R[:, 2])
    m.blindagem(f"{n}_joelho", n + "_lower", elipsoide(b, (r * 1.02, r * 1.10, r * 1.05)), vj.mascara(chanfrar([(-0.070 * k, 0.085 * k), (0.0, 0.120 * k), (0.070 * k, 0.085 * k), (0.105 * k, -0.010 * k), (0.050 * k, -0.080 * k), (0.0, -0.100 * k), (-0.050 * k, -0.080 * k), (-0.105 * k, -0.010 * k)], 0.010)),
                somar(rampa(b + lo.R[:, 1] * 0.08 * k, -lo.R[:, 1], 0.18 * k, 0.020, 0.044 * k), quilha(b, lo.R[:, 0], 0.03 * k, 0.018 * k)), 0.030 * k, 0.008, voxel=0.007, peso=1.2, minimo=220, lascas=0.2, esconder=None)
    # Anel de osso no tornozelo e casco largo.
    m.casca(f"{n}_punho", 0.006, "lado", n + "_foot", OSSO, manchado(OSSO_VELHO), quina=45, esconder=None).torno(
        [(r * 0.55, -0.030), (r * 0.98, -0.026), (r * 1.06, -0.004), (r * 1.00, 0.024), (r * 0.55, 0.030)], c + w * 0.12, w, 14)
    pe = curva([c + w * 0.08, c + w * 0.50, d + vec(0, 0.045, 0), d + vec(0, 0.003, 0)], 6)
    m.varrida(f"{n}_casco", n + "_foot", pe, feixes(14, 7, 0.03), [r * 0.80, r * 0.90, r * 1.05, r * 1.18, r * 1.15], (0, 0, 1), CARNE, manchado(MUSCULO_FUNDO), quina=60, esconder=None)
    for i, (ang, q) in enumerate(dedos):
        g = math.radians(ang)
        f = vec(math.sin(g), 0, math.cos(g))
        p = vec(d[0], 0, d[2])
        dedo = curva([p + f * r * 0.62 + vec(0, 0.105 * k, 0), p + f * r * 1.18 + vec(0, 0.082 * k, 0), p + f * r * 1.52 + vec(0, 0.030 * k, 0), p + f * r * 1.66 + vec(0, 0.002, 0)], 6)
        m.varrida(f"{n}_unha{i}", n + "_foot", dedo, GARRA, [(0, 0.040 * k * q), (0.4, 0.046 * k * q), (0.8, 0.030 * k * q), (1, 0.006)], (0, 1, 0), cor=ao_longo(dedo, [CASCO_FUNDO, OSSO_VELHO, OSSO_CLARO]), esconder=None)


def pernas(m: Bicho):
    a, b, _, _ = DIANTEIRA
    pata(m, "leg0", DIANTEIRA, vec(0.215, 0.850, 0.250), [(0, 0.150), (0.14, 0.165), (0.30, 0.140), (0.44, 0.112), (0.52, 0.114), (0.70, 0.112), (0.90, 0.092), (1, 0.098)], (0.45, 0, 1), ((-38, 0.95), (0, 1.1), (38, 1.0), (78, 0.8)), 0.120)
    pata(m, "leg2", TRASEIRA, vec(0.110, 0.720, -0.540), [(0, 0.120), (0.14, 0.135), (0.30, 0.112), (0.46, 0.078), (0.54, 0.080), (0.70, 0.072), (0.90, 0.062), (1, 0.068)], (0.35, 0, 1), ((-30, 1.0), (8, 1.15), (46, 1.0)), 0.086)
    # Coxa traseira: placa única.
    cx = Eixo(TRASEIRA[0], TRASEIRA[1], (1, 0, 0.1))
    molde = fundir(varrer([cx(-0.03), cx(0.13), cx(cx.L)], redonda(20), [0.138, 0.120, 0.086], cx.R[:, 2])[0], elipsoide(cx.a, (0.120, 0.150, 0.150)), k=0.04)
    v = Volta(cx.a, cx.R[:, 1], 0.125, cima=cx.R[:, 2])
    m.blindagem("coxa", "leg2_upper", molde, v.mascara(chanfrar([(-0.130, -0.030), (0.0, -0.110), (0.130, -0.050), (0.165, 0.070), (0.100, 0.220), (0.020, 0.300), (-0.080, 0.220), (-0.150, 0.080)], 0.014)),
                somar(rampa(cx(-0.09), cx.R[:, 1], 0.38, 0.010, 0.046), quilha(cx.a, cx.R[:, 0], 0.05, 0.026)), 0.034, 0.010, voxel=0.008, peso=1.4, minimo=360, lascas=0.15, esconder=None)


def construir(grosseiro=1.0) -> Bicho:
    m = Bicho("brute", esqueleto(), poeira(1.33), grosseiro)
    for parte in (tronco, glandula, cabeca, paves, pernas):
        parte(m)
    return m


if __name__ == "__main__":
    executar("brute", construir, FATOR, ALTURA, 22000, 5000)
