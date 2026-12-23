"""Simplificação quádrica com costuras, atributos e orçamento único para o personagem inteiro.

Todas as cascas entram juntas em uma fila só: a próxima aresta a sumir é sempre a que menos muda a
aparência, esteja ela no capacete ou na bota. O orçamento se distribui sozinho; `peso` por vértice
puxa detalhe para onde o olho vai, e `minimo` por grupo impede que a concorrência esmague uma peça.

- Costura (troca de material/cor ou borda aberta) só encolhe ao longo dela mesma.
- Atributos (pesos de pele) entram no erro pela métrica de Hoppe (1999), então a malha mantém
  vértice onde a deformação muda, não só onde a forma muda.
- `pele` limita quanto o peso de osso pode variar ao longo de uma aresta: a articulação guarda os
  anéis de que precisa para dobrar, sem gastar triângulo em volta do membro.

O miolo é escrito em escalares de propósito: expressão com vetor aloca memória a cada chamada e
fechamento explode o tempo de compilação do numba (de segundos para minutos).
"""

from __future__ import annotations

import numpy as np
from numba import njit

LIVRE, COSTURA, PRESO = 0, 1, 2


@njit(cache=True)
def _erro(A, b, c, G, W, na, x, y, z):
    """Erro quádrico no ponto, já com os atributos escolhidos do melhor jeito possível."""
    e = (A[0] * x * x + A[3] * y * y + A[5] * z * z + 2 * (A[1] * x * y + A[2] * x * z + A[4] * y * z)
         + 2 * (b[0] * x + b[1] * y + b[2] * z) + c)
    if W > 1e-18:
        for k in range(na):
            s = G[k, 0] * x + G[k, 1] * y + G[k, 2] * z + G[k, 3]
            e -= s * s / W
    return e if e > 0.0 else 0.0


@njit(cache=True)
def _custo(u, v, V, A, b, c, G, W, base_e, tu, tv, tA, tb, tG, pos):
    """Custo de fundir u e v. Escreve a posição final em `pos`."""
    na = G.shape[1]
    for i in range(6):
        tA[i] = A[u, i] + A[v, i]
    for i in range(3):
        tb[i] = b[u, i] + b[v, i]
    for k in range(na):
        for i in range(4):
            tG[k, i] = G[u, k, i] + G[v, k, i]
    tc, tw = c[u] + c[v], W[u] + W[v]
    base = base_e[u] + base_e[v]
    ux, uy, uz = V[u, 0], V[u, 1], V[u, 2]
    vx, vy, vz = V[v, 0], V[v, 1], V[v, 2]
    l2 = (ux - vx) ** 2 + (uy - vy) ** 2 + (uz - vz) ** 2

    if tu != tv:
        if tu > tv:
            pos[0], pos[1], pos[2] = ux, uy, uz
        else:
            pos[0], pos[1], pos[2] = vx, vy, vz
        e = _erro(tA, tb, tc, tG, tw, na, pos[0], pos[1], pos[2])
        return max(e - base, 0.0) + 1e-13 * l2

    mx, my, mz = (ux + vx) * 0.5, (uy + vy) * 0.5, (uz + vz) * 0.5
    melhor = _erro(tA, tb, tc, tG, tw, na, mx, my, mz)
    pos[0], pos[1], pos[2] = mx, my, mz
    e = _erro(tA, tb, tc, tG, tw, na, ux, uy, uz)
    if e < melhor:
        melhor = e
        pos[0], pos[1], pos[2] = ux, uy, uz
    e = _erro(tA, tb, tc, tG, tw, na, vx, vy, vz)
    if e < melhor:
        melhor = e
        pos[0], pos[1], pos[2] = vx, vy, vz

    a00, a01, a02, a11, a12, a22 = tA[0], tA[1], tA[2], tA[3], tA[4], tA[5]
    r0, r1, r2 = -tb[0], -tb[1], -tb[2]
    if tw > 1e-18:
        for k in range(na):
            g0, g1, g2, g3 = tG[k, 0], tG[k, 1], tG[k, 2], tG[k, 3]
            a00 -= g0 * g0 / tw
            a01 -= g0 * g1 / tw
            a02 -= g0 * g2 / tw
            a11 -= g1 * g1 / tw
            a12 -= g1 * g2 / tw
            a22 -= g2 * g2 / tw
            r0 += g0 * g3 / tw
            r1 += g1 * g3 / tw
            r2 += g2 * g3 / tw
    c00 = a11 * a22 - a12 * a12
    c01 = a02 * a12 - a01 * a22
    c02 = a01 * a12 - a02 * a11
    det = a00 * c00 + a01 * c01 + a02 * c02
    esc = a00 + a11 + a22
    if abs(det) >= 1e-5 * esc * esc * esc and det != 0.0:
        c11 = a00 * a22 - a02 * a02
        c12 = a01 * a02 - a00 * a12
        c22 = a00 * a11 - a01 * a01
        x = (c00 * r0 + c01 * r1 + c02 * r2) / det
        y = (c01 * r0 + c11 * r1 + c12 * r2) / det
        z = (c02 * r0 + c12 * r1 + c22 * r2) / det
        lim = 1.0 if tu == LIVRE else 0.36
        if (x - mx) ** 2 + (y - my) ** 2 + (z - mz) ** 2 <= lim * l2:
            e = _erro(tA, tb, tc, tG, tw, na, x, y, z)
            if e < melhor:
                melhor = e
                pos[0], pos[1], pos[2] = x, y, z
    return max(melhor - base, 0.0) + 1e-13 * l2


@njit(cache=True)
def _aresta(u, v, F, rot, vivo, cab, prox):
    """(triângulos na aresta u-v, há troca de rótulo?)"""
    q, r0, dif = 0, -1, False
    j = cab[u]
    while j >= 0:
        h = j // 3
        if vivo[h] and (F[h, 0] == v or F[h, 1] == v or F[h, 2] == v):
            if q == 0:
                r0 = rot[h]
            elif rot[h] != r0:
                dif = True
            q += 1
        j = prox[j]
    return q, dif


@njit(cache=True)
def _tipo_vertice(v, F, rot, vivo, cab, prox):
    cont = 0
    i = cab[v]
    while i >= 0:
        f = i // 3
        if vivo[f]:
            for k in range(3):
                o = F[f, k]
                if o == v:
                    continue
                # Cada aresta aparece em até dois triângulos: conta só no primeiro.
                j, primeiro = cab[v], -1
                while j >= 0:
                    h = j // 3
                    if vivo[h] and (F[h, 0] == o or F[h, 1] == o or F[h, 2] == o):
                        primeiro = h
                        break
                    j = prox[j]
                if primeiro != f:
                    continue
                q, dif = _aresta(v, o, F, rot, vivo, cab, prox)
                if q > 2:
                    return PRESO
                if q == 1 or dif:
                    cont += 1
        i = prox[i]
    return LIVRE if cont == 0 else (COSTURA if cont == 2 else PRESO)


@njit(cache=True)
def _sobe(hc, ha, i, cst, u, v, vu, vv):
    while i > 0:
        p = (i - 1) >> 1
        if hc[p] <= cst:
            break
        hc[i] = hc[p]
        for k in range(4):
            ha[i, k] = ha[p, k]
        i = p
    hc[i] = cst
    ha[i, 0], ha[i, 1], ha[i, 2], ha[i, 3] = u, v, vu, vv


@njit(cache=True)
def _tira_topo(hc, ha, n):
    """Remove o topo de um monte com n itens (o último vira candidato e desce)."""
    n -= 1
    if n == 0:
        return
    c = hc[n]
    a0, a1, a2, a3 = ha[n, 0], ha[n, 1], ha[n, 2], ha[n, 3]
    i = 0
    while True:
        f = 2 * i + 1
        if f >= n:
            break
        if f + 1 < n and hc[f + 1] < hc[f]:
            f += 1
        if hc[f] >= c:
            break
        hc[i] = hc[f]
        for k in range(4):
            ha[i, k] = ha[f, k]
        i = f
    hc[i] = c
    ha[i, 0], ha[i, 1], ha[i, 2], ha[i, 3] = a0, a1, a2, a3


@njit(cache=True)
def _quadricas(V, F, peso, attr, regular, A, b, c, G, W, nrm):
    na = attr.shape[2]
    g = np.zeros((na, 4))
    q = np.zeros(6)
    for f in range(len(F)):
        i0, i1, i2 = F[f, 0], F[f, 1], F[f, 2]
        x0, y0, z0 = V[i0, 0], V[i0, 1], V[i0, 2]
        ax, ay, az = V[i1, 0] - x0, V[i1, 1] - y0, V[i1, 2] - z0
        bx, by, bz = V[i2, 0] - x0, V[i2, 1] - y0, V[i2, 2] - z0
        nx, ny, nz = ay * bz - az * by, az * bx - ax * bz, ax * by - ay * bx
        ar = np.sqrt(nx * nx + ny * ny + nz * nz)
        if ar < 1e-16:
            continue
        nx, ny, nz = nx / ar, ny / ar, nz / ar
        nrm[f, 0], nrm[f, 1], nrm[f, 2] = nx, ny, nz
        w = 0.5 * ar * (peso[i0] + peso[i1] + peso[i2]) / 3.0
        d = -(nx * x0 + ny * y0 + nz * z0)
        q[0], q[1], q[2] = nx * nx * w, nx * ny * w, nx * nz * w
        q[3], q[4], q[5] = ny * ny * w, ny * nz * w, nz * nz * w
        q0, q1, q2, qc = nx * d * w, ny * d * w, nz * d * w, d * d * w
        d11 = ax * ax + ay * ay + az * az
        d12 = ax * bx + ay * by + az * bz
        d22 = bx * bx + by * by + bz * bz
        den = d11 * d22 - d12 * d12
        for k in range(na):
            g[k, 0] = g[k, 1] = g[k, 2] = 0.0
            g[k, 3] = attr[f, 0, k] * w
            if den <= 1e-24:
                continue
            # Gradiente do atributo no plano do triângulo: g . p + d = atributo.
            s1, s2 = attr[f, 1, k] - attr[f, 0, k], attr[f, 2, k] - attr[f, 0, k]
            m1, m2 = (d22 * s1 - d12 * s2) / den, (d11 * s2 - d12 * s1) / den
            gx, gy, gz = ax * m1 + bx * m2, ay * m1 + by * m2, az * m1 + bz * m2
            gd = attr[f, 0, k] - (gx * x0 + gy * y0 + gz * z0)
            q[0] += gx * gx * w
            q[1] += gx * gy * w
            q[2] += gx * gz * w
            q[3] += gy * gy * w
            q[4] += gy * gz * w
            q[5] += gz * gz * w
            q0 += gx * gd * w
            q1 += gy * gd * w
            q2 += gz * gd * w
            qc += gd * gd * w
            g[k, 0], g[k, 1], g[k, 2], g[k, 3] = gx * w, gy * w, gz * w, gd * w
        for j in range(3):
            v = F[f, j]
            for i in range(6):
                A[v, i] += q[i]
            b[v, 0] += q0
            b[v, 1] += q1
            b[v, 2] += q2
            c[v] += qc
            for k in range(na):
                for i in range(4):
                    G[v, k, i] += g[k, i]
            W[v] += w
            # Termo isotrópico: evita agulha em região plana, onde o erro geométrico é zero.
            r = regular * w
            A[v, 0] += r
            A[v, 3] += r
            A[v, 5] += r
            vx, vy, vz = V[v, 0], V[v, 1], V[v, 2]
            b[v, 0] -= vx * r
            b[v, 1] -= vy * r
            b[v, 2] -= vz * r
            c[v] += (vx * vx + vy * vy + vz * vz) * r


@njit(cache=True)
def _quadricas_costura(V, F, rot, vivo, cab, prox, tipo, peso, forca, nrm, A, b, c):
    """Planos perpendiculares à superfície nas costuras: seguram a linha no lugar."""
    for f in range(len(F)):
        for k in range(3):
            v, o = F[f, k], F[f, (k + 1) % 3]
            if tipo[v] == LIVRE or tipo[o] == LIVRE:
                continue
            q, dif = _aresta(v, o, F, rot, vivo, cab, prox)
            if q != 1 and not dif:
                continue
            ex, ey, ez = V[o, 0] - V[v, 0], V[o, 1] - V[v, 1], V[o, 2] - V[v, 2]
            mx = ey * nrm[f, 2] - ez * nrm[f, 1]
            my = ez * nrm[f, 0] - ex * nrm[f, 2]
            mz = ex * nrm[f, 1] - ey * nrm[f, 0]
            lm = np.sqrt(mx * mx + my * my + mz * mz)
            if lm < 1e-16:
                continue
            mx, my, mz = mx / lm, my / lm, mz / lm
            w = (ex * ex + ey * ey + ez * ez) * forca * 0.5 * (peso[v] + peso[o])
            # Borda aberta fora do plano de simetria é a orla de uma face escondida: pode ceder.
            if q == 1 and (abs(V[v, 0]) > 1e-9 or abs(V[o, 0]) > 1e-9):
                w *= 0.1
            d = -(mx * V[v, 0] + my * V[v, 1] + mz * V[v, 2])
            for u in (v, o):
                A[u, 0] += mx * mx * w
                A[u, 1] += mx * my * w
                A[u, 2] += mx * mz * w
                A[u, 3] += my * my * w
                A[u, 4] += my * mz * w
                A[u, 5] += mz * mz * w
                b[u, 0] += mx * d * w
                b[u, 1] += my * d * w
                b[u, 2] += mz * d * w
                c[u] += d * d * w


@njit(cache=True)
def _estraga(w_, outro, V, F, vivo, cab, prox, pele, dpele, cos_min, nova, pos):
    """Mover w_ para `pos` faz algum triângulo virar, sumir ou esticar demais a pele?"""
    px, py, pz = pos[0], pos[1], pos[2]
    wx, wy, wz = V[w_, 0], V[w_, 1], V[w_, 2]
    i = cab[w_]
    while i >= 0:
        f, k = i // 3, i % 3
        i = prox[i]
        if not vivo[f]:
            continue
        p1, p2 = F[f, (k + 1) % 3], F[f, (k + 2) % 3]
        if p1 == outro or p2 == outro:
            continue
        ax, ay, az = V[p1, 0] - px, V[p1, 1] - py, V[p1, 2] - pz
        bx, by, bz = V[p2, 0] - px, V[p2, 1] - py, V[p2, 2] - pz
        nx, ny, nz = ay * bz - az * by, az * bx - ax * bz, ax * by - ay * bx
        lm = np.sqrt(nx * nx + ny * ny + nz * nz)
        if lm < 1e-14:
            return True
        cx, cy, cz = V[p1, 0] - wx, V[p1, 1] - wy, V[p1, 2] - wz
        dx, dy, dz = V[p2, 0] - wx, V[p2, 1] - wy, V[p2, 2] - wz
        ox, oy, oz = cy * dz - cz * dy, cz * dx - cx * dz, cx * dy - cy * dx
        lo = np.sqrt(ox * ox + oy * oy + oz * oz)
        l1, l2 = ax * ax + ay * ay + az * az, bx * bx + by * by + bz * bz
        o1, o2 = cx * cx + cy * cy + cz * cz, dx * dx + dy * dy + dz * dz
        l3 = (ax - bx) ** 2 + (ay - by) ** 2 + (az - bz) ** 2
        maior = max(l1, l2, l3)
        # Lasca só passa se já era pior antes.
        if lm < 0.035 * maior and lo * maior > lm * max(o1, o2, l3):
            return True
        if lo > 1e-14 and nx * ox + ny * oy + nz * oz < cos_min * lm * lo:
            return True
        for q in (p1, p2):
            d, antes = 0.0, 0.0
            for j in range(pele.shape[1]):
                d = max(d, abs(nova[j] - pele[q, j]))
                antes = max(antes, abs(pele[w_, j] - pele[q, j]))
            if d > dpele and d > antes + 1e-9:
                return True
    return False


@njit(cache=True)
def _elo_ok(u, v, F, vivo, cab, prox, marca, marca2, carimbo):
    """Condição de elo: os únicos vizinhos comuns são os vértices opostos à aresta."""
    i = cab[u]
    while i >= 0:
        f = i // 3
        if vivo[f]:
            for k in range(3):
                marca[F[f, k]] = carimbo
        i = prox[i]
    comuns, compart = 0, 0
    i = cab[v]
    while i >= 0:
        f = i // 3
        if vivo[f]:
            tem = False
            for k in range(3):
                o = F[f, k]
                if o == u:
                    tem = True
                elif o != v and marca[o] == carimbo and marca2[o] != carimbo:
                    marca2[o] = carimbo
                    comuns += 1
            if tem:
                compart += 1
        i = prox[i]
    return comuns == compart and 0 < compart <= 2


@njit(cache=True)
def _semear(V, F, rot, vivo, cab, prox, tipo, versao, A, b, c, G, W, base_e, tA, tb, tG, pos, hc, ha):
    """Enche a fila com todas as arestas vivas que podem encolher."""
    nh = 0
    for f in range(len(F)):
        if not vivo[f]:
            continue
        for k in range(3):
            u, v = F[f, k], F[f, (k + 1) % 3]
            if tipo[u] == PRESO and tipo[v] == PRESO:
                continue
            if u > v and tipo[u] == LIVRE and tipo[v] == LIVRE:
                continue
            if tipo[u] != LIVRE and tipo[v] != LIVRE:
                q, dif = _aresta(u, v, F, rot, vivo, cab, prox)
                if q != 1 and not dif:
                    continue
            cst = _custo(u, v, V, A, b, c, G, W, base_e, tipo[u], tipo[v], tA, tb, tG, pos)
            _sobe(hc, ha, nh, cst, u, v, versao[u], versao[v])
            nh += 1
    return nh


@njit(cache=True, nogil=True)
def _dizimar(V, F, rot, mult, peso, preso, pele, dpele, attr, alvo, custo_max, regular, forca, grupo, minimo):
    nv, nf, na = len(V), len(F), attr.shape[2]
    A, b, c = np.zeros((nv, 6)), np.zeros((nv, 3)), np.zeros(nv)
    G, W = np.zeros((nv, na, 4)), np.zeros(nv)
    vivo = np.ones(nf, np.bool_)
    cab, cauda = np.full(nv, -1, np.int64), np.full(nv, -1, np.int64)
    prox = np.full(3 * nf, -1, np.int64)
    versao = np.zeros(nv, np.int64)
    tipo = np.zeros(nv, np.int64)
    nrm = np.zeros((nf, 3))
    tris, do_grupo = 0, np.zeros(len(minimo), np.int64)
    for f in range(nf):
        tris += mult[f]
        do_grupo[grupo[F[f, 0]]] += mult[f]
        for k in range(3):
            v, i = F[f, k], 3 * f + k
            if cab[v] < 0:
                cab[v] = i
            else:
                prox[cauda[v]] = i
            cauda[v] = i

    _quadricas(V, F, peso, attr, regular, A, b, c, G, W, nrm)
    for v in range(nv):
        if cab[v] >= 0:
            tipo[v] = PRESO if preso[v] else _tipo_vertice(v, F, rot, vivo, cab, prox)
    _quadricas_costura(V, F, rot, vivo, cab, prox, tipo, peso, forca, nrm, A, b, c)

    # Resíduo inicial (quina, atributo descontínuo): só o que o colapso acrescenta conta como custo.
    base_e = np.zeros(nv)
    for v in range(nv):
        base_e[v] = _erro(A[v], b[v], c[v], G[v], W[v], na, V[v, 0], V[v, 1], V[v, 2])

    marca, marca2 = np.full(nv, -1, np.int64), np.full(nv, -1, np.int64)
    carimbo = 0
    tA, tb, tG, pos = np.zeros(6), np.zeros(3), np.zeros((na, 4)), np.zeros(3)
    nova = np.zeros(pele.shape[1])
    cap = 6 * nf + 1024
    hc, ha = np.empty(cap), np.empty((cap, 4), np.int64)
    nh = _semear(V, F, rot, vivo, cab, prox, tipo, versao, A, b, c, G, W, base_e, tA, tb, tG, pos, hc, ha)

    ultimo, cos_min, repescagem, feitos = 0.0, 0.35, 0, 0
    while tris > alvo:
        if nh == 0:
            # Colapso barrado não volta à fila sozinho. Se o orçamento não fechou, tenta de novo com
            # tolerância maior; só acontece nos níveis reduzidos.
            repescagem += 1
            if repescagem > 12 or (feitos == 0 and repescagem > 6) or custo_max < 1e300:
                break
            feitos = 0
            cos_min = max(cos_min - 0.08, -0.2)
            dpele *= 1.15
            nh = _semear(V, F, rot, vivo, cab, prox, tipo, versao, A, b, c, G, W, base_e, tA, tb, tG, pos, hc, ha)
            if nh == 0:
                break
        cst = hc[0]
        u, v, vu, vv = ha[0, 0], ha[0, 1], ha[0, 2], ha[0, 3]
        _tira_topo(hc, ha, nh)
        nh -= 1
        if versao[u] != vu or versao[v] != vv:
            continue
        if cst > custo_max:
            break
        # Peça que chegou ao mínimo sai da disputa; o orçamento é cobrado das outras.
        if do_grupo[grupo[u]] <= minimo[grupo[u]]:
            continue
        if tipo[v] > tipo[u]:
            u, v = v, u
        if tipo[v] != LIVRE:
            q, dif = _aresta(u, v, F, rot, vivo, cab, prox)
            if q != 1 and not dif:
                continue
        _custo(u, v, V, A, b, c, G, W, base_e, tipo[u], tipo[v], tA, tb, tG, pos)
        carimbo += 1
        if not _elo_ok(u, v, F, vivo, cab, prox, marca, marca2, carimbo):
            continue
        l2, t = 0.0, 0.0
        for i in range(3):
            l2 += (V[v, i] - V[u, i]) ** 2
            t += (V[v, i] - V[u, i]) * (pos[i] - V[u, i])
        t = min(max(t / max(l2, 1e-18), 0.0), 1.0)
        for j in range(pele.shape[1]):
            nova[j] = pele[u, j] + (pele[v, j] - pele[u, j]) * t
        if (_estraga(u, v, V, F, vivo, cab, prox, pele, dpele, cos_min, nova, pos)
                or _estraga(v, u, V, F, vivo, cab, prox, pele, dpele, cos_min, nova, pos)):
            continue

        feitos += 1
        ultimo = max(ultimo, cst)
        for i in range(3):
            V[u, i] = pos[i]
            b[u, i] += b[v, i]
        for i in range(6):
            A[u, i] += A[v, i]
        for k in range(na):
            for i in range(4):
                G[u, k, i] += G[v, k, i]
        c[u] += c[v]
        W[u] += W[v]
        base_e[u] = _erro(A[u], b[u], c[u], G[u], W[u], na, V[u, 0], V[u, 1], V[u, 2])
        for j in range(pele.shape[1]):
            pele[u, j] = nova[j]
        i = cab[v]
        while i >= 0:
            f, k = i // 3, i % 3
            if vivo[f]:
                if F[f, 0] == u or F[f, 1] == u or F[f, 2] == u:
                    vivo[f] = False
                    tris -= mult[f]
                    do_grupo[grupo[u]] -= mult[f]
                else:
                    F[f, k] = u
            i = prox[i]
        prox[cauda[u]] = cab[v]
        cauda[u] = cauda[v]
        cab[v] = -1
        versao[u] += 1
        versao[v] += 1

        # Enxuga a lista de u e reavalia as arestas em volta.
        ant = -1
        i = cab[u]
        while i >= 0:
            seg = prox[i]
            if not vivo[i // 3]:
                if ant < 0:
                    cab[u] = seg
                else:
                    prox[ant] = seg
            else:
                ant = i
            i = seg
        cauda[u] = ant
        if ant >= 0:
            prox[ant] = -1
        if nh + 256 >= cap:
            cap *= 2
            hc2, ha2 = np.empty(cap), np.empty((cap, 4), np.int64)
            hc2[:nh] = hc[:nh]
            ha2[:nh] = ha[:nh]
            hc, ha = hc2, ha2
        carimbo += 1
        i = cab[u]
        while i >= 0:
            f = i // 3
            for k in range(3):
                o = F[f, k]
                if o == u or marca[o] == carimbo:
                    continue
                marca[o] = carimbo
                if tipo[u] != LIVRE and tipo[o] != LIVRE:
                    if tipo[u] == PRESO and tipo[o] == PRESO:
                        continue
                    q, dif = _aresta(u, o, F, rot, vivo, cab, prox)
                    if q != 1 and not dif:
                        continue
                cst = _custo(u, o, V, A, b, c, G, W, base_e, tipo[u], tipo[o], tA, tb, tG, pos)
                if nh < cap:
                    _sobe(hc, ha, nh, cst, u, o, versao[u], versao[o])
                    nh += 1
            i = prox[i]
    return vivo, tris, ultimo


def dizimar(V, F, rotulo, alvo=0, custo_max=np.inf, mult=None, peso=None, preso=None, pele=None, dpele=0.3,
            atributos=None, regular=1.5e-5, costura=1.0, grupo=None, minimo=None):
    """Reduz a malha até `alvo` triângulos ou até o próximo colapso custar mais que `custo_max`.

    rotulo: inteiro por triângulo (troca de rótulo = costura). mult: quantas cópias o triângulo terá
    no modelo final (2 para peça espelhada). preso: vértice que não se move (malha em anéis).
    pele: (N, ossos), pesos; `dpele` é a maior variação aceita ao longo de uma aresta. atributos: (M, 3, K), já em metros equivalentes.
    grupo: inteiro por vértice (a peça a que ele pertence); minimo: triângulos garantidos a cada grupo.
    O custo é área x distância² (m⁴). Devolve (V, F, triângulos_de_origem, maior_custo)."""
    nv, nf = len(V), len(F)
    mult = np.ones(nf, np.int64) if mult is None else mult.astype(np.int64)
    peso = np.ones(nv) if peso is None else peso.astype(np.float64)
    preso = np.zeros(nv, np.bool_) if preso is None else preso.astype(np.bool_)
    pele = np.zeros((nv, 0)) if pele is None else np.array(pele, dtype=np.float64)
    attr = np.zeros((nf, 3, 0)) if atributos is None else np.ascontiguousarray(atributos, np.float64)
    grupo = np.zeros(nv, np.int64) if grupo is None else np.ascontiguousarray(grupo, np.int64)
    minimo = np.zeros(int(grupo.max()) + 1, np.int64) if minimo is None else np.ascontiguousarray(minimo, np.int64)
    V = np.ascontiguousarray(V, dtype=np.float64).copy()
    F = np.ascontiguousarray(F, dtype=np.int64).copy()
    vivo, _, custo = _dizimar(V, F, rotulo.astype(np.int64), mult, peso, preso, pele, float(dpele), attr, int(alvo),
                              float(custo_max), float(regular), float(costura), grupo, minimo)
    return V, F[vivo], np.nonzero(vivo)[0], float(custo)
