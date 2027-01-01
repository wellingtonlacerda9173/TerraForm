"""O Guardião: chefe de três fases, meio animal, meio catedral.

    python guardian.py [--saida pasta] [--rascunho]

Quatro pernas-coluna presas por arcobotantes, nave ogival, rosácea com o núcleo atrás de quatro pétalas.
Fases: `plate0..5` se soltam (a carne por baixo está modelada) e `petal0..3` abrem com giro positivo em X.
Desenhado em 1/5 do tamanho real (FATOR). Frente em +Z; o que tem par é desenhado só em +X.
"""

from __future__ import annotations

import math
import sys
from pathlib import Path

import numpy as np

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))

from forja.bicho import (BRASA, BRASA_FUNDA, CASCA_MEMBRO, CASCO, CASCO_CLARO, CASCO_FUNDO, GARRA, LAMINA, MUSCULO,
                         MUSCULO_FUNDO, OSSO_CLARO, OSSO_VELHO, Bicho, Volta, aduelas, ao_longo, ao_redor, calha, executar, feixes, fundir, irradiar,
                         janela, laminado, manchado, par, poeira, pousar, quilha, rampa, raso, redonda, somar, varrer)
from forja.esqueleto import Esqueleto, corrente
from forja.montagem import CARNE, EMISSIVO, OSSO, QUITINA
from forja.sdf import (Campo, Eixo, Plano, base, chanfrar, cilindro, curva, elipsoide, esfera, intersecao, loft, tubo, unitario, vec)

FATOR = 5.0
ALTURA = 9.0

# Quadril, joelho (mais alto que o quadril), tornozelo e sola.
DIANTEIRA = (vec(0.250, 1.150, 0.220), vec(0.580, 1.330, 0.430), vec(0.625, 0.215, 0.520), vec(0.625, 0.0, 0.520))
TRASEIRA = (vec(0.215, 1.110, -0.300), vec(0.510, 1.270, -0.500), vec(0.545, 0.215, -0.590), vec(0.545, 0.0, -0.590))

OGIVA = np.array([(0, 1.14), (0.16, 0.98), (0.36, 0.78), (0.58, 0.54), (0.78, 0.26), (0.90, -0.04), (0.90, -0.34), (0.74, -0.62), (0.48, -0.84), (0.20, -0.96), (0, -1.02)])
OGIVA = np.vstack([OGIVA, OGIVA[-2:0:-1] * [-1, 1]])
NAVE = curva([(0, 0.985, -0.570), (0, 1.030, -0.420), (0, 1.060, -0.120), (0, 1.075, 0.180), (0, 1.050, 0.360), (0, 1.030, 0.440)], 21)
TRONCO = fundir(varrer(NAVE, OGIVA, [0.110, 0.225, 0.300, 0.325, 0.290, 0.235], (0, 1, 0), espessura=[0.120, 0.250, 0.330, 0.355, 0.320, 0.260])[0],
               elipsoide((0.205, 1.130, 0.220), (0.110, 0.120, 0.130)).simetrico(), elipsoide((0.170, 1.090, -0.300), (0.105, 0.115, 0.125)).simetrico(), k=0.05)

NUCLEO = vec(0, 1.010, 0.470)
FACE = unitario((0, -0.12, 1))
R_FACE = base((0, 1, 0.12), FACE)
CUPULA = elipsoide(NUCLEO + FACE * 0.010, (0.295, 0.295, 0.150), R_FACE)

CRANIO0 = vec(0, 1.415, 0.455)
OLHAR = unitario((0, -0.50, 1))
R_CRANIO = base(OLHAR, (0, 1, 0))
CRANIO = loft([(-0.030, 0.070, 0.066), (0.050, 0.092, 0.076, 0, 0.0, 2.4), (0.130, 0.074, 0.060, 0, -0.004, 2.6), (0.215, 0.047, 0.040, 0, -0.012, 2.6), (0.285, 0.026, 0.022, 0, -0.022, 2.3)],
              CRANIO0, R_CRANIO, borda=0.010)


FOLHA = np.array([(0, 1.0), (0.24, 0.50), (0.36, 0.0), (0.24, -0.50), (0, -1.0), (-0.24, -0.50), (-0.36, 0.0), (-0.24, 0.50)])
ADUELA = np.array([(0, 1.05), (0.55, 0.86), (0.95, 0.35), (0.95, -0.80), (-0.95, -0.80), (-0.95, 0.35), (-0.55, 0.86)])


PORAO = (68, 40, 35)  # carne do tronco: um tom acima das outras, porque vive na sombra


def na_face(x, y, z=0.0):
    return NUCLEO + R_FACE @ vec(x, y, z)


def no_cranio(t, x, y):
    return CRANIO0 + OLHAR * t + R_CRANIO[:, 2] * y + vec(x, 0, 0)


def esqueleto() -> Esqueleto:
    e = Esqueleto()
    e.osso("root", None, (0, 0, 0), (0, 0.2, 0))
    e.osso("pelvis", "root", (0, 1.035, -0.400), (0, 1.055, -0.140), (0, 1, 0))
    e.osso("spine0", "pelvis", (0, 1.055, -0.140), (0, 1.075, 0.080), (0, 1, 0))
    e.osso("spine1", "spine0", (0, 1.075, 0.080), (0, 1.060, 0.360), (0, 1, 0))
    e.osso("neck", "spine1", (0, 1.290, 0.330), CRANIO0, (0, 1, 0))
    e.osso("head", "neck", CRANIO0, no_cranio(0.28, 0, 0), (0, 1, 0))
    e.osso("jaw_l", "head", no_cranio(0.060, 0.070, -0.045), no_cranio(0.280, 0.060, -0.060), (0, 1, 0))
    for n, s in ((0, 1), (2, -1)):
        d = R_FACE @ vec(math.sqrt(0.5), s * math.sqrt(0.5), 0)
        e.osso(f"petal{n}", "spine1", NUCLEO + d * 0.268 + FACE * 0.045, NUCLEO + d * 0.020 + FACE * 0.165, FACE)
    e.osso("plate0", "spine1", (0.045, 1.440, 0.190), (0.250, 1.300, 0.190), (0.6, 0.8, 0))
    e.osso("plate2", "spine0", (0.240, 1.240, -0.030), (0.300, 0.960, -0.030), (1, 0.2, 0))
    e.osso("plate4", "pelvis", (0.040, 1.380, -0.240), (0.225, 1.240, -0.260), (0.6, 0.8, 0))
    e.osso("tail0", "pelvis", (0, 0.985, -0.520), (0, 0.800, -0.760), (0, 1, 0))
    e.osso("tail1", "tail0", (0, 0.800, -0.760), (0, 0.560, -0.930), (0, 1, 0))
    for n, (a, b, c, d), pai, raiz in (("leg0", DIANTEIRA, "spine1", (0.120, 1.110, 0.180)), ("leg2", TRASEIRA, "pelvis", (0.090, 1.070, -0.270))):
        e.osso(n + "_hip", pai, raiz, a, (0, 1, 0))
        e.osso(n + "_upper", n + "_hip", a, b, (0, 1, 0))
        e.osso(n + "_lower", n + "_upper", b, c, vec(b[0], 0, b[2]))
        e.osso(n + "_foot", n + "_lower", c, d, vec(b[0], 0, b[2]))
    e.encaixe("socket_eye_l", "head", no_cranio(0.115, 0.076, 0.012), (0.8, -0.1, 0.6))
    e.espelhar()
    e.encaixe("socket_muzzle", "head", no_cranio(0.310, 0, -0.050), OLHAR)
    e.encaixe("socket_core", "spine1", NUCLEO + FACE * 0.060, FACE, radius=0.150)
    e.encaixe("socket_hit", "spine1", (0, 1.050, 0.150), (0, 0, 1), radius=0.400)
    return e


ROLO = Volta((0, 1.060, 0), (0, 0, 1), 0.33, lado=(1, 0, 0))


def nave(m: Bicho):
    """Tronco: carne de fundo, costelas e brasa. Tudo aqui aparece quando as placas caem, por isso nada é escondido."""
    e = m.esq
    pele = corrente(e, ["pelvis", "spine0", "spine1"], [0.08, 0.08], normais=[(0, 0, 1)] * 2)
    c = m.casca("tronco", 0.008, "centro", pele, CARNE, manchado(PORAO), peso=0.8, minimo=5600, quina=62, esconder=None)
    c.peca(TRONCO)
    c.corte(cilindro(NUCLEO - FACE * 0.170, NUCLEO + FACE * 0.3, 0.198), material=CARNE, cor=irradiar(NUCLEO, 0.24, [(120, 56, 34), MUSCULO, MUSCULO_FUNDO]))

    def fresta(z, ang0, ang1, r, queda=-0.030):
        pts, _ = ao_redor(TRONCO, (0, 1.060, z), (0, 0, 1), ang0, ang1, 0.0, 11, queda, 0.35)
        c.corte(intersecao(tubo(pts, r * np.array([0.15, 0.6, 0.85, 1, 1, 1, 1, 1, 0.85, 0.6, 0.15])), raso(TRONCO, 0.020)).simetrico(), material=EMISSIVO,
                cor=irradiar(pts[5], 0.16, [BRASA, BRASA, BRASA_FUNDA]))

    # Sob cada placa, três frestas largas: o alvo que a queda da placa revela.
    for z in (0.330, 0.270, 0.080):
        fresta(z, 18, 46, 0.013)
    for z in (0.050, -0.030, -0.110):
        fresta(z, 60, 112, 0.014)
    for z in (-0.170, -0.260, -0.350):
        fresta(z, 18, 46, 0.012)
    # Vistas de baixo: brasa entre as costelas do porão.
    for z in (0.235, 0.105, -0.025, -0.155, -0.285):
        fresta(z, 132, 164, 0.011, 0.0)
    for i, z in enumerate((0.300, 0.170, 0.040, -0.090, -0.220, -0.350)):
        osso = "spine1" if z > 0.1 else "spine0" if z > -0.12 else "pelvis"
        pts, _ = ao_redor(TRONCO, (0, 1.060, z), (0, 0, 1), 26 if i in (1, 3, 4) else 100, 176, 0.010, 17, -0.02, 0.35)
        m.varrida(f"costela{i}", osso, pts, redonda(7), [0.014, 0.024, 0.027, 0.028, 0.024, 0.014], (0, 0, 1), OSSO, manchado(OSSO_VELHO), quina=60, esconder=None)
    # Quilha com pingentes de abóbada.
    quilha_ = [(0, float(pousar(TRONCO, [(0, 0.2, z)], (0, 1, 0), 0.0)[0, 1]) - 0.010, z) for z in (0.360, 0.230, 0.090, -0.060, -0.210, -0.350, -0.470)]
    m.varrida("quilha", pele, quilha_, CASCA_MEMBRO, [0.018, 0.034, 0.040, 0.040, 0.036, 0.030, 0.014], (0, -1, 0), OSSO, manchado(OSSO_VELHO), "unico", n=15, quina=50, esconder=None)
    for i, (z, L, osso) in enumerate(((0.300, 0.150, "spine1"), (0.170, 0.215, "spine1"), (0.030, 0.160, "spine0"), (-0.110, 0.120, "spine0"), (-0.250, 0.090, "pelvis"))):
        p = vec(0, float(np.interp(z, [q[2] for q in quilha_[::-1]], [q[1] for q in quilha_[::-1]])), z)
        m.varrida(f"pingente{i}", osso, [p + vec(0, 0.010, 0), p - vec(0, L * 0.22, 0), p - vec(0, L * 0.34, 0), p - vec(0, L * 0.62, 0), p - vec(0, L, 0)], redonda(8),
                  [0.034, 0.024, 0.034, 0.022, 0.0], (0, 0, 1), OSSO, ao_longo([p, p - vec(0, L, 0)], [CASCO_FUNDO, OSSO_VELHO, OSSO_CLARO]), "unico", quina=38, esconder=None)


def portal(m: Bicho):
    """Fachada: arquivoltas ogivais em volta da rosácea e o que se vê com as pétalas abertas."""
    for i, (w, topo, base_, r, material, cor) in enumerate(((0.272, 0.330, -0.225, 0.024, OSSO, OSSO_VELHO), (0.318, 0.400, -0.190, 0.030, QUITINA, CASCO), (0.362, 0.460, -0.120, 0.027, QUITINA, CASCO_FUNDO))):
        arco = [(0.10 + 0.02 * i, base_ - 0.075), (w * 0.86, base_ + 0.02), (w, -0.02), (w * 0.93, topo * 0.42), (w * 0.62, topo * 0.74), (0.0, topo)]
        pts = curva([na_face(x, y, 0.01 - 0.030 * i - 0.30 * max(0.0, abs(x) - 0.20)) for x, y in arco], 15)
        pts[-1, 0] = 0.0
        em, raios = aduelas((11, 9, 8)[i], r)
        m.varrida(f"arquivolta{i}", "spine1", pts, ADUELA, raios, FACE, material, manchado(cor), quina=34, esconder=None, peso=1.3, em=em)
    m.casca("rosacea", 0.006, "unico", "spine1", OSSO, manchado(OSSO_VELHO), quina=42, esconder=None).torno(
        [(0.186, -0.060), (0.246, -0.050), (0.268, -0.014), (0.258, 0.022), (0.226, 0.036), (0.200, 0.022), (0.186, -0.010)], NUCLEO, FACE, 32)
    for i in range(6):
        a = math.radians(15 + 30 * i)
        p = na_face(0.246 * math.sin(a), 0.246 * math.cos(a), 0.020)
        m.casca(f"botao{i}", 0.006, "lado", "spine1", OSSO, manchado(OSSO_CLARO), quina=40, esconder=None).disco(p, p + FACE * 0.026, 0.016, 7, 0.007)
    # O núcleo e os dedos que o seguram.
    coracao = NUCLEO - FACE * 0.010
    m.casca("nucleo", 0.007, "centro", "spine1", EMISSIVO, irradiar(coracao + FACE * 0.115, 0.200, [(255, 184, 104), BRASA, (206, 82, 24), BRASA_FUNDA]), peso=1.2, minimo=700, quina=80, esconder=None).peca(esfera(coracao, 0.112))
    m.casca("iris", 0.007, "unico", "spine1", CARNE, irradiar(NUCLEO, 0.20, [(150, 70, 38), (96, 48, 34), MUSCULO_FUNDO]), quina=70, esconder=None).torno(
        [(0.090, -0.090), (0.200, -0.070), (0.200, -0.020), (0.165, -0.004), (0.132, -0.030), (0.108, -0.062)], NUCLEO, FACE, 28)
    # Crosta em gomos: a luz só escapa pelas fendas e pela estrela do meio. Lisa, a esfera viraria um olho.
    concha, frente = esfera(coracao, 0.112), Plano(coracao, R_FACE, 0.3)
    for i in range(4):
        borda = [(0.036, 0), (0.060, -14), (0.110, -18.5), (0.110, 18.5), (0.060, 14)]
        gomo = [(r * math.sin(math.radians(22.5 + 45 * i + g)), r * math.cos(math.radians(22.5 + 45 * i + g))) for r, g in borda]
        m.blindagem(f"gomo{i}", "spine1", concha, frente.mascara(gomo), rampa(coracao + FACE * 0.11, -FACE, 0.10, 0.012, 0.007), 0.016, 0.005, voxel=0.004, material=CARNE, gasto=BRASA_FUNDA,
                    cor=irradiar(coracao + FACE * 0.11, 0.14, [(96, 44, 26), MUSCULO_FUNDO, CASCO_FUNDO]), peso=1.2, minimo=260, esconder=None)
    for i in range(4):
        a = math.radians(22.5 + 45 * i)
        d = R_FACE @ vec(math.sin(a), math.cos(a), 0)
        dedo = curva([NUCLEO + d * 0.200 + FACE * 0.004, NUCLEO + d * 0.168 + FACE * 0.040, NUCLEO + d * 0.122 + FACE * 0.078, NUCLEO + d * 0.070 + FACE * 0.124], 8)
        m.varrida(f"garra{i}", "spine1", dedo, GARRA, [0.022, 0.018, 0.013, 0.0], FACE, cor=ao_longo(dedo, [CASCO_FUNDO, OSSO_VELHO, OSSO_CLARO]), esconder=None)


def petalas(m: Bicho):
    prancha = Plano(NUCLEO - FACE * 0.02, R_FACE, 0.5)
    f = 0.0065
    meia = [(f, f), (f, 0.262), (0.066, 0.272), (0.100, 0.236), (0.150, 0.232), (0.196, 0.196)]
    contorno = meia + [(y, x) for x, y in reversed(meia[1:-1])]
    for n, s in ((0, 1), (2, -1)):
        diag, lado = R_FACE @ unitario((1, s, 0)), R_FACE @ unitario((1, -s, 0))
        mascara = prancha.mascara([(x, y * s) for x, y in contorno][::s])
        relevo = somar(rampa(NUCLEO + diag * 0.27, -diag, 0.27, 0.030, 0.012), quilha(NUCLEO, lado, 0.045, 0.018), laminado(NUCLEO + diag * 0.285, -diag, 0.066, 0.009), quilha(NUCLEO + lado * 0.095, unitario(lado + diag * 0.5), 0.022, 0.010),
                       quilha(NUCLEO - lado * 0.095, unitario(-lado + diag * 0.5), 0.022, 0.010))
        m.blindagem(f"petala{n}", f"petal{n}", CUPULA, mascara, relevo, 0.026, 0.008, voxel=0.005, peso=1.8, minimo=1500, lascas=0.15, esconder=None,
                    cor=irradiar(NUCLEO, 0.36, [CASCO_CLARO, CASCO, CASCO, CASCO_FUNDO]))
        pts = pousar(CUPULA, [NUCLEO + diag * t + FACE * 0.4 for t in (0.262, 0.205, 0.140, 0.075, 0.026)], -FACE) + FACE * 0.044
        pts[-1] += FACE * 0.040
        m.varrida(f"espinho_petala{n}", f"petal{n}", curva(pts, 9), GARRA, [0.012, 0.022, 0.020, 0.016, 0.0], FACE, cor=ao_longo(pts, [OSSO_VELHO, OSSO_VELHO, OSSO_CLARO]), esconder=None, peso=1.3)
        # Veios de brasa no avesso, vistos só com a pétala aberta.
        for i, (g, t0, t1) in enumerate(((0, 0.225, 0.050), (-24, 0.200, 0.085), (24, 0.200, 0.085))):
            eixo = diag * math.cos(math.radians(g)) + lado * math.sin(math.radians(g))
            pts = pousar(CUPULA, [NUCLEO + eixo * t + FACE * 0.4 for t in np.linspace(t0, t1, 6)], -FACE) - FACE * 0.001
            m.varrida(f"veio{n}{i}", f"petal{n}", pts, redonda(6), [0.003, 0.009, 0.010, 0.008, 0.005, 0.0], FACE, EMISSIVO, irradiar(NUCLEO, 0.24, [BRASA, BRASA, BRASA_FUNDA]), quina=70, esconder=None)
        dobra = NUCLEO + diag * 0.272 + FACE * 0.040
        m.casca(f"dobradica{n}", 0.006, "lado", f"petal{n}", OSSO, manchado(OSSO_VELHO), quina=40, esconder=None).torno([(0.0, -0.044), (0.013, -0.044), (0.020, -0.034), (0.014, -0.012), (0.014, 0.012), (0.020, 0.034), (0.013, 0.044), (0.0, 0.044)], dobra, lado, 9)


def placas(m: Bicho):
    """Telhados e escudos soltáveis. A beira alta fica junto da espinha; a de baixo sobra no ar como beiral."""
    beiral = manchado(CASCO, topo=(1.10, 1.50, CASCO_CLARO))
    for n, z0, z1, L, h0, h1 in ((0, 0.385, 0.020, 0.250, 0.034, 0.105), (4, -0.030, -0.500, 0.235, 0.030, 0.095)):
        meio = (z0 + z1) / 2
        contorno = chanfrar([(0.030, z0 - 0.015), (0.120, z0 + 0.020), (L, z0 - 0.050), (L + 0.030, meio + 0.040), (L + 0.055, meio - 0.040), (L - 0.010, z1 + 0.050), (0.130, z1 - 0.030), (0.030, z1 + 0.020)], 0.012)
        telha = [quilha((0, 0, z), (0, 0.15, 1), 0.024, 0.016) for z in np.linspace(z0 - 0.06, z1 + 0.06, 5)]
        m.blindagem(f"telhado{n}", f"plate{n}", TRONCO, ROLO.mascara(contorno), somar(rampa((0.03, 1.45, meio), (0.80, -0.60, 0), 0.30, h0, h1), *telha), 0.034, 0.010, voxel=0.0065, peso=1.6, minimo=2000,
                    lascas=0.2, esconder=None, cor=beiral, alto=0.16)
        # Crista de osso na cumeeira.
        for i, z in enumerate(np.linspace(z0 - 0.055, z1 + 0.070, 4)):
            p = pousar(TRONCO, [(0.300, 1.700, z)], unitario((-0.62, -0.78, 0)), -h1 * 0.75)[0]
            esp = curva([p - vec(0.025, 0.030, 0), p + vec(0.020, 0.030, -0.010), p + vec(0.028, 0.095 - 0.012 * abs(i - 1), -0.035)], 5)
            m.varrida(f"pinaculo{n}{i}", f"plate{n}", esp, redonda(6), [0.024, 0.018, 0.0], (0, 0, 1), cor=ao_longo(esp, [CASCO_FUNDO, OSSO_VELHO, OSSO_CLARO]), quina=38, esconder=None)
    contorno = chanfrar([(0.255, 0.075), (0.330, 0.105), (0.520, 0.090), (0.640, 0.020), (0.730, -0.035), (0.640, -0.095), (0.520, -0.165), (0.330, -0.180), (0.255, -0.150)], 0.012)
    c = m.blindagem("escudo", "plate2", TRONCO, ROLO.mascara(contorno), somar(rampa((0.25, 1.24, 0), (0.1, -1, 0), 0.42, 0.034, 0.070), quilha((0, 0, -0.035), (0, 0, 1), 0.030, 0.022),
                    quilha((0, 0, 0.055), (0, 0.25, 1), 0.022, 0.012), quilha((0, 0, -0.125), (0, 0.25, -1), 0.022, 0.012)), 0.034, 0.010, voxel=0.0055, peso=1.6, minimo=1700, lascas=0.2, esconder=None, alto=0.16)
    for z in (0.022, -0.035, -0.092):
        c.corte(lanceta(1.055, z, 0.066, 0.0125), material=QUITINA, cor=CASCO_FUNDO)


def lanceta(y, z, meia, r) -> Campo:
    """Janela ogival estreita que atravessa a placa do flanco de lado a lado."""
    perfil = tubo([(0, y - meia, z), (0, y - meia * 0.4, z), (0, y + meia * 0.5, z), (0, y + meia, z)], [r * 0.7, r, r * 0.9, r * 0.15])

    def f(P):
        Q = P.copy()
        Q[0] = 0.0
        return np.maximum(perfil.f(Q), 0.15 - P[0])
    return Campo(f, [0.15, *perfil.lo[1:]], [0.60, *perfil.hi[1:]], f"lanceta-{perfil.sig}")


def dorso(m: Bicho):
    """Cumeeira: pináculos que descem para a cauda."""
    linha = [(0, float(pousar(TRONCO, [(0, 2.0, z)], (0, -1, 0))[0, 1]) + 0.006, z) for z in (0.300, 0.180, 0.040, -0.100, -0.240, -0.380, -0.500)]
    pele = corrente(m.esq, ["pelvis", "spine0", "spine1"], [0.05, 0.05], normais=[(0, 0, 1)] * 2)
    m.varrida("cumeeira", pele, linha, CASCA_MEMBRO, [0.022, 0.038, 0.042, 0.042, 0.038, 0.030, 0.014], (0, 1, 0), QUITINA, manchado(CASCO_FUNDO), "unico", n=15, quina=45, esconder=None)
    for i, (z, h) in enumerate(((0.205, 0.135), (0.095, 0.170), (-0.020, 0.150), (-0.135, 0.125), (-0.250, 0.100), (-0.365, 0.075))):
        y = float(np.interp(z, [q[2] for q in linha[::-1]], [q[1] for q in linha[::-1]]))
        esp = curva([(0, y - 0.010, z), (0, y + h * 0.45, z - 0.010), (0, y + h, z - 0.045)], 6)
        m.varrida(f"flecha{i}", "spine1" if z > 0.08 else "spine0" if z > -0.14 else "pelvis", esp, LAMINA, [0.050, 0.036, 0.0], (0, 0.2, 1), OSSO, ao_longo(esp, [CASCO_FUNDO, OSSO_VELHO, OSSO_CLARO]), "unico", quina=38, esconder=None)
    cauda = corrente(m.esq, ["pelvis", "tail0", "tail1"], [0.05, 0.05], normais=[(0, 0, -1), None])
    linha = curva([(0, 1.000, -0.470), (0, 0.920, -0.640), (0, 0.800, -0.760), (0, 0.560, -0.930)], 11)
    m.varrida("cauda", cauda, linha, feixes(12, 4, 0.08), [0.125, 0.085, 0.060, 0.034], (0, 1, 0), CARNE, manchado(MUSCULO_FUNDO), "unico", quina=75, esconder=None)
    for i, (t, r) in enumerate(((0.10, 0.132), (0.28, 0.108), (0.46, 0.088), (0.64, 0.072), (0.80, 0.058))):
        k = t * (len(linha) - 1)
        p = np.array([np.interp(k, np.arange(len(linha)), linha[:, j]) for j in range(3)])
        d = unitario(np.array([np.interp(min(k + 1, 10), np.arange(len(linha)), linha[:, j]) for j in range(3)]) - p)
        cima = unitario(np.cross((1, 0, 0), d))
        cima = cima if cima[1] > 0 or cima[2] < 0 else -cima
        telha = curva([p - d * 0.035, p + d * 0.020 + cima * 0.006, p + d * 0.095 + cima * 0.022], 5)
        m.varrida(f"vertebra{i}", "pelvis" if i == 0 else "tail0" if i < 3 else "tail1", telha, CASCA_MEMBRO, [r * 0.70, r, r * 1.05, r * 1.02, r * 0.55], cima, QUITINA, manchado(CASCO), "unico", quina=42, esconder=None)
    aguilhao = curva([linha[-2], linha[-1], linha[-1] + vec(0, -0.110, -0.030), linha[-1] + vec(0, -0.250, 0.030)], 8)
    m.varrida("aguilhao", "tail1", aguilhao, LAMINA, [0.030, 0.052, 0.040, 0.0], (0, 0, -1), OSSO, ao_longo(aguilhao, [CASCO_FUNDO, OSSO_VELHO, OSSO_CLARO]), "unico", quina=38, esconder=None, peso=1.3)


def cabeca(m: Bicho):
    """Caveira pequena sob uma coroa pesada: o olhar vai para a coroa, depois para o núcleo."""
    e = m.esq
    pele = corrente(e, ["spine1", "neck", "head"], [0.05, 0.035])
    m.varrida("pescoco", pele, curva([(0, 1.200, 0.260), (0, 1.300, 0.345), (0, 1.380, 0.420), no_cranio(0.030, 0, 0)], 10), feixes(16, 5, 0.09), [0.150, 0.115, 0.090, 0.066], (0, 0, 1), CARNE, manchado(MUSCULO), "unico", quina=75, esconder=None)
    c = m.casca("cranio", 0.0045, "centro", "head", OSSO, manchado(OSSO_VELHO, 0.34, 13.0), peso=1.8, minimo=1300, quina=45, esconder=None)
    c.peca(CRANIO)
    for i, (t, y, L) in enumerate(((0.135, 0.014, 0.026), (0.092, 0.018, 0.022), (0.054, 0.020, 0.018))):
        pts = pousar(CRANIO, [no_cranio(t + L, 0.30, y - 0.014), no_cranio(t, 0.30, y), no_cranio(t - L, 0.30, y + 0.010)], (-1, 0, 0))
        c.corte(intersecao(tubo(pts, [0.0035, 0.0085, 0.0040]), raso(CRANIO, 0.014)).simetrico(), material=EMISSIVO, cor=BRASA)
    # Suturas do crânio: sem elas a caveira parece lisa e pequena.
    for linha in ([(0.225, 0.004), (0.170, 0.020), (0.120, 0.016), (0.070, 0.036), (0.020, 0.030)], [(0.120, 0.016), (0.105, 0.044), (0.085, 0.062)], [(0.070, 0.036), (0.045, 0.058), (0.010, 0.066)]):
        pts = pousar(CRANIO, [no_cranio(t, x, 0.30) for t, x in linha], -R_CRANIO[:, 2])
        c.corte(tubo(pts, [0.002] + [0.0045] * (len(pts) - 2) + [0.002]).simetrico(), material=OSSO, cor=(58, 44, 34))
    nariz = pousar(CRANIO, [no_cranio(0.245, 0.013, 0.30), no_cranio(0.205, 0.011, 0.30)], -R_CRANIO[:, 2])
    c.corte(tubo(nariz, [0.0075, 0.003]).simetrico(), material=CARNE, cor=(30, 20, 18))
    for nome, linha, r in (("sobrolho", [(0.215, 0.020, 0.030), (0.160, 0.058, 0.044), (0.085, 0.090, 0.050), (0.010, 0.098, 0.040)], [0.007, 0.014, 0.017, 0.012]),
                           ("zigoma", [(0.185, 0.050, -0.026), (0.125, 0.082, -0.022), (0.060, 0.102, -0.016), (0.000, 0.094, 0.000)], [0.006, 0.012, 0.014, 0.010])):
        m.varrida(nome, "head", curva([no_cranio(*q) for q in linha], 9), CASCA_MEMBRO, r, (0.4, 1, 0), OSSO, manchado(OSSO_VELHO), quina=48, esconder=None, peso=1.4)
    # Mitra: a placa frontal que carrega a coroa.
    fronte = elipsoide(no_cranio(0.000, 0, 0.018), (0.140, 0.125, 0.110))
    olha = unitario((0, 0.42, 1))
    mitra = janela(no_cranio(0.030, 0, 0.040), olha, (0, 1, 0), par([(0.0, 0.110), (0.040, 0.078), (0.085, 0.096), (0.132, 0.052), (0.112, -0.020), (0.060, -0.030), (0.022, -0.090), (0.0, -0.118)]), 0.5)
    m.blindagem("mitra", "head", fronte, mitra, somar(rampa(no_cranio(0.10, 0, 0.0), (0, 1, -0.4), 0.22, 0.008, 0.036), quilha((0, 0, 0), (1, 0, 0), 0.024, 0.022)), 0.026, 0.007, voxel=0.0045, modo="centro", peso=1.8, minimo=900,
                lascas=0.3, esconder=None)
    # Coroa: raios de osso em leque, o do meio mais alto.
    centro, tomba = vec(0, 1.440, 0.405), math.radians(16)
    for i, (ang, L, r) in enumerate(((0, 0.392, 0.034), (14, 0.290, 0.024), (27, 0.372, 0.029), (41, 0.250, 0.022), (54, 0.320, 0.027), (68, 0.205, 0.020), (82, 0.250, 0.024))):
        a = math.radians(ang)
        d = vec(math.sin(a), math.cos(a) * math.cos(tomba), -math.cos(a) * math.sin(tomba))
        tang = vec(math.cos(a), -math.sin(a) * math.cos(tomba), math.sin(a) * math.sin(tomba))
        raio = curva([centro + d * 0.050, centro + d * L * 0.45 + vec(0, 0, 0.012), centro + d * L + vec(0, 0, -0.020)], 7)
        m.varrida(f"raio{i}", "head", raio, FOLHA, [(0, r * 0.80), (0.42, r * 0.62), (0.56, r), (0.68, r * 0.92), (1, 0)], tang, OSSO, ao_longo(raio, [CASCO_FUNDO, CASCO_FUNDO, CASCO_FUNDO, OSSO_VELHO, OSSO_CLARO]),
                  "unico" if i == 0 else "lado", quina=36, esconder=None, peso=1.5)
    aro = [centro + vec(math.sin(a), math.cos(a) * math.cos(tomba), -math.cos(a) * math.sin(tomba)) * 0.150 + vec(0, 0, 0.012) for a in np.radians(np.linspace(0, 96, 13))]
    em, raios = aduelas(8, 0.017)
    m.varrida("aro", "head", aro, ADUELA, raios, (0, 0.25, 1), QUITINA, manchado(CASCO), quina=34, esconder=None, em=em)
    # Mandíbulas em pinça e o céu da boca.
    m.casca("boca", 0.006, "centro", "head", CARNE, manchado(MUSCULO), peso=0.8, minimo=160, quina=70, esconder=None).peca(elipsoide(no_cranio(0.120, 0, -0.058), (0.046, 0.030, 0.100), R_CRANIO))
    linha = curva([no_cranio(0.030, 0.070, -0.040), no_cranio(0.090, 0.108, -0.072), no_cranio(0.190, 0.104, -0.098), no_cranio(0.280, 0.056, -0.094), no_cranio(0.318, 0.012, -0.078)], 11)
    c = m.varrida("mandibula", "jaw_l", linha, GARRA, [(0, 0.022), (0.2, 0.032), (0.55, 0.026), (0.85, 0.015), (1, 0)], (0, 1, 0), cor=ao_longo(linha, [CASCO_FUNDO, OSSO_VELHO, OSSO_CLARO, OSSO_CLARO]), esconder=None, peso=1.5)
    for i, t in ((4, 0.040), (6, 0.040), (8, 0.030)):
        p = linha[i]
        m.varrida("", "jaw_l", [p, p + vec(-t * 0.6, 0.012, 0.004), p + vec(-t, 0.030, 0.010)], redonda(5), [0.011, 0.008, 0], (0, 0, 1), casca=c, cor=OSSO_CLARO)
    for i, t in enumerate((0.150, 0.190, 0.228, 0.262)):
        p = no_cranio(t, 0.052 - 0.010 * i, -0.034)
        m.varrida(f"dente{i}", "head", [p, p - R_CRANIO[:, 2] * 0.022, p - R_CRANIO[:, 2] * 0.042], redonda(5), [0.008, 0.006, 0], (0, 0, 1), cor=OSSO_CLARO, esconder=None)
    for i, (t, r) in enumerate(((0.30, 0.128), (0.62, 0.108))):
        gola = elipsoide((0, 1.255 + 0.20 * t, 0.300 + 0.16 * t), (r * 1.08, r * 1.25, r))
        m.blindagem(f"gola{i}", "spine1" if i == 0 else "neck", gola, janela((0, 1.255 + 0.20 * t, 0.300 + 0.16 * t), (0, 0.5, 1), (0, 1, 0), par([(0.0, 0.060), (0.070, 0.080), (0.125, 0.040), (0.105, -0.030), (0.040, -0.050), (0.0, -0.090)]), 0.4),
                    somar(rampa((0, 1.45, 0.3), (0, -1, 0.3), 0.25, 0.004, 0.026), quilha((0, 0, 0), (1, 0, 0), 0.025, 0.014)), 0.020, 0.006, voxel=0.0055, modo="centro", peso=1.0, minimo=300, esconder=None)


def caneluras(n=10, fundo=0.16):
    a = np.arange(2 * n) * math.pi / n
    r = np.where(np.arange(2 * n) % 2 == 0, 1.0, 1.0 - fundo)
    return np.stack([r * np.sin(a), r * np.cos(a)], axis=1)


def perna(m: Bicho, n, pontos, raiz, k):
    """Arcobotante (coxa) que sobe do quadril ao joelho e coluna canelada (canela) que desce a prumo."""
    e = m.esq
    a, b, c, d = pontos
    u = unitario(b - a)
    cima = unitario(np.cross(np.cross(u, (0, 1, 0)), u))
    co, lo = Eixo(a, b, cima), Eixo(b, c, vec(b[0], 0, b[2]))
    pele = corrente(e, [n + "_hip", n + "_upper", n + "_lower"], [0.06, 0.05])
    m.varrida(f"{n}_carne", pele, curva([raiz, a, a + (b - a) * 0.35, b - (b - a) * 0.12, b + (c - b) * 0.07, b + (c - b) * 0.24], 18), feixes(14, 4, 0.08, 0.5),
              [(0, 0.120 * k), (0.25, 0.100 * k), (0.5, 0.070 * k), (0.75, 0.060 * k), (1, 0.046 * k)], cima, CARNE, manchado(MUSCULO), quina=75, esconder=None)
    m.casca(f"{n}_anel", 0.006, "lado", n + "_hip", OSSO, manchado(OSSO_VELHO), quina=42, esconder=None).torno(
        [(0.092 * k, -0.030), (0.128 * k, -0.034), (0.140 * k, -0.006), (0.128 * k, 0.024), (0.092 * k, 0.026)], a - u * 0.006, u, 18)
    # Arco de cima em quitina, arco de baixo em osso e os montantes entre os dois.
    alto = [co(-0.02, 0, 0.030), co(co.L * 0.30, 0, 0.072), co(co.L * 0.62, 0, 0.070), co(co.L * 1.02, 0, 0.026)]
    em, gomo = aduelas(5, 1.0, 0.84)
    perfil = np.interp(em, *np.transpose(calha(0.084 * k, 0.092 * k, 0.074 * k, 0.078 * k)))
    m.varrida(f"{n}_arco", n + "_upper", alto, CASCA_MEMBRO, [(t, r * g) for t, r, (_, g) in zip(em, perfil, gomo)], cima, QUITINA, ao_longo(alto, [CASCO_FUNDO, CASCO, CASCO_CLARO]), em=em, quina=34, esconder=None, peso=1.4)
    baixo = curva([co(0.035, 0, -0.082 * k), co(co.L * 0.38, 0, -0.128 * k), co(co.L * 0.72, 0, -0.150 * k), co(co.L * 1.00, 0, -0.175 * k)], 9)
    m.varrida(f"{n}_contra", n + "_upper", baixo, CASCA_MEMBRO, [0.022 * k, 0.026 * k, 0.024 * k, 0.018 * k], -cima, OSSO, manchado(OSSO_VELHO), quina=45, esconder=None)
    for i, t in enumerate((0.30, 0.50, 0.70)):
        q = baixo[round(t * 8)]
        m.varrida(f"{n}_montante{i}", n + "_upper", [q, q + cima * 0.055 * k, co(co.L * (t + 0.02), 0, -0.020)], redonda(6), [0.013 * k, 0.009 * k, 0.014 * k], u, OSSO, manchado(OSSO_VELHO), quina=60, esconder=None)

    # Coluna.
    L = lo.L
    m.varrida(f"{n}_fuste", n + "_lower", [lo(L * t) for t in (0.10, 0.18, 0.34, 0.52, 0.70, 0.86, 0.985)], caneluras(), np.array([0.060, 0.070, 0.062, 0.056, 0.057, 0.063, 0.074]) * k, lo.R[:, 2], QUITINA,
              ao_longo([b, c], [CASCO_FUNDO, CASCO, CASCO, CASCO]), quina=30, esconder=None)
    for i, (t, r, h, perfil) in enumerate(((0.085, 0.104, 0.034, "capitel"), (0.560, 0.074, 0.016, "anel"), (0.595, 0.070, 0.010, "anel"), (0.940, 0.092, 0.024, "base"))):
        r *= k
        P = [(r * 0.55, -h), (r * 1.06, -h), (r * 1.10, -h * 0.55), (r * 0.90, 0.0), (r * 0.80, h * 0.9), (r * 0.55, h)] if perfil == "capitel" else [(r * 0.6, -h), (r * 0.92, -h * 0.8), (r, 0), (r * 0.92, h * 0.8), (r * 0.6, h)]
        m.casca(f"{n}_{perfil}{i}", 0.006, "lado", n + "_lower", OSSO, manchado(OSSO_VELHO), quina=40, esconder=None).torno(P, lo(L * t), lo.R[:, 1], 18)
    corpo = varrer([lo(L * 0.05), lo(L * 0.5), lo(L)], redonda(20), [0.078 * k, 0.066 * k, 0.080 * k], lo.R[:, 2])[0]
    v = Volta(b, lo.R[:, 1], 0.070 * k, cima=lo.R[:, 2])
    alta = chanfrar([(-0.075, 0.075), (0.0, 0.055), (0.075, 0.075), (0.104, 0.170), (0.086, 0.330), (0.040, 0.440), (0.0, 0.560), (-0.040, 0.440), (-0.086, 0.330), (-0.104, 0.170)], 0.010)
    m.blindagem(f"{n}_greva", n + "_lower", corpo, v.mascara([(x * k, y) for x, y in alta]), somar(rampa(lo(0.05), lo.R[:, 1], 0.50, 0.008, 0.026 * k), quilha(b, lo.R[:, 0], 0.018, 0.016), laminado(b, lo.R[:, 1], 0.092, 0.013, 0.45)), 0.024, 0.007, voxel=0.0055, peso=1.4, minimo=900,
                lascas=0.2, esconder=None)
    baixa = chanfrar([(0.0, L - 0.330), (0.040, L - 0.235), (0.092, L - 0.180), (0.100, L - 0.030), (0.0, L + 0.010), (-0.100, L - 0.030), (-0.092, L - 0.180), (-0.040, L - 0.235)], 0.010)
    m.blindagem(f"{n}_soco", n + "_lower", corpo, v.mascara([(x * k, y) for x, y in baixa]), somar(rampa(lo(L - 0.33), lo.R[:, 1], 0.33, 0.006, 0.030 * k), quilha(b, lo.R[:, 0], 0.018, 0.014), laminado(b, lo.R[:, 1], 0.092, 0.012, -0.45)), 0.024, 0.007, voxel=0.0055, peso=1.2, minimo=600,
                lascas=0.2, esconder=None)
    # Três lancetas acesas entre as duas placas.
    for i, g in enumerate((-38, 0, 38)):
        r_ = math.radians(g)
        fora = lo.R[:, 2] * math.cos(r_) + lo.R[:, 0] * math.sin(r_)
        pts = [lo(L * t) + fora * 0.0535 * k for t in (0.615, 0.635, 0.665, 0.690 + 0.012 * (i == 1))]
        m.varrida(f"{n}_lanceta{i}", n + "_lower", pts, redonda(6, 0.7), [0.004, 0.0085, 0.0085, 0.0], fora, EMISSIVO, irradiar(pts[1], 0.09, [BRASA, BRASA, BRASA_FUNDA]), quina=70, esconder=None)
    # Estais de tendão, do capitel ao soco, do lado de dentro.
    for i, g in enumerate((140, 180, 220)):
        r_ = math.radians(g)
        fora = lo.R[:, 2] * math.cos(r_) + lo.R[:, 0] * math.sin(r_)
        pts = curva([lo(L * 0.10) + fora * 0.070 * k, lo(L * 0.30) + fora * 0.092 * k, lo(L * 0.70) + fora * 0.088 * k, lo(L * 0.93) + fora * 0.066 * k], 8)
        m.varrida(f"{n}_estai{i}", n + "_lower", pts, redonda(6), [0.016 * k, 0.010 * k, 0.010 * k, 0.016 * k], fora, CARNE, manchado(MUSCULO), quina=75, esconder=None)
    # Joelho: elmo com pináculo.
    elmo = elipsoide(b, (0.092 * k, 0.098 * k, 0.098 * k), lo.R)
    vj = Volta(b, lo.R[:, 1], 0.095 * k, cima=lo.R[:, 2])
    m.blindagem(f"{n}_elmo", n + "_lower", elmo, vj.mascara([(x * k, y * k) for x, y in chanfrar([(-0.130, -0.085), (0.0, -0.105), (0.130, -0.085), (0.165, 0.010), (0.080, 0.070), (0.0, 0.125), (-0.080, 0.070), (-0.165, 0.010)], 0.010)]),
                somar(rampa(lo(-0.09), lo.R[:, 1], 0.20, 0.006, 0.030), quilha(b, lo.R[:, 0], 0.022, 0.018)), 0.028, 0.008, voxel=0.0055, peso=1.3, minimo=600, lascas=0.3, esconder=None)
    for i, (x, z, h, r) in enumerate(((0.0, 0.026, 0.330, 0.027), (0.060, -0.010, 0.185, 0.018), (-0.060, -0.010, 0.185, 0.018))):
        p = b + (lo.R[:, 0] * x + lo.R[:, 2] * z) * k + vec(0, 0.040, 0)
        fora = lo.R[:, 2]
        esp = [p, p + vec(0, h * 0.28, 0) + fora * 0.006, p + vec(0, h * 0.34, 0) + fora * 0.008, p + vec(0, h * 0.62, 0) + fora * 0.018, p + vec(0, h, 0) + fora * 0.040]
        m.varrida(f"{n}_pinaculo{i}", n + "_lower", esp, redonda(7), np.array([r * 1.25, r * 0.80, r * 1.10, r * 0.66, 0.0]) * k, fora, OSSO, ao_longo([esp[0], esp[-1]], [CASCO_FUNDO, CASCO_FUNDO, OSSO_VELHO, OSSO_CLARO]), quina=36, esconder=None, peso=1.2)

    # Pé: plinto em degraus e garras.
    m.casca(f"{n}_tornozelo", 0.006, "lado", n + "_foot", CARNE, manchado(MUSCULO_FUNDO), quina=70, esconder=None, peso=0.6, minimo=160).peca(elipsoide(c, (0.066 * k, 0.050, 0.066 * k)))
    m.casca(f"{n}_plinto", 0.006, "lado", n + "_foot", QUITINA, manchado(CASCO), quina=34, esconder=None).torno(
        [(0.0, 0.0), (0.150 * k, 0.0), (0.158 * k, 0.012), (0.158 * k, 0.034), (0.128 * k, 0.050), (0.130 * k, 0.082), (0.102 * k, 0.100), (0.092 * k, 0.150), (0.072 * k, 0.176), (0.030, 0.150), (0.0, 0.150)], d, (0, 1, 0), 16)
    for i, g in enumerate((-60, -20, 20, 60, 180)):
        r_ = math.radians(g)
        fora = lo.R[:, 2] * math.cos(r_) + lo.R[:, 0] * math.sin(r_)
        fora = unitario(vec(fora[0], 0, fora[2]))
        t = 0.8 if g == 180 else 1.0
        garra = curva([d + fora * 0.095 * k + vec(0, 0.112, 0), d + fora * 0.160 * k + vec(0, 0.100, 0), d + fora * (0.120 + 0.095 * t) * k + vec(0, 0.046, 0), d + fora * (0.120 + 0.125 * t) * k + vec(0, 0.002, 0)], 7)
        m.varrida(f"{n}_garra{i}", n + "_foot", garra, GARRA, [(0, 0.030 * k), (0.35, 0.037 * k), (0.75, 0.024 * k), (1, 0.003)], (0, 1, 0), cor=ao_longo(garra, [CASCO_FUNDO, OSSO_VELHO, OSSO_CLARO]), esconder=None)


def pernas(m: Bicho):
    perna(m, "leg0", DIANTEIRA, vec(0.140, 1.115, 0.185), 1.08)
    perna(m, "leg2", TRASEIRA, vec(0.110, 1.075, -0.275), 0.96)


def construir(grosseiro=1.0) -> Bicho:
    m = Bicho("guardian", esqueleto(), poeira(1.8), grosseiro)
    for parte in (nave, portal, petalas, placas, dorso, cabeca, pernas):
        parte(m)
    return m


if __name__ == "__main__":
    executar("guardian", construir, FATOR, ALTURA, 60000, 14000)
