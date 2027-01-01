"""Consultas ao campo do personagem inteiro: oclusão ambiente e faces escondidas."""

from __future__ import annotations

import math

import numpy as np

from .sdf import dist_caixa


class CampoTotal:
    """Menor distância até qualquer casca, avaliando só as que podem estar dentro do `teto`."""

    def __init__(self, campos):
        self.campos = list(campos)

    def __call__(self, P, teto):
        d = np.broadcast_to(np.asarray(teto, dtype=P.dtype), P.shape[1:]).copy()
        if d.size == 0:
            return d
        lo, hi, folga = P.min(axis=1), P.max(axis=1), float(d.max())
        for c in self.campos:
            if (c.lo > hi + folga).any() or (c.hi < lo - folga).any():
                continue
            perto = dist_caixa(c.lo, c.hi, P) < d
            if perto.any():
                d[perto] = np.minimum(d[perto], c.f(P[:, perto]))
        return d


def _hemisferio(n):
    """Direções com densidade proporcional ao cosseno, em torno de +Z."""
    i = np.arange(n) + 0.5
    r, a = np.sqrt(i / n), i * math.pi * (3.0 - math.sqrt(5.0))
    return np.stack([r * np.cos(a), r * np.sin(a), np.sqrt(1.0 - r * r)])


def _tangentes(N):
    """Base ortonormal estável por normal (Duff et al., 2017)."""
    x, y, z = N
    s = np.where(z >= 0, 1.0, -1.0)
    a = -1.0 / (s + z)
    b = x * y * a
    return (np.stack([1.0 + s * x * x * a, s * b, -s * x]), np.stack([b, s + y * y * a, -y]))


def oclusao(total: CampoTotal, V, N, direcoes=40, distancias=(0.006, 0.013, 0.028, 0.055, 0.11, 0.2),
            partida=0.0015, lote=24_000):
    """Fração do hemisfério aberta em cada vértice (1 = céu livre), por cones traçados no campo."""
    D = _hemisferio(direcoes)
    tan = math.tan(math.acos(1.0 - 1.0 / direcoes))
    N = N / np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-9)
    livre = np.zeros(len(V))
    por_lote = max(1, lote // direcoes)
    # Lote de vértices vizinhos: a caixa dele fica pequena e quase toda casca é descartada de uma vez.
    ordem = np.lexsort((V[:, 0], np.floor(V[:, 2] / 0.12), np.floor(np.abs(V[:, 0]) / 0.12), np.floor(V[:, 1] / 0.10)))
    V, N = V[ordem], N[ordem]
    for i in range(0, len(V), por_lote):
        n = N[i:i + por_lote].T
        t, b = _tangentes(n)
        W = (t[:, :, None] * D[0] + b[:, :, None] * D[1] + n[:, :, None] * D[2]).reshape(3, -1)
        o = np.repeat(V[i:i + por_lote].T + n * partida, direcoes, axis=1)
        vis = np.ones(W.shape[1])
        for s in distancias:
            aberto = np.nonzero(vis > 0.02)[0]
            if len(aberto) == 0:
                break
            raio = s * tan
            d = total((o[:, aberto] + W[:, aberto] * s).astype(np.float32), raio)
            vis[aberto] = np.minimum(vis[aberto], np.clip(0.5 + 0.5 * d / raio, 0.0, 1.0))
        livre[i:i + por_lote] = vis.reshape(-1, direcoes).mean(axis=1)
    volta = np.empty_like(livre)
    volta[ordem] = livre
    return volta


def escondidos(outros: CampoTotal, V, F, margem):
    """Triângulos com os três cantos e o centro a mais de `margem` dentro de outra casca."""
    d = outros(V.T.astype(np.float32), 0.05)
    c = outros(V[F].mean(axis=1).T.astype(np.float32), 0.05)
    return (d[F] < -margem).all(axis=1) & (c < -margem)
