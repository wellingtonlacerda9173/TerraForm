"""Gera texturas, modelos de cenario e creditos a partir de fontes CC0.

    python -m venv .venv && .venv/Scripts/pip install -r tools/assets/requirements.txt
    .venv/Scripts/python -I tools/assets/build_environment.py --previews <pasta>
"""
import argparse
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import numpy as np
from PIL import Image

import preview
import props
import textures
from fetch import Cache
from mesh import read_glb

ASSETS = Path(__file__).resolve().parents[2] / "assets"
LIMITS = {"stone": (300, 600, 120), "other": (2500, 600, 120)}
DIMENSIONS = {"boulder": (1.2, 3.55), "outcrop": (5, 12.1), "stone": (0.15, 0.51), "crate": (0.4, 1.3),
              "barrel": (0.5, 1.2), "container": (5.5, 6.5), "debris": (1.5, 4.5)}


def seam_ratio(data):
    """Salto na borda de repeticao comparado ao salto tipico entre colunas/linhas vizinhas."""
    worst = 0.0
    for axis in (0, 1):
        rolled = np.moveaxis(data.astype(np.float32), axis, 0)
        inner = np.abs(np.diff(rolled, axis=0)).mean(axis=tuple(range(1, rolled.ndim)))
        worst = max(worst, float(np.abs(rolled[0] - rolled[-1]).mean() / max(np.percentile(inner, 99), 1e-3)))
    return worst


def validate(assets: Path):
    errors = []
    for folder, specs in (("terrain", textures.TERRAIN), ("build", textures.BUILD)):
        for name in specs:
            for suffix, mode in (("albedo.jpg", "RGB"), ("nrh.png", "RGBA")):
                image = Image.open(assets / "textures" / folder / f"{name}_{suffix}")
                ratio = seam_ratio(np.asarray(image))
                if image.size != (1024, 1024) or image.mode != mode:
                    errors.append(f"{name}_{suffix}: {image.size} {image.mode}")
                if ratio > 1.5:
                    errors.append(f"{name}_{suffix}: emenda {ratio:.2f}")
    for name in props.PROPS:
        lods, _, _ = read_glb(assets / "models" / "props" / f"{name}.glb")
        limits = LIMITS["stone" if name.startswith("stone") else "other"]
        if list(lods) != ["lod0", "lod1", "lod2"]:
            errors.append(f"{name}: malhas {list(lods)}")
        for (level, lod), limit in zip(lods.items(), limits):
            if lod.triangles > limit or len(lod.position) >= 65000 or not lod.triangles:
                errors.append(f"{name} {level}: {lod.triangles} tris, {len(lod.position)} vertices")
            if abs(lod.position[:, 1].min()) > 1e-3:
                errors.append(f"{name} {level}: base em y={lod.position[:, 1].min():.3f}")
        largest = np.ptp(lods["lod0"].position, axis=0).max()
        low, high = DIMENSIONS[name.rsplit("_", 1)[0]]
        if not low * 0.98 <= largest <= high * 1.02:
            errors.append(f"{name}: maior dimensao {largest:.2f} m")
    files = [p for d in (assets / "textures", assets / "models" / "props") for p in d.rglob("*") if p.is_file()]
    total = sum(p.stat().st_size for p in files)
    errors += [f"{p.name}: acima de 10 MB" for p in files if p.stat().st_size > 10e6]
    if total > 70e6:
        errors.append(f"pacote com {total / 1e6:.1f} MB")
    print(f"validacao: {len(files)} arquivos, {total / 1e6:.1f} MB, {len(errors)} erro(s)")
    print("\n".join(errors))
    return not errors


def credits(cache: Cache, assets: Path):
    def row(file, origin):
        kind, asset = origin
        if kind == "synth":
            return f"| {file} | gerado por codigo (synth.py) | projeto TerraForm | - | CC0 1.0 |"
        if kind == "ph":
            return f"| {file} | {asset} | {cache.authors(asset)} | https://polyhaven.com/a/{asset} | CC0 1.0 |"
        return f"| {file} | {asset} | ambientCG (Lennart Demes) | https://ambientcg.com/view?id={asset} | CC0 1.0 |"

    lines = ["# Creditos dos assets de cenario", "",
             "Gerado por `tools/assets/build_environment.py`. Arquivos processados (cor, escala, LOD, atlas).", "",
             "| Arquivo final | Nome original | Autor | URL | Licenca |", "|---|---|---|---|---|"]
    for folder, specs in (("terrain", textures.TERRAIN), ("build", textures.BUILD)):
        for name, spec in specs.items():
            for key in ("source", "veins"):
                if key in spec:
                    lines.append(row(f"textures/{folder}/{name}_albedo.jpg, _nrh.png", spec[key]))
    for name, spec in props.PROPS.items():
        file = f"models/props/{name}.glb"
        if "source" in spec:
            lines.append(row(file, ("ph", spec["source"])))
        else:
            lines.append(f"| {file} | gerado por codigo (procedural.py), usa materiais de textures/build | "
                         "projeto TerraForm | - | CC0 1.0 |")
    # As bibliotecas do jogo sao escritas a mao no fim do arquivo.
    target = assets / "CREDITS.md"
    old = target.read_text(encoding="utf8") if target.exists() else ""
    libraries = "\n" + old[old.index("## Bibliotecas"):] if "## Bibliotecas" in old else ""
    target.write_text("\n".join(lines) + "\n" + libraries, encoding="utf8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cache", type=Path, default=Path(tempfile.gettempdir()) / "terraform-cc0")
    parser.add_argument("--previews", type=Path)
    parser.add_argument("--only", choices=("textures", "props", "check"))
    parser.add_argument("--names", nargs="*", help="limita a geracao a estes props")
    args = parser.parse_args()
    cache = Cache(args.cache.resolve())

    if args.only in (None, "textures"):
        textures.build_all(cache, ASSETS)
    if args.only in (None, "props"):
        props.build_all(cache, ASSETS, args.names)
    credits(cache, ASSETS)
    ok = validate(ASSETS)
    if args.previews:
        args.previews.mkdir(parents=True, exist_ok=True)
        preview.textures_sheets(ASSETS, args.previews)
        preview.props_sheet(ASSETS, args.previews)
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
