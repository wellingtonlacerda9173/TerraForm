"""Do campo de distância para triângulos.

Contorno dual (dual contouring) sobre grade esparsa: o vértice de cada célula nasce no encontro dos
planos tangentes, então aresta viva sai viva. Surface nets e marching cubes arredondam tudo no
tamanho do voxel, e é daí que vem a aparência de massa derretida.
"""

from __future__ import annotations

import numpy as np
from numba import njit

from .sdf import gradiente

MAX_VOXELS = 60e6  # acima disso a caixa do campo está errada ou o voxel é fino demais para a peça

_CANTO = np.array([[c & 1, (c >> 1) & 1, (c >> 2) & 1] for c in range(8)])
_ARESTA = [(0, 1), (2, 3), (4, 5), (6, 7), (0, 2), (1, 3), (4, 6), (5, 7), (0, 4), (1, 5), (2, 6), (3, 7)]
_FACE = [(0, 1, 3, 2), (4, 5, 7, 6), (0, 1, 5, 4), (2, 3, 7, 6), (0, 2, 6, 4), (1, 3, 7, 5)]


def _tabela_componentes() -> np.ndarray:
    """Para cada configuração de sinais, a qual folha da superfície pertence cada aresta cortada.

    Face ambígua isola sempre os cantos de dentro: a regra é a mesma nas duas células vizinhas, e a
    superfície fecha. Cada folha vira um vértice próprio (duas paredes finas não se soldam)."""
    indice = {tuple(sorted(a)): i for i, a in enumerate(_ARESTA)}
    T = np.full((256, 12), -1, dtype=np.int8)
    for cfg in range(256):
        dentro = [(cfg >> c) & 1 for c in range(8)]
        pai = list(range(12))

        def raiz(i):
            while pai[i] != i:
                i = pai[i]
            return i

        for face in _FACE:
            cortes = []
            for i in range(4):
                a, b = face[i], face[(i + 1) % 4]
                if dentro[a] != dentro[b]:
                    cortes.append((i, indice[tuple(sorted((a, b)))]))
            if len(cortes) == 2:
                pai[raiz(cortes[0][1])] = raiz(cortes[1][1])
            elif len(cortes) == 4:
                por_pos = dict(cortes)
                for i in range(4):
                    if dentro[face[i]]:
                        pai[raiz(por_pos[(i - 1) % 4])] = raiz(por_pos[i])
        rotulos = {}
        for e, (a, b) in enumerate(_ARESTA):
            if dentro[a] != dentro[b]:
                T[cfg, e] = rotulos.setdefault(raiz(e), len(rotulos))
    return T


_COMPONENTE = _tabela_componentes()


def _avaliar_em_lotes(f, P, lote=400_000):
    if P.shape[1] <= lote:
        return f(P)
    return np.concatenate([f(P[:, i:i + lote]) for i in range(0, P.shape[1], lote)])


def extrair(campo, lo, hi, voxel, bloco=8, folga=1.7):
    """Devolve (V, F): vértices (N, 3) e triângulos (M, 3), normais para fora.

    `folga` cobre campos que não são distância exata (elipsoide, relevo): quanto maior, mais blocos
    são avaliados por segurança."""
    lo = np.asarray(lo, dtype=np.float64) - 2.5 * voxel
    nb = np.ceil((np.asarray(hi) + 2.5 * voxel - lo) / (voxel * bloco)).astype(int)
    n = nb * bloco + 1
    if np.prod(n.astype(float)) > MAX_VOXELS:
        raise ValueError(f"grade de {np.prod(n.astype(float)) / 1e6:.0f} M voxels: caixa {np.round(lo, 2)} a "
                         f"{np.round(hi, 2)} grande demais para voxel de {voxel * 1000:.1f} mm")

    centros = np.stack(np.meshgrid(*[np.arange(k) for k in nb], indexing="ij"), -1).reshape(-1, 3)
    P = (lo + (centros + 0.5) * bloco * voxel).T.astype(np.float32)
    dc = _avaliar_em_lotes(campo, P)
    raio = bloco * voxel * 0.8661
    ativo = np.abs(dc) <= raio * folga

    precisa = np.zeros(n, dtype=bool)
    for b in centros[ativo]:
        i, j, k = b * bloco
        precisa[i:i + bloco + 1, j:j + bloco + 1, k:k + bloco + 1] = True
    D = np.full(n, 1e3, dtype=np.float32)
    for b, d in zip(centros[~ativo], dc[~ativo]):
        i, j, k = b * bloco
        D[i:i + bloco + 1, j:j + bloco + 1, k:k + bloco + 1] = d
    idx = np.nonzero(precisa)
    P = np.stack([lo[a] + idx[a] * voxel for a in range(3)]).astype(np.float32)
    v = _avaliar_em_lotes(campo, P)
    D[idx] = np.where(v == 0, 1e-9, v)

    dentro = D < 0
    cfg = np.zeros(np.array(n) - 1, dtype=np.uint8)
    for c, (x, y, z) in enumerate(_CANTO):
        cfg |= (dentro[x:n[0] - 1 + x, y:n[1] - 1 + y, z:n[2] - 1 + z] << c).astype(np.uint8)
    nc = np.array(cfg.shape)

    arestas, chaves, sinais = [], [], []
    for eixo in range(3):
        passo = np.eye(3, dtype=int)[eixo]
        a = dentro[:n[0] - passo[0], :n[1] - passo[1], :n[2] - passo[2]]
        b = dentro[passo[0]:, passo[1]:, passo[2]:]
        I = np.stack(np.nonzero(a != b), -1)
        u, w = (eixo + 1) % 3, (eixo + 2) % 3
        ok = (I[:, u] > 0) & (I[:, w] > 0) & (I[:, u] < nc[u]) & (I[:, w] < nc[w])
        I = I[ok]
        d0, d1 = D[tuple(I.T)], D[tuple((I + passo).T)]
        t = d0 / (d0 - d1)
        p = lo + (I + t[:, None] * passo) * voxel
        arestas.append(p)
        sinais.append(d0 < 0)
        k4 = []
        # Ordem (u-,w-), (u+,w-), (u+,w+), (u-,w+): anti-horária vista do lado positivo do eixo.
        for du, dw in ((-1, -1), (0, -1), (0, 0), (-1, 0)):
            cel = I.copy()
            cel[:, u] += du
            cel[:, w] += dw
            # Posição da aresta dentro da célula -> número da aresta na tabela.
            cu, cw = -du, -dw
            canto = np.zeros(3, dtype=int)
            canto[u], canto[w] = cu, cw
            c0 = canto[0] | canto[1] << 1 | canto[2] << 2
            e = _ARESTA.index((c0, c0 | 1 << eixo))
            comp = _COMPONENTE[cfg[tuple(cel.T)], e]
            k4.append(np.ravel_multi_index(cel.T, nc) * 4 + comp)
        chaves.append(np.stack(k4, -1))

    p = np.concatenate(arestas)
    chave = np.concatenate(chaves)
    sinal = np.concatenate(sinais)
    p, nrm = _refinar_cruzamentos(campo, p, voxel)

    unicas, inv = np.unique(chave.ravel(), return_inverse=True)
    quads = inv.reshape(-1, 4)
    V = _resolver_qef(p, nrm, quads, unicas, nc, lo, voxel)
    quads = np.where(sinal[:, None], quads, quads[:, ::-1])
    F = _triangular(campo, V, quads)
    return V, F


def _refinar_cruzamentos(campo, p, voxel):
    P = p.T.astype(np.float32)
    eps = min(voxel * 0.2, 6e-4)
    for _ in range(2):
        d = campo(P)
        G = gradiente(campo, P, eps)
        g2 = np.maximum((G * G).sum(0), 0.1)
        P = P - G * np.clip(d / g2, -0.25 * voxel, 0.25 * voxel)
    G = gradiente(campo, P, eps)
    G /= np.maximum(np.sqrt((G * G).sum(0)), 1e-9)
    return P.T.astype(np.float64), G.T.astype(np.float64)


def _resolver_qef(p, nrm, quads, chaves, nc, lo, voxel):
    """Um vértice por folha de célula, no ponto que melhor satisfaz os planos tangentes."""
    m = len(chaves)
    alvo = quads.ravel()
    P, N = np.repeat(p, 4, axis=0), np.repeat(nrm, 4, axis=0)
    cont = np.bincount(alvo, minlength=m).astype(float)
    massa = np.stack([np.bincount(alvo, P[:, i], m) for i in range(3)], -1) / cont[:, None]
    A = np.empty((m, 3, 3))
    for i in range(3):
        for j in range(i, 3):
            A[:, i, j] = A[:, j, i] = np.bincount(alvo, N[:, i] * N[:, j], m)
    r = np.einsum("ij,ij->i", N, P - massa[alvo])
    b = np.stack([np.bincount(alvo, N[:, i] * r, m) for i in range(3)], -1)
    w, U = np.linalg.eigh(A)
    inv = np.where(w > 0.08 * w[:, 2:3], 1.0 / np.maximum(w, 1e-12), 0.0)
    x = massa + np.einsum("nij,nj,nkj,nk->ni", U, inv, U, b)
    cel = np.stack(np.unravel_index(chaves // 4, nc), -1)
    c0 = lo + cel * voxel
    return np.clip(x, c0 - 0.05 * voxel, c0 + 1.05 * voxel)


def _triangular(campo, V, q):
    """Divide cada quadrilátero pela diagonal que fica mais perto da superfície."""
    a, b, c, d = V[q[:, 0]], V[q[:, 1]], V[q[:, 2]], V[q[:, 3]]
    e1 = np.abs(campo(((a + c) / 2).T.astype(np.float32)))
    e2 = np.abs(campo(((b + d) / 2).T.astype(np.float32)))
    usa1 = (e1 <= e2)[:, None]
    t1 = np.where(usa1, q[:, [0, 1, 2]], q[:, [0, 1, 3]])
    t2 = np.where(usa1, q[:, [0, 2, 3]], q[:, [1, 2, 3]])
    F = np.concatenate([t1, t2])
    return F[(F[:, 0] != F[:, 1]) & (F[:, 1] != F[:, 2]) & (F[:, 0] != F[:, 2])]


# --- cortes e limpeza -------------------------------------------------------------------------------

def cortar(V, F, g, refinar=None, encaixe=0.12, origem=False):
    """Corta a malha na linha g = 0 (g: valor por vértice), criando arestas exatas sobre ela.

    `refinar(P)` reavalia g nos pontos novos e corrige a posição. Vértice a menos de `encaixe` da
    linha (fração da aresta) é puxado para cima dela, o que evita triângulo em lasca. Com `origem`,
    devolve também o triângulo de onde cada um saiu."""
    V, g = V.copy(), g.astype(np.float64).copy()
    E = np.concatenate([F[:, [0, 1]], F[:, [1, 2]], F[:, [2, 0]]])
    E = np.concatenate([E, E[:, ::-1]])  # borda aberta só aparece num sentido
    ga, gb = g[E[:, 0]], g[E[:, 1]]
    cruza = (ga * gb) < 0
    if not cruza.any():
        return (V, F, g, np.arange(len(F))) if origem else (V, F, g)
    a, b = E[cruza, 0], E[cruza, 1]
    t = g[a] / (g[a] - g[b])
    # Quem está em X = 0 só anda ao longo do plano: é onde as duas metades se soldam.
    perto = (t < encaixe) & ((V[a, 0] != 0.0) | (V[b, 0] == 0.0))
    ordem = np.argsort(-t[perto])
    va, vb, vt = a[perto][ordem], b[perto][ordem], t[perto][ordem]
    V0 = V.copy()
    V[va] = V0[va] + (V0[vb] - V0[va]) * vt[:, None]
    g[va] = 0.0

    ga, gb = g[E[:, 0]], g[E[:, 1]]
    cruza = (ga * gb) < 0
    par = np.sort(E[cruza], axis=1)
    if len(par) == 0:
        return (V, F, g, np.arange(len(F))) if origem else (V, F, g)
    par = np.unique(par, axis=0)
    ga, gb = g[par[:, 0]], g[par[:, 1]]
    t = ga / (ga - gb)
    novos = V[par[:, 0]] * (1 - t[:, None]) + V[par[:, 1]] * t[:, None]
    if refinar is not None:
        for _ in range(2):
            gn = refinar(novos.T.astype(np.float32)).astype(np.float64)
            t = np.clip(t + gn / (ga - gb), 0.05, 0.95)
            novos = V[par[:, 0]] * (1 - t[:, None]) + V[par[:, 1]] * t[:, None]
    base = len(V)
    mapa = {(int(i), int(j)): base + k for k, (i, j) in enumerate(par)}
    s = np.sign(g).astype(int)
    misto = (s[F].min(1) < 0) & (s[F].max(1) > 0)
    fora, de = [F[~misto]], [np.nonzero(~misto)[0]]
    novos_f = []
    for i in np.nonzero(misto)[0]:
        partes = _partir(F[i], s, mapa)
        novos_f += partes
        de.append(np.full(len(partes), i))
    if novos_f:
        fora.append(np.array(novos_f, dtype=F.dtype))
    r = np.vstack([V, novos]), np.vstack(fora), np.concatenate([g, np.zeros(len(novos))])
    return (*r, np.concatenate(de)) if origem else r


def semear(V, F, g):
    """Acrescenta um vértice em toda aresta que a linha g = 0 cruza duas vezes (listra mais estreita que o
    triângulo). `cortar` compara só as pontas da aresta e passaria por ela sem ver."""
    E = np.unique(np.sort(np.concatenate([F[:, [0, 1]], F[:, [1, 2]], F[:, [2, 0]]]), axis=1), axis=0)
    t = np.linspace(0.0, 1.0, 11)[None, :, None]
    P = V[E[:, 0], None] * (1 - t) + V[E[:, 1], None] * t
    G = g(P.reshape(-1, 3).T.astype(np.float32)).reshape(len(E), -1)
    G = G * np.sign(G[:, [0]])
    k = np.argmin(G[:, 1:-1], axis=1) + 1
    n = np.arange(len(E))
    parte = np.nonzero((G[:, -1] > 0) & (G[n, k] < 0))[0]
    if len(parte) == 0:
        return V, F
    mapa = {(int(a), int(b)): len(V) + i for i, (a, b) in enumerate(E[parte])}
    saida = []
    for tri in F:
        a, b, c = (int(x) for x in tri)
        for _ in range(3):  # gira até o caso padrão: primeira aresta partida, última inteira
            ab, bc, ca = (mapa.get((min(i, j), max(i, j))) for i, j in ((a, b), (b, c), (c, a)))
            if (ab is not None and ca is None) or (ab is None) == (bc is None) == (ca is None):
                break
            a, b, c = b, c, a
        if ab is None:
            saida.append((a, b, c))
        elif bc is None:
            saida += [(a, ab, c), (ab, b, c)]
        elif ca is None:
            saida += [(ab, b, bc), (a, ab, bc), (a, bc, c)]
        else:
            saida += [(a, ab, ca), (ab, b, bc), (ca, bc, c), (ab, bc, ca)]
    return np.vstack([V, P[parte, k[parte]]]), np.array(saida, dtype=F.dtype)


def _partir(tri, s, mapa):
    a, b, c = (int(x) for x in tri)
    for _ in range(3):
        if s[a] != 0 and s[a] != s[b] and s[a] != s[c]:
            break
        a, b, c = b, c, a

    def no(i, j):
        return mapa[(i, j) if i < j else (j, i)]

    if s[b] == 0:
        k = no(a, c)
        return [[a, b, k], [b, c, k]]
    if s[c] == 0:
        k = no(a, b)
        return [[a, k, c], [k, b, c]]
    ab, ac = no(a, b), no(a, c)
    return [[a, ab, ac], [ab, b, c], [ab, c, ac]]


def compactar(V, F):
    """Descarta vértices sem uso."""
    usados = np.unique(F)
    novo = np.full(len(V), -1, dtype=np.int64)
    novo[usados] = np.arange(len(usados))
    return V[usados], novo[F], usados


@njit(cache=True, nogil=True)
def vizinhos_por_aresta(F):
    """Para cada triângulo, o vizinho do lado oposto a cada aresta (k, k+1); -1 se não houver
    vizinho único."""
    n = len(F)
    chave = np.empty(3 * n, np.int64)
    m = np.int64(F.max()) + 1
    for f in range(n):
        for k in range(3):
            a, b = np.int64(F[f, k]), np.int64(F[f, (k + 1) % 3])
            chave[3 * f + k] = min(a, b) * m + max(a, b)
    ordem = np.argsort(chave)
    viz = np.full((n, 3), -1, np.int64)
    i = 0
    while i < len(ordem):
        j = i
        while j < len(ordem) and chave[ordem[j]] == chave[ordem[i]]:
            j += 1
        if j - i == 2:
            x, y = ordem[i], ordem[i + 1]
            viz[x // 3, x % 3] = y // 3
            viz[y // 3, y % 3] = x // 3
        i = j
    return viz


def limpar_rotulos(F, rot, passadas=3):
    """Tira ilhas de um triângulo só: se dois ou três vizinhos concordam entre si, vence a maioria."""
    viz = vizinhos_por_aresta(F.astype(np.int64))
    for _ in range(passadas):
        r = np.where(viz >= 0, rot[viz], rot[:, None])
        igual01, igual12, igual02 = r[:, 0] == r[:, 1], r[:, 1] == r[:, 2], r[:, 0] == r[:, 2]
        maioria = np.where(igual01 | igual02, r[:, 0], np.where(igual12, r[:, 1], rot))
        muda = maioria != rot
        if not muda.any():
            break
        rot = np.where(muda, maioria, rot)
    return rot


def remover_ilhas(V, F, minimo):
    """Descarta componentes conexos com área menor que `minimo` (m²)."""
    pai = np.arange(len(V))
    pai = _unir(pai, F.astype(np.int64))
    raiz = pai[F[:, 0]]
    area = 0.5 * np.linalg.norm(np.cross(V[F[:, 1]] - V[F[:, 0]], V[F[:, 2]] - V[F[:, 0]]), axis=1)
    soma = np.bincount(raiz, area, len(V))
    return soma[raiz] >= minimo


@njit(cache=True, nogil=True)
def _unir(pai, F):
    def raiz(i):
        while pai[i] != i:
            pai[i] = pai[pai[i]]
            i = pai[i]
        return i
    for f in range(len(F)):
        a = raiz(F[f, 0])
        for k in (1, 2):
            b = raiz(F[f, k])
            if a != b:
                pai[b] = a
    for i in range(len(pai)):
        pai[i] = raiz(i)
    return pai
