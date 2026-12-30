"""Helena: o mesmo traje do jogador, com outra cor. Troca o laranja pelo verde-mar e a lona cinza por azul-petroleo.

    python -I tools/characters/helena.py [entrada astronaut.glb] [saida helena.glb]"""

import json
import shutil
import struct
import sys
from pathlib import Path

import numpy as np

PASTA = Path(__file__).resolve().parents[2] / "assets" / "models" / "characters"
entrada = Path(sys.argv[1]) if len(sys.argv) > 1 else PASTA / "astronaut.glb"
saida = Path(sys.argv[2]) if len(sys.argv) > 2 else PASTA / "helena.glb"


def tingir(rgb, vidro):
    """Matiz por matiz, em 0..1. A oclusao mora no alfa e nao muda; o visor tambem nao."""
    alto, baixo = rgb.max(1), rgb.min(1)
    cor = (alto - baixo) / np.maximum(alto, 1e-3)
    laranja = (rgb[:, 0] > rgb[:, 1]) & (rgb[:, 1] > rgb[:, 2]) & (cor > 0.70) & ~vidro
    lona = (alto < 0.34) & (alto > 0.20) & (cor < 0.25) & ~vidro
    novo = rgb.copy()
    novo[laranja] = np.outer(alto[laranja] / 0.82, (0.07, 0.50, 0.47))
    novo[lona] = np.outer(alto[lona] / 0.28, (0.15, 0.24, 0.31))
    return novo


dados = bytearray(entrada.read_bytes())
n = struct.unpack_from("<I", dados, 12)[0]
j = json.loads(dados[20:20 + n])
bloco = 20 + n + 8


def vista(indice, tipo, colunas):
    a = j["accessors"][indice]
    v = j["bufferViews"][a["bufferView"]]
    onde = bloco + v.get("byteOffset", 0) + a.get("byteOffset", 0)
    return np.frombuffer(dados, tipo, a["count"] * colunas, onde).reshape(-1, colunas)


for malha in j["meshes"]:
    for p in malha["primitives"]:
        cor = vista(p["attributes"]["COLOR_0"], np.uint8, 4)
        material = (vista(p["attributes"]["TEXCOORD_0"], np.float32, 2)[:, 0] * 16).astype(int)
        cor[:, :3] = np.clip(tingir(cor[:, :3] / 255.0, np.isin(material, (3, 5))) * 255 + 0.5, 0, 255).astype(np.uint8)
saida.write_bytes(dados)
encaixes = entrada.with_name(entrada.stem + ".sockets.json")
if encaixes.exists():
    shutil.copyfile(encaixes, saida.with_name(saida.stem + ".sockets.json"))
print(saida, len(dados))
