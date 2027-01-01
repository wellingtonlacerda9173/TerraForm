"""Da peça pronta para o GLB: oclusão, poeira, osso por parte móvel e os dois níveis no mesmo arquivo."""

from __future__ import annotations

import math
from pathlib import Path
from types import SimpleNamespace

import numpy as np

from forja import glb
from forja.esqueleto import Encaixe, Esqueleto

from .malha import Peca

RAIZ = Path(__file__).resolve().parents[3]
SAIDA = RAIZ / "assets/models/props"
MODELOS = {}
QUALIDADE = dict(direcoes=72, pontos=260_000)       # gerar.py --rascunho baixa


def modelo(nome, tri, corte, poeira=None, chao=True, alcance=None, fino=0.0):
    """Registra o roteiro de um modelo. `tri`: limites de triângulos (lod0, lod1); `corte`: no lod1, some o que for
    menor que isto (m); `poeira`: ver _poeira; `chao`: o solo também tapa a luz; `fino`: chanfro
    menor que isto (m) não é criado."""
    def registrar(f):
        MODELOS[nome] = SimpleNamespace(nome=nome, f=f, tri=tri, corte=corte, poeira=poeira or {}, chao=chao, alcance=alcance, fino=fino)
        return f
    return registrar


def _direcoes(n):
    i = np.arange(n) + 0.5
    y = 1 - 2 * i / n
    r, a = np.sqrt(1 - y * y), i * math.pi * (3 - math.sqrt(5))
    return np.stack([r * np.cos(a), y, r * np.sin(a)], 1)


def oclusao(P, N, F, alcance, chao, direcoes, pontos, malha=256):
    """Quanto do céu cada vértice vê, contando só o que está a menos de `alcance` metros.

    Mapa de profundidade por direção: a superfície é semeada de pontos, e cada vértice é comparado com o ponto
    mais alto da sua célula."""
    a, b, c = P[F[:, 0]], P[F[:, 1]], P[F[:, 2]]
    area = np.linalg.norm(np.cross(b - a, c - a), axis=1)
    sorte = np.random.default_rng(7)
    t = np.searchsorted(np.cumsum(area) / area.sum(), (np.arange(pontos) + 0.5) / pontos).clip(0, len(F) - 1)
    u, v = sorte.random(pontos), sorte.random(pontos)
    dobra = u + v > 1
    u[dobra], v[dobra] = 1 - u[dobra], 1 - v[dobra]
    S = a[t] + (b[t] - a[t]) * u[:, None] + (c[t] - a[t]) * v[:, None]
    centro, raio = (P.min(0) + P.max(0)) / 2, np.linalg.norm(np.ptp(P, axis=0)) / 2 + 1e-6
    celula = 2 * raio / malha
    V = P + N * celula * 0.9
    livre, peso = np.zeros(len(P)), np.zeros(len(P))
    for d in _direcoes(direcoes):
        nd = N @ d
        olha = nd > 0.05
        if chao and d[1] < 0:           # por baixo só há o solo, a menos de `alcance`
            perto = np.clip(1 - P[olha, 1] / (alcance * max(-d[1], 0.05)), 0, 1)
            livre[olha] += nd[olha] * (1 - 0.8 * perto)
            peso[olha] += nd[olha]
            continue
        x = np.cross(d, [0.0, 0.0, 1.0] if abs(d[2]) < 0.9 else [1.0, 0.0, 0.0])
        x /= np.linalg.norm(x)
        y = np.cross(d, x)
        E = np.stack([x, y], 1)
        q = ((S - centro) @ E + raio) / celula
        q = q.astype(np.int64).clip(0, malha - 1)
        mapa = np.full(malha * malha, -np.inf)
        np.maximum.at(mapa, q[:, 0] * malha + q[:, 1], (S - centro) @ d)
        W = V[olha]
        w = ((W - centro) @ E + raio) / celula - 0.5
        h = (W - centro) @ d
        i = np.floor(w).astype(np.int64)
        f = w - i
        vis = np.zeros(len(W))
        for dx, dy in ((0, 0), (1, 0), (0, 1), (1, 1)):
            k = (i[:, 0] + dx).clip(0, malha - 1) * malha + (i[:, 1] + dy).clip(0, malha - 1)
            acima = mapa[k] - h - 1.3 * celula
            tapa = np.where(acima > 0, np.clip(1.15 - acima / alcance, 0, 1), 0)
            vis += (1 - tapa) * np.where(dx, f[:, 0], 1 - f[:, 0]) * np.where(dy, f[:, 1], 1 - f[:, 1])
        livre[olha] += nd[olha] * vis
        peso[olha] += nd[olha]
    return np.clip(livre / np.maximum(peso, 1e-6), 0, 1)


def _poeira(P, N, ao, base=0.10, baixo=0.55, altura=0.35, topo=0.22, fresta=0.30, piso=0.0):
    """Desgaste por vértice: sobe do chão (`baixo`, some em `altura` metros), deita no que olha para cima (`topo`) e
    junta nas frestas."""
    h = np.maximum(P[:, 1] - piso, 0)
    return base + baixo * np.exp(-h / altura) + topo * np.clip(N[:, 1], 0, 1) ** 2 + fresta * np.clip(0.75 - ao, 0, 1)


def construir(m, nivel):
    k = Peca(nivel, m.corte, m.fino)
    m.f(k)
    P, N, F, cor, mat, sujo, J = k.juntar()
    alcance = m.alcance or 0.35 * np.linalg.norm(np.ptp(P, axis=0))
    ao = oclusao(P, N, F, alcance, m.chao, **QUALIDADE)
    wear = np.clip(_poeira(P, N, ao, **m.poeira) + sujo, 0.0, 0.98)
    ao = np.clip(0.10 + 0.95 * ao, 0, 1)
    W = np.zeros((len(P), 4), np.float32)
    W[:, 0] = 1
    ossos = np.zeros((len(P), 4), np.uint8)
    ossos[:, 0] = J
    rgba = np.column_stack([cor, ao * 255]).round().astype(np.uint8)
    # Vértices iguais viram um só.
    chave = np.column_stack([np.round(P, 5), np.round(N, 3), rgba, mat, np.round(wear, 3), J])
    _, primeiro, volta = np.unique(chave, axis=0, return_index=True, return_inverse=True)
    ordem = np.argsort(primeiro, kind="stable")
    posicao = np.empty_like(ordem)
    posicao[ordem] = np.arange(len(ordem))
    manter = primeiro[ordem]
    F = posicao[volta.ravel()][F]
    F = F[(F[:, 0] != F[:, 1]) & (F[:, 1] != F[:, 2]) & (F[:, 0] != F[:, 2])]
    N = N[manter] / np.linalg.norm(N[manter], axis=1)[:, None]
    malha = SimpleNamespace(nome=f"lod{nivel}", P=P[manter], N=N, I=F, cor=rgba[manter], J=ossos[manter], W=W[manter],
                            UV=np.column_stack([(mat[manter] + 0.5) / 16, wear[manter]]))
    return k, malha


def gravar(nome, pasta=SAIDA):
    m = MODELOS[nome]
    k, lod0 = construir(m, 0)
    _, lod1 = construir(m, 1)
    esq = Esqueleto()
    for p in k.partes:
        c = np.asarray(k.pivos[p], float)
        esq.osso(p, k.pais[p], c, c + np.array([0.0, 1.0, 0.0]))
    for nome_, osso, pos, frente, cima, extras in k.encaixes:
        z = frente / np.linalg.norm(frente)
        y = cima - z * (cima @ z)
        if np.linalg.norm(y) < 1e-6:
            y = np.array([0.0, 0.0, -1.0 if z[1] > 0 else 1.0])
            y -= z * (y @ z)
        y /= np.linalg.norm(y)
        esq.encaixes.append(Encaixe(nome_, osso, pos, np.stack([np.cross(y, z), y, z], axis=1), extras))
    caminho = Path(pasta) / f"{nome}.glb"
    glb.exportar(caminho, esq, [lod0, lod1])
    glb.conferir(caminho)
    for malha, limite in zip((lod0, lod1), m.tri):
        assert len(malha.I) <= limite, f"{nome} {malha.nome}: {len(malha.I)} triângulos, limite {limite}"
    lo, hi = lod0.P.min(0), lod0.P.max(0)
    print(f"{nome:20s} {len(lod0.I):6d} /{len(lod1.I):6d} tri  {caminho.stat().st_size / 1024:6.0f} KB  "
          f"x {lo[0]:.2f}..{hi[0]:.2f}  y {lo[1]:.2f}..{hi[1]:.2f}  z {lo[2]:.2f}..{hi[2]:.2f}  "
          f"{' '.join(e[0] for e in k.encaixes)}", flush=True)
    return len(lod0.I), len(lod1.I)
