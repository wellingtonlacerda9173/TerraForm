"""Gera as plantas: assets/models/plants/*.glb e assets/textures/plants/leaves.png.

    python -I tools/plantas/gerar.py [nome...] [--saida pasta/assets] [--sem-atlas]

Tudo é desenhado por código (numpy e Pillow); nada é baixado. A mesma entrada dá sempre o mesmo arquivo."""

import argparse
import fnmatch
import sys
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))

from especies import ESPECIES  # noqa: E402
from folhas import desenhar  # noqa: E402
from malha import gravar  # noqa: E402

if __name__ == "__main__":
    a = argparse.ArgumentParser()
    a.add_argument("nomes", nargs="*", help="aceita curinga: tree_*")
    a.add_argument("--saida", default=str(Path(__file__).resolve().parents[2] / "assets"))
    a.add_argument("--sem-atlas", action="store_true")
    a = a.parse_args()
    modelos, texturas = Path(a.saida) / "models/plants", Path(a.saida) / "textures/plants"
    for pasta in (modelos, texturas):
        pasta.mkdir(parents=True, exist_ok=True)
    if not a.sem_atlas:
        desenhar().save(texturas / "leaves.png", optimize=True)
    for nome, (f, limites) in ESPECIES.items():
        if a.nomes and not any(fnmatch.fnmatch(nome, p) for p in a.nomes):
            continue
        planta = f()
        niveis = [planta.nivel(k) for k in range(3)]
        gravar(modelos / f"{nome}.glb", niveis)
        tri = [len(n[5]) for n in niveis]
        lo, hi = niveis[0][0].min(0), niveis[0][0].max(0)
        print(f"{nome:12s} tri {tri}  vert {[len(n[0]) for n in niveis]}  x {lo[0]:.2f}..{hi[0]:.2f}  y {lo[1]:.2f}..{hi[1]:.2f}  z {lo[2]:.2f}..{hi[2]:.2f}")
        assert all(t <= m for t, m in zip(tri, limites)), f"{nome}: passou do limite {limites}"
