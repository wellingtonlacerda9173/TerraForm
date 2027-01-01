"""Espreitador: bípede magro de pernas invertidas, braços-lâmina recolhidos e cabeça-fenda que se abre ao atirar.

    python stalker.py [--saida pasta] [--rascunho]

Unidades em metros, na medida real. Frente em +Z; o que tem par é desenhado só em +X.
"""

from __future__ import annotations

import sys
from pathlib import Path

import numpy as np

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))

from forja.bicho import (ANEIS_CALHA, BRASA, BRASA_FUNDA, CASCA_MEMBRO, CASCO, CASCO_CLARO, CASCO_FUNDO, GARRA, GASTO, LAMINA, MUSCULO,
                         MUSCULO_FUNDO, OSSO_CLARO, OSSO_VELHO, Bicho, Volta, ao_longo, ao_redor, calha, executar, feixes, fundir, irradiar,
                         manchado, par, poeira, quilha, rampa, raso, redonda, somar, varrer)
from forja.esqueleto import Esqueleto, corrente
from forja.montagem import CARNE, EMISSIVO, OSSO, QUITINA
from forja.sdf import Eixo, base, chanfrar, curva, elipsoide, extrusao, intersecao, loft, semiespaco, tubo, uniao, unitario, vec

FATOR = 1.0
ALTURA = 2.10

QUADRIL, JOELHO, JARRETE, BOLA, PONTA = (vec(0.092, 1.11, -0.095), vec(0.150, 0.785, 0.165), vec(0.148, 0.410, -0.165),
                                         vec(0.155, 0.055, 0.030), vec(0.155, 0.0, 0.200))
OMBRO, COTOVELO, PULSO, FIO = vec(0.165, 1.555, -0.005), vec(0.300, 1.300, -0.110), vec(0.255, 1.425, 0.225), vec(0.225, 0.830, 0.140)
CABECA = vec(0, 1.795, 0.165)
FRENTE = unitario((0, -0.24, 1))
R_CABECA = base(FRENTE, (0, 1, 0))

COLUNA = curva([(0, 1.02, -0.095), (0, 1.14, -0.110), (0, 1.27, -0.110), (0, 1.42, -0.070), (0, 1.56, -0.010), (0, 1.68, 0.050), (0, 1.755, 0.105)], 25)
LARGO = [0.070, 0.092, 0.062, 0.118, 0.142, 0.092, 0.058]
FUNDO = [0.078, 0.094, 0.064, 0.122, 0.128, 0.088, 0.060]
TRONCO = varrer(COLUNA, redonda(28), LARGO, (0, 0, 1), espessura=FUNDO)[0]
CRANIO = loft([(-0.02, 0.044, 0.050), (0.06, 0.074, 0.092, 0, 0.012), (0.17, 0.080, 0.112, 0, 0.012, 2.1), (0.31, 0.062, 0.092, 0, 0.0, 2.1), (0.44, 0.036, 0.058, 0, -0.014),
               (0.545, 0.010, 0.020, 0, -0.030)], CABECA, R_CABECA, borda=0.004)


def na_cabeca(t, x, y):
    return CABECA + FRENTE * t + R_CABECA[:, 2] * y + vec(x, 0, 0)


def esqueleto() -> Esqueleto:
    e = Esqueleto()
    e.osso("root", None, (0, 0, 0), (0, 0.2, 0))
    e.osso("pelvis", "root", (0, 1.10, -0.105), (0, 1.24, -0.112))
    e.osso("spine0", "pelvis", (0, 1.24, -0.112), (0, 1.38, -0.085))
    e.osso("spine1", "spine0", (0, 1.38, -0.085), (0, 1.60, 0.010))
    e.osso("neck", "spine1", (0, 1.64, 0.030), CABECA)
    e.osso("head", "neck", CABECA, na_cabeca(0.30, 0, 0), (0, 1, 0))
    e.osso("jaw_l", "head", na_cabeca(0.045, 0.058, 0), na_cabeca(0.52, 0.012, -0.02), (0, 1, 0))
    e.osso("clavicle_l", "spine1", (0.06, 1.56, 0.0), OMBRO)
    e.osso("arm_upper_l", "clavicle_l", OMBRO, COTOVELO, (0, 0, -1))
    e.osso("arm_lower_l", "arm_upper_l", COTOVELO, PULSO, (0, 1, 0))
    e.osso("blade_l", "arm_lower_l", PULSO, FIO, (0, 0, 1))
    e.osso("leg0_hip", "pelvis", (0.040, 1.12, -0.10), QUADRIL, (0, 0, 1))
    e.osso("leg0_upper", "leg0_hip", QUADRIL, JOELHO, (0, 0.6, 1))
    e.osso("leg0_lower", "leg0_upper", JOELHO, JARRETE, (0, 0, 1))
    e.osso("leg0_foot", "leg0_lower", JARRETE, BOLA, (0, 0, 1))
    e.osso("leg0_toe", "leg0_foot", BOLA, PONTA, (0, 1, 0))
    for i, (t, y) in enumerate(((0.235, 0.058), (0.175, 0.030))):
        e.encaixe(f"socket_eye{i}_l", "jaw_l", na_cabeca(t, 0.078, y), (0.9, 0.1, 0.3))
    e.espelhar()
    e.encaixe("socket_muzzle", "head", na_cabeca(0.40, 0, -0.005), FRENTE)
    e.encaixe("socket_core", "spine1", (0, 1.50, 0.115), (0, 0.1, 1), radius=0.10)
    e.encaixe("socket_hit", "spine1", (0, 1.45, 0.0), (0, 0, 1), radius=0.32)
    return e


def tronco(m: Bicho):
    e = m.esq
    pele = corrente(e, ["pelvis", "spine0", "spine1", "neck"], [0.06, 0.06, 0.05], normais=[(0, 1, 0), (0, 1, 0.2), (0, 1, 0.5)])
    c = m.casca("tronco", 0.005, "centro", pele, CARNE, manchado(MUSCULO_FUNDO), peso=1.0, minimo=1500, quina=65, esconder=0.006)
    c.peca(TRONCO)
    # Ventre côncavo e costelas de osso, com a brasa entre elas.
    pos = [(1.355, 0.62), (1.420, 0.80), (1.485, 0.92), (1.550, 0.92)]
    for i, (y, w) in enumerate(pos):
        z = float(np.interp(y, COLUNA[:, 1], COLUNA[:, 2]))
        eixo = unitario((0, 1, 0.42))
        pts, _ = ao_redor(TRONCO, (0, y, z), eixo, 168, 30 + 12 * (3 - i), 0.004, 13, queda=-0.052)
        m.varrida(f"costela{i}", "spine1", pts, redonda(6, 1.15), [(0, 0.012), (0.3, 0.017), (0.75, 0.014), (1, 0.006)], eixo, cor=ao_longo(pts, [OSSO_VELHO, OSSO_CLARO, OSSO_VELHO]), quina=70)
        if i < 3:
            pts, _ = ao_redor(TRONCO, (0, y + 0.032, z + 0.014), eixo, 126, 52, 0.0, 8, queda=-0.040)
            c.corte(tubo(pts, np.array([0.002, 0.005, 0.007, 0.0085, 0.0085, 0.007, 0.005, 0.002])).simetrico(), material=EMISSIVO, cor=irradiar(pts[4], 0.085, [BRASA, BRASA_FUNDA, BRASA_FUNDA]))
    # Esterno em quilha, placas da cintura e a placa púbica.
    v = Volta((0, 1.50, -0.035), (0, 1, 0.42), 0.14, cima=(0, 0, 1))
    m.blindagem("esterno", "spine1", TRONCO, v.mascara(par([(0.0, -0.135), (0.034, -0.060), (0.082, 0.040), (0.088, 0.118), (0.0, 0.150)])),
                somar(rampa((0, 1.40, 0), (0, 1, 0), 0.25, 0.010, 0.026), quilha((0, 0, 0), (1, 0, 0), 0.045, 0.026)), 0.016, 0.005, modo="centro", voxel=0.004, peso=1.5, minimo=260,
                cor=manchado(CASCO))
    for i, (y, z, a) in enumerate(((1.215, -0.112, 0.042), (1.275, -0.110, 0.036))):
        v = Volta((0, y, z), (0, 1, 0), 0.075, cima=(0, 0, 1))
        m.blindagem(f"ventre{i}", "spine0" if i else "pelvis", TRONCO, v.mascara(par([(0.0, -0.040), (a * 1.4, -0.018), (a * 1.6, 0.030), (0.0, 0.038)])),
                    rampa((0, y - 0.04, 0), (0, 1, 0), 0.08, 0.018, 0.006), 0.012, 0.004, modo="centro", voxel=0.004, cor=manchado(CASCO_FUNDO), peso=0.8)
    v = Volta((0, 1.10, -0.10), (0, 1, 0), 0.10, cima=(0, 0, 1))
    m.blindagem("pubis", "pelvis", TRONCO, v.mascara(par([(0.0, -0.150), (0.030, -0.075), (0.075, 0.010), (0.090, 0.072), (0.0, 0.050)])),
                somar(rampa((0, 1.17, 0), (0, -1, 0), 0.2, 0.006, 0.034), quilha((0, 0, 0), (1, 0, 0), 0.03, 0.016)), 0.014, 0.005, modo="centro", voxel=0.004, peso=1.0)
    dorso(m)


def dorso(m: Bicho):
    """Escamas da coluna, cada uma com um espinho de osso voltado para trás."""
    dados = [(1.13, 0.085, 0.10, "pelvis", 0.050), (1.225, 0.066, 0.09, "pelvis", 0.060), (1.315, 0.082, 0.10, "spine0", 0.085), (1.405, 0.108, 0.115, "spine1", 0.130),
             (1.500, 0.125, 0.125, "spine1", 0.190), (1.595, 0.105, 0.115, "spine1", 0.165)]
    for i, (y, a, h, osso, esp) in enumerate(dados):
        z = float(np.interp(y, COLUNA[:, 1], COLUNA[:, 2]))
        t = unitario(COLUNA[min(np.searchsorted(COLUNA[:, 1], y) + 1, 24)] - COLUNA[max(np.searchsorted(COLUNA[:, 1], y) - 2, 0)])
        v = Volta((0, y, z), t, 0.11, cima=(0, 0, -1))
        contorno = par([(0.0, -h * 0.78), (a * 0.50, -h * 0.40), (a, -h * 0.30), (a * 0.92, h * 0.35), (0.0, h * 0.55)])
        c = m.blindagem(f"escama{i}", osso, TRONCO, v.mascara(contorno), somar(rampa((0, y + h * 0.5, z), -t, h * 1.2, 0.004, 0.036), quilha((0, 0, 0), (1, 0, 0), 0.040, 0.018)),
                        0.016, 0.005, modo="centro", voxel=0.004, peso=1.1, minimo=110)
        tras = unitario(np.cross((1, 0, 0), t))
        tras = tras if tras[2] < 0 else -tras
        prof = float(np.interp(y, COLUNA[:, 1], np.interp(np.linspace(0, 1, 25), np.linspace(0, 1, 7), FUNDO)))
        p = vec(0, y - h * 0.10, z) + tras * (prof + 0.026)
        linha = curva([p - tras * 0.012, p + tras * esp * 0.45 + vec(0, esp * 0.10, 0), p + tras * esp * 0.80 - vec(0, esp * 0.22, 0), p + tras * esp * 0.95 - vec(0, esp * 0.70, 0)], 7)
        m.varrida(f"espinho{i}", osso, linha, LAMINA, [(0, 0.030), (0.4, 0.024), (0.8, 0.012), (1, 0)], (0, 1, 0), cor=ao_longo(linha, [CASCO_FUNDO, OSSO_VELHO, OSSO_CLARO]), modo="unico")


def cabeca(m: Bicho):
    e = m.esq
    pele = corrente(e, ["spine1", "neck", "head"], [0.05, 0.04])
    linha = curva([(0, 1.62, 0.030), (0, 1.705, 0.085), (0, 1.770, 0.135), na_cabeca(0.07, 0, 0)], 11)
    m.varrida("pescoco", pele, linha, feixes(14, 5, 0.07), [0.072, 0.052, 0.048, 0.055], (0, 0, 1), CARNE, manchado(MUSCULO), modo="unico", quina=75, esconder=None)
    colar = varrer(linha, redonda(20), [0.074, 0.056, 0.052, 0.058], (0, 0, 1))[0]
    for i, (s, osso) in enumerate(((0.10, "spine1"), (0.30, "spine1"), (0.50, "neck"), (0.72, "neck"))):
        k = int(round(s * 10))
        t = unitario(linha[k + 1] - linha[k - 1])
        v = Volta(linha[k], t, 0.058, cima=(0, 0.5, -1))
        m.blindagem(f"nuca{i}", osso, colar, v.mascara(par([(0.0, -0.066), (0.050, -0.038), (0.118, -0.030), (0.110, 0.030), (0.0, 0.040)])),
                    somar(rampa(linha[k] + t * 0.03, -t, 0.09, 0.002, 0.020), quilha((0, 0, 0), (1, 0, 0), 0.03, 0.014)), 0.014, 0.004, modo="centro", voxel=0.004, peso=0.8, esconder=None)

    # Cada metade é uma concha: abre para o lado e mostra a garganta com o cano de osso.
    meia = intersecao(CRANIO, semiespaco((0.007, 0, 0), (-1, 0, 0)))
    c = m.casca("concha", 0.0035, "lado", "jaw_l", QUITINA, irradiar(CABECA + FRENTE * 0.02, 0.5, [CASCO_FUNDO, CASCO, CASCO, CASCO_CLARO]), peso=2.0, minimo=1100, quina=42, esconder=None)
    c.peca(meia)
    c.corte(semiespaco(na_cabeca(0.050, 0, 0), FRENTE))
    # Occipício: fica com a cabeça quando as conchas abrem, e é onde as cristas nascem.
    m.casca("occipicio", 0.004, "centro", "head", QUITINA, manchado(CASCO_FUNDO), peso=1.2, minimo=200, quina=42, esconder=None).peca(
        intersecao(CRANIO.inflado(0.003), semiespaco(na_cabeca(0.056, 0, 0), FRENTE)))
    R = R_CABECA
    # Fendas dos olhos: três cortes oblíquos, de tamanho decrescente.
    for t, y, L in ((0.235, 0.050, 0.040), (0.180, 0.030, 0.034), (0.130, 0.012, 0.026)):
        a, b = na_cabeca(t - L * 0.7, 0, y - L * 0.35), na_cabeca(t + L * 0.7, 0, y + L * 0.35)
        largura = loft([(-0.001, 0.0045, 0.12), (np.linalg.norm(b - a) + 0.001, 0.0025, 0.12)], a, base(b - a, (1, 0, 0)))
        c.corte(intersecao(intersecao(largura, CRANIO.inflado(0.02)), raso(CRANIO, 0.006)), material=EMISSIVO, cor=BRASA)
    c.corte(CRANIO.inflado(-0.016), material=CARNE, cor=manchado(MUSCULO))  # por último: a parede de dentro é carne
    # Máscara em duas camadas: fronte que sobe para a crista e bochecha.
    plano = lateral()
    for nome, contorno, h0, h1, d in (("fronte", [(0.500, -0.020), (0.400, 0.030), (0.290, 0.068), (0.160, 0.062), (0.040, 0.050), (-0.040, 0.130), (0.060, 0.160), (0.300, 0.140), (0.460, 0.060)], 0.004, 0.024, -1),
                                      ("bochecha", [(0.420, -0.030), (0.300, -0.006), (0.180, -0.022), (0.060, -0.040), (0.000, -0.100), (0.110, -0.130), (0.260, -0.120), (0.400, -0.080)], 0.004, 0.022, -1)):
        m.blindagem(nome, "jaw_l", CRANIO, intersecao(plano(contorno), semiespaco((0.010, 0, 0), (-1, 0, 0))), rampa(na_cabeca(0.46, 0, 0), -FRENTE, 0.46, h0, h1), 0.014, 0.0045, voxel=0.0035, peso=1.8,
                    minimo=240, esconder=None, lascas=0.1)
    # Dentes que se entrelaçam na fenda.
    for i, t in enumerate(np.linspace(0.20, 0.50, 7)):
        for s in (1, -1):
            topo = float(np.interp(t, [0.17, 0.31, 0.44, 0.545], [0.112, 0.092, 0.058, 0.020]))
            meio = float(np.interp(t, [0.17, 0.31, 0.44, 0.545], [0.012, 0.0, -0.014, -0.030]))
            p = na_cabeca(t + 0.010 * (i % 2), 0.020, meio + s * topo * 0.80)
            alvo = na_cabeca(t + 0.022, -0.004, meio + s * topo * 0.30)
            m.varrida(f"dente{i}{'a' if s > 0 else 'b'}", "jaw_l", curva([p, (p + alvo) / 2 + FRENTE * 0.008, alvo], 4), redonda(5), [0.0085, 0.006, 0], FRENTE, cor=OSSO_CLARO if i % 2 else OSSO_VELHO, esconder=None, quina=60)
    # Garganta: glândula acesa e cano.
    goela = loft([(-0.01, 0.036, 0.042), (0.09, 0.050, 0.072, 0, 0.010), (0.17, 0.048, 0.066, 0, 0.008), (0.26, 0.030, 0.036), (0.31, 0.024, 0.026)], CABECA, R, borda=0.006)
    c = m.casca("goela", 0.0035, "centro", "head", CARNE, manchado(MUSCULO), peso=0.9, minimo=420, quina=70, esconder=None)
    c.peca(goela)
    for y in (0.048, 0.018, -0.012, -0.040):
        pts = curva([na_cabeca(0.07, 0.056, y * 1.05), na_cabeca(0.16, 0.054, y), na_cabeca(0.25, 0.036, y * 0.55)], 8)
        c.corte(intersecao(tubo(pts, [0.002, 0.006, 0.008, 0.008, 0.008, 0.007, 0.005, 0.002]), raso(goela, 0.007)).simetrico(), material=EMISSIVO, cor=irradiar(pts[4], 0.10, [BRASA, BRASA, BRASA_FUNDA]))
    m.casca("cano", 0.004, "unico", "head", OSSO, manchado(OSSO_VELHO), quina=50, esconder=None).torno(
        [(0.0, 0.24), (0.024, 0.24), (0.026, 0.30), (0.019, 0.315), (0.020, 0.385), (0.024, 0.392), (0.021, 0.402), (0.011, 0.402), (0.010, 0.36), (0.0, 0.36)], CABECA, FRENTE, 12)
    m.varrida("ardor", "head", [na_cabeca(0.340, 0, 0), na_cabeca(0.385, 0, 0)], redonda(8), [0.0105, 0.0105], (0, 1, 0), EMISSIVO, BRASA, modo="unico", esconder=None)
    # Crista dupla, varrida para trás.
    for i, (t0, y0, dx, dy, dz, r) in enumerate(((0.045, 0.082, 0.026, 0.268, -0.34, 0.036), (0.030, 0.052, 0.054, 0.150, -0.36, 0.029), (0.015, 0.014, 0.066, 0.044, -0.30, 0.022))):
        p = na_cabeca(t0, 0.034, y0)
        fim = na_cabeca(dz, 0.034 + dx, dy)
        linha = curva([p - (fim - p) * 0.05, p + (fim - p) * 0.35 + vec(0, 0.030, 0), p + (fim - p) * 0.72 + vec(0, 0.024, 0), fim], 9)
        m.varrida(f"crista{i}", "head", linha, LAMINA, [(0, r), (0.35, r * 0.92), (0.75, r * 0.5), (1, 0)], (0, 1, 0), QUITINA if i else OSSO,
                  ao_longo(linha, [CASCO_FUNDO, OSSO_VELHO, OSSO_CLARO] if i == 0 else [CASCO_FUNDO, CASCO, GASTO]), peso=1.5, esconder=None)


def lateral():
    """Riscador da cabeça vista de lado: contornos em (frente, altura)."""
    R = np.stack([FRENTE, R_CABECA[:, 2], np.cross(FRENTE, R_CABECA[:, 2])], axis=1)
    return lambda poligono: extrusao(poligono, 0.6, CABECA, R)


def bracos(m: Bicho):
    e = m.esq
    pele = corrente(e, ["spine1", "clavicle_l", "arm_upper_l", "arm_lower_l"], [0.03, 0.045, 0.035], normais=[(1, 0, 0), unitario((0.8, -0.6, 0)), None],
                    centros=[(0.085, 1.55, 0), None, None])
    b, a = COTOVELO - OMBRO, PULSO - COTOVELO
    linha = curva([(0.050, 1.560, 0.0), OMBRO, OMBRO + b * 0.35, OMBRO + b * 0.80, COTOVELO + vec(0.006, -0.010, -0.012), COTOVELO + a * 0.22, COTOVELO + a * 0.6, PULSO], 19)
    m.varrida("braco", pele, linha, feixes(10, 3, 0.10), [(0, 0.062), (0.16, 0.062), (0.34, 0.050), (0.52, 0.036), (0.60, 0.040), (0.75, 0.043), (1, 0.026)], (0, 0, 1), CARNE, manchado(MUSCULO), quina=75,
              esconder=None)
    # Ombreiras em telha, com ponta para trás.
    molde = elipsoide(OMBRO + vec(-0.012, 0.004, -0.004), (0.082, 0.078, 0.086))
    v = Volta(OMBRO, unitario((0.15, 0.25, -1)), 0.080, cima=unitario((0.62, 0.78, 0.1)), lado=(1, -1, 0))
    m.blindagem("ombreira", "clavicle_l", molde, v.mascara([(-0.085, -0.055), (0.0, -0.082), (0.092, -0.050), (0.112, 0.010), (0.070, 0.050), (0.010, 0.135), (-0.040, 0.060), (-0.095, 0.020)]),
                somar(rampa(OMBRO + vec(0, 0, 0.07), (0.05, 0.3, -1), 0.20, 0.012, 0.052), quilha(OMBRO, (0.78, -0.62, 0), 0.035, 0.016)), 0.016, 0.005, voxel=0.004, peso=1.5, minimo=300, lascas=0.1, esconder=None)
    m.blindagem("ombreira_baixa", "arm_upper_l", molde.inflado(-0.010), v.mascara([(0.040, -0.050), (0.110, -0.052), (0.165, 0.000), (0.120, 0.052), (0.080, 0.105), (0.040, 0.050)]),
                rampa(OMBRO, (0.7, -0.7, -0.2), 0.10, 0.006, 0.030), 0.014, 0.0045, voxel=0.004, peso=1.2, minimo=130, esconder=None)
    p = OMBRO + vec(0.020, 0.088, -0.045)
    esp = curva([p + vec(-0.006, -0.030, 0.030), p + vec(0.012, 0.030, -0.045), p + vec(0.030, 0.050, -0.135)], 6)
    m.varrida("esporao_ombro", "clavicle_l", esp, GARRA, [0.030, 0.021, 0], (0, 1, 0), cor=ao_longo(esp, [CASCO_FUNDO, OSSO_VELHO, OSSO_CLARO]), esconder=None)
    br = Eixo(OMBRO, COTOVELO, (1, 0, 0.2))
    corpo_ = varrer([br(0.02), br(br.L * 0.5), br(br.L * 0.98)], redonda(18), [0.054, 0.048, 0.040], br.R[:, 2])[0]
    v = Volta(br.a, br.R[:, 1], 0.05, cima=br.R[:, 2])
    m.blindagem("umero", "arm_upper_l", corpo_, v.mascara([(-0.050, 0.070), (0.0, 0.055), (0.050, 0.070), (0.058, 0.170), (0.030, 0.262), (0.0, 0.295), (-0.030, 0.262), (-0.058, 0.170)]),
                somar(rampa(br(0.06), br.R[:, 1], 0.23, 0.006, 0.020), quilha(br.a, br.R[:, 0], 0.03, 0.012)), 0.013, 0.0045, voxel=0.004, peso=1.2, minimo=170, esconder=None)
    an = Eixo(COTOVELO, PULSO, (0, 1, 0))
    dorso_ = an.R[:, 2]
    c = m.varrida("antebraco", "arm_lower_l", [an(0.028), an(0.12, 0, 0.004), an(an.L * 0.97)], CASCA_MEMBRO, calha(0.043, 0.051, 0.046, 0.039), dorso_, QUITINA,
                  ao_longo([an(0), an(an.L)], [CASCO_FUNDO, CASCO, CASCO, CASCO_CLARO]), peso=1.4, esconder=None, em=ANEIS_CALHA)
    # Esporão do cotovelo.
    p = COTOVELO - unitario(a) * 0.012
    esp = curva([p + unitario(a) * 0.03, p - unitario(a) * 0.055 + vec(0.004, 0.012, 0), p - unitario(a) * 0.150 + vec(0.008, 0.050, 0)], 6)
    m.varrida("esporao", "arm_lower_l", esp, GARRA, [0.030, 0.022, 0], (0, 1, 0), cor=ao_longo(esp, [CASCO_FUNDO, OSSO_VELHO, OSSO_CLARO]), esconder=None)
    # Lâmina: foice de osso com fio claro e lombada de quitina.
    d = FIO - PULSO
    fio = curva([PULSO - unitario(d) * 0.050 + vec(0, 0.0, -0.012), PULSO + d * 0.10 + vec(0, 0, 0.035), PULSO + d * 0.45 + vec(0, 0, 0.082), PULSO + d * 0.78 + vec(0, 0, 0.058), FIO], 13)
    m.varrida("foice", "blade_l", fio, LAMINA, [(0, 0.022), (0.10, 0.046), (0.35, 0.047), (0.70, 0.032), (0.92, 0.014), (1, 0)], (0, 0, 1), espessura=[(0, 0.020), (0.10, 0.044), (0.35, 0.050), (0.70, 0.036), (0.92, 0.015), (1, 0)],
              cor=ao_longo(fio, [OSSO_VELHO, OSSO_CLARO, OSSO_CLARO, OSSO_VELHO]), peso=1.6, esconder=None, quina=30)
    lomb = np.array([q - vec(0, 0, 0.026) for q in fio[1:9]])
    m.varrida("lombada", "blade_l", lomb, CASCA_MEMBRO, [(0, 0.018), (0.12, 0.030), (0.5, 0.027), (1, 0.006)], (0, 0, -1), QUITINA, ao_longo(fio, [CASCO_FUNDO, CASCO, CASCO_CLARO]), esconder=None)
    m.casca("pulso", 0.004, "lado", "arm_lower_l", OSSO, manchado(OSSO_VELHO), quina=50, esconder=None).torno(
        [(0.0, -0.034), (0.026, -0.034), (0.031, -0.026), (0.031, 0.026), (0.026, 0.034), (0.0, 0.034)], PULSO, (1, 0, 0.1), 12)


def pernas(m: Bicho):
    e = m.esq
    pele = corrente(e, ["pelvis", "leg0_hip", "leg0_upper", "leg0_lower", "leg0_foot"], [0.03, 0.05, 0.055, 0.05], normais=[(1, 0, 0), (0.3, -1, 0.5), None, None], centros=[(0.055, 1.1, -0.1), None, None, None])
    c, t, p = JOELHO - QUADRIL, JARRETE - JOELHO, BOLA - JARRETE
    linha = curva([(0.045, 1.135, -0.105), QUADRIL, QUADRIL + c * 0.40 + vec(0.006, 0, 0.012), JOELHO - c * 0.12, JOELHO + vec(0, -0.010, 0.012), JOELHO + t * 0.14, JOELHO + t * 0.45, JARRETE - t * 0.08, JARRETE + vec(0, -0.008, -0.010),
                   JARRETE + p * 0.15, JARRETE + p * 0.6, BOLA], 34)
    m.varrida("perna", pele, linha, feixes(12, 3, 0.10, 0.6), [(0, 0.066), (0.10, 0.078), (0.22, 0.068), (0.33, 0.046), (0.37, 0.050), (0.44, 0.050), (0.52, 0.043), (0.66, 0.028), (0.70, 0.031), (0.76, 0.026), (1, 0.026)],
              (0, 0, 1), CARNE, manchado(MUSCULO), quina=75, peso=1.0, esconder=None)
    # Coxa: placa lateral grande e outra na frente.
    cx = Eixo(QUADRIL, JOELHO, (1, 0, 0.2))
    molde = varrer([cx(-0.02), cx(cx.L * 0.45), cx(cx.L)], redonda(20), [0.084, 0.076, 0.052], cx.R[:, 2])[0]
    v = Volta(cx.a, cx.R[:, 1], 0.085, cima=cx.R[:, 2])
    m.blindagem("coxa", "leg0_upper", molde, v.mascara([(-0.105, 0.010), (-0.020, -0.062), (0.075, -0.030), (0.112, 0.060), (0.082, 0.180), (0.030, 0.300), (-0.004, 0.345), (-0.042, 0.290), (-0.095, 0.170)]),
                somar(rampa(cx(-0.05), cx.R[:, 1], 0.38, 0.006, 0.030), quilha(cx.a, cx.R[:, 0], 0.045, 0.018)), 0.016, 0.005, voxel=0.0045, peso=1.4, minimo=320, lascas=0.1, esconder=None)
    # Canela em quilha afiada na frente; atrás, tendão solto como um cabo.
    k = Eixo(JOELHO, JARRETE, (0, 0, 1))
    canela = [k(0.022, 0, 0.010), k(0.12, 0, 0.018), k(k.L * 0.5, 0, 0.010), k(k.L * 0.95, 0, 0.004)]
    m.varrida("canela", "leg0_lower", canela, CASCA_MEMBRO, calha(0.052, 0.058, 0.044, 0.038), k.R[:, 2], QUITINA,
              ao_longo([k(0), k(k.L)], [CASCO_CLARO, CASCO, CASCO, CASCO_FUNDO, CASCO]), peso=1.4, esconder=None, em=ANEIS_CALHA)
    joe = elipsoide(JOELHO + vec(0, 0.0, 0.004), (0.056, 0.070, 0.060))
    v = Volta(JOELHO, k.R[:, 1], 0.058, cima=(0, 0.35, 1))
    m.blindagem("joelho", "leg0_lower", joe, v.mascara([(0.0, -0.125), (0.034, -0.050), (0.062, 0.0), (0.046, 0.055), (0.0, 0.080), (-0.046, 0.055), (-0.062, 0.0), (-0.034, -0.050)]),
                somar(rampa(k(0.06), -k.R[:, 1], 0.16, 0.012, 0.034), quilha(JOELHO, (1, 0, 0), 0.028, 0.018)), 0.014, 0.0045, voxel=0.004, peso=1.4, minimo=170, cor=manchado(CASCO_CLARO), lascas=0.15, esconder=None)
    tend = curva([k(0.05, 0, -0.050), k(k.L * 0.45, 0, -0.064), k(k.L * 0.97, 0, -0.046)], 8)
    m.varrida("tendao", "leg0_lower", tend, redonda(6), [0.018, 0.0095, 0.0085, 0.014], (0, 0, 1), OSSO, ao_longo(tend, [MUSCULO, OSSO_VELHO, OSSO_VELHO, MUSCULO]), quina=75, esconder=None)
    # Metatarso, esporão do jarrete e garras.
    f = Eixo(JARRETE, BOLA, (0, 0, 1))
    met = [f(0.006, 0, 0.004), f(f.L * 0.4, 0, 0.010), f(f.L * 1.0, 0, 0.004)]
    m.varrida("metatarso", "leg0_foot", met, CASCA_MEMBRO, calha(0.039, 0.041, 0.034, 0.040), f.R[:, 2], QUITINA, ao_longo([f(0), f(f.L)], [CASCO, CASCO_FUNDO, CASCO, CASCO_CLARO]), peso=1.2, esconder=None, em=ANEIS_CALHA)
    esp = curva([f(0.02, 0, -0.020), f(-0.030, 0, -0.062), f(-0.105, 0, -0.085)], 6)
    m.varrida("esporao_pe", "leg0_foot", esp, GARRA, [0.026, 0.019, 0], (0, 0, -1), cor=ao_longo(esp, [CASCO_FUNDO, OSSO_VELHO, OSSO_CLARO]), esconder=None)
    for i, (x, z, r) in enumerate(((0.052, 0.185, 0.030), (-0.040, 0.200, 0.031), (0.012, -0.120, 0.022))):
        fim = vec(BOLA[0] + x, 0.004, BOLA[2] + z)
        s = np.sign(z)
        linha = curva([BOLA + vec(x * 0.1, 0.018, -0.022 * s), BOLA + vec(x * 0.55, 0.030, z * 0.40), BOLA + vec(x * 0.92, 0.0, z * 0.78), fim], 8)
        m.varrida(f"dedo{i}", "leg0_toe" if i < 2 else "leg0_foot", linha, GARRA, [(0, r), (0.35, r * 0.90), (0.62, r * 0.72), (1, 0)], (0, 1, 0), QUITINA if i < 2 else OSSO,
                  ao_longo(linha, [CASCO, CASCO, OSSO_VELHO, OSSO_CLARO]), esconder=None, peso=1.2)


def construir(grosseiro=1.0) -> Bicho:
    m = Bicho("stalker", esqueleto(), poeira(ALTURA), grosseiro)
    for parte in (tronco, cabeca, bracos, pernas):
        parte(m)
    return m


if __name__ == "__main__":
    executar("stalker", construir, FATOR, ALTURA, 18000, 4000)
