"""Esqueleto, encaixes e regras de peso.

Eixos locais de todo osso
-------------------------
- Y: ao longo do osso, da cabeça para a ponta.
- Z: "frente" do osso (parâmetro `frente`, ortogonalizado).
- X = Y x Z: eixo de flexão. Giro positivo em X leva a ponta do osso na direção de Z.

O lado direito nasce refletindo Y e Z do esquerdo. Por isso o mesmo ângulo em X flexiona os dois
lados igual; em Y (torção) e Z (abertura) o sinal inverte entre os lados.
"""

from __future__ import annotations

import re
from typing import NamedTuple

import numpy as np

from .sdf import base, unitario, vec

ESPELHO = np.array([-1.0, 1.0, 1.0])
_PAR = re.compile(r"(leg|petal|plate)(\d+)(.*)")  # numerados em pares: par = esquerda, ímpar = direita


class Osso(NamedTuple):
    nome: str
    pai: str | None
    cabeca: np.ndarray
    cauda: np.ndarray
    R: np.ndarray


class Encaixe(NamedTuple):
    nome: str
    osso: str
    pos: np.ndarray
    R: np.ndarray
    extras: dict


def outro_lado(nome: str) -> str:
    if nome.endswith("_l"):
        return nome[:-2] + "_r"
    if nome.endswith("_r"):
        return nome[:-2] + "_l"
    par = _PAR.fullmatch(nome)
    return f"{par[1]}{int(par[2]) ^ 1}{par[3]}" if par else nome


def _da_esquerda(nome: str) -> bool:
    par = _PAR.fullmatch(nome)
    return nome.endswith("_l") or bool(par and int(par[2]) % 2 == 0)


class Esqueleto:
    def __init__(self):
        self.ossos: list[Osso] = []
        self.encaixes: list[Encaixe] = []

    def osso(self, nome, pai, cabeca, cauda, frente=(0, 0, 1)):
        a, b = vec(cabeca), vec(cauda)
        self.ossos.append(Osso(nome, pai, a, b, base(b - a, frente)))

    def espelhar(self):
        """Cria os ossos e encaixes da direita que faltam: `_r` a partir de `_l`, `leg1` a partir de `leg0`."""
        nomes = {o.nome for o in self.ossos}
        for o in list(self.ossos):
            n = outro_lado(o.nome)
            if _da_esquerda(o.nome) and n not in nomes:
                pai = outro_lado(o.pai) if o.pai else None
                self.ossos.append(Osso(n, pai, o.cabeca * ESPELHO, o.cauda * ESPELHO,
                                       base((o.cauda - o.cabeca) * ESPELHO, o.R[:, 2] * ESPELHO)))
        nomes = {e.nome for e in self.encaixes}
        for e in list(self.encaixes):
            n = outro_lado(e.nome)
            if _da_esquerda(e.nome) and n not in nomes:
                self.encaixes.append(Encaixe(n, outro_lado(e.osso), e.pos * ESPELHO,
                                             base(e.R[:, 1] * ESPELHO, e.R[:, 2] * ESPELHO), dict(e.extras)))

    def encaixe(self, nome, osso, pos, frente, cima=(0, 1, 0), **extras):
        """Ponto de fixação em coordenadas do modelo. Z local = `frente`; Y local perto de `cima`."""
        z = unitario(frente)
        y = np.asarray(cima, dtype=float)
        y = unitario(y - z * y.dot(z))
        self.encaixes.append(Encaixe(nome, osso, vec(pos), np.stack([np.cross(y, z), y, z], axis=1), extras))

    def __getitem__(self, nome) -> Osso:
        for o in self.ossos:
            if o.nome == nome:
                return o
        raise KeyError(nome)

    @property
    def nomes(self) -> list[str]:
        return [o.nome for o in self.ossos]

    def indice(self, nome) -> int:
        return self.nomes.index(nome)

    def local(self, o: Osso | Encaixe):
        """(translação, rotação 3x3) em relação ao pai (ou ao osso, no caso de encaixe)."""
        pai = o.pai if isinstance(o, Osso) else o.osso
        origem = o.cabeca if isinstance(o, Osso) else o.pos
        if pai is None:
            return origem, o.R
        p = self[pai]
        return p.R.T @ (origem - p.cabeca), p.R.T @ o.R


def quaternio(R) -> np.ndarray:
    """(x, y, z, w) de uma matriz de rotação."""
    m = np.asarray(R, dtype=float)
    q = np.empty(4)
    t = np.trace(m)
    if t > 0:
        s = np.sqrt(t + 1.0) * 2
        q[:] = (m[2, 1] - m[1, 2]) / s, (m[0, 2] - m[2, 0]) / s, (m[1, 0] - m[0, 1]) / s, s / 4
    else:
        i = int(np.argmax(np.diag(m)))
        j, k = (i + 1) % 3, (i + 2) % 3
        s = np.sqrt(max(1.0 + m[i, i] - m[j, j] - m[k, k], 1e-12)) * 2
        q[i], q[j], q[k] = s / 4, (m[j, i] + m[i, j]) / s, (m[k, i] + m[i, k]) / s
        q[3] = (m[k, j] - m[j, k]) / s
    return q / np.linalg.norm(q)


# --- regras de peso ---------------------------------------------------------------------------------
# Regra: função P (3, N) -> {osso: (N,)}. Os pesos somam 1.

def degrau(x):
    x = np.clip(x, 0.0, 1.0)
    return x * x * (3.0 - 2.0 * x)


def rigido(osso):
    return lambda P: {osso: np.ones(P.shape[1])}


def corrente(esq: Esqueleto, ossos, larguras, normais=None, centros=None):
    """Pele ao longo de uma cadeia. Em cada articulação o peso passa de um osso ao seguinte numa
    faixa de meia-largura `larguras[i]`, medida ao longo da bissetriz (ou de `normais[i]`)."""
    if np.isscalar(larguras):
        larguras = [larguras] * (len(ossos) - 1)
    planos = []
    for i in range(len(ossos) - 1):
        a, b = esq[ossos[i]], esq[ossos[i + 1]]
        n = normais[i] if normais and normais[i] is not None else a.R[:, 1] + b.R[:, 1]
        c = centros[i] if centros and centros[i] is not None else b.cabeca
        planos.append((vec(c), unitario(n), larguras[i]))

    def f(P):
        pesos, resto = {}, np.ones(P.shape[1])
        for nome, (c, n, r) in zip(ossos, planos):
            s = degrau((n @ (P - c[:, None]) + r) / (2 * r))
            pesos[nome] = resto * (1.0 - s)
            resto = resto * s
        pesos[ossos[-1]] = pesos.get(ossos[-1], 0.0) + resto
        return pesos

    return f


def misturar(regra_a, regra_b, fator):
    """fator(P) = 0 usa a regra A, 1 usa a B."""
    def f(P):
        t = np.clip(fator(P), 0.0, 1.0)
        w = {k: v * (1.0 - t) for k, v in regra_a(P).items()}
        for k, v in regra_b(P).items():
            w[k] = w.get(k, 0.0) + v * t
        return w
    return f


def matriz_de_pesos(esq: Esqueleto, regra, P) -> np.ndarray:
    """(N, ossos) a partir de uma regra ou do nome de um osso."""
    W = np.zeros((P.shape[1], len(esq.ossos)))
    for nome, w in (rigido(regra) if isinstance(regra, str) else regra)(P).items():
        W[:, esq.indice(nome)] += w
    return W


def quatro_maiores(W):
    """Índices e pesos dos quatro ossos mais fortes, renormalizados e em ordem decrescente."""
    ordem = np.argsort(-W, axis=1, kind="stable")[:, :4]
    w = np.take_along_axis(W, ordem, axis=1)
    w[w < 0.004] = 0.0
    w /= w.sum(axis=1, keepdims=True)
    ordem = np.where(w > 0, ordem, 0)
    return ordem, w
