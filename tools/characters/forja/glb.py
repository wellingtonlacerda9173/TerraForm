"""Exportação GLB no formato que o carregador do raylib 5.5 aceita, mais o JSON de encaixes.

O que o raylib exige (rmodels.c, LoadGLTF):
- um skin só; a pose de ligação sai da transformação dos nós, não das matrizes inversas;
- a transformação do nó da malha é aplicada aos vértices, então ela fica na identidade;
- índices de 16 bits e, portanto, menos de 65536 vértices por malha;
- nome de malha não é guardado: o nível de detalhe é a posição (0 = lod0, 1 = lod1);
- nó que não é osso é descartado: por isso os encaixes também saem em `<nome>.sockets.json`.
"""

from __future__ import annotations

import json
import struct
from pathlib import Path

import numpy as np

from .esqueleto import Esqueleto, quaternio

_TIPO = {"f": (5126, np.float32), "B": (5121, np.uint8), "H": (5123, np.uint16)}


class _Binario:
    def __init__(self):
        self.dados = bytearray()
        self.vistas, self.acessores = [], []

    def acessor(self, a, letra, tipo, alvo=34962, normalizado=False, limites=False):
        comp, dt = _TIPO[letra]
        a = np.ascontiguousarray(a, dtype=dt)
        while len(self.dados) % 4:
            self.dados.append(0)
        vista = {"buffer": 0, "byteOffset": len(self.dados), "byteLength": a.nbytes}
        if alvo:
            vista["target"] = alvo
        self.vistas.append(vista)
        self.dados += a.tobytes()
        ac = {"bufferView": len(self.vistas) - 1, "componentType": comp, "count": len(a), "type": tipo}
        if normalizado:
            ac["normalized"] = True
        if limites:
            ac["min"], ac["max"] = a.min(axis=0).tolist(), a.max(axis=0).tolist()
        self.acessores.append(ac)
        return len(self.acessores) - 1


def _lista(v, casas=7):
    return [round(float(x), casas) for x in v]


def exportar(caminho, esq: Esqueleto, malhas):
    """Grava `caminho` (.glb) e, ao lado, `<nome>.sockets.json`."""
    caminho = Path(caminho)
    caminho.parent.mkdir(parents=True, exist_ok=True)
    b = _Binario()
    nos, primitivas = [], []
    n_malhas, n_ossos = len(malhas), len(esq.ossos)

    for i, m in enumerate(malhas):
        if len(m.P) >= 65536:
            raise ValueError(f"{m.nome}: {len(m.P)} vértices não cabem em índices de 16 bits")
        atributos = {
            "POSITION": b.acessor(m.P, "f", "VEC3", limites=True),
            "NORMAL": b.acessor(m.N, "f", "VEC3"),
            "TEXCOORD_0": b.acessor(m.UV, "f", "VEC2"),
            "COLOR_0": b.acessor(m.cor, "B", "VEC4", normalizado=True),
            "JOINTS_0": b.acessor(m.J, "B", "VEC4"),
            "WEIGHTS_0": b.acessor(m.W, "f", "VEC4"),
        }
        primitivas.append({"name": m.nome, "primitives": [{
            "attributes": atributos, "indices": b.acessor(m.I.reshape(-1), "H", "SCALAR", 34963), "material": 0}]})
        nos.append({"name": m.nome, "mesh": i, "skin": 0})

    for o in esq.ossos:
        t, R = esq.local(o)
        nos.append({"name": o.nome, "translation": _lista(t), "rotation": _lista(quaternio(R))})
    for e in esq.encaixes:
        t, R = esq.local(e)
        nos.append({"name": e.nome, "translation": _lista(t), "rotation": _lista(quaternio(R))})

    raizes = []
    for j, o in enumerate(esq.ossos):
        if o.pai is None:
            raizes.append(n_malhas + j)
        else:
            nos[n_malhas + esq.indice(o.pai)].setdefault("children", []).append(n_malhas + j)
    for j, e in enumerate(esq.encaixes):
        nos[n_malhas + esq.indice(e.osso)].setdefault("children", []).append(n_malhas + n_ossos + j)

    inversas = np.zeros((n_ossos, 16), dtype=np.float32)
    for j, o in enumerate(esq.ossos):
        M = np.eye(4)
        M[:3, :3], M[:3, 3] = o.R.T, -o.R.T @ o.cabeca
        inversas[j] = M.T.ravel()
    ibm = b.acessor(inversas, "f", "MAT4", alvo=None)

    doc = {
        "asset": {"version": "2.0", "generator": "TerraForma tools/characters"},
        "scene": 0,
        "scenes": [{"nodes": list(range(n_malhas)) + raizes}],
        "nodes": nos,
        "meshes": primitivas,
        "skins": [{"name": caminho.stem, "skeleton": raizes[0], "inverseBindMatrices": ibm,
                   "joints": list(range(n_malhas, n_malhas + n_ossos))}],
        "materials": [{"name": "personagem", "pbrMetallicRoughness": {
            "baseColorFactor": [1, 1, 1, 1], "metallicFactor": 0.0, "roughnessFactor": 0.75}}],
        "accessors": b.acessores,
        "bufferViews": b.vistas,
        "buffers": [{"byteLength": len(b.dados)}],
    }
    texto = json.dumps(doc, separators=(",", ":"), ensure_ascii=False).encode()
    texto += b" " * (-len(texto) % 4)
    dados = bytes(b.dados) + b"\0" * (-len(b.dados) % 4)
    with open(caminho, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(texto) + 8 + len(dados)))
        f.write(struct.pack("<II", len(texto), 0x4E4F534A) + texto)
        f.write(struct.pack("<II", len(dados), 0x004E4942) + dados)
    if esq.encaixes:
        gravar_encaixes(caminho.with_suffix(".sockets.json"), caminho.name, esq)


def gravar_encaixes(caminho, modelo, esq: Esqueleto):
    itens = []
    for e in esq.encaixes:
        t, R = esq.local(e)
        itens.append({"name": e.nome, "bone": e.osso, "bone_index": esq.indice(e.osso),
                      "position": _lista(t, 5), "rotation": _lista(quaternio(R), 6), **e.extras})
    linhas = ",\n".join("    " + json.dumps(i, ensure_ascii=False) for i in itens)
    Path(caminho).write_text(f'{{\n  "model": "{modelo}",\n  "sockets": [\n{linhas}\n  ]\n}}\n', encoding="utf-8")


def ler(caminho):
    """Lê de volta um GLB gerado aqui: (documento, função que devolve cada acessor em numpy)."""
    bruto = Path(caminho).read_bytes()
    n = struct.unpack_from("<I", bruto, 12)[0]
    doc = json.loads(bruto[20:20 + n])
    ini = 20 + n + 8
    larg = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}
    dts = {5126: np.float32, 5121: np.uint8, 5123: np.uint16}

    def acessor(i):
        a = doc["accessors"][i]
        v = doc["bufferViews"][a["bufferView"]]
        return np.frombuffer(bruto, dts[a["componentType"]], a["count"] * larg[a["type"]],
                             ini + v["byteOffset"]).reshape(a["count"], -1)

    return doc, acessor


def conferir(caminho, altura=None, max_triangulos=None):
    """Valida a convenção por vértice e os limites do raylib. Levanta AssertionError se algo destoa."""
    doc, ac = ler(caminho)
    assert len(doc["skins"]) == 1, "o raylib só lê um skin"
    n_ossos = len(doc["skins"][0]["joints"])
    resumo = []
    for i, m in enumerate(doc["meshes"]):
        (p,) = m["primitives"]
        a = p["attributes"]
        P, N, UV, C, J, W = (ac(a[k]) for k in ("POSITION", "NORMAL", "TEXCOORD_0", "COLOR_0", "JOINTS_0", "WEIGHTS_0"))
        I = ac(p["indices"]).reshape(-1, 3)
        assert len(P) < 65536 and I.max() < len(P), f"{m['name']}: índices"
        assert np.isfinite(P).all() and np.isfinite(N).all(), f"{m['name']}: valores inválidos"
        assert np.abs(np.linalg.norm(N, axis=1) - 1).max() < 1e-3, f"{m['name']}: normal sem norma 1"
        assert np.abs(W.sum(axis=1) - 1).max() < 1e-3, f"{m['name']}: pesos não somam 1"
        assert J.max() < n_ossos, f"{m['name']}: osso inexistente"
        mat = UV[:, 0] * 16 - 0.5
        assert np.abs(mat - np.round(mat)).max() < 1e-3 and mat.min() > -0.5 and mat.max() < 15.5, "material"
        assert 0 <= UV[:, 1].min() and UV[:, 1].max() <= 1, "sujeira fora de 0..1"
        if i == 0 and altura:
            assert abs(P[:, 1].min()) < 0.006 and abs(P[:, 1].max() - altura) < 0.012, (
                f"altura {P[:, 1].min():.3f}..{P[:, 1].max():.3f}")
        if i == 0 and max_triangulos:
            assert len(I) <= max_triangulos, f"{len(I)} triângulos"
        resumo.append((m["name"], len(I), len(P), P.min(axis=0).round(3).tolist(), P.max(axis=0).round(3).tolist(),
                       sorted(set(np.round(mat).astype(int).tolist())), round(float(C[:, 3].mean()), 1)))
    return resumo
