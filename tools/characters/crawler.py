"""Rastejador: enxame de seis pernas, baixo e rápido, com a carapaça em leque.

    python crawler.py [--saida pasta] [--rascunho]

Desenhado três vezes maior que o real (FATOR). Frente em +Z; o que tem par é desenhado só em +X.
"""

from __future__ import annotations

import math
import sys
from pathlib import Path

import numpy as np

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))

from forja.bicho import (ANEIS_CALHA, BRASA, BRASA_FUNDA, CASCA_MEMBRO, CASCO, CASCO_CLARO, CASCO_FUNDO, GARRA, GASTO, MUSCULO,
                         MUSCULO_FUNDO, OSSO_CLARO, OSSO_VELHO, Bicho, Volta, ao_longo, calha, executar, feixes, irradiar,
                         lamina, lascado, manchado, poeira, quilha, quina_gasta, rampa, redonda, somar, varrer)
from forja.esqueleto import Esqueleto, corrente
from forja.montagem import CARNE, EMISSIVO, OSSO, QUITINA
from forja.sdf import caixa, chanfrar, curva, elipsoide, extrusao, intersecao, loft, semiespaco, unitario, vec

FATOR = 1 / 3
ALTURA = 0.35

DEITADO = np.array([[-1.0, 0, 0], [0, 0, 1.0], [0, 1.0, 0]])  # loft com Y local para a frente e Z local para cima
DO_ALTO = np.array([[1.0, 0, 0], [0, 0, -1.0], [0, 1.0, 0]])  # contorno (x, z) visto de cima

# Quadril, joelho, tornozelo e ponta, da frente para trás.
PERNAS = [((0.20, 0.50, 0.30), (0.33, 0.52, 0.36), (0.66, 0.86, 0.62), (0.90, 0.26, 0.86), (0.97, 0.0, 0.93)),
          ((0.23, 0.50, 0.06), (0.37, 0.52, 0.06), (0.78, 0.86, 0.02), (1.06, 0.26, -0.02), (1.14, 0.0, -0.03)),
          ((0.21, 0.50, -0.18), (0.34, 0.52, -0.24), (0.70, 0.88, -0.60), (0.94, 0.28, -0.96), (1.01, 0.0, -1.05))]
CUBO = vec(0, 0.90, 0.40)  # centro de onde o leque abre
DOMO = elipsoide((0, -0.16, 0.0), (1.12, 1.06, 1.62))


def esqueleto() -> Esqueleto:
    e = Esqueleto()
    e.osso("root", None, (0, 0, 0), (0, 0.2, 0))
    e.osso("pelvis", "root", (0, 0.55, -0.12), (0, 0.55, 0.08), (0, 1, 0))
    e.osso("spine", "pelvis", (0, 0.55, 0.08), (0, 0.54, 0.40), (0, 1, 0))
    e.osso("neck", "spine", (0, 0.54, 0.40), (0, 0.51, 0.52), (0, 1, 0))
    e.osso("head", "neck", (0, 0.51, 0.52), (0, 0.42, 0.90), (0, 1, 0))
    e.osso("tail0", "pelvis", (0, 0.52, -0.30), (0, 0.46, -0.62), (0, 1, 0))
    e.osso("tail1", "tail0", (0, 0.46, -0.62), (0, 0.40, -0.96), (0, 1, 0))
    e.osso("jaw_l", "head", (0.13, 0.43, 0.74), (0.20, 0.38, 1.06), (0, 1, 0))
    e.osso("fan_l", "spine", (0.05, 0.84, 0.34), (0.50, 0.70, -0.40), (0, 1, 0))
    for i, (a, b, c, d, f) in enumerate(PERNAS):
        n = f"leg{2 * i}"
        fora = unitario(vec(c[0], 0, c[2]) - vec(b[0], 0, b[2])) + vec(0, 0.6, 0)
        e.osso(n + "_hip", "spine" if i < 2 else "pelvis", a, b, (0, 1, 0))
        e.osso(n + "_upper", n + "_hip", b, c, fora)
        e.osso(n + "_lower", n + "_upper", c, d, fora)
        e.osso(n + "_foot", n + "_lower", d, f, fora)
    e.encaixe("socket_eye_l", "head", (0.125, 0.52, 0.83), (0.45, 0.2, 0.9))
    e.espelhar()
    e.encaixe("socket_muzzle", "head", (0, 0.40, 0.98), (0, 0, 1))
    e.encaixe("socket_core", "spine", (0, 0.70, 0.05), (0, 1, 0), cima=(0, 0, 1), radius=0.20)
    e.encaixe("socket_hit", "spine", (0, 0.55, 0.05), (0, 0, 1), radius=0.45)
    return e


def do_alto(poligono, y=0.6, meia=0.7):
    return extrusao(poligono, meia * 2, (0, y, 0), DO_ALTO)


def corpo(m: Bicho):
    e = m.esq
    pele = corrente(e, ["tail0", "pelvis", "spine", "neck"], [0.14, 0.18, 0.08], normais=[(0, 0, 1)] * 3)
    linha = [(0, 0.505 + 0.015 * (z > -0.3), z) for z in (-0.52, -0.42, -0.26, -0.04, 0.18, 0.36, 0.50, 0.57)]
    m.varrida("torax", pele, linha, redonda(14), [0.07, 0.17, 0.25, 0.285, 0.27, 0.22, 0.14, 0.08], (0, 1, 0), CARNE, manchado(MUSCULO_FUNDO), "unico", quina=75,
              espessura=[0.07, 0.14, 0.195, 0.22, 0.22, 0.185, 0.12, 0.08])
    forma = loft([(-0.50, 0.10, 0.10, 0, -0.03), (-0.34, 0.23, 0.18, 0, 0.0, 2.2), (-0.05, 0.28, 0.22, 0, 0.0, 2.3), (0.24, 0.26, 0.22, 0, 0.0, 2.3),
                  (0.42, 0.19, 0.17, 0, 0.0, 2.2), (0.56, 0.11, 0.10, 0, -0.01)], (0, 0.52, 0), DEITADO, borda=0.03)
    # Forro sob o leque: fecha a vista e dá fundo escuro à brasa.
    m.casca("forro", 0.014, "centro", "spine", CARNE, manchado(CASCO_FUNDO), peso=0.3, minimo=160, quina=70, esconder=None).peca(
        lamina(DOMO, do_alto([(-0.30, 0.44), (0.30, 0.44), (0.50, 0.10), (0.42, -0.45), (0, -0.70), (-0.42, -0.45), (-0.50, 0.10)]), -0.012, 0.05, 0.0))
    # Pleuritos: abas que cobrem a raiz das pernas.
    v = Volta((0, 0.52, 0), (0, 0, 1), 0.30, lado=(1, 0, 0))
    for i, (z0, z1) in enumerate(((0.20, 0.45), (-0.06, 0.18), (-0.34, -0.08))):
        mask = v.mascara(chanfrar([(0.20, z0), (0.20, z1), (0.40, z1 - 0.02), (0.475, (z0 + z1) / 2 + 0.02), (0.40, z0 + 0.03)], 0.03))
        m.blindagem(f"pleurito{i}", "pelvis" if i == 2 else "spine", forma, mask, rampa((0.10, 0.75, 0), (0.5, -1, 0), 0.4, 0.03, 0.075), 0.026, 0.007, cor=manchado(CASCO), peso=0.8)
    for i, (z0, z1, w) in enumerate(((0.16, 0.46, 0.15), (-0.12, 0.20, 0.19), (-0.40, -0.08, 0.15))):
        mask = intersecao(do_alto(chanfrar([(-w, z0), (w, z0), (w * 0.9, z1), (-w * 0.9, z1)], 0.05), 0.35, 0.18), semiespaco((0, 0.45, 0), (0, 1, 0)))
        m.blindagem(f"ventre{i}", "pelvis" if i else "spine", forma, mask, rampa((0, 0, z1), (0, 0, -1), z1 - z0, 0.006, 0.030), 0.024, 0.007,
                    cor=manchado(CASCO_FUNDO), gasto=None, modo="centro", voxel=0.012, peso=0.4)


def setor(a0, a1, r0, r1, ponta, passos=5):
    """Lamela do leque vista de cima: gomo de `a0` a `a1` graus (0 = para trás), que termina em ponta."""
    def p(a, r):
        return (r * math.sin(math.radians(a)), CUBO[2] - r * math.cos(math.radians(a)))
    meio = (a0 + a1) / 2
    abre = np.linspace(0, 1, passos + 1)
    lado0 = [p(a0 + 1.6 * (1 - t), r0 + (r1 - r0) * t) for t in abre]
    lado1 = [p(a1 - 1.6 * (1 - t), r0 + (r1 - r0) * t) for t in abre]
    return lado0 + [p(meio, r1 + ponta)] + lado1[::-1]


def leque(m: Bicho):
    """Placa central e quatro lamelas por lado, cada uma passando por cima da seguinte; a brasa respira nas frestas."""
    lamelas = [(-11.0, 11.0, 1.06, 0.20, 0.070, "centro", "spine"), (14.0, 36.0, 1.00, 0.20, 0.060, "lado", "fan_l"), (39.5, 61.0, 0.86, 0.18, 0.050, "lado", "fan_l"),
               (65.0, 86.0, 0.68, 0.15, 0.040, "lado", "fan_l"), (90.5, 114.0, 0.50, 0.12, 0.030, "lado", "fan_l")]
    for i, (a0, a1, r, ponta, h, modo, osso) in enumerate(lamelas):
        meio = math.radians((a0 + a1) / 2)
        d, lado = vec(math.sin(meio), 0, -math.cos(meio)), vec(math.cos(meio), 0, math.sin(meio))
        relevo = [rampa(CUBO, d, r + ponta, h - 0.012, h + 0.075, 2.0), quilha(CUBO, lado, 0.045, 0.026)]
        m.blindagem(f"lamela{i}", osso, DOMO, do_alto(setor(a0, a1, 0.13, r, ponta)), somar(*relevo), 0.026, 0.009, voxel=0.009, modo=modo,
                    cor=irradiar(CUBO, r + ponta, [CASCO_FUNDO, CASCO, CASCO, CASCO_CLARO]), peso=1.4, minimo=130 if i == 0 else 200, esconder=None)
        if i < 4:
            a = math.radians((a1 + lamelas[i + 1][0]) / 2)
            alto = np.array([CUBO + vec(math.sin(a), 0, -math.cos(a)) * t for t in np.linspace(0.16, 0.78 * lamelas[i + 1][2], 6)])
            alto[:, 1] = -0.16 + 1.06 * np.sqrt(1 - (alto[:, 0] / 1.12) ** 2 - (alto[:, 2] / 1.62) ** 2) + h - 0.020
            m.varrida(f"brasa{i}", osso, alto, redonda(4), [0.010, 0.020, 0.018, 0.011, 0.0], (0, 1, 0), EMISSIVO, irradiar(CUBO, 0.72 * r, [BRASA, BRASA, BRASA_FUNDA]), esconder=None)
    # Escudo da nuca, onde o leque se prende, e as duas golas que descem para a cabeça.
    nuca = elipsoide((0, 0.27, 0.06), (0.62, 0.60, 0.80))
    esc = [(0, 0.66), (0.075, 0.585), (0.17, 0.60), (0.27, 0.48), (0.285, 0.34), (0.20, 0.20), (0.09, 0.17), (0, 0.08)]
    esc = esc + [(-x, z) for x, z in esc[-2:0:-1]]
    m.blindagem("escudo", "spine", nuca, do_alto(esc), somar(rampa((0, 0, 0.66), (0, 0, -1), 0.55, 0.062, 0.125), quilha((0, 0, 0), (1, 0, 0), 0.05, 0.034),
                quilha((0.135, 0, 0.4), (1, 0, 0.25), 0.04, 0.024), quilha((-0.135, 0, 0.4), (-1, 0, 0.25), 0.04, 0.024)), 0.040, 0.010, modo="centro",
                cor=irradiar(CUBO, 0.42, [CASCO_CLARO, CASCO, CASCO_FUNDO]), peso=1.6, minimo=330, lascas=0.15, esconder=None)
    pescoco = elipsoide((0, 0.50, 0.42), (0.19, 0.175, 0.33))
    m.varrida("nuca", corrente(m.esq, ["spine", "neck", "head"], [0.05, 0.05], normais=[(0, 0, 1)] * 2), [(0, 0.50, z) for z in (0.36, 0.42, 0.50, 0.58, 0.66, 0.72)], redonda(12),
              [0.17, 0.185, 0.18, 0.165, 0.14, 0.10], (0, 1, 0), CARNE, manchado(MUSCULO), "unico", quina=75, espessura=[0.16, 0.17, 0.165, 0.15, 0.125, 0.09], tampas=(False, False))
    for i, (z0, z1, w, osso) in enumerate(((0.50, 0.66, 0.20, "spine"), (0.60, 0.735, 0.15, "neck"))):
        mask = intersecao(do_alto([(-w, z0), (w, z0), (w * 0.92, z1 - 0.05), (0, z1), (-w * 0.92, z1 - 0.05)]), semiespaco((0, 0.50, 0), (0, -1, 0)))
        m.blindagem(f"gola{i}", osso, pescoco, mask, somar(rampa((0, 0, z0), (0, 0, 1), z1 - z0, 0.050 - 0.02 * i, 0.030 - 0.02 * i), quilha((0, 0, 0), (1, 0, 0), 0.05, 0.02)),
                    0.024, 0.007, modo="centro", peso=0.8, esconder=None)


FRONTE = do_alto([(0, 0.97), (0.040, 0.86), (0.105, 0.80), (0.125, 0.68), (0.09, 0.58), (0, 0.50), (-0.09, 0.58), (-0.125, 0.68), (-0.105, 0.80), (-0.040, 0.86)])
TESTA = somar(rampa((0, 0, 0.97), (0, 0, -1), 0.42, 0.010, 0.050), quilha((0, 0, 0), (1, 0, 0), 0.040, 0.020))


def cabeca(m: Bicho):
    c = m.casca("cabeca", 0.007, "centro", "head", QUITINA, manchado(CASCO, topo=(0.40, 0.62, CASCO_CLARO)), peso=1.1, minimo=480, quina=40)
    forma = loft([(0.50, 0.115, 0.095, 0, 0.0, 2.2), (0.64, 0.165, 0.115, 0, -0.010, 2.5), (0.78, 0.155, 0.098, 0, -0.040, 2.6), (0.88, 0.110, 0.070, 0, -0.075, 2.6),
                  (0.97, 0.055, 0.036, 0, -0.110, 2.3)], (0, 0.52, 0), DEITADO, borda=0.012)
    c.peca(forma)
    c.peca(lamina(forma, FRONTE, TESTA, 0.030, 0.007), cor=manchado(CASCO_CLARO))
    c.pintar(quina_gasta(forma, FRONTE, TESTA, 0.007), cor=lascado(CASCO, GASTO), pecas=(1,), fina=True)
    # Olhos: duas frestas oblíquas por lado, sem globo.
    for k, (x, y, z, w) in enumerate(((0.128, 0.520, 0.835, 0.040), (0.158, 0.505, 0.745, 0.030))):
        for s in (1, -1):
            c.corte(caixa((s * x, y, z), (0.030, 0.0075, w), rot=np.array([[1, 0, 0], [0, 1, 0], [-0.55 * s, 0.25, 1]]).T / 1.1), material=EMISSIVO, cor=BRASA)
    m.casca("boca", 0.009, "centro", "head", CARNE, manchado(MUSCULO), peso=0.6).peca(elipsoide((0, 0.405, 0.80), (0.095, 0.045, 0.15)))
    # Mandíbulas laterais em foice, com dentes na face interna.
    linha = curva([(0.12, 0.43, 0.70), (0.245, 0.415, 0.83), (0.265, 0.39, 1.00), (0.165, 0.365, 1.17), (0.02, 0.35, 1.24)], 11)
    c = m.varrida("mandibula", "jaw_l", linha, GARRA, [(0, 0.050), (0.18, 0.066), (0.5, 0.050), (0.8, 0.030), (1, 0)], (0, 1, 0), cor=ao_longo(linha, [CASCO_FUNDO, OSSO_VELHO, OSSO_CLARO, CASCO_FUNDO]),
                  espessura=[(0, 0.040), (0.18, 0.046), (0.5, 0.032), (0.8, 0.020), (1, 0)], peso=2.0, esconder=None)
    for i, t in ((4, 0.075), (6, 0.070), (8, 0.055)):
        d = unitario(linha[i + 1] - linha[i - 1])
        dentro = unitario(np.cross(d, (0, 1, 0))) * -1
        dentro = dentro if dentro[0] < 0 else -dentro
        m.varrida("", "jaw_l", [linha[i], linha[i] + dentro * t * 0.6 + d * 0.012, linha[i] + dentro * t + d * 0.035], redonda(5), [0.024, 0.015, 0], (0, 1, 0), casca=c, cor=OSSO_CLARO)
    m.casca("raiz_mandibula", 0.007, "lado", "head", CARNE, manchado(MUSCULO), peso=0.8, quina=70).peca(elipsoide((0.115, 0.435, 0.72), (0.070, 0.055, 0.080)))


def cauda(m: Bicho):
    e = m.esq
    pele = corrente(e, ["pelvis", "tail0", "tail1"], [0.06, 0.06], normais=[(0, 0, -1)] * 2)
    linha = curva([(0, 0.53, -0.30), (0, 0.47, -0.62), (0, 0.40, -0.96)], 9)
    m.varrida("cauda", pele, linha, feixes(10, 2, 0.06), [0.17, 0.125, 0.07], (0, 1, 0), CARNE, manchado(MUSCULO_FUNDO), "unico", quina=75)
    corpo_ = varrer(linha, redonda(16), [0.175, 0.13, 0.075], (0, 1, 0))[0]
    for i, (z0, z1, w, osso) in enumerate(((-0.30, -0.60, 0.21, "tail0"), (-0.54, -0.80, 0.16, "tail0"), (-0.74, -0.99, 0.12, "tail1"))):
        mask = intersecao(do_alto([(-w * 0.8, z0), (w * 0.8, z0), (w, z1 + 0.10), (w * 0.4, z1 + 0.03), (0, z1 - 0.05), (-w * 0.4, z1 + 0.03), (-w, z1 + 0.10)]),
                          semiespaco((0, 0.44 - 0.03 * i, 0), (0, -1, 0)))
        m.casca(f"tergito{i}", 0.008, "centro", osso, QUITINA, manchado(CASCO), peso=0.8, quina=38).peca(
            lamina(corpo_, mask, somar(rampa((0, 0, z0), (0, 0, -1), z0 - z1, 0.012, 0.040), quilha((0, 0, 0), (1, 0, 0), 0.04, 0.018)), 0.024, 0.006))
    ferrao = curva([(0, 0.40, -0.90), (0, 0.41, -1.04), (0, 0.48, -1.20)], 6)
    m.varrida("ferrao", "tail1", ferrao, GARRA, [0.045, 0.034, 0], (0, 1, 0), cor=ao_longo(ferrao, [OSSO_VELHO, OSSO_CLARO]), modo="unico")


def pernas(m: Bicho):
    e = m.esq
    for i, (a, b, c_, d, f) in enumerate(PERNAS):
        a, b, c_, d, f = map(vec, (a, b, c_, d, f))
        n = f"leg{2 * i}"
        dorso = e[n + "_upper"].R[:, 2]
        # Carne contínua do quadril ao tornozelo.
        pele = corrente(e, [n + "_hip", n + "_upper", n + "_lower"], [0.05, 0.05])
        linha = curva([a, b, b + (c_ - b) * 0.5, c_ - (c_ - b) * 0.10, c_ + (d - c_) * 0.10, c_ + (d - c_) * 0.5, d], 11)
        m.varrida(f"carne{i}", pele, linha, feixes(7, 2, 0.08), [(0, 0.085), (0.18, 0.072), (0.40, 0.052), (0.52, 0.050), (0.62, 0.046), (1, 0.028)], dorso, CARNE, manchado(MUSCULO),
                  quina=75, esconder=None, peso=0.8)
        m.casca(f"anel{i}", 0.006, "lado", "spine" if i < 2 else "pelvis", OSSO, manchado(OSSO_VELHO), quina=45).torno(
            [(0.070, -0.03), (0.112, -0.03), (0.118, 0.0), (0.104, 0.022), (0.070, 0.022)], a + (b - a) * 0.30, b - a, 9)
        # Fêmur: calha de quitina com crista; canela: esporão que afina até a garra.
        L = c_ - b
        fem = [b + L * 0.08, b + L * 0.5 + dorso * 0.018, b + L * 0.95]
        k = m.varrida(f"femur{i}", n + "_upper", fem, CASCA_MEMBRO, calha(0.066, 0.084, 0.076, 0.074), dorso, QUITINA,
                      ao_longo(fem, [CASCO_FUNDO, CASCO, CASCO, CASCO, CASCO_CLARO]), esconder=None, peso=1.2, em=ANEIS_CALHA)
        p = b + L * 0.80 + dorso * 0.062
        m.varrida("", n + "_upper", [p, p + dorso * 0.040 + unitario(L) * 0.020, p + dorso * 0.055 + unitario(L) * 0.075], GARRA, [0.026, 0.018, 0], dorso, casca=k, cor=OSSO_VELHO)
        L = d - c_
        fora = e[n + "_lower"].R[:, 2]
        tib = [c_ + L * 0.03, c_ + L * 0.35 + fora * 0.022, c_ + L * 1.02]
        m.varrida(f"tibia{i}", n + "_lower", tib, CASCA_MEMBRO, calha(0.060, 0.070, 0.054, 0.043), fora, QUITINA,
                  ao_longo(tib, [CASCO_CLARO, CASCO, CASCO, CASCO_FUNDO, CASCO_FUNDO]), esconder=None, peso=1.2, em=ANEIS_CALHA)
        esp = c_ + L * 0.30 + fora * 0.070
        m.varrida(f"espinho{i}", n + "_lower", [esp, esp + fora * 0.030 + unitario(L) * 0.050, esp + fora * 0.035 + unitario(L) * 0.115], GARRA, [0.022, 0.015, 0], fora, cor=OSSO_VELHO)
        gar = curva([d - unitario(L) * 0.02, d + (f - d) * 0.5 + fora * 0.012, f], 5)
        m.varrida(f"garra{i}", n + "_foot", gar, GARRA, [0.034, 0.026, 0], fora, cor=ao_longo(gar, [OSSO_VELHO, OSSO_CLARO, CASCO_FUNDO]), esconder=None)


def construir(grosseiro=1.0) -> Bicho:
    m = Bicho("crawler", esqueleto(), poeira(1.0), grosseiro)
    for parte in (corpo, leque, cabeca, cauda, pernas):
        parte(m)
    return m


if __name__ == "__main__":
    executar("crawler", construir, FATOR, ALTURA, 8000, 2000)
