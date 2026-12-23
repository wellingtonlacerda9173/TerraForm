"""Campos de distância (SDF) vetorizados em numpy.

Convenções
----------
- Pontos: matriz (3, N). Campo: devolve (N,), negativo dentro do sólido, em metros.
- Todo campo carrega a caixa que o contém (`lo`, `hi`), usada para não avaliar peça longe do
  ponto, e uma assinatura textual (`sig`), usada pelo cache de malhas.
- Ângulo das seções (`loft`, relevos): 0 aponta para +Z local e cresce para +X local.
"""

from __future__ import annotations

import hashlib
import inspect
import math

import numpy as np
from numba import njit
from scipy.interpolate import PchipInterpolator

LONGE = 1e3


def _sig(*partes) -> str:
    """Texto estável que muda quando qualquer parâmetro muda."""
    saida = []
    for p in partes:
        if isinstance(p, Campo):
            saida.append(p.sig)
        elif isinstance(p, np.ndarray):
            saida.append(np.array2string(np.round(p.astype(float), 6), threshold=10**7))
        elif isinstance(p, (list, tuple)):
            saida.append("[" + _sig(*p) + "]")
        elif callable(p):
            saida.append(getattr(p, "sig", None) or _sig_funcao(p))
        elif isinstance(p, float):
            saida.append(f"{p:.6g}")
        else:
            saida.append(repr(p))
    return hashlib.sha1("|".join(saida).encode()).hexdigest()


def _sig_funcao(f) -> str:
    try:
        texto = inspect.getsource(f)
    except (OSError, TypeError):
        texto = repr(f)
    fechos = [c.cell_contents for c in (f.__closure__ or ())] if hasattr(f, "__closure__") else []
    return _sig(texto, *[c for c in fechos if not callable(c)])


def vec(*v) -> np.ndarray:
    return np.asarray(v[0] if len(v) == 1 else v, dtype=np.float64).reshape(3)


def unitario(v) -> np.ndarray:
    v = np.asarray(v, dtype=np.float64)
    return v / np.linalg.norm(v)


def base(eixo_y, frente=(0.0, 0.0, 1.0)) -> np.ndarray:
    """Matriz 3x3 cujas colunas são os eixos locais: Y segue `eixo_y`, Z fica o mais perto
    possível de `frente`."""
    y = unitario(eixo_y)
    f = np.asarray(frente, dtype=np.float64)
    z = f - y * f.dot(y)
    if np.linalg.norm(z) < 1e-6:
        z = np.cross([1.0, 0.0, 0.0], y)
    z = unitario(z)
    return np.stack([np.cross(y, z), y, z], axis=1)


def giro(eixo, graus) -> np.ndarray:
    """Matriz de rotação (regra da mão direita) em torno de um eixo."""
    x, y, z = unitario(eixo)
    c, s = math.cos(math.radians(graus)), math.sin(math.radians(graus))
    k = 1.0 - c
    return np.array([[c + x * x * k, x * y * k - z * s, x * z * k + y * s],
                     [y * x * k + z * s, c + y * y * k, y * z * k - x * s],
                     [z * x * k - y * s, z * y * k + x * s, c + z * z * k]])


class Eixo:
    """Referencial de um membro: origem em `a`, Y local até `b`, Z local perto de `frente`."""

    def __init__(self, a, b, frente=(0, 0, 1)):
        self.a, self.b = vec(a), vec(b)
        self.R = base(self.b - self.a, frente)
        self.L = float(np.linalg.norm(self.b - self.a))

    def __call__(self, t, x=0.0, z=0.0) -> np.ndarray:
        """Ponto a `t` metros da origem, deslocado nos eixos X e Z locais."""
        return self.a + self.R @ np.array([x, t, z], dtype=float)

    def virado(self, graus) -> np.ndarray:
        """Rotação do membro girada em torno do próprio eixo (para placa lateral ou traseira)."""
        return self.R @ giro((0, 1, 0), graus)

    def fatia(self, t0, t1) -> "Campo":
        """Trecho do membro entre t0 e t1 (máscara de faixa pintada)."""
        return faixa(self((t0 + t1) / 2), self.R[:, 1], (t1 - t0) / 2)

    def janela(self, poligono, graus=0.0, alcance=0.2) -> "Campo":
        """Contorno (x, t) projetado sobre um lado do membro: 0 = frente, 90 = lado +X local."""
        R = self.virado(graus)
        return extrusao(poligono, alcance, self.a + R[:, 2] * alcance / 2, R)

    def plano(self, graus=0.0) -> "Plano":
        """Prancheta para `chapa` no mesmo referencial de `janela`."""
        return Plano(self.a, self.virado(graus))


class Plano:
    """Prancheta reta: o contorno (x, y) desce sobre o corpo ao longo de -Z local."""

    def __init__(self, origem, rot=None, alcance=0.2):
        self.o, self.R, self.alcance = vec(origem), np.eye(3) if rot is None else np.asarray(rot, float), alcance

    def mascara(self, poligono) -> "Campo":
        return extrusao(poligono, self.alcance, self.o + self.R[:, 2] * self.alcance / 2, self.R)

    def raios(self, Q):
        """(origem, direção) por ponto 2D; a superfície fica em origem + direção * r."""
        return self.o[:, None] + self.R[:, :2] @ Q.T, np.repeat(self.R[:, [2]], len(Q), axis=1)


class Esfera:
    """Prancheta radial: o contorno é medido em arco sobre uma esfera de raio `raio`. Abraça mais que o
    plano sem esticar na beirada (ombreira, elmo, carapaça)."""

    def __init__(self, centro, raio, rot=None):
        self.o, self.R, self.raio = vec(centro), np.eye(3) if rot is None else np.asarray(rot, float), raio
        self.alcance = 3.0 * raio

    def mascara(self, poligono) -> "Campo":
        return contorno_esferico(poligono, self.raio, self.o, self.R)

    def raios(self, Q):
        a = np.hypot(Q[:, 0], Q[:, 1]) / self.raio
        s = np.sinc(a / math.pi) / self.raio
        return np.repeat(self.o[:, None], len(Q), axis=1), self.R @ np.stack([Q[:, 0] * s, Q[:, 1] * s, np.cos(a)])


class Campo:
    """Função de distância com caixa delimitadora."""

    __slots__ = ("f", "lo", "hi", "sig")

    def __init__(self, f, lo, hi, sig):
        self.f = f
        self.lo = np.asarray(lo, dtype=np.float64)
        self.hi = np.asarray(hi, dtype=np.float64)
        self.sig = sig

    def __call__(self, P):
        return self.f(P)

    def __or__(self, outro):
        return uniao(self, outro)

    def __sub__(self, outro):
        return subtracao(self, outro)

    def __and__(self, outro):
        return intersecao(self, outro)

    def espelhado(self) -> "Campo":
        """Reflexo no plano X = 0."""
        f = self.f

        def g(P):
            Q = P.copy()
            Q[0] = -Q[0]
            return f(Q)

        lo, hi = self.lo.copy(), self.hi.copy()
        lo[0], hi[0] = -self.hi[0], -self.lo[0]
        return Campo(g, lo, hi, _sig("espelho", self))

    def simetrico(self) -> "Campo":
        """Une o campo ao próprio reflexo (avalia só o lado +X)."""
        f = self.f

        def g(P):
            Q = P.copy()
            Q[0] = np.abs(Q[0])
            return f(Q)

        lo, hi = self.lo.copy(), self.hi.copy()
        m = max(abs(lo[0]), abs(hi[0]))
        lo[0], hi[0] = -m, m
        return Campo(g, lo, hi, _sig("simetrico", self))

    def inflado(self, r: float) -> "Campo":
        f = self.f
        return Campo(lambda P: f(P) - r, self.lo - r, self.hi + r, _sig("inflado", self, r))

    def movido(self, t=(0, 0, 0), rot=None) -> "Campo":
        """Aplica rotação (em torno da origem) e depois translação."""
        f, t = self.f, vec(t)
        R = np.eye(3) if rot is None else np.asarray(rot, dtype=np.float64)
        lo, hi = _caixa_girada(self.lo, self.hi, t, R)
        return Campo(lambda P: f(_local(P, t, R)), lo, hi, _sig("movido", self, t, R))


def _local(P, origem, R=None):
    Q = P - origem.astype(P.dtype)[:, None]
    return Q if R is None else R.T.astype(P.dtype) @ Q


def _caixa_girada(lo, hi, t, R):
    c, m = (np.asarray(lo) + hi) / 2, (np.asarray(hi) - lo) / 2
    c2, m2 = R @ c + t, np.abs(R) @ m
    return c2 - m2, c2 + m2


def _norma(P):
    return np.sqrt(P[0] * P[0] + P[1] * P[1] + P[2] * P[2])


def suave_min(a, b, k):
    if k <= 0:
        return np.minimum(a, b)
    h = np.maximum(k - np.abs(a - b), 0.0) / k
    return np.minimum(a, b) - h * h * h * k * (1.0 / 6.0)


def suave_max(a, b, k):
    return -suave_min(-a, -b, k)


# --- primitivas ---------------------------------------------------------------------------------

def esfera(c, r) -> Campo:
    c = vec(c)
    return Campo(lambda P: _norma(_local(P, c)) - r, c - r, c + r, _sig("esfera", c, r))


def elipsoide(c, raios, rot=None) -> Campo:
    c, raios = vec(c), vec(raios)
    R = np.eye(3) if rot is None else rot

    def f(P):
        Q = _local(P, c, R)
        r = raios.astype(P.dtype)[:, None]
        k0 = _norma(Q / r)
        k1 = _norma(Q / (r * r))
        return k0 * (k0 - 1.0) / np.maximum(k1, 1e-9)

    lo, hi = _caixa_girada(-raios, raios, c, R)
    return Campo(f, lo, hi, _sig("elipsoide", c, raios, R))


def capsula(a, b, r) -> Campo:
    return cone_arredondado(a, b, r, r)


def cone_arredondado(a, b, ra, rb) -> Campo:
    """Cápsula de raio variável: `ra` em `a`, `rb` em `b`."""
    a, b = vec(a), vec(b)
    ba = b - a
    l2 = float(ba.dot(ba))

    def f(P):
        Q = _local(P, a)
        d = ba.astype(P.dtype)
        h = np.clip((Q[0] * d[0] + Q[1] * d[1] + Q[2] * d[2]) / l2, 0.0, 1.0)
        return _norma(Q - d[:, None] * h) - (ra + (rb - ra) * h)

    m = max(ra, rb)
    return Campo(f, np.minimum(a, b) - m, np.maximum(a, b) + m, _sig("cone", a, b, ra, rb))


def caixa(c, meia, r=0.0, rot=None, chanfro=0.0) -> Campo:
    """Caixa de meias-medidas `meia`, com arestas arredondadas (`r`) ou chanfradas."""
    c, meia = vec(c), vec(meia)
    R = np.eye(3) if rot is None else rot

    def f(P):
        Q = np.abs(_local(P, c, R)) - (meia - r).astype(P.dtype)[:, None]
        d = _norma(np.maximum(Q, 0.0)) + np.minimum(np.max(Q, axis=0), 0.0) - r
        if chanfro > 0:
            q = Q + r
            s = 0.70710678
            corte = np.maximum(np.maximum(q[0] + q[1], q[1] + q[2]), q[0] + q[2])
            d = np.maximum(d, (corte + chanfro) * s)
        return d

    lo, hi = _caixa_girada(-meia, meia, c, R)
    return Campo(f, lo, hi, _sig("caixa", c, meia, r, R, chanfro))


def toro(c, eixo, raio, r) -> Campo:
    c, R = vec(c), base(eixo)

    def f(P):
        Q = _local(P, c, R)
        a = np.sqrt(Q[0] ** 2 + Q[2] ** 2) - raio
        return np.sqrt(a * a + Q[1] ** 2) - r

    m = vec(raio + r, r, raio + r)
    lo, hi = _caixa_girada(-m, m, c, R)
    return Campo(f, lo, hi, _sig("toro", c, eixo, raio, r))


def semiespaco(ponto, normal) -> Campo:
    """Tudo que fica atrás do plano (a normal aponta para fora)."""
    p, n = vec(ponto), unitario(normal)

    def f(P):
        Q, m = _local(P, p), n.astype(P.dtype)
        return Q[0] * m[0] + Q[1] * m[1] + Q[2] * m[2]

    return Campo(f, [-LONGE] * 3, [LONGE] * 3, _sig("semiespaco", p, n))


def faixa(ponto, normal, meia) -> Campo:
    """Fatia infinita de espessura 2*`meia`."""
    plano = semiespaco(ponto, normal)
    return Campo(lambda P: np.abs(plano(P)) - meia, plano.lo, plano.hi, _sig("faixa", plano, meia))


# --- sólidos a partir de contorno 2D --------------------------------------------------------------

@njit(cache=True, nogil=True)
def _poligono(x, y, ax, ay, ex, ey, inv, d):
    n = len(ax)
    for i in range(x.size):
        px, py = x[i], y[i]
        m, dentro = 1e30, False
        for j in range(n):
            wx, wy = px - ax[j], py - ay[j]
            t = (wx * ex[j] + wy * ey[j]) * inv[j]
            t = 0.0 if t < 0.0 else (1.0 if t > 1.0 else t)
            qx, qy = wx - ex[j] * t, wy - ey[j] * t
            q = qx * qx + qy * qy
            if q < m:
                m = q
            if (wy >= 0.0) != (wy >= ey[j]):
                if (ex[j] * wy > ey[j] * wx) == (ey[j] > 0.0):
                    dentro = not dentro
        m = np.sqrt(m)
        d[i] = -m if dentro else m


def _dist_poligono(x, y, V):
    """Distância com sinal até um polígono simples fechado."""
    V = np.asarray(V, dtype=np.float64)
    e = np.roll(V, 1, axis=0) - V
    d = np.empty_like(x)
    _poligono(np.ascontiguousarray(x), np.ascontiguousarray(y), V[:, 0], V[:, 1], e[:, 0], e[:, 1],
              1.0 / np.maximum((e * e).sum(axis=1), 1e-18), d)
    return d


def chanfrar(poligono, c, so_convexos=True):
    """Troca cada quina por um chanfro de recuo `c` (número ou lista por vértice)."""
    V = np.asarray(poligono, dtype=float)
    n = len(V)
    cs = np.broadcast_to(np.asarray(c, dtype=float), (n,))
    area = 0.5 * np.sum(V[:, 0] * np.roll(V[:, 1], -1) - np.roll(V[:, 0], -1) * V[:, 1])
    saida = []
    for i in range(n):
        a, v, b = V[i - 1], V[i], V[(i + 1) % n]
        u, w = a - v, b - v
        lu, lw = np.linalg.norm(u), np.linalg.norm(w)
        cruz = (v[0] - a[0]) * (b[1] - v[1]) - (v[1] - a[1]) * (b[0] - v[0])
        convexo = cruz * area > 1e-12
        k = min(cs[i], lu * 0.45, lw * 0.45)
        if k <= 0 or (so_convexos and not convexo):
            saida.append(tuple(v))
        else:
            saida.append(tuple(v + u / lu * k))
            saida.append(tuple(v + w / lw * k))
    return saida


def revolucao(perfil, origem=(0, 0, 0), eixo=(0, 1, 0)) -> Campo:
    """Gira um contorno fechado [(raio, altura), ...] em torno de `eixo`."""
    V = [tuple(map(float, p)) for p in perfil]
    # Aresta sobre o eixo não é superfície: empurrada para raio negativo, deixa de gerar distância.
    ajustado = []
    for i, p in enumerate(V):
        q = V[(i + 1) % len(V)]
        ajustado.append(p)
        if p[0] <= 1e-9 and q[0] <= 1e-9:
            ajustado += [(-1.0, p[1]), (-1.0, q[1])]
    o, R = vec(origem), base(eixo)
    r = max(p[0] for p in V)
    ys = [p[1] for p in V]

    def f(P):
        Q = _local(P, o, R)
        return _dist_poligono(np.sqrt(Q[0] ** 2 + Q[2] ** 2), Q[1], ajustado)

    lo, hi = _caixa_girada(vec(-r, min(ys), -r), vec(r, max(ys), r), o, R)
    return Campo(f, lo, hi, _sig("revolucao", V, o, eixo))


def cilindro(a, b, r, chanfro=0.0) -> Campo:
    a, b = vec(a), vec(b)
    h = float(np.linalg.norm(b - a))
    c = min(chanfro, r * 0.9, h * 0.45)
    if c > 0:
        perfil = [(0, 0), (r - c, 0), (r, c), (r, h - c), (r - c, h), (0, h)]
    else:
        perfil = [(0, 0), (r, 0), (r, h), (0, h)]
    return revolucao(perfil, a, b - a)


def tubo_oco(a, b, r, espessura, chanfro=0.0) -> Campo:
    a, b = vec(a), vec(b)
    h = float(np.linalg.norm(b - a))
    perfil = chanfrar([(r - espessura, 0), (r, 0), (r, h), (r - espessura, h)], chanfro)
    return revolucao(perfil, a, b - a)


def extrusao(poligono, espessura, origem=(0, 0, 0), rot=None, chanfro=0.0) -> Campo:
    """Contorno fechado no plano XY local, com espessura centrada em Z local."""
    V = [tuple(map(float, p)) for p in poligono]
    o = vec(origem)
    R = np.eye(3) if rot is None else rot
    m = espessura / 2

    def f(P):
        Q = _local(P, o, R)
        d2 = _dist_poligono(Q[0], Q[1], V)
        dz = np.abs(Q[2]) - m
        d = np.minimum(np.maximum(d2, dz), 0.0) + np.hypot(np.maximum(d2, 0.0), np.maximum(dz, 0.0))
        return np.maximum(d, (d2 + dz + chanfro) * 0.70710678) if chanfro > 0 else d

    xs, ys = [p[0] for p in V], [p[1] for p in V]
    lo, hi = _caixa_girada(vec(min(xs), min(ys), -m), vec(max(xs), max(ys), m), o, R)
    return Campo(f, lo, hi, _sig("extrusao", V, espessura, o, R, chanfro))


def retangulo(lx, ly, canto=0.0, passos=3):
    """Contorno retangular centrado, com cantos arredondados (passos=1 vira chanfro)."""
    x, y = lx / 2, ly / 2
    if canto <= 0:
        return [(-x, -y), (x, -y), (x, y), (-x, y)]
    pts = []
    for sx, sy, a0 in ((1, -1, -90), (1, 1, 0), (-1, 1, 90), (-1, -1, 180)):
        for i in range(passos + 1):
            a = math.radians(a0 + 90 * i / passos)
            pts.append((sx * (x - canto) + canto * math.cos(a), sy * (y - canto) + canto * math.sin(a)))
    return pts


def contorno_cilindrico(poligono, raio, centro=(0, 0, 0)) -> Campo:
    """Contorno desenhado sobre um cilindro vertical e extrudado na radial: (arco, altura), com o
    arco em metros medidos no `raio` e zero em +Z. É a máscara certa para visor e placa curva."""
    V = [tuple(map(float, p)) for p in poligono]
    c = vec(centro)

    def f(P):
        Q = _local(P, c)
        return _dist_poligono(np.arctan2(Q[0], Q[2]) * raio, Q[1], V)

    ys = [p[1] for p in V]
    lo, hi = np.array([-LONGE, c[1] + min(ys), -LONGE]), np.array([LONGE, c[1] + max(ys), LONGE])
    return Campo(f, lo, hi, _sig("contorno_cilindrico", V, raio, c))


def contorno_esferico(poligono, raio, centro=(0, 0, 0), rot=None) -> Campo:
    """Contorno desenhado sobre uma esfera e extrudado na radial: coordenadas em arco, a partir de +Z local."""
    V = [tuple(map(float, p)) for p in poligono]
    c, R = vec(centro), np.eye(3) if rot is None else np.asarray(rot, float)

    def f(P):
        Q = _local(P, c, R)
        h = np.maximum(np.hypot(Q[0], Q[1]), 1e-9)
        s = np.arctan2(h, Q[2]) * raio / h
        return _dist_poligono(Q[0] * s, Q[1] * s, V)

    return Campo(f, [-LONGE] * 3, [LONGE] * 3, _sig("contorno_esferico", V, raio, c, R))


# --- corpos por estações e tubos ------------------------------------------------------------------

@njit(cache=True, nogil=True)
def _loft(x, y, z, T, D, t0, t1, d, ang):
    """Distância aproximada (forma implícita / gradiente) a um corpo de seções superelípticas."""
    m = T.shape[1] - 1
    esc = m / (t1 - t0)
    for i in range(x.size):
        u = min(max((y[i] - t0) * esc, 0.0), float(m))
        j = min(int(u), m - 1)
        w = u - j
        rx, rz = T[0, j] + (T[0, j + 1] - T[0, j]) * w, T[1, j] + (T[1, j + 1] - T[1, j]) * w
        px, pz = x[i] - T[2, j] - (T[2, j + 1] - T[2, j]) * w, z[i] - T[3, j] - (T[3, j + 1] - T[3, j]) * w
        n = T[4, j] + (T[4, j + 1] - T[4, j]) * w
        ax, az = max(abs(px) / rx, 1e-7), max(abs(pz) / rz, 1e-7)
        if abs(n - 2.0) < 1e-3:
            g = np.sqrt(ax * ax + az * az)
            hx, hz = ax / g, az / g
        else:
            fx, fz = np.exp(n * np.log(ax)), np.exp(n * np.log(az))
            g = np.exp(np.log(fx + fz) / n)
            hx, hz = fx * g / (ax * (fx + fz)), fz * g / (az * (fx + fz))
        gx, gz = hx / rx, hz / rz
        gy = (gx * (D[2, j] if px > 0 else -D[2, j]) + gz * (D[3, j] if pz > 0 else -D[3, j])
              + hx * ax * D[0, j] / rx + hz * az * D[1, j] / rz)
        d[i] = (g - 1.0) / max(np.sqrt(gx * gx + gz * gz + gy * gy), 1e-6)
        ang[i] = np.arctan2(px, pz)


def loft(estacoes, origem=(0, 0, 0), rot=None, borda=0.004, relevo=None, alcance_relevo=0.012) -> Campo:
    """Corpo de seção superelíptica que muda ao longo do eixo Y local.

    estacoes: [(t, rx, rz[, cx, cz, n])], com t crescente; n = 2 é elipse, 4 já é quase retângulo.
    relevo(t, ang): metros somados ao raio (sanfona, dobra, costura).
    É a primitiva certa para membro e tronco: dá perfil com controle, sem cara de balão.
    """
    E = np.array([tuple(e) + (0.0, 0.0, 2.0)[len(e) - 3:] for e in estacoes], dtype=np.float64)
    t0, t1 = E[0, 0], E[-1, 0]
    ts = np.linspace(t0, t1, 768)
    tab = np.stack([PchipInterpolator(E[:, 0], E[:, i])(ts) for i in range(1, 6)])
    der = np.gradient(tab, ts, axis=1)
    o = vec(origem)
    R = np.eye(3) if rot is None else rot
    meio, metade = (t0 + t1) / 2, (t1 - t0) / 2

    def f(P):
        Q = np.ascontiguousarray(_local(P, o, R))
        d, ang = np.empty_like(Q[0]), np.empty_like(Q[0])
        _loft(Q[0], Q[1], Q[2], tab, der, t0, t1, d, ang)
        if relevo is not None:
            perto = np.abs(d) < 0.04
            if perto.any():
                d[perto] -= relevo(Q[1][perto], ang[perto]).astype(P.dtype)
        return suave_max(d, np.abs(Q[1] - meio) - metade, borda)

    sobra = alcance_relevo if relevo is not None else 0.0
    m_lo = vec((E[:, 3] - E[:, 1]).min() - sobra, t0, (E[:, 4] - E[:, 2]).min() - sobra)
    m_hi = vec((E[:, 3] + E[:, 1]).max() + sobra, t1, (E[:, 4] + E[:, 2]).max() + sobra)
    lo, hi = _caixa_girada(m_lo, m_hi, o, R)
    return Campo(f, lo, hi, _sig("loft", E, o, R, borda, relevo, alcance_relevo))


def curva(pontos, n=24) -> np.ndarray:
    """Catmull-Rom centrípeta reamostrada em `n` pontos igualmente espaçados."""
    P = np.asarray(pontos, dtype=float)
    P = np.vstack([2 * P[0] - P[1], P, 2 * P[-1] - P[-2]])
    denso = []
    for i in range(1, len(P) - 2):
        p0, p1, p2, p3 = P[i - 1:i + 3]
        k = [0.0]
        for a, b in ((p0, p1), (p1, p2), (p2, p3)):
            k.append(k[-1] + max(np.linalg.norm(b - a), 1e-9) ** 0.5)
        for t in np.linspace(k[1], k[2], 40, endpoint=False):
            a1 = (k[1] - t) / (k[1] - k[0]) * p0 + (t - k[0]) / (k[1] - k[0]) * p1
            a2 = (k[2] - t) / (k[2] - k[1]) * p1 + (t - k[1]) / (k[2] - k[1]) * p2
            a3 = (k[3] - t) / (k[3] - k[2]) * p2 + (t - k[2]) / (k[3] - k[2]) * p3
            b1 = (k[2] - t) / (k[2] - k[0]) * a1 + (t - k[0]) / (k[2] - k[0]) * a2
            b2 = (k[3] - t) / (k[3] - k[1]) * a2 + (t - k[1]) / (k[3] - k[1]) * a3
            denso.append((k[2] - t) / (k[2] - k[1]) * b1 + (t - k[1]) / (k[2] - k[1]) * b2)
    denso.append(P[-2])
    D = np.array(denso)
    s = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(D, axis=0), axis=1))])
    alvo = np.linspace(0, s[-1], n)
    return np.stack([np.interp(alvo, s, D[:, i]) for i in range(3)], axis=1)


def curva_fechada(pontos, n=40) -> list:
    """Contorno 2D liso que passa pelos pontos, reamostrado em `n` vértices."""
    P = np.asarray(pontos, dtype=float)
    k = len(P)
    volta = np.vstack([P[-2:], P, P[:3]])
    D = curva(np.column_stack([volta, np.zeros(len(volta))]), 40 * len(volta))
    a = int(np.argmin(np.linalg.norm(D[:len(D) // 2, :2] - P[0], axis=1)))
    b = len(D) // 2 + int(np.argmin(np.linalg.norm(D[len(D) // 2:, :2] - P[0], axis=1)))
    s = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(D[a:b + 1, :2], axis=0), axis=1))])
    alvo = np.linspace(0, s[-1], n, endpoint=False)
    return [tuple(q) for q in np.stack([np.interp(alvo, s, D[a:b + 1, i]) for i in range(2)], axis=1)] if k else []


def tubo(pontos, r, relevo=None, alcance_relevo=0.004) -> Campo:
    """Tubo ao longo de uma polilinha (use `curva`). `r` pode ser lista por ponto.
    relevo(s): metros somados ao raio em função do comprimento percorrido."""
    A = np.asarray(pontos, dtype=np.float64)
    raios = np.broadcast_to(np.asarray(r, dtype=float), (len(A),)).copy()
    seg = np.diff(A, axis=0)
    comp = np.linalg.norm(seg, axis=1)
    inicio = np.concatenate([[0], np.cumsum(comp)])

    def f(P):
        melhor = np.full(P.shape[1], np.inf, dtype=P.dtype)
        for i in range(len(seg)):
            Q = _local(P, A[i])
            e = seg[i].astype(P.dtype)
            h = np.clip((Q[0] * e[0] + Q[1] * e[1] + Q[2] * e[2]) / float(comp[i] ** 2), 0.0, 1.0)
            d = _norma(Q - e[:, None] * h) - (raios[i] + (raios[i + 1] - raios[i]) * h).astype(P.dtype)
            if relevo is not None:
                d = d - relevo(inicio[i] + h * comp[i]).astype(P.dtype)
            np.minimum(melhor, d, out=melhor)
        return melhor

    m = raios.max() + (alcance_relevo if relevo is not None else 0.0)
    return Campo(f, A.min(axis=0) - m, A.max(axis=0) + m, _sig("tubo", A, raios, relevo))


def fita(pontos, largura, espessura, normais, canto=0.35) -> Campo:
    """Tira chata ao longo de uma polilinha. `normais`: direção "para fora" em cada ponto."""
    A = np.asarray(pontos, dtype=np.float64)
    N = np.asarray(normais, dtype=np.float64)
    seg = np.diff(A, axis=0)
    comp = np.linalg.norm(seg, axis=1)
    r = espessura * canto

    def f(P):
        melhor = np.full(P.shape[1], np.inf, dtype=P.dtype)
        for i in range(len(seg)):
            t = seg[i] / comp[i]
            n = N[i] + N[i + 1]
            n = unitario(n - t * n.dot(t))
            Q = _local(P, (A[i] + A[i + 1]) / 2, np.stack([np.cross(t, n), t, n], axis=1))
            q = np.abs(Q) - np.array([largura / 2 - r, comp[i] / 2 + espessura * 0.2, espessura / 2 - r],
                                     dtype=P.dtype)[:, None]
            d = _norma(np.maximum(q, 0.0)) + np.minimum(np.max(q, axis=0), 0.0) - r
            np.minimum(melhor, d, out=melhor)
        return melhor

    m = largura / 2 + espessura
    return Campo(f, A.min(axis=0) - m, A.max(axis=0) + m, _sig("fita", A, largura, espessura, N, canto))


# --- operações ------------------------------------------------------------------------------------

@njit(cache=True, nogil=True)
def _dist_caixa(lo, hi, P, d):
    for i in range(P.shape[1]):
        s = 0.0
        for k in range(3):
            q = max(lo[k] - P[k, i], P[k, i] - hi[k], 0.0)
            s += q * q
        d[i] = np.sqrt(s)


def dist_caixa(lo, hi, P):
    """Distância até uma caixa alinhada (0 dentro). Limite inferior barato para a peça que ela contém."""
    d = np.empty(P.shape[1], dtype=P.dtype)
    _dist_caixa(lo, hi, np.ascontiguousarray(P), d)
    return d


def _avaliar_perto(campo, P, limite):
    """Avalia o campo só onde ele pode ficar abaixo de `limite`; no resto devolve o limite inferior."""
    d = dist_caixa(campo.lo, campo.hi, P)
    perto = d < limite
    n = int(np.count_nonzero(perto))
    if n > 0.7 * d.size:
        return campo.f(P)
    if n:
        d[perto] = campo.f(P[:, perto])
    return d


def uniao(*campos, k=0.0) -> Campo:
    """União; `k` é o raio de mistura. Peça longe do ponto não é avaliada, mas dentro da caixa dela sim:
    `placa` recorta por profundidade, então o interior também precisa ser contínuo."""
    def f(P):
        d = None
        for c in campos:
            if d is None:
                d = _avaliar_perto(c, P, max(0.02, 1.05 * k)) if len(campos) > 1 else c.f(P)
            else:
                d = suave_min(d, _avaliar_perto(c, P, np.maximum(d + k, 1e-6)), k)
        return d

    lo = np.min([c.lo for c in campos], axis=0) - k * 0.25
    hi = np.max([c.hi for c in campos], axis=0) + k * 0.25
    return Campo(f, lo, hi, _sig("uniao-2", *campos, k))


def intersecao(a, b, k=0.0) -> Campo:
    return Campo(lambda P: suave_max(a(P), b(P), k), np.maximum(a.lo, b.lo), np.minimum(a.hi, b.hi),
                 _sig("intersecao", a, b, k))


def subtracao(a, b, k=0.0) -> Campo:
    def f(P):
        d = a.f(P)
        perto = dist_caixa(b.lo, b.hi, P) <= k + 1e-6
        if perto.any():
            d = np.array(d, copy=True)
            d[perto] = suave_max(d[perto], -b.f(P[:, perto]), k)
        return d

    return Campo(f, a.lo, a.hi, _sig("subtracao", a, b, k))


def intersecao_chanfro(a, b, c) -> Campo:
    """Interseção com chanfro de recuo `c` na quina."""
    def f(P):
        x, y = a.f(P), b.f(P)
        return np.maximum(np.maximum(x, y), (x + y + c) * 0.70710678)
    return Campo(f, np.maximum(a.lo, b.lo), np.minimum(a.hi, b.hi), _sig("intersecao_chanfro", a, b, c))


def banda(mascara, dentro, fora) -> Campo:
    """Faixa em torno do contorno de uma máscara, de `dentro` para o lado de dentro a `fora` para fora."""
    m, h = (fora - dentro) / 2, (fora + dentro) / 2
    return Campo(lambda P: np.abs(mascara.f(P) - m) - h, mascara.lo - fora, mascara.hi + fora,
                 _sig("banda", mascara, dentro, fora))


def placa(corpo, mascara, altura, chanfro=0.002, fundo=0.008) -> Campo:
    """Chapa que acompanha a superfície de `corpo`: recorte da `mascara`, com topo a `altura` metros
    e borda chanfrada. É o que dá camada de equipamento de verdade sobre um corpo curvo."""
    def f(P):
        d = corpo.f(P)
        topo, lado = d - altura, mascara.f(P)
        r = np.maximum(topo, lado)
        if chanfro > 0:
            r = np.maximum(r, (topo + lado + chanfro) * 0.70710678)
        return np.maximum(r, -d - fundo)
    return Campo(f, np.maximum(corpo.lo - altura, mascara.lo), np.minimum(corpo.hi + altura, mascara.hi),
                 _sig("placa", corpo, mascara, altura, chanfro, fundo))


def assentar(campo, pontos, altura=0.0, n=24):
    """Leva uma curva até a superfície do campo. Devolve (pontos, normais) prontos para `fita`."""
    P = curva(pontos, n).T
    for _ in range(12):
        d = campo(P) - altura
        G = gradiente(campo, P, 1e-3)
        P = P - G * np.clip(d / np.maximum((G * G).sum(axis=0), 0.05), -0.02, 0.02)
    N = normal(campo, P, 4e-3)
    return P.T, N.T


def oco(campo, espessura) -> Campo:
    """Parede de `espessura` para dentro da superfície do campo."""
    m = espessura / 2
    return Campo(lambda P: np.abs(campo.f(P) + m) - m, campo.lo, campo.hi, _sig("oco", campo, espessura))


def deslocado(campo, g, alcance, *partes) -> Campo:
    """Soma g(P) metros para fora da superfície (ruído, amassado). `alcance`: maior |g|. O que muda
    o resultado de g precisa entrar em `partes`, senão o cache devolve malha velha."""
    return Campo(lambda P: campo.f(P) - g(P).astype(P.dtype), campo.lo - alcance, campo.hi + alcance,
                 _sig("deslocado", campo, g, alcance, *partes))


def radial(campo, n, eixo=(0, 1, 0), centro=(0, 0, 0)) -> Campo:
    """Repete um campo `n` vezes em torno de um eixo (desenhe a cópia que aponta para `frente`)."""
    c, R = vec(centro), base(eixo)
    passo = 2 * math.pi / n

    def f(P):
        Q = _local(P, c, R)
        ang = np.arctan2(Q[0], Q[2])
        ang = ang - np.round(ang / passo) * passo
        r = np.sqrt(Q[0] ** 2 + Q[2] ** 2)
        L = np.stack([r * np.sin(ang), Q[1], r * np.cos(ang)])
        return campo(R.astype(P.dtype) @ L + c.astype(P.dtype)[:, None])

    cantos = np.array([[(campo.lo, campo.hi)[k >> i & 1][i] for i in range(3)] for k in range(8)])
    L = (cantos - c) @ R
    raio = float(np.hypot(L[:, 0], L[:, 2]).max())
    lo, hi = _caixa_girada(vec(-raio, L[:, 1].min(), -raio), vec(raio, L[:, 1].max(), raio), c, R)
    return Campo(f, lo, hi, _sig("radial", campo, n, eixo, c))


def linear(campo, passo, n) -> Campo:
    """Repete um campo `n` vezes, deslocado de `passo` a cada cópia, a partir da original."""
    passo = vec(passo)
    fs = [campo.movido(passo * i) for i in range(n)]
    return uniao(*fs)


# --- relevos para `loft` ----------------------------------------------------------------------------

def _relevo(f, *partes):
    f.sig = _sig(f.__qualname__, *partes)
    return f


def sanfona(t0, t1, n, amp, agudo=2.6, ang=None, largura_ang=None, minimo=0.0) -> callable:
    """`n` gomos entre t0 e t1: topo redondo, vale em V. Com `ang`/`largura_ang` os gomos ficam
    fortes naquele lado e caem até `minimo` (0..1) no oposto."""
    def f(t, a):
        u = (t - t0) / (t1 - t0)
        s = u * n
        gomo = 1.0 - np.abs(2.0 * (s - np.floor(s)) - 1.0) ** agudo
        dentro = np.clip(np.minimum(u, 1.0 - u) * n * 1.4, 0.0, 1.0)
        r = (gomo - 0.55) * amp * dentro
        if ang is not None:
            r = r * (minimo + (1 - minimo) * np.clip(0.5 + np.cos(a - ang) / (2 * largura_ang), 0, 1))
        return r
    return _relevo(f, "sanfona", t0, t1, n, amp, agudo, ang, largura_ang, minimo)


def gomos(s0, s1, n, amp, agudo=2.6) -> callable:
    """Sanfona para `tubo`: função só do comprimento percorrido."""
    g = sanfona(s0, s1, n, amp, agudo)
    return _relevo(lambda s: g(s, None), "gomos", s0, s1, n, amp, agudo)


def dobras(lista) -> callable:
    """Pregas de tecido. Cada uma: (t, ang, inclinacao, largura_t, largura_ang, altura).
    O perfil é assimétrico (sobe suave, cai abrupto), que é o que separa pano de massa."""
    lista = [tuple(map(float, x)) for x in lista]

    def f(t, a):
        r = np.zeros_like(t)
        for t0, a0, inc, lt, la, h in lista:
            da = np.mod(a - a0 + math.pi, 2 * math.pi) - math.pi
            s = (t - t0 - inc * da) / lt
            perfil = np.where(s < 0, np.exp(-s * s), np.exp(-(s * 2.1) ** 2))
            r = r + h * perfil * np.exp(-(da / la) ** 2)
        return r
    return _relevo(f, "dobras", lista)


def dobras_sorteadas(t0, t1, n, altura, semente, largura=0.016, inclinacao=0.03, ang=None, abertura=math.pi):
    """Sorteio reprodutível de pregas, espalhadas sem se empilhar."""
    g = np.random.default_rng(semente)
    lista = []
    for i in range(n):
        t = t0 + (t1 - t0) * (i + g.uniform(0.2, 0.8)) / n
        a = (g.uniform(-math.pi, math.pi) if ang is None else ang + g.uniform(-1, 1) * abertura)
        lista.append((t, a, g.uniform(-1, 1) * inclinacao, largura * g.uniform(0.7, 1.3),
                      g.uniform(0.7, 1.5), altura * g.uniform(0.6, 1.15)))
    return dobras(lista)


def soma_relevos(*fs) -> callable:
    def f(t, a):
        r = fs[0](t, a)
        for g in fs[1:]:
            r = r + g(t, a)
        return r
    return _relevo(f, "soma", *fs)


# --- ruído ------------------------------------------------------------------------------------------

_PERM = np.random.default_rng(20471).permutation(256).astype(np.int64)
_PERM = np.concatenate([_PERM, _PERM])
_GRAD = np.array([[1, 1, 0], [-1, 1, 0], [1, -1, 0], [-1, -1, 0], [1, 0, 1], [-1, 0, 1],
                  [1, 0, -1], [-1, 0, -1], [0, 1, 1], [0, -1, 1], [0, 1, -1], [0, -1, -1]], dtype=np.float32)


def ruido(P, freq=1.0, semente=0):
    """Ruído de gradiente 3D, aproximadamente em [-1, 1]. `freq` pode ser vetor (anisotropia)."""
    f = np.broadcast_to(np.asarray(freq, dtype=P.dtype), (3,))
    Q = P * f[:, None] + np.asarray([17.13, 5.71, 31.39], dtype=P.dtype)[:, None] * (semente + 1)
    I = np.floor(Q)
    u = Q - I
    I = I.astype(np.int64) & 255
    w = u * u * u * (u * (u * 6 - 15) + 10)
    total = 0.0
    for cx in (0, 1):
        for cy in (0, 1):
            for cz in (0, 1):
                h = _PERM[_PERM[_PERM[(I[0] + cx) & 255] + ((I[1] + cy) & 255)] + ((I[2] + cz) & 255)] % 12
                g = _GRAD[h]
                s = g[:, 0] * (u[0] - cx) + g[:, 1] * (u[1] - cy) + g[:, 2] * (u[2] - cz)
                p = ((w[0] if cx else 1 - w[0]) * (w[1] if cy else 1 - w[1]) * (w[2] if cz else 1 - w[2]))
                total = total + s * p
    return total


def fbm(P, freq=1.0, oitavas=3, semente=0, ganho=0.5):
    """Soma de oitavas de `ruido`."""
    r, amp, f = 0.0, 1.0, np.asarray(freq, dtype=P.dtype)
    for i in range(oitavas):
        r = r + amp * ruido(P, f, semente + i)
        amp *= ganho
        f = f * 2.03
    return r


def gradiente(campo, P, eps=4e-4):
    """Gradiente por diferenças centrais, (3, N)."""
    G = np.empty_like(P)
    for i in range(3):
        Q = P.copy()
        Q[i] += eps
        a = campo(Q)
        Q[i] -= 2 * eps
        G[i] = (a - campo(Q)) / (2 * eps)
    return G


def normal(campo, P, eps=4e-4):
    G = gradiente(campo, P, eps)
    return G / np.maximum(_norma(G), 1e-9)


def projetar(campo, P, passos=3, limite=0.004, eps=4e-4):
    """Leva pontos até a superfície andando pelo gradiente (Newton)."""
    Q = P.copy()
    for _ in range(passos):
        d = campo(Q)
        G = gradiente(campo, Q, eps)
        g2 = np.maximum(np.sum(G * G, axis=0), 0.05)
        passo = np.clip(d / g2, -limite, limite)
        Q = Q - G * passo
    return Q
