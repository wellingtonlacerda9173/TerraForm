"""Montagem de uma planta em três níveis de detalhe que se transformam um no outro sem salto.

A planta é uma soma de elementos (folha, lâmina, caule). Cada elemento tem um pivô e dois tamanhos: o que terá no fim
do nível 0 e o que terá no fim do nível 1. Tamanho 0 quer dizer que ele some, e o nível seguinte nem o traz; os que
ficam crescem para ocupar o lugar. O shader (plant.glsl) faz a passagem pela distância, então a troca de malha
acontece com as duas iguais.

Vértice: posição, normal, uv; tangente = deslocamento desde o pivô e os dois tamanhos (w = a + 256 b, em vinte avos);
cor = quanto balança, tom, oclusão, folha (0 casca, 255 folha)."""

from __future__ import annotations

import json
import math
import struct
from pathlib import Path

import numpy as np

NIVEIS = 3


def unit(v):
    v = np.asarray(v, float)
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)


class Planta:
    def __init__(self, semente):
        self.sorte = np.random.default_rng(semente)
        self.partes = [[] for _ in range(NIVEIS)]

    def soma(self, malhas, pivo, tamanhos=(1.0, 1.0), balanco=0.0, tom=0.5, ao=1.0, folha=1.0):
        """`malhas`: uma (P, N, UV, F) por nível, ou uma só para todos. `pivo`: um ponto ou um por vértice."""
        if isinstance(malhas, tuple):
            malhas = [malhas] * NIVEIS
        fica = (True, tamanhos[0] > 0, tamanhos[0] > 0 and tamanhos[1] > 0)
        w = round(tamanhos[0] * 20) + 256 * round(tamanhos[1] * 20)
        for nivel, malha in enumerate(malhas):
            if not fica[nivel] or malha is None:
                continue
            P, N, UV, F = malha
            n = len(P)
            desvio = P - (pivo(P) if callable(pivo) else np.broadcast_to(np.asarray(pivo, float), P.shape))
            por_vertice = lambda v: np.broadcast_to(v(P) if callable(v) else v, n)  # noqa: E731
            cor = np.stack([por_vertice(v) for v in (balanco, tom, ao, folha)], 1)
            self.partes[nivel].append((P, unit(N), UV, np.column_stack([desvio, np.full(n, w)]), (cor.clip(0, 1) * 255).round(), F))

    def nivel(self, k):
        base, saida = 0, [[] for _ in range(6)]
        for parte in self.partes[k]:
            for lista, a in zip(saida, (*parte[:5], parte[5] + base)):
                lista.append(a)
            base += len(parte[0])
        return [np.concatenate(a) for a in saida]


# ------------------------------------------------------------------------------------------------ elementos

def carta(centro, para_cima, normal, largura, altura, casa, dobra=0.0, pe=0.12):
    """Retângulo com um ramo desenhado, preso pelo pé. `dobra` afunda as bordas e ele deixa de ser uma placa."""
    from folhas import uv
    y = unit(para_cima)
    x = unit(np.cross(y, normal))
    z = np.cross(x, y)
    c = np.asarray(centro, float) - y * altura * pe
    colunas = (-0.5, 0.0, 0.5) if dobra else (-0.5, 0.5)
    P, UV = [], []
    for v in (0.0, 1.0):
        for u in colunas:
            P.append(c + x * u * largura + y * v * altura - z * abs(u) * 2 * dobra * largura)
            UV.append(uv(casa, u + 0.5, v))
    n = len(colunas)
    F = [t for i in range(n - 1) for t in ((i, i + 1, n + i), (i + 1, n + i + 1, n + i))]
    P = np.array(P)
    return P, np.broadcast_to(z, P.shape).copy(), np.array(UV), np.array(F)


def fita(eixo, lado, larguras, casa, u0=0.0, u1=1.0, v0=0.0, v1=1.0, ponta=True, frente=None):
    """Lâmina ao longo de `eixo` (n pontos). Com `ponta`, o último ponto fecha em um vértice só."""
    from folhas import uv
    eixo, larguras = np.asarray(eixo, float), np.asarray(larguras, float)
    n = len(eixo)
    lado = np.broadcast_to(np.asarray(lado, float), eixo.shape)
    t = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(eixo, axis=0), axis=1))])
    t = t / t[-1]
    P, UV, F, dono = [], [], [], []
    for i in range(n):
        v = v0 + (v1 - v0) * t[i]
        if ponta and i == n - 1:
            P.append(eixo[i]); UV.append(uv(casa, (u0 + u1) / 2, v)); dono.append(i)
            F.append((2 * i - 2, 2 * i - 1, 2 * i))
            break
        P += [eixo[i] - lado[i] * larguras[i] / 2, eixo[i] + lado[i] * larguras[i] / 2]
        UV += [uv(casa, u0, v), uv(casa, u1, v)]
        dono += [i, i]
        if i:
            a = 2 * i
            F += [(a - 2, a - 1, a), (a - 1, a + 1, a)]
    dono = np.array(dono)
    rumo = np.gradient(eixo, axis=0)
    N = unit(np.cross(lado, rumo))[dono]
    if frente is not None:
        N = unit(N * 0.45 + np.asarray(frente, float))
    return np.array(P), N, np.array(UV), np.array(F), eixo[dono]


def tubo(eixo, raios, faces, casa, voltas=1.0, tampa=None):
    """Caule ou tronco. A casa vai e volta `voltas` vezes em torno, virando sempre num vértice, e uma vez na altura."""
    from folhas import uv
    eixo, raios = np.asarray(eixo, float), np.asarray(raios, float)
    n = len(eixo)
    rumo = unit(np.gradient(eixo, axis=0))
    x = unit(np.cross(rumo, [0.0, 0.31, 0.95]))
    z = np.cross(rumo, x)
    a = np.linspace(0, 2 * np.pi, faces + 1)
    fora = np.cos(a)[None, :, None] * x[:, None] + np.sin(a)[None, :, None] * z[:, None]
    P = eixo[:, None] + fora * raios[:, None, None]
    ao_longo = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(eixo, axis=0), axis=1))])
    ao_longo = ao_longo / ao_longo[-1]
    passo = np.arange(faces + 1) / max(1, round(faces / (2 * voltas)))
    UV = np.stack([uv(casa, 1 - np.abs((passo + 1) % 2 - 1), np.full(faces + 1, v)) for v in ao_longo])
    F = []
    for i in range(n - 1):
        for k in range(faces):
            p, q = i * (faces + 1) + k, (i + 1) * (faces + 1) + k
            F += [(p, q, p + 1), (p + 1, q, q + 1)]
    P, N, UV, F = P.reshape(-1, 3), fora.reshape(-1, 3), UV.reshape(-1, 2), np.array(F)
    if tampa:
        base = len(P)
        P = np.concatenate([P, eixo[-1:], eixo[-1] + fora[-1] * raios[-1]])
        N = np.concatenate([N, np.repeat(rumo[-1:], faces + 2, 0)])
        UV = np.concatenate([UV, uv(tampa, [0.5], [0.5]), uv(tampa, 0.5 + 0.48 * np.cos(a), 0.5 + 0.48 * np.sin(a))])
        F = np.concatenate([F, [(base, base + 2 + k, base + 1 + k) for k in range(faces)]])
    return P, N, UV, F


# ------------------------------------------------------------------------------------------------ arquivo

def gravar(caminho, niveis):
    """GLB sem esqueleto, uma malha por nível, nos atributos que o LoadModel da raylib lê."""
    dados, vistas, acessores, malhas = bytearray(), [], [], []

    def acessor(a, tipo, componente, forma, alvo=34962, **extras):
        a = np.ascontiguousarray(a, dtype=tipo)
        while len(dados) % 4:
            dados.append(0)
        vistas.append({"buffer": 0, "byteOffset": len(dados), "byteLength": a.nbytes, "target": alvo})
        dados.extend(a.tobytes())
        acessores.append({"bufferView": len(vistas) - 1, "componentType": componente, "count": len(a), "type": forma, **extras})
        return len(acessores) - 1

    for k, (P, N, UV, T, cor, F) in enumerate(niveis):
        assert len(P) < 65536
        P = P.astype(np.float32)
        malhas.append({"name": f"lod{k}", "primitives": [{"material": 0, "attributes": {
            "POSITION": acessor(P, np.float32, 5126, "VEC3", min=P.min(0).tolist(), max=P.max(0).tolist()),
            "NORMAL": acessor(N, np.float32, 5126, "VEC3"),
            "TEXCOORD_0": acessor(UV, np.float32, 5126, "VEC2"),
            "TANGENT": acessor(T, np.float32, 5126, "VEC4"),
            "COLOR_0": acessor(cor, np.uint8, 5121, "VEC4", normalized=True),
        }, "indices": acessor(F.reshape(-1), np.uint16, 5123, "SCALAR", 34963)}]})
    doc = {"asset": {"version": "2.0", "generator": "TerraForma tools/plantas"}, "scene": 0,
           "scenes": [{"nodes": list(range(len(malhas)))}], "nodes": [{"mesh": k} for k in range(len(malhas))], "meshes": malhas,
           "materials": [{"name": "planta", "pbrMetallicRoughness": {"metallicFactor": 0.0}}],
           "accessors": acessores, "bufferViews": vistas, "buffers": [{"byteLength": len(dados)}]}
    texto = json.dumps(doc, separators=(",", ":")).encode()
    texto += b" " * (-len(texto) % 4)
    dados += b"\0" * (-len(dados) % 4)
    with open(Path(caminho), "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(texto) + 8 + len(dados)))
        f.write(struct.pack("<II", len(texto), 0x4E4F534A) + texto)
        f.write(struct.pack("<II", len(dados), 0x004E4942) + dados)


def polar(angulo, inclina):
    """Direção: `angulo` em volta, `inclina` a partir da vertical, em radianos."""
    return np.array([math.cos(angulo) * math.sin(inclina), math.cos(inclina), math.sin(angulo) * math.sin(inclina)])
