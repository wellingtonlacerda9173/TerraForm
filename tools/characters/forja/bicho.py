"""Peças de criatura: varreduras (garra, chifre, membro, tendão), lâminas de quitina e marcas de uso.

As criaturas são desenhadas perto do tamanho de uma pessoa e levadas à medida real na exportação
(`fator`): as folgas, margens e raios de oclusão da forja foram calibrados nessa escala.
"""

from __future__ import annotations

import argparse
import math
from functools import partial
from pathlib import Path

import numpy as np
from numba import njit
from scipy.interpolate import PchipInterpolator

from . import aneis, glb, montagem, prioridade_baixa
from .esqueleto import Encaixe, Esqueleto, Osso
from .montagem import CARNE, EMISSIVO, OSSO, QUITINA, Modelo
from .sdf import Campo, Plano, _dist_poligono, _sig, base, curva, fbm, suave_min, unitario, vec

RAIZ = Path(__file__).resolve().parents[3]

# Paleta comum: o que faz as cinco parecerem obra da mesma usina.
CASCO = (58, 50, 49)
CASCO_FUNDO = (34, 29, 30)
CASCO_CLARO = (84, 69, 61)
GASTO = (128, 104, 84)
OSSO_CLARO = (196, 176, 142)
OSSO_VELHO = (138, 114, 86)
MUSCULO = (80, 47, 41)
MUSCULO_FUNDO = (48, 28, 27)
BRASA = (244, 112, 34)
BRASA_FUNDA = (98, 44, 15)


# --- seções de varredura: (x, z) unitários; +Z é o dorso, o lado de `frente` ---------------------------

def redonda(n=10, achatar=1.0):
    a = np.arange(n) * 2 * math.pi / n
    return np.stack([np.sin(a), achatar * np.cos(a)], axis=1)


def feixes(n=12, lobos=3, amp=0.10, fase=0.0, achatar=1.0):
    """Seção de músculo: feixes que correm ao longo do membro."""
    a = np.arange(n) * 2 * math.pi / n
    r = 1.0 + amp * np.cos(lobos * a + fase)
    return np.stack([r * np.sin(a), achatar * r * np.cos(a)], axis=1)


LAMINA = np.array([(0, 1.0), (0.26, 0.42), (0.36, -0.30), (0.20, -0.80), (-0.20, -0.80), (-0.36, -0.30), (-0.26, 0.42)])
GARRA = np.array([(0, 1.0), (0.62, 0.45), (0.78, -0.25), (0.34, -0.80), (-0.34, -0.80), (-0.78, -0.25), (-0.62, 0.45)])
CASCA_MEMBRO = np.array([(0, 1.12), (0.42, 0.86), (0.90, 0.42), (0.98, -0.18), (0.66, -0.74), (-0.66, -0.74), (-0.98, -0.18), (-0.90, 0.42), (-0.42, 0.86)])


# Calha de membro: nasce e morre dentro da carne, com lábio saliente perto da ponta.
ANEIS_CALHA = [0.0, 0.05, 0.22, 0.50, 0.80, 0.94, 1.0]


def calha(raiz, bojo, meio, labio, dentro=0.5):
    """Perfil de raio para `CASCA_MEMBRO` nos `ANEIS_CALHA`."""
    return list(zip(ANEIS_CALHA, (raiz * dentro, raiz, bojo, meio, labio * 0.90, labio, labio * dentro)))


@njit(cache=True, nogil=True)
def _varredura(x, y, z, A, T, X, Z, rx, rz, S, d):
    n, m = len(A) - 1, len(S)
    for i in range(x.size):
        px, py, pz = x[i], y[i], z[i]
        perto, bj, bh, livre = 1e30, 0, 0.0, 0.0
        for j in range(n):
            ex, ey, ez = A[j + 1, 0] - A[j, 0], A[j + 1, 1] - A[j, 1], A[j + 1, 2] - A[j, 2]
            qx, qy, qz = px - A[j, 0], py - A[j, 1], pz - A[j, 2]
            h = (qx * ex + qy * ey + qz * ez) / (ex * ex + ey * ey + ez * ez)
            solto = h
            h = 0.0 if h < 0.0 else (1.0 if h > 1.0 else h)
            wx, wy, wz = qx - ex * h, qy - ey * h, qz - ez * h
            w = wx * wx + wy * wy + wz * wz
            if w < perto:
                perto, bj, bh = w, j, h
                livre = 0.0
                if (j == 0 and solto < 0.0) or (j == n - 1 and solto > 1.0):
                    livre = abs(solto - h) * np.sqrt(ex * ex + ey * ey + ez * ez)
        j, h, g = bj, bh, 1.0 - bh
        qx = px - A[j, 0] * g - A[j + 1, 0] * h
        qy = py - A[j, 1] * g - A[j + 1, 1] * h
        qz = pz - A[j, 2] * g - A[j + 1, 2] * h
        u = qx * (X[j, 0] * g + X[j + 1, 0] * h) + qy * (X[j, 1] * g + X[j + 1, 1] * h) + qz * (X[j, 2] * g + X[j + 1, 2] * h)
        v = qx * (Z[j, 0] * g + Z[j + 1, 0] * h) + qy * (Z[j, 1] * g + Z[j + 1, 1] * h) + qz * (Z[j, 2] * g + Z[j + 1, 2] * h)
        a, b = rx[j] * g + rx[j + 1] * h, rz[j] * g + rz[j + 1] * h
        menor, dentro = 1e30, False
        x1, y1 = S[m - 1, 0] * a, S[m - 1, 1] * b
        for k in range(m):
            x2, y2 = S[k, 0] * a, S[k, 1] * b
            ex, ey = x2 - x1, y2 - y1
            wx, wy = u - x1, v - y1
            t = (wx * ex + wy * ey) / max(ex * ex + ey * ey, 1e-18)
            t = 0.0 if t < 0.0 else (1.0 if t > 1.0 else t)
            w = (wx - ex * t) ** 2 + (wy - ey * t) ** 2
            if w < menor:
                menor = w
            if (y1 > v) != (y2 > v) and u < x1 + (v - y1) * ex / (y2 - y1):
                dentro = not dentro
            x1, y1 = x2, y2
        r = -np.sqrt(menor) if dentro else np.sqrt(menor)
        if livre > 0.0:
            r = livre if r < 0.0 else np.sqrt(r * r + livre * livre)
        d[i] = r


def _ao_longo(valores, u):
    """Lista de raios (igualmente espaçados) ou de pares (posição 0..1, raio) -> raio em cada estação."""
    if np.isscalar(valores):
        return np.full(len(u), float(valores))
    v = np.asarray(valores, dtype=float)
    t, r = (np.linspace(0, 1, len(v)), v) if v.ndim == 1 else (v[:, 0], v[:, 1])
    return PchipInterpolator(t, r)(u) if len(t) > 2 else np.interp(u, t, r)


def aduelas(n, raio, sulco=0.72):
    """(em, raio) de um arco feito de blocos, como aduelas ou vértebras: passar a `varrida`."""
    em = [(i + t) / n for i in range(n) for t in (0.07, 0.20, 0.80, 0.93)]
    r = [raio * f for _ in range(n) for f in (sulco, 1.0, 1.0, sulco)]
    em = [0.0] + em + [1.0]
    return em, list(zip(em, [raio * sulco] + r + [raio * sulco]))


def varrer(linha, secao, raio, frente=(0, 0, 1), n=None, espessura=None, torcao=0.0, tampas=(True, True), em=None):
    """Seção poligonal levada ao longo de uma linha. raio: escala da seção (número, lista ao longo da linha ou
    pares); espessura: escala só do eixo Z local. Raio final zero vira ponta. em: posições (0..1) dos anéis,
    para borda que muda depressa. Devolve (campo, (V, F))."""
    P = curva(linha, n) if n else np.asarray(linha, dtype=float)
    if em is not None:
        denso = curva(linha, 201)
        P = np.stack([np.interp(em, np.linspace(0, 1, 201), denso[:, i]) for i in range(3)], axis=1)
    p = aneis.Percurso(P, frente)
    u = p.s / p.L
    rx = np.maximum(_ao_longo(raio, u), 0.0)
    rz = rx if espessura is None else np.maximum(_ao_longo(espessura, u), 0.0)
    Z = p.Z
    X = np.cross(p.T, Z)
    if torcao:
        a = np.radians(torcao) * u[:, None]
        X, Z = X * np.cos(a) - Z * np.sin(a), X * np.sin(a) + Z * np.cos(a)
    S = np.asarray(secao, dtype=float)
    if np.sum(S[:, 0] * np.roll(S[:, 1], -1) - np.roll(S[:, 0], -1) * S[:, 1]) > 0:
        S = S[::-1]
    voltas = P[:, None] + (rx[:, None] * S[:, 0])[..., None] * X[:, None] + (rz[:, None] * S[:, 1])[..., None] * Z[:, None]
    V, F = aneis.tecer(voltas, tampas=(tampas[0] and rx[0] > 1e-5, tampas[1] and rx[-1] > 1e-5))

    def f(Q):
        d = np.empty(Q.shape[1])
        q = np.ascontiguousarray(Q, dtype=np.float64)
        _varredura(q[0], q[1], q[2], P, p.T, X, Z, np.maximum(rx, 1e-5), np.maximum(rz, 1e-5), S, d)
        return d.astype(Q.dtype)

    return Campo(f, V.min(axis=0) - 0.003, V.max(axis=0) + 0.003, _sig("varredura-1", P, X, Z, rx, rz, S)), (V, F)


# --- lâminas de quitina ----------------------------------------------------------------------------------

class Volta:
    """Prancheta enrolada num eixo: x = arco (metros medidos em `raio`) de `cima` para `lado`; y = posição ao
    longo do eixo. É onde se riscam as placas do dorso e das patas."""

    def __init__(self, origem, eixo, raio, cima=(0, 1, 0), lado=None):
        self.o, self.y, self.raio = vec(origem), unitario(eixo), raio
        c = vec(cima)
        self.z = unitario(c - self.y * c.dot(self.y))
        x = np.cross(self.y, self.z)
        self.x = x if lado is None or x.dot(vec(lado)) > 0 else -x

    def mascara(self, poligono) -> Campo:
        V = [tuple(map(float, p)) for p in poligono]
        o, x, y, z, raio = self.o, self.x, self.y, self.z, self.raio

        def f(P):
            Q = P.astype(np.float64) - o[:, None]
            return _dist_poligono(np.arctan2(x @ Q, z @ Q) * raio, y @ Q, V).astype(P.dtype)
        return Campo(f, [-1e3] * 3, [1e3] * 3, _sig("volta", V, o, x, y, z, raio))


def janela(centro, normal_, cima, poligono, alcance=0.4) -> Campo:
    """Contorno riscado de frente para `normal_` e projetado sobre o corpo, só do lado de cá."""
    return Plano(centro, base(cima, normal_), alcance).mascara(poligono)


def par(meio):
    """Contorno simétrico a partir da metade +X."""
    return list(meio) + [(-x, y) for x, y in reversed(meio) if x > 1e-9]


def _altura(f, *partes):
    f.sig = _sig(f.__qualname__, *partes)
    return f


def ao_redor(corpo, centro, eixo, ang0, ang1, altura, n, queda=0.0, raio=0.25):
    """Arco pousado em `corpo`, do ângulo `ang0` ao `ang1` em volta do eixo (0 = frente, 90 = +X), descendo
    `queda` metros ao longo dele. Devolve (pontos, normais)."""
    c, y = vec(centro), unitario(eixo)
    R = base(y, (0, 0, 1))
    x = R[:, 0] if R[0, 0] > 0 else -R[:, 0]
    a = np.radians(np.linspace(ang0, ang1, n))
    E = x[:, None] * np.sin(a) + R[:, [2]] * np.cos(a)
    C = c[:, None] + y[:, None] * (queda * np.linspace(0, 1, n))
    r = aneis._raio(corpo, C, E, raio, altura)
    return (C + E * r).T, E.T


def pousar(corpo, pontos, direcao, recuo=0.0):
    """Leva pontos até a superfície de `corpo`, andando ao longo de `direcao`. recuo > 0 enterra."""
    P, d = np.atleast_2d(np.asarray(pontos, dtype=float)).copy(), unitario(direcao)
    for _ in range(60):
        P += d * 0.8 * (corpo(P.T) + recuo)[:, None]
    return P


def rampa(ponto, direcao, comprimento, de, ate, curva_=1.0):
    """Altura que cresce de `de` a `ate`: raiz enfiada sob a placa vizinha, ponta livre no ar."""
    p, d = vec(ponto), unitario(direcao)

    def f(P):
        t = np.clip((d @ (P - p[:, None])) / comprimento, 0.0, 1.0)
        return de + (ate - de) * t ** curva_
    return _altura(f, p, d, comprimento, de, ate, curva_)


def quilha(ponto, normal, largura, altura):
    """Vinco saliente ao longo do plano dado."""
    p, n = vec(ponto), unitario(normal)
    return _altura(lambda P: altura * np.clip(1.0 - np.abs(n @ (P - p[:, None])) / largura, 0.0, 1.0), p, n, largura, altura)


def ondulado(freq, altura, semente=0):
    return _altura(lambda P: altura * fbm(P.astype(np.float32), freq, 2, semente), freq, altura, semente)


def laminado(ponto, direcao, passo, altura, desvio=0.0):
    """Telhas sobrepostas ao longo de `direcao`: sobe devagar e cai de uma vez a cada `passo`. desvio: quanto o
    meio avança em relação às beiras (degrau em bico), por metro de afastamento do plano X = ponto."""
    p, d = vec(ponto), unitario(direcao)

    def f(P):
        t = (d @ (P - p[:, None]) + desvio * np.abs(P[0] - p[0])) / passo
        t = t - np.floor(t)
        return altura * np.where(t < 0.88, t / 0.88, (1.0 - t) / 0.12)
    return _altura(f, p, d, passo, altura, desvio)


def somar(*fs):
    return _altura(lambda P: sum(f(P) for f in fs), *fs)


def fundir(*campos, k=0.0) -> Campo:
    """União exata também longe da superfície. `sdf.uniao` troca a peça distante por um limite inferior, o que
    serve para extrair a forma mas estilhaça a placa que flutua a mais de alguns centímetros dela."""
    def f(P):
        d = campos[0].f(P)
        for c in campos[1:]:
            d = suave_min(d, c.f(P), k)
        return d
    folga = k * 0.25
    return Campo(f, np.min([c.lo for c in campos], axis=0) - folga, np.max([c.hi for c in campos], axis=0) + folga, _sig("fundir", *campos, k))


def lamina(corpo, mascara, altura, espessura=0.014, chanfro=0.004, alto=0.12) -> Campo:
    """Placa de quitina que flutua sobre `corpo`: recorte da `mascara`, topo a `altura` (número ou função de P,
    nunca acima de `alto`) e parede de `espessura`. A sombra entre uma placa e a de baixo é real, não pintada."""
    h = altura if callable(altura) else (lambda P: altura)

    def f(P):
        topo = corpo.f(P) - h(P)
        lado = mascara.f(P)
        r = np.maximum(topo, lado)
        if chanfro > 0:
            r = np.maximum(r, (topo + lado + chanfro) * 0.70710678)
        return np.maximum(r, -topo - espessura).astype(P.dtype)

    return Campo(f, np.maximum(corpo.lo - alto, mascara.lo), np.minimum(corpo.hi + alto, mascara.hi),
                 _sig("lamina-1", corpo, mascara, altura, espessura, chanfro))


def raso(campo, fundo) -> Campo:
    """Tudo o que está a menos de `fundo` da superfície: fenda que não pode atravessar a casca."""
    return Campo(lambda P: -campo.f(P) - fundo, [-1e3] * 3, [1e3] * 3, _sig("raso", campo, fundo))


def quina_gasta(corpo, mascara, altura, chanfro) -> Campo:
    """Região do chanfro de uma `lamina`, onde a quitina gasta primeiro. As fronteiras caem sobre vincos que a
    malha já tem, então pintar não custa quase nada."""
    h = altura if callable(altura) else (lambda P: altura)
    return Campo(lambda P: np.maximum(-mascara.f(P) - chanfro, h(P) - 1.15 * chanfro - corpo.f(P)), [-1e3] * 3, [1e3] * 3,
                 _sig("quina", corpo, mascara, altura, chanfro))


# --- cor ----------------------------------------------------------------------------------------------------

def manchado(cor, variacao=0.16, freq=6.0, semente=3, topo=None):
    """Cor com variação larga, assimétrica entre os lados. topo: (y0, y1, cor) escurece ou clareia com a altura."""
    c = np.asarray(cor, dtype=float)[:, None]

    def f(P):
        r = c * (1.0 + variacao * 1.6 * fbm(P.astype(np.float32), freq, 3, semente))
        if topo is not None:
            t = np.clip((P[1] - topo[0]) / (topo[1] - topo[0]), 0, 1)
            r = r + (np.asarray(topo[2], dtype=float)[:, None] - c) * t
        return np.clip(r, 0, 255)
    return f


def lascado(cor, gasto, freq=7.0, semente=8, quanto=0.0):
    """Quina que lasca em trechos: entre a cor da placa e a do desgaste. quanto > 0 gasta mais."""
    a, b = np.asarray(cor, dtype=float)[:, None], np.asarray(gasto, dtype=float)[:, None]

    def f(P):
        t = np.clip(0.42 + quanto + 1.9 * fbm(P.astype(np.float32), freq, 2, semente), 0.0, 1.0)
        return a + (b - a) * t * t * (3 - 2 * t)
    return f


def irradiar(centro, raio, cores, semente=6, variacao=0.16):
    """Cor pela distância ao centro (simétrica em X): raiz escura, ponta gasta."""
    c, C = vec(centro), np.asarray(cores, dtype=float)

    def f(P):
        r = np.sqrt((np.abs(P[0]) - abs(c[0])) ** 2 + (P[1] - c[1]) ** 2 + (P[2] - c[2]) ** 2)
        t = np.clip(r / raio, 0, 1) * (len(C) - 1)
        cor = np.stack([np.interp(t, np.arange(len(C)), C[:, i]) for i in range(3)])
        return np.clip(cor * (1.0 + variacao * 1.6 * fbm(P.astype(np.float32), 6.0, 3, semente)), 0, 255)
    return f


def ao_longo(linha, cores, semente=5, variacao=0.12):
    """Cor que muda da raiz para a ponta de uma varredura (garra que escurece, chifre gasto)."""
    a, b = vec(linha[0]), vec(linha[-1])
    d = (b - a) / max((b - a) @ (b - a), 1e-12)
    C = np.asarray(cores, dtype=float)

    def f(P):
        Q = np.stack([np.abs(P[0]) * np.sign(a[0] + b[0] or 1.0), P[1], P[2]]) if abs(a[0] + b[0]) > 1e-6 else P
        t = np.clip(d @ (Q - a[:, None]), 0, 1) * (len(C) - 1)
        r = np.stack([np.interp(t, np.arange(len(C)), C[:, i]) for i in range(3)])
        return np.clip(r * (1.0 + variacao * 1.6 * fbm(P.astype(np.float32), 14.0, 2, semente)), 0, 255)
    return f


def poeira(altura, forte=0.80, corpo=0.16, semente=4):
    """Pó de Marte: patas cobertas, ventre sujo, dorso só marcado e com pó preso nas frestas."""
    def f(P, N, ao):
        h = P[1] / altura
        s = np.interp(h, [0.0, 0.05, 0.16, 0.35, 0.6, 1.0], [forte, 0.75 * forte, 0.46, corpo + 0.12, corpo, corpo * 0.8])
        s = s + 0.13 * np.clip(N[1], 0, 1) + 0.18 * (1.0 - ao)
        return s * (0.72 + 0.55 * fbm(P.astype(np.float32), 5.0, 3, semente)) + 0.02
    return f


# --- modelo e exportação ---------------------------------------------------------------------------------------

class Bicho(Modelo):
    """Modelo com atalhos de criatura. `grosseiro` multiplica o voxel, para rascunho."""

    def __init__(self, nome, esq, sujeira, grosseiro=1.0):
        super().__init__(nome if grosseiro == 1.0 else nome + "_rascunho", esq, sujeira)
        self.grosseiro = grosseiro

    def casca(self, nome, voxel=0.006, modo="lado", osso="root", material=QUITINA, cor=CASCO, **ap):
        ap.setdefault("eps", 1e-3)
        return super().casca(nome, voxel * self.grosseiro, modo, osso, material, cor, **ap)

    def varrida(self, nome, osso, linha, secao, raio, frente=(0, 0, 1), material=OSSO, cor=OSSO_CLARO, modo="lado", n=None,
                quina=40.0, casca=None, k=0.0, esconder=0.004, tampas=(True, True), peso=1.0, **ap):
        """Garra, chifre, haste ou membro numa casca própria (ou somada a `casca`)."""
        campo, grade = varrer(linha, secao, raio, frente, n, tampas=tampas, **ap)
        c = casca or self.casca(nome, 0.004, modo, osso, material, cor, quina=quina, esconder=esconder, peso=peso)
        # De longe a dizimação comeria primeiro as hastes finas, que são a silhueta: cada uma guarda a sua parte.
        c.minimo_tecida += round(0.8 * len(grade[1]) * (1 if c.modo == "unico" else 2))
        return c._tecida(campo, grade, osso=osso, material=material, cor=cor, k=k)

    def blindagem(self, nome, osso, corpo, mascara, altura, espessura=0.022, chanfro=0.007, cor=None, gasto=GASTO, lascas=0.0,
                  voxel=0.008, modo="lado", casca=None, material=QUITINA, alto=0.12, **ap):
        """Placa solta sobre `corpo`, com a borda gasta. A tinta da borda some no lod1."""
        ap.setdefault("quina", 38)
        c = casca or self.casca(nome, voxel, modo, osso, material, cor or manchado(CASCO), **ap)
        c.ilha = 8e-4
        c.peca(lamina(corpo, mascara, altura, espessura, chanfro, alto), osso=osso, cor=cor or manchado(CASCO))
        if gasto is not None:
            c.pintar(quina_gasta(corpo, mascara, altura, chanfro), cor=lascado(CASCO, gasto, quanto=lascas), pecas=(len(c.pecas) - 1,), fina=True)
        return c


def escalar(esq: Esqueleto, malhas, fator):
    """Leva o personagem à medida real."""
    novo = Esqueleto()
    novo.ossos = [Osso(o.nome, o.pai, o.cabeca * fator, o.cauda * fator, o.R) for o in esq.ossos]
    medida = {"radius", "size", "length"}
    novo.encaixes = [Encaixe(e.nome, e.osso, e.pos * fator, e.R,
                             {k: (np.round(np.multiply(v, fator), 5).tolist() if k in medida else v) for k, v in e.extras.items()})
                     for e in esq.encaixes]
    for m in malhas:
        m.P = (m.P * fator).astype(np.float32)
        tamanho = np.linalg.norm(m.N, axis=1)
        torta = ~(np.abs(tamanho - 1.0) < 1e-3)
        boa = torta & (tamanho > 1e-3)
        m.N[boa] /= tamanho[boa, None]
        m.N[torta & ~boa] = (0, 1, 0)  # triângulo sem área: invisível, mas o formato pede normal
    return novo


def executar(nome, construir, fator, altura, lod0, lod1):
    """Linha de comando comum: gera, leva à medida real, exporta e confere."""
    a = argparse.ArgumentParser()
    a.add_argument("--saida", default=str(RAIZ / "assets/models/characters"))
    a.add_argument("--rascunho", action="store_true", help="só lod0, com voxel grosso")
    op = a.parse_args()
    prioridade_baixa()
    if op.rascunho:
        montagem.oclusao = partial(montagem.oclusao, direcoes=12, distancias=(0.012, 0.04, 0.12))
    m = construir(2.0 if op.rascunho else 1.0)
    malhas = m.gerar({"lod0": lod0} if op.rascunho else {"lod0": lod0, "lod1": lod1}, detalhar=not op.rascunho)
    destino = Path(op.saida) / f"{nome}.glb"
    glb.exportar(destino, escalar(m.esq, malhas, fator), malhas)
    for linha in glb.conferir(destino, max_triangulos=None if op.rascunho else lod0):
        print("  ", *linha)
    print(f"   {len(m.esq.ossos)} ossos, {len(m.esq.encaixes)} encaixes, altura prevista {altura} m")
