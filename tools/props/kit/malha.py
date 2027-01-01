"""Construtor de peças de superfície dura: caixa, torno, extrusão, tubo e chapa curva, todos com chanfro.

O chanfro é uma fita estreita entre faces que guardam a normal inteira: a luz corre redonda na aresta e a face
continua plana, com um segmento só. O mesmo roteiro gera os dois níveis de detalhe: no `lod1` as primitivas
usam menos lados, perdem o chanfro, e o que for menor que `corte` nem é criado.
"""

from __future__ import annotations

import math
from contextlib import contextmanager
from typing import NamedTuple

import numpy as np

from forja.sdf import unitario


class Material(NamedTuple):
    id: int                 # o de assets/shaders/character_material.glsl; 9 (janela) e 10 (vidraça) são só de prop.fs
    cor: tuple              # sRGB, 0..255
    sujo: float = 0.0       # desgaste a mais


TECIDO, PLASTICO, METAL, VIDRO, BORRACHA, EMISSIVO, QUITINA, CARNE, OSSO_, JANELA_, VIDRACA_ = range(11)

BRANCO = Material(PLASTICO, (222, 218, 208))
BRANCO_USADO = Material(PLASTICO, (204, 198, 186), 0.08)
CINZA = Material(PLASTICO, (150, 149, 146))
GRAFITE = Material(PLASTICO, (62, 64, 68))
ESCURO = Material(PLASTICO, (34, 35, 38))
LARANJA = Material(PLASTICO, (184, 82, 38))
AMARELO = Material(PLASTICO, (204, 146, 50))
VERDE = Material(PLASTICO, (70, 128, 92))
AZUL = Material(PLASTICO, (40, 84, 142))
ACO = Material(METAL, (176, 177, 178))
TITANIO = Material(METAL, (124, 118, 112))
FERRO = Material(METAL, (78, 77, 78))
COBRE = Material(METAL, (190, 116, 74))
OURO = Material(METAL, (206, 158, 74))      # manta térmica
FULIGEM = Material(METAL, (46, 40, 37), 0.05)
BORRACHA_PRETA = Material(BORRACHA, (30, 30, 32))
LONA = Material(TECIDO, (70, 72, 76))
PANO = Material(TECIDO, (192, 187, 176))
VISOR = Material(VIDRO, (52, 58, 66))
VISOR_OURO = Material(VIDRO, (170, 112, 44))
CELULA = Material(VIDRO, (26, 40, 92))
JANELA = Material(JANELA_, (255, 206, 142))
VIDRACA = Material(VIDRACA_, (196, 214, 210))    # transparente: só em modelo `_glass`
TERRA = Material(BORRACHA, (92, 58, 40), 0.2)
FOLHA = Material(TECIDO, (62, 124, 48))
FOLHA_CLARA = Material(TECIDO, (112, 160, 66))
CIANO = Material(EMISSIVO, (120, 225, 245))
AMBAR = Material(EMISSIVO, (255, 170, 60))
LUZ_QUENTE = Material(EMISSIVO, (255, 236, 204))
LUZ_FRIA = Material(EMISSIVO, (214, 236, 255))
LUZ_VERDE = Material(EMISSIVO, (90, 240, 130))
LUZ_VERMELHA = Material(EMISSIVO, (255, 60, 42))
MAGENTA = Material(EMISSIVO, (255, 96, 214))
VIOLETA = Material(EMISSIVO, (186, 120, 255))
PEDRA = Material(QUITINA, (52, 45, 43))
PEDRA_CLARA = Material(QUITINA, (84, 72, 64))
OSSO = Material(OSSO_, (178, 152, 112))


def girar(eixo, graus):
    """Matriz de rotação pela regra da mão direita; `eixo` é 'x', 'y', 'z' ou um vetor."""
    e = {"x": (1, 0, 0), "y": (0, 1, 0), "z": (0, 0, 1)}.get(eixo, eixo) if isinstance(eixo, str) else eixo
    x, y, z = unitario(e)
    a = math.radians(graus)
    c, s, t = math.cos(a), math.sin(a), 1 - math.cos(a)
    return np.array([[t * x * x + c, t * x * y - s * z, t * x * z + s * y],
                     [t * x * y + s * z, t * y * y + c, t * y * z - s * x],
                     [t * x * z - s * y, t * y * z + s * x, t * z * z + c]])


def orientar(eixo_y, frente=(0.0, 0.0, 1.0)):
    """Base cujas colunas são X, Y, Z locais: Y segue `eixo_y`, Z fica perto de `frente`."""
    y = unitario(np.asarray(eixo_y, float))
    f = np.asarray(frente, float)
    z = f - y * f.dot(y)
    if np.linalg.norm(z) < 1e-5:
        z = np.cross([1.0, 0.0, 0.0], y)
        if np.linalg.norm(z) < 1e-5:
            z = np.array([0.0, 0.0, 1.0])
    z = unitario(z)
    return np.stack([np.cross(y, z), y, z], axis=1)


_EIXOS = {"y": np.eye(3), "z": orientar((0, 0, 1), (0, 1, 0)), "x": orientar((1, 0, 0), (0, 0, 1))}


class Peca:
    """Uma malha em construção num nível de detalhe."""

    def __init__(self, nivel=0, corte=0.0, fino=0.0):
        self.nivel, self.corte, self.fino = nivel, corte, fino
        self.partes = ["body"]
        self.pivos = {"body": np.zeros(3)}
        self.pais = {"body": None}
        self.encaixes = []
        self._osso = 0
        self._R, self._t = np.eye(3), np.zeros(3)
        self._P, self._N, self._F, self._cor, self._mat, self._sujo, self._J = ([] for _ in range(7))
        self._n = 0

    # --- onde ---------------------------------------------------------------------------------------
    @contextmanager
    def em(self, pos=(0, 0, 0), giro=None, espelho=False):
        """Tudo que for criado aqui dentro sai deslocado, girado e, se `espelho`, refletido em X. `giro`: (eixo,
        graus), uma matriz, ou uma lista deles, aplicada da esquerda para a direita."""
        antes = self._R, self._t
        R = np.eye(3)
        for g in giro if isinstance(giro, list) else [] if giro is None else [giro]:
            R = R @ (girar(*g) if isinstance(g, tuple) else g)
        if espelho:
            R = R @ np.diag([-1.0, 1.0, 1.0])
        self._t = self._R @ np.asarray(pos, float) + self._t
        self._R = self._R @ R
        yield self
        self._R, self._t = antes

    def espelhados(self):
        """`for lado in k.espelhados():` repete o bloco à esquerda (+X) e refletido à direita."""
        for lado in (1, -1):
            with self.em(espelho=lado < 0):
                yield lado

    def em_volta(self, n, inicio=0.0, raio=0.0):
        """Repete o bloco n vezes em volta de Y; dentro dele, +Z aponta para fora."""
        for i in range(n):
            a = inicio + 360.0 * i / n
            with self.em(giro=("y", a)), self.em((0, 0, raio)):
                yield i

    @contextmanager
    def parte(self, nome, pivo=(0, 0, 0), pai="body"):
        """Peça móvel: vira um osso rígido com origem em `pivo` (no espaço atual)."""
        if nome not in self.partes:
            self.partes.append(nome)
            self.pivos[nome] = self._R @ np.asarray(pivo, float) + self._t
            self.pais[nome] = pai
        antes, self._osso = self._osso, self.partes.index(nome)
        yield self
        self._osso = antes

    def encaixe(self, nome, pos, frente=(0, 0, 1), cima=(0, 1, 0), parte=None, **extras):
        self.encaixes.append((nome, parte or self.partes[self._osso], self._R @ np.asarray(pos, float) + self._t,
                              self._R @ np.asarray(frente, float), self._R @ np.asarray(cima, float), extras))

    # --- o quê --------------------------------------------------------------------------------------
    def seg(self, n, minimo=6):
        """Lados de um círculo neste nível."""
        return n if self.nivel == 0 else max(minimo, int(round(n * 0.5)))

    def chanfro(self, c):
        """O que é menor que `fino` não aparece à distância em que a peça é vista: não gasta triângulo."""
        return 0.0 if self.nivel or c < self.fino else c

    def pequeno(self, tamanho):
        return self.nivel > 0 and tamanho < self.corte

    def add(self, P, N, F, mat: Material, sujo=0.0):
        P, N, F = np.asarray(P, float), np.asarray(N, float), np.asarray(F, int).reshape(-1, 3)
        a, b, c = P[F[:, 0]], P[F[:, 1]], P[F[:, 2]]
        g = np.cross(b - a, c - a)
        F = F[np.linalg.norm(g, axis=1) > 1e-10]
        if len(F) == 0:
            return
        # O sentido do triângulo sai da normal: assim nenhuma primitiva precisa cuidar disso.
        a, b, c = P[F[:, 0]], P[F[:, 1]], P[F[:, 2]]
        vira = np.einsum("ij,ij->i", np.cross(b - a, c - a), N[F].sum(axis=1)) < 0
        F = np.where(vira[:, None], F[:, ::-1], F)
        if np.linalg.det(self._R) < 0:
            F = F[:, ::-1]
        N = N / np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-12)
        self._P.append(P @ self._R.T + self._t)
        self._N.append(N @ self._R.T)
        self._F.append(F + self._n)
        n = len(P)
        self._cor.append(np.tile(np.asarray(mat.cor, float), (n, 1)))
        self._mat.append(np.full(n, mat.id))
        self._sujo.append(np.full(n, mat.sujo + sujo))
        self._J.append(np.full(n, self._osso))
        self._n += n

    # --- primitivas ---------------------------------------------------------------------------------
    def caixa(self, tam, pos=(0, 0, 0), mat=BRANCO, ch=None, giro=None, afina=None, sujo=0.0):
        """Caixa chanfrada. `afina=(fx, fz)` encolhe o topo (tronco de pirâmide)."""
        h = np.asarray(tam, float) / 2
        if self.pequeno(2 * h.max()):
            return
        c = min(0.16 * h.min() * 2, 0.02 + 0.012 * h.max()) if ch is None else min(ch, 0.45 * h.min() * 2)
        c = self.chanfro(c)
        P, N = [], []
        indice = {}
        for sx in (-1, 1):
            for sy in (-1, 1):
                for sz in (-1, 1):
                    for e in range(3):
                        s = np.array([sx, sy, sz], float)
                        p = s * (h - np.where(np.arange(3) == e, 0.0, c))
                        n = np.zeros(3)
                        n[e] = s[e]
                        indice[(sx, sy, sz, e)] = len(P)
                        P.append(p)
                        N.append(n)
        F = []

        def quad(eixos, *cantos):
            """`cantos`: sinais em (e, u, w); `eixos`: de que face sai cada vértice."""
            i = []
            for eixo, sinais in zip(eixos, cantos):
                k = [0, 0, 0]
                k[e], k[u], k[w] = sinais
                i.append(indice[(*k, eixo)])
            F.extend([(i[0], i[1], i[2]), (i[0], i[2], i[3])])

        for e in range(3):
            u, w = (e + 1) % 3, (e + 2) % 3
            for s in (-1, 1):
                quad((e, e, e, e), (s, -1, -1), (s, 1, -1), (s, 1, 1), (s, -1, 1))
                for t in (-1, 1) if c > 0 else ():
                    quad((e, e, u, u), (s, t, -1), (s, t, 1), (s, t, 1), (s, t, -1))
        if c > 0:
            for sx in (-1, 1):
                for sy in (-1, 1):
                    for sz in (-1, 1):
                        F.append(tuple(indice[(sx, sy, sz, e)] for e in range(3)))
        P, N = np.array(P), np.array(N)
        if afina is not None:
            t = (P[:, 1] + h[1]) / (2 * h[1])
            fx, fz = afina
            P[:, 0] *= 1 + (fx - 1) * t
            P[:, 2] *= 1 + (fz - 1) * t
            N[:, 1] += np.abs(N[:, 0]) * h[0] * (1 - fx) / (2 * h[1]) + np.abs(N[:, 2]) * h[2] * (1 - fz) / (2 * h[1])
        with self.em(pos, giro):
            self.add(P, N, F, mat, sujo)

    def torno(self, perfil, pos=(0, 0, 0), eixo="y", lados=20, mat=BRANCO, ch=0.01, de=0.0, ate=360.0, giro=None,
              liso=32.0, sujo=0.0):
        """Sólido de revolução. `perfil`: pontos (raio, altura) com o material à esquerda de quem caminha por
        ele de baixo para cima pelo lado de fora. `eixo`: 'x', 'y', 'z' ou um vetor."""
        perfil = [(float(r), float(y)) for r, y in perfil]
        maior = max(2 * max(r for r, _ in perfil), max(y for _, y in perfil) - min(y for _, y in perfil))
        if self.pequeno(maior):
            return
        if perfil[0][0] < 1e-9 and perfil[-1][0] < 1e-9 or perfil[0] == perfil[-1]:
            if sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(perfil, perfil[1:] + perfil[:1])) < 0:
                perfil = perfil[::-1]
        aneis = _aneis_do_perfil(perfil, self.chanfro(ch), liso)
        n = self.seg(lados)
        inteiro = abs(ate - de) >= 360.0
        if not inteiro:
            n = max(2, int(math.ceil(n * abs(ate - de) / 360.0)))
        a = np.radians(np.linspace(de, ate, n + 1))
        S, C = np.sin(a), np.cos(a)
        P, N, F = [], [], []
        for r, y, nr, ny in aneis:
            P.append(np.stack([S * r, np.full(n + 1, y), C * r], 1))
            N.append(np.stack([S * nr, np.full(n + 1, ny), C * nr], 1))
        m = n + 1
        for i in range(len(aneis) - 1):
            if aneis[i][:2] == aneis[i + 1][:2]:
                continue
            j = np.arange(n)
            p, q = i * m, (i + 1) * m
            F.append(np.stack([p + j, p + j + 1, q + j + 1], 1))
            F.append(np.stack([p + j, q + j + 1, q + j], 1))
        R = _EIXOS[eixo] if isinstance(eixo, str) else orientar(eixo)
        with self.em(pos, giro), self.em(giro=R):
            self.add(np.concatenate(P), np.concatenate(N), np.concatenate(F), mat, sujo)

    def cilindro(self, raio, y0, y1, pos=(0, 0, 0), eixo="y", lados=20, mat=BRANCO, ch=None, r1=None, giro=None, sujo=0.0):
        """Cilindro ou cone fechado, de y0 a y1 ao longo do eixo."""
        r1 = raio if r1 is None else r1
        c = min(0.18 * min(raio, abs(y1 - y0)), 0.03) if ch is None else ch
        self.torno([(0, y0), (raio, y0), (r1, y1), (0, y1)], pos, eixo, lados, mat, c, giro=giro, sujo=sujo)

    def anel(self, raio, grossura, pos=(0, 0, 0), eixo="y", lados=24, mat=ACO, gomos=8, giro=None):
        """Toro."""
        g = 5 if self.nivel else gomos
        t = np.linspace(-math.pi, math.pi, g + 1)
        self.torno([(raio + grossura * math.cos(a), grossura * math.sin(a)) for a in t], pos, eixo, lados, mat, 0.0,
                   giro=giro, liso=181.0)

    def esfera(self, raio, pos=(0, 0, 0), mat=BRANCO, lados=16, achata=1.0):
        g = self.seg(max(6, lados // 2), 4)
        t = np.linspace(-math.pi / 2, math.pi / 2, g + 1)
        self.torno([(raio * math.cos(a), raio * achata * math.sin(a)) for a in t], pos, "y", lados, mat, 0.0, liso=181.0)

    def placa(self, contorno, z, mat, pos=(0, 0, 0), giro=None, sujo=0.0):
        """Só a face da frente de um contorno (x, y): vidro, adesivo, faixa pintada."""
        C = np.asarray(contorno, float)
        if (C[:, 0] * np.roll(C[:, 1], -1) - np.roll(C[:, 0], -1) * C[:, 1]).sum() < 0:
            C = C[::-1]
        if self.pequeno(max(np.ptp(C[:, 0]), np.ptp(C[:, 1]))):
            return
        with self.em(pos, giro):
            self.add(np.column_stack([C, np.full(len(C), z)]), np.tile([0, 0, 1.0], (len(C), 1)), _triangular(C), mat, sujo)

    def extrusao(self, contorno, z0, z1, mat=BRANCO, pos=(0, 0, 0), giro=None, ch=None, sujo=0.0, fundo=True):
        """Contorno (x, y) fechado, levado de z0 a z1, com chanfro em todas as arestas. Sem `fundo`, a face de z0
        (encostada em outra peça) não é criada."""
        C = np.asarray(contorno, float)
        x, y = C[:, 0], C[:, 1]
        if (x * np.roll(y, -1) - np.roll(x, -1) * y).sum() < 0:
            C = C[::-1]
        esp = abs(z1 - z0)
        tam = max(np.ptp(C[:, 0]), np.ptp(C[:, 1]), esp)
        if self.pequeno(tam):
            return
        c = self.chanfro(min(0.22 * esp, 0.012) if ch is None else min(ch, 0.45 * esp))
        n = len(C)
        d = np.roll(C, -1, axis=0) - C
        comp = np.linalg.norm(d, axis=1)
        d /= comp[:, None]
        fora = np.stack([d[:, 1], -d[:, 0]], 1)
        # Cada canto vira dois pontos (fim de um lado, começo do outro), salvo se for curva suave.
        aro, nor = [], []
        for i in range(n):
            a, b = i - 1, i
            giro_ = math.degrees(math.acos(np.clip(d[a] @ d[b], -1, 1)))
            if giro_ < 30:
                m = unitario2(fora[a] + fora[b])
                aro.append(C[i]); nor.append(m)
                aro.append(C[i]); nor.append(m)
            else:
                k = min(c, 0.35 * comp[a], 0.35 * comp[b])
                aro.append(C[i] - d[a] * k); nor.append(fora[a])
                aro.append(C[i] + d[b] * k); nor.append(fora[b])
        aro, nor = np.array(aro), np.array(nor)
        dentro = aro - nor * c
        m = len(aro)
        zs = sorted((z0, z1))
        P, N, F = [], [], []
        base = 0
        for z, nz in ((zs[0], -1.0), (zs[1], 1.0)):         # tampa e o chanfro dela
            P += [np.column_stack([dentro, np.full(m, z)])]
            N += [np.tile([0, 0, nz], (m, 1))]
            tapa = fundo or nz > 0
            if tapa:
                F += [np.asarray(_triangular(dentro)) + base]
            P += [np.column_stack([aro, np.full(m, z - nz * c)])]
            N += [np.column_stack([nor, np.zeros(m)])]
            i, j = np.arange(m), (np.arange(m) + 1) % m
            if c > 0 and tapa:
                F += [np.stack([base + i, base + j, base + m + j], 1), np.stack([base + i, base + m + j, base + m + i], 1)]
            base += 2 * m
        i, j = np.arange(m), (np.arange(m) + 1) % m
        a, b = m, 3 * m
        F += [np.stack([a + i, a + j, b + j], 1), np.stack([a + i, b + j, b + i], 1)]
        with self.em(pos, giro):
            self.add(np.concatenate(P), np.concatenate(N), np.concatenate(F), mat, sujo)

    def moldura(self, fora, dentro, z0, z1, mat=GRAFITE, pos=(0, 0, 0), giro=None, ch=None, fundo=False):
        """Aro entre dois contornos com o mesmo número de pontos (batente, caixilho). `fundo`: também a face de z0."""
        A, B = np.asarray(fora, float), np.asarray(dentro, float)
        if self.pequeno(max(np.ptp(A[:, 0]), np.ptp(A[:, 1]))):
            return
        c = self.chanfro(min(0.2 * abs(z1 - z0), 0.015) if ch is None else ch)
        n = len(A)
        P, N, F = [], [], []

        def vertices(C, sinal):
            d = np.roll(C, -1, axis=0) - C
            d /= np.linalg.norm(d, axis=1)[:, None]
            f = np.stack([d[:, 1], -d[:, 0]], 1) * sinal
            m = f + np.roll(f, 1, axis=0)
            return f, m / np.linalg.norm(m, axis=1)[:, None]

        if ((A[:, 0] * np.roll(A[:, 1], -1) - np.roll(A[:, 0], -1) * A[:, 1]).sum()) < 0:
            A, B = A[::-1], B[::-1]
        zs = sorted((z0, z1))
        base = 0
        for C, sinal in ((A, 1.0), (B, -1.0)):              # paredes, com o chanfro de cada tampa
            f, m = vertices(C, sinal)
            for i in range(n):
                j = (i + 1) % n
                suave = f[i] @ m[i] > 0.93
                ni, nj = (m[i], m[j]) if suave else (f[i], f[i])
                for p, z, k, nz in ((C[i], zs[0], ni, 0), (C[j], zs[0], nj, 0), (C[j], zs[1], nj, 0), (C[i], zs[1], ni, 0)):
                    P.append((*p, z + (c if z == zs[0] else -c) * (sinal > 0 or fundo)))
                    N.append((*k, nz))
                F += [(base, base + 1, base + 2), (base, base + 2, base + 3)]
                canto = base
                base += 4
                if c > 0:
                    for z, nz, q in ((zs[0], -1.0, (0, 1)), (zs[1], 1.0, (3, 2))):
                        if (nz < 0 and not fundo) or sinal < 0 and not fundo:
                            continue
                        P += [(*(C[i] - m[i] * c), z), (*(C[j] - m[j] * c), z)]
                        N += [(0, 0, nz), (0, 0, nz)]
                        o = canto
                        F += [(o + q[0], o + q[1], base + 1), (o + q[0], base + 1, base)]
                        base += 2
        for z, nz in ((zs[0], -1.0), (zs[1], 1.0)):         # tampas em anel
            if nz < 0 and not fundo:
                continue
            _, ma = vertices(A, 1.0)
            _, mb = vertices(B, -1.0)
            P += [(*p, z) for p in A - ma * c] + [(*p, z) for p in (B - mb * c if fundo else B)]
            N += [(0, 0, nz)] * (2 * n)
            for i in range(n):
                j = (i + 1) % n
                F += [(base + i, base + j, base + n + j), (base + i, base + n + j, base + n + i)]
            base += 2 * n
        with self.em(pos, giro):
            self.add(P, N, F, mat)

    def tubo(self, pontos, raio, mat=BORRACHA_PRETA, lados=8, curva=None, fechado=False, tampas=True, r1=None, perfil=None,
             passo=None, frente=None, aberto=False):
        """Tubo que segue `pontos`, com os cantos arredondados em `curva` metros. `perfil`: seção (x, y) própria;
        `aberto`: sem a face de baixo dela, a que encosta em outra peça."""
        pts = np.asarray(pontos, float)
        pts = pts[np.concatenate([[True], np.linalg.norm(np.diff(pts, axis=0), axis=1) > 1e-6])]
        if self.pequeno(max(np.ptp(pts, axis=0).max(), 2 * raio)) or (self.nivel and raio * 2 < self.corte * 0.12):
            return
        C = _curvar(pts, 2.5 * raio if curva is None else curva, fechado, 2 if self.nivel else (passo or 4))
        n = len(C)
        T = np.gradient(C, axis=0) if not fechado else np.roll(C, -1, axis=0) - np.roll(C, 1, axis=0)
        T /= np.linalg.norm(T, axis=1)[:, None]
        u = np.asarray(frente, float) if frente is not None else np.array([0.0, 1.0, 0.0])
        if abs(u @ T[0]) > 0.9:
            u = np.array([1.0, 0.0, 0.0]) if frente is None else np.array([0.0, 0.0, 1.0])
        U = np.empty_like(C)
        for i in range(n):                                  # transporte paralelo: a seção não torce
            u = u - T[i] * (u @ T[i])
            u /= np.linalg.norm(u)
            U[i] = u
        V = np.cross(T, U)
        if perfil is None:
            k = self.seg(lados, 4)
            a = np.linspace(0, 2 * math.pi, k + 1)
            sec, nsec = np.stack([np.cos(a), np.sin(a)], 1), np.stack([np.cos(a), np.sin(a)], 1)
            pares = [(i, i + 1) for i in range(k)]
        else:
            sec, nsec, pares = _secao(np.asarray(perfil, float))
            if aberto:
                fundo = sec[:, 0].min()
                pares = [(i, j) for i, j in pares if max(sec[i][0], sec[j][0]) > fundo + 1e-6 and nsec[i][0] + nsec[j][0] > -0.5]
        r = np.linspace(1.0, 1.0 if r1 is None else r1 / raio, n)[:, None, None]
        esc = raio if perfil is None else 1.0
        P = C[:, None] + (U[:, None] * sec[None, :, :1] + V[:, None] * sec[None, :, 1:]) * esc * r
        Nn = U[:, None] * nsec[None, :, :1] + V[:, None] * nsec[None, :, 1:]
        m = len(sec)
        F = []
        for i in range(n if fechado else n - 1):
            p, q = i * m, ((i + 1) % n) * m
            for a, b in pares:
                F += [(p + a, p + b, q + b), (p + a, q + b, q + a)]
        P, Nn = P.reshape(-1, 3), Nn.reshape(-1, 3)
        if tampas and not fechado:
            for i, s in ((0, -1.0), (n - 1, 1.0)):
                b = len(P)
                P = np.vstack([P, P[i * m:(i + 1) * m], C[i]])
                Nn = np.vstack([Nn, np.tile(T[i] * s, (m + 1, 1))])
                F += [(b + x, b + y, b + m) for x, y in pares]
        self.add(P, Nn, F, mat)

    def chapa(self, S, u, v, esp, mat=BRANCO, nu=4, nv=2, ch=None, fundo=False, folga=0.0, sujo=0.0, enterra=0.02):
        """Chapa de espessura `esp` assente na superfície S(u, v) -> (P, N), com a borda chanfrada.

        `folga` recua as quatro bordas (m): é ela que abre a junta entre chapas vizinhas. Com `fundo`, a chapa
        também tem face de dentro."""
        nu, nv = (max(1, (nu + 1) // 2), max(1, (nv + 1) // 2)) if self.nivel else (nu, nv)
        um, vm = (u[0] + u[1]) / 2, (v[0] + v[1]) / 2
        lu = _comprimento(S, np.linspace(u[0], u[1], 9), np.full(9, vm))
        lv = _comprimento(S, np.full(9, um), np.linspace(v[0], v[1], 9))
        if self.pequeno(max(lu, lv)) or lu < 1e-4 or lv < 1e-4:
            return
        c = 0.0 if self.nivel else (min(0.6 * esp, 0.02) if ch is None else ch)
        folga = 0.0 if self.nivel else folga
        su, sv = (u[1] - u[0]) / lu, (v[1] - v[0]) / lv

        def grade(recuo):
            U = np.linspace(u[0] + su * recuo, u[1] - su * recuo, nu + 1)
            V = np.linspace(v[0] + sv * recuo, v[1] - sv * recuo, nv + 1)
            G, H = np.meshgrid(U, V, indexing="ij")
            P, N = S(G.ravel(), H.ravel())
            return P, N

        I = np.arange((nu + 1) * (nv + 1)).reshape(nu + 1, nv + 1)
        P0, N0 = grade(folga + c)
        a, b, d, e = I[:-1, :-1].ravel(), I[1:, :-1].ravel(), I[1:, 1:].ravel(), I[:-1, 1:].ravel()
        faces_m = np.concatenate([np.stack([a, b, d], 1), np.stack([a, d, e], 1)])
        self.add(P0 + N0 * esp, N0, faces_m, mat, sujo)
        if fundo:
            self.add(P0, -N0, faces_m, mat, sujo)
        # Borda: um lado por vez, para a quina entre lados continuar viva.
        Pb, Nb = grade(folga)
        lados = [I[:, 0], I[-1, :], I[::-1, -1], I[0, ::-1]]
        centro = P0.mean(axis=0)
        P, N, F = [], [], []
        k = 0
        for L in lados:
            q = len(L)
            t = np.gradient(Pb[L], axis=0) if q > 1 else np.zeros((1, 3))
            fora = np.cross(t, Nb[L])
            fora /= np.maximum(np.linalg.norm(fora, axis=1)[:, None], 1e-9)
            if ((Pb[L] - centro) * fora).sum() < 0:
                fora = -fora
            # Uma fita só, da aresta de cima ao pé: a normal corre de uma face à outra e faz o chanfro.
            P += [P0[L] + N0[L] * esp, Pb[L] - Nb[L] * (0.0 if fundo else enterra)]
            N += [N0[L] * 0.8 + fora * 0.6, fora]
            j = np.arange(q - 1)
            F += [np.stack([k + j, k + j + 1, k + q + j + 1], 1), np.stack([k + j, k + q + j + 1, k + q + j], 1)]
            k += 2 * q
        self.add(np.concatenate(P), np.concatenate(N), np.concatenate(F), mat, sujo)

    def superficie(self, S, u, v, mat, nu=8, nv=4, sujo=0.0):
        """Superfície lisa, sem espessura: o casco por baixo das chapas."""
        nu, nv = (max(3, (nu + 1) // 2), max(1, (nv + 1) // 2)) if self.nivel else (nu, nv)
        G, H = np.meshgrid(np.linspace(*u, nu + 1), np.linspace(*v, nv + 1), indexing="ij")
        P, N = S(G.ravel(), H.ravel())
        I = np.arange((nu + 1) * (nv + 1)).reshape(nu + 1, nv + 1)
        a, b, d, e = I[:-1, :-1].ravel(), I[1:, :-1].ravel(), I[1:, 1:].ravel(), I[:-1, 1:].ravel()
        self.add(P, N, np.concatenate([np.stack([a, b, d], 1), np.stack([a, d, e], 1)]), mat, sujo)

    # --- resultado ----------------------------------------------------------------------------------
    def juntar(self):
        return [np.concatenate(x) for x in (self._P, self._N, self._F, self._cor, self._mat, self._sujo, self._J)]


def unitario2(v):
    return v / max(np.linalg.norm(v), 1e-12)


def _aneis_do_perfil(perfil, ch, liso):
    """(raio, altura, normal radial, normal vertical) de cada anel: canto vivo vira dois, com o chanfro entre eles."""
    P = np.asarray(perfil, float)
    d = P[1:] - P[:-1]
    comp = np.linalg.norm(d, axis=1)
    ok = comp > 1e-9
    P = np.vstack([P[:1], P[1:][ok]])
    d, comp = d[ok] / comp[ok][:, None], comp[ok]
    nor = np.stack([d[:, 1], -d[:, 0]], 1)
    aneis = [(*P[0], *nor[0])]
    for i in range(1, len(P) - 1):
        a, b = i - 1, i
        ang = math.degrees(math.acos(np.clip(d[a] @ d[b], -1, 1)))
        if ang < liso:
            aneis.append((*P[i], *unitario2(nor[a] + nor[b])))
            continue
        k = min(ch, 0.35 * comp[a], 0.35 * comp[b])
        aneis.append((*(P[i] - d[a] * k), *nor[a]))
        aneis.append((*(P[i] + d[b] * k), *nor[b]))
    aneis.append((*P[-1], *nor[-1]))
    return [tuple(float(x) for x in a) for a in aneis]


def _secao(C):
    """Seção poligonal com quina viva: dois vértices por canto."""
    if (C[:, 0] * np.roll(C[:, 1], -1) - np.roll(C[:, 0], -1) * C[:, 1]).sum() < 0:
        C = C[::-1]
    d = np.roll(C, -1, axis=0) - C
    comp = np.linalg.norm(d, axis=1)
    d /= comp[:, None]
    f = np.stack([d[:, 1], -d[:, 0]], 1)
    n = len(C)
    k = 0.14 * comp.min()
    p, nr = [], []
    for i in range(n):
        p += [C[i] + d[i] * k, C[(i + 1) % n] - d[i] * k]
        nr += [f[i], f[i]]
    m = 2 * n
    return np.array(p), np.array(nr), [(i, (i + 1) % m) for i in range(m)]


def _curvar(P, raio, fechado, n):
    """Troca cada canto da linha por um arco."""
    if raio <= 0 or (len(P) < 3):
        return P
    saida = []
    k = len(P)
    for i in range(k):
        if not fechado and i in (0, k - 1):
            saida.append(P[i][None])
            continue
        a, b, c = P[i - 1], P[i], P[(i + 1) % k]
        u, w = a - b, c - b
        lu, lw = np.linalg.norm(u), np.linalg.norm(w)
        r = min(raio, 0.49 * lu, 0.49 * lw)
        if r < 1e-6 or abs((u @ w) / (lu * lw)) > 0.9995:
            saida.append(b[None])
            continue
        p, q = b + u / lu * r, b + w / lw * r
        t = np.linspace(0, 1, n + 1)[:, None]
        saida.append((1 - t) ** 2 * p + 2 * t * (1 - t) * b + t ** 2 * q)
    C = np.concatenate(saida)
    manter = np.concatenate([[True], np.linalg.norm(np.diff(C, axis=0), axis=1) > 1e-6])
    return C[manter]


def _comprimento(S, u, v):
    P, _ = S(u, v)
    return float(np.linalg.norm(np.diff(P, axis=0), axis=1).sum())


def _triangular(C):
    """Orelhas, num contorno anti-horário que pode ter pontos repetidos."""
    idx = [i for i in range(len(C)) if np.linalg.norm(C[i] - C[i - 1]) > 1e-9]
    if len(idx) < 3:
        return np.zeros((0, 3), int)
    conv = all(_area(C[idx[i - 1]], C[idx[i]], C[idx[(i + 1) % len(idx)]]) > -1e-12 for i in range(len(idx)))
    if conv:            # em zigue-zague: triângulos mais gordos que um leque
        F, a, b = [], 0, len(idx) - 1
        while b - a >= 2:
            F.append((idx[a], idx[a + 1], idx[b]))
            a += 1
            if b - a >= 2:
                F.append((idx[a], idx[b - 1], idx[b]))
                b -= 1
        return np.array(F)
    F = []
    while len(idx) > 3:
        melhor, onde = -1.0, 0
        for i in range(len(idx)):
            a, b, c = C[idx[i - 1]], C[idx[i]], C[idx[(i + 1) % len(idx)]]
            ar = _area(a, b, c)
            if ar <= 1e-12:
                continue
            if any(_dentro(C[j], a, b, c) for j in idx if j not in (idx[i - 1], idx[i], idx[(i + 1) % len(idx)])):
                continue
            q = ar / (np.sum((a - b) ** 2) + np.sum((b - c) ** 2) + np.sum((c - a) ** 2))
            if q > melhor:
                melhor, onde = q, i
        F.append((idx[onde - 1], idx[onde], idx[(onde + 1) % len(idx)]))
        idx.pop(onde)
    F.append(tuple(idx))
    return np.array(F)


def _area(a, b, c):
    return (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1])


def _dentro(p, a, b, c):
    e = 1e-12
    return _area(a, b, p) >= -e and _area(b, c, p) >= -e and _area(c, a, p) >= -e


# --- superfícies para `chapa` e `superficie` ----------------------------------------------------------

def cilindro_y(raio, centro=(0, 0, 0)):
    """u = azimute em graus (0 = +Z, 90 = +X), v = altura."""
    c = np.asarray(centro, float)

    def S(u, v):
        a = np.radians(u)
        N = np.stack([np.sin(a), np.zeros_like(a), np.cos(a)], 1)
        return c + N * raio + np.stack([np.zeros_like(a), v, np.zeros_like(a)], 1), N
    return S


def cilindro_z(raio, centro=(0, 0, 0)):
    """Deitado: u = ângulo em volta do eixo (0 = topo, 90 = +X), v = posição em Z."""
    c = np.asarray(centro, float)

    def S(u, v):
        a = np.radians(u)
        N = np.stack([np.sin(a), np.cos(a), np.zeros_like(a)], 1)
        return c + N * raio + np.stack([np.zeros_like(a), np.zeros_like(a), v], 1), N
    return S


def domo(raio, altura, base=0.0):
    """Calota elíptica: u = azimute, v = 0 na base e 90 no topo (graus)."""
    k = altura / raio

    def S(u, v):
        a, p = np.radians(u), np.radians(v)
        r, y = np.cos(p), np.sin(p)
        n = np.stack([r * k, y], 1)
        n /= np.linalg.norm(n, axis=1)[:, None]
        P = np.stack([np.sin(a) * r * raio, base + y * altura, np.cos(a) * r * raio], 1)
        return P, np.stack([np.sin(a) * n[:, 0], n[:, 1], np.cos(a) * n[:, 0]], 1)
    return S


def plano(origem, eu, ev):
    """Plano com eixos unitários eu e ev; a normal é eu x ev."""
    o, a, b = (np.asarray(x, float) for x in (origem, eu, ev))
    n = np.cross(a, b)
    n = n / np.linalg.norm(n)

    def S(u, v):
        return o + np.outer(u, a) + np.outer(v, b), np.tile(n, (len(u), 1))
    return S


def girada(S, R=np.eye(3), t=(0, 0, 0)):
    t = np.asarray(t, float)

    def T(u, v):
        P, N = S(u, v)
        return P @ R.T + t, N @ R.T
    return T


# --- contornos --------------------------------------------------------------------------------------

def retangulo(w, h, raio=0.0, n=3, x=0.0, y=0.0):
    if raio <= 0:
        return [(x - w / 2, y - h / 2), (x + w / 2, y - h / 2), (x + w / 2, y + h / 2), (x - w / 2, y + h / 2)]
    pts = []
    for cx, cy, a0 in ((w / 2 - raio, -h / 2 + raio, -90), (w / 2 - raio, h / 2 - raio, 0), (-w / 2 + raio, h / 2 - raio, 90),
                       (-w / 2 + raio, -h / 2 + raio, 180)):
        for i in range(n + 1):
            a = math.radians(a0 + 90 * i / n)
            pts.append((x + cx + raio * math.cos(a), y + cy + raio * math.sin(a)))
    return pts


def circulo(raio, n=20, x=0.0, y=0.0, inicio=0.0):
    return [(x + raio * math.cos(math.radians(inicio) + 2 * math.pi * i / n),
             y + raio * math.sin(math.radians(inicio) + 2 * math.pi * i / n)) for i in range(n)]
