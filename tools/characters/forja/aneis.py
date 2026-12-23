"""Malha em anéis: laços de aresta em volta de um eixo (sanfona, cós, cinto, dedo, torneado, alça).

A extração por voxels acerta a forma, mas escolhe sozinha onde ficam as arestas. Onde o corpo dobra, ou
onde a borda tem de correr reta, a malha precisa nascer com laços. As funções daqui devolvem (V, F) e
são usadas pelos métodos de `Casca` (montagem.py), que criam junto o campo equivalente.
"""

from __future__ import annotations

import math

import numpy as np

from .sdf import Eixo, base, unitario, vec


class Percurso:
    """Linha com referencial que acompanha a curva sem torcer: Y é a tangente e Z parte de `frente`.
    Fora das pontas, segue reto."""

    def __init__(self, linha, frente=None):
        if isinstance(linha, Eixo):
            frente = linha.R[:, 2] if frente is None else frente
            linha = [linha.a, linha.b]
        self.P = np.asarray(linha, dtype=float)
        seg = np.diff(self.P, axis=0)
        comp = np.linalg.norm(seg, axis=1)
        self.s = np.concatenate([[0.0], np.cumsum(comp)])
        d = seg / comp[:, None]
        self.T = np.array([unitario(v) for v in np.vstack([d[:1], d[:-1] + d[1:], d[-1:]])])
        z = base(self.T[0], (0, 0, 1) if frente is None else frente)[:, 2]
        self.Z = []
        for t in self.T:
            z = unitario(z - t * z.dot(t))
            self.Z.append(z)
        self.Z = np.array(self.Z)
        self.L = float(self.s[-1])

    def __call__(self, s):
        """(centro, matriz com X, Y, Z locais nas colunas) a `s` metros do começo."""
        s0 = min(max(s, 0.0), self.L)
        i = min(int(np.searchsorted(self.s, s0, side="right")) - 1, len(self.s) - 2)
        w = (s0 - self.s[i]) / (self.s[i + 1] - self.s[i])
        t = unitario(self.T[i] * (1 - w) + self.T[i + 1] * w)
        c = self.P[i] * (1 - w) + self.P[i + 1] * w + t * (s - s0)
        return c, base(t, self.Z[i] * (1 - w) + self.Z[i + 1] * w)


def _angulos(lados, meia):
    return np.linspace(0.0, math.pi, lados // 2 + 1) if meia else np.arange(lados) * (2 * math.pi / lados)


def _raio(corpo, c, E, alcance):
    """Distância do eixo até a superfície em cada direção, entrando de fora para dentro."""
    r = np.full(E.shape[1], float(alcance))
    for _ in range(80):
        d = corpo(c[:, None] + E * r)
        r = np.clip(r - 0.95 * d, 0.0, alcance)
        if np.abs(d).max() < 2e-6:
            break
    return r


def tecer(aneis, fechado=True, tampas=(False, False)):
    """Liga anéis consecutivos de mesmo número de pontos. Pontos coincidentes são soldados, então um
    anel de raio zero vira ponta. `tampas`: fecha o primeiro e o último anel."""
    L = np.asarray(aneis, dtype=float)
    a, n = L.shape[:2]
    V = L.reshape(-1, 3)
    F = []
    for j in range(a - 1):
        for i in range(n if fechado else n - 1):
            k = (i + 1) % n
            p, q, r, s = j * n + i, j * n + k, (j + 1) * n + i, (j + 1) * n + k
            if np.linalg.norm(V[p] - V[s]) < np.linalg.norm(V[q] - V[r]) - 1e-9:
                F += [(p, q, s), (p, s, r)]
            else:
                F += [(p, q, r), (q, s, r)]
    if tampas[0]:
        F += [(t[0], t[2], t[1]) for t in _orelhas(L[0], np.arange(n))]
    if tampas[1]:
        F += _orelhas(L[-1], np.arange(n) + (a - 1) * n)
    F = np.array(F, dtype=np.int64)
    _, prim, inv = np.unique(np.round(V * 1e7).astype(np.int64), axis=0, return_index=True, return_inverse=True)
    F = inv.ravel()[F]
    F = F[(F[:, 0] != F[:, 1]) & (F[:, 1] != F[:, 2]) & (F[:, 0] != F[:, 2])]
    return V[prim], F


def _orelhas(P, idx):
    """Triangula um contorno plano, mantendo a normal no sentido em que os anéis avançam."""
    c = P - P.mean(axis=0)
    n = sum(np.cross(c[i - 1], c[i]) for i in range(len(c)))
    if np.linalg.norm(n) < 1e-14:
        return []
    R = base(n)
    x, y = c @ R[:, 2], c @ R[:, 0]
    vivos, F = list(range(len(P))), []

    def cruz(i, j, k):
        return (x[j] - x[i]) * (y[k] - y[i]) - (y[j] - y[i]) * (x[k] - x[i])

    while len(vivos) > 3:
        melhor, q = None, -1e9
        for m in range(len(vivos)):
            i, j, k = vivos[m - 1], vivos[m], vivos[(m + 1) % len(vivos)]
            ar = cruz(i, j, k)
            if ar <= 1e-14 or any(cruz(i, j, o) >= 0 and cruz(j, k, o) >= 0 and cruz(k, i, o) >= 0
                                  for o in vivos if o not in (i, j, k)):
                continue
            lado = max(np.hypot(x[a] - x[b], y[a] - y[b]) for a, b in ((i, j), (j, k), (k, i)))
            if ar / lado ** 2 > q:
                melhor, q = m, ar / lado ** 2
        if melhor is None:
            break
        i, j, k = vivos[melhor - 1], vivos[melhor], vivos[(melhor + 1) % len(vivos)]
        F.append((int(idx[i]), int(idx[j]), int(idx[k])))
        vivos.pop(melhor)
    if len(vivos) == 3:
        F.append(tuple(int(idx[i]) for i in vivos))
    return F


def sobre(corpo, linha, lacos, lados, frente=None, meia=False, ponta=False, alcance=0.25):
    """Anéis pousados na superfície de `corpo`. lacos: [(s, folga)], posição ao longo da linha e metros
    para fora da superfície. ponta: fecha o fim com um vértice (dedo, antena)."""
    p = Percurso(linha, frente)
    ang = _angulos(lados, meia)
    aneis, raios = [], {}
    for s, folga in lacos:
        c, R = p(s)
        E = R[:, [0]] * np.sin(ang) + R[:, [2]] * np.cos(ang)
        if s not in raios:
            raios[s] = _raio(corpo, c, E, alcance)
        aneis.append((c[:, None] + E * (raios[s] + folga)).T)
    if ponta:
        c, R = p(lacos[-1][0])
        r = _raio(corpo, c, R[:, [1]], alcance)
        aneis.append(np.repeat((c + R[:, 1] * r)[None], len(ang), axis=0))
    aneis = np.array(aneis)
    if meia:
        aneis[:, [0, -1], 0] = 0.0
    return tecer(aneis, fechado=not meia)


def torneado(perfil, origem, eixo, lados, meia=False, frente=(0, 0, 1)):
    """Sólido de revolução. perfil: [(raio, altura)], contorno fechado."""
    P = np.asarray(perfil, dtype=float)
    if np.sum(P[:, 0] * np.roll(P[:, 1], -1) - np.roll(P[:, 0], -1) * P[:, 1]) < 0:
        P = P[::-1]
    # Começa num ponto do eixo, se houver, para não costurar a volta por dentro.
    eixo_ = np.nonzero(P[:, 0] <= 1e-9)[0]
    if len(eixo_):
        ini = next(i for i in eixo_ if P[(i + 1) % len(P), 0] > 1e-9)
        P = np.roll(P, -ini, axis=0)
        P = P[:next((i for i in range(1, len(P)) if P[i, 0] <= 1e-9), len(P) - 1) + 1]
    else:
        P = np.vstack([P, P[:1]])
    R = base(eixo, frente)
    ang = _angulos(lados, meia)
    roda = R[:, [0]] * np.sin(ang) + R[:, [2]] * np.cos(ang)
    aneis = np.array([(vec(origem)[:, None] + R[:, [1]] * h + roda * r).T for r, h in P])
    if meia:
        aneis[:, [0, -1], 0] = 0.0
    return tecer(aneis, fechado=not meia)


def tira(pontos, normais, largura, espessura, chanfro):
    """Fita de seção retangular com as quinas de cima chanfradas. Aberta por baixo: a face que encosta no
    corpo nunca aparece."""
    P, N = np.asarray(pontos, dtype=float), np.asarray(normais, dtype=float)
    T = np.gradient(P, axis=0)
    x, z = largura / 2, espessura / 2
    secao = np.array([(-x, -z), (-x, z - chanfro), (-x + chanfro, z), (x - chanfro, z), (x, z - chanfro), (x, -z)])
    aneis = []
    for p, t, n in zip(P, T, N):
        R = base(t, n)
        aneis.append(p + secao[:, [0]] * R[:, 0] + secao[:, [1]] * R[:, 2])
    return tecer(aneis, fechado=False, tampas=(True, True))


def empilhar(contorno, camadas, origem, rot):
    """Contorno 2D (plano XY local) empilhado em Z local. camadas: [(z, folga)], de baixo para cima;
    `folga` alarga o contorno e pode ser uma lista, um valor por ponto (gomo de sola, dente)."""
    C = np.asarray(contorno, dtype=float)
    if np.sum(C[:, 0] * np.roll(C[:, 1], -1) - np.roll(C[:, 0], -1) * C[:, 1]) < 0:
        C = C[::-1]
    t = np.roll(C, -1, axis=0) - np.roll(C, 1, axis=0)
    fora = np.stack([t[:, 1], -t[:, 0]], axis=1) / np.linalg.norm(t, axis=1, keepdims=True)
    aneis = []
    for z, folga in camadas:
        Q = C + fora * np.broadcast_to(np.asarray(folga, dtype=float), (len(C),))[:, None]
        aneis.append(vec(origem) + np.column_stack([Q, np.full(len(C), z)]) @ np.asarray(rot).T)
    return tecer(aneis, tampas=(True, True))
