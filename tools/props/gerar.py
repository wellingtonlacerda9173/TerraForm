"""Gera os modelos dos objetos de engenharia.

    python -I tools/props/gerar.py [nome...] [--saida pasta] [--rascunho]

Sem nomes, gera todos. Ver README.md."""

import argparse
import fnmatch
import sys
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))

import kit  # noqa: E402,F401  (acha a forja dos personagens)
from forja import prioridade_baixa  # noqa: E402
from kit.saida import MODELOS, QUALIDADE, SAIDA, gravar  # noqa: E402

for _roteiro in ("base", "modulos", "equipamento", "rover", "campanha", "ruinas", "posto", "ato3", "ato4"):
    if (Path(__file__).resolve().parent / f"{_roteiro}.py").exists():
        __import__(_roteiro)

if __name__ == "__main__":
    a = argparse.ArgumentParser()
    a.add_argument("nomes", nargs="*", help="aceita curinga: base_*")
    a.add_argument("--saida", default=str(SAIDA))
    a.add_argument("--rascunho", action="store_true", help="oclusão grosseira, para ver a forma depressa")
    a = a.parse_args()
    if a.rascunho:
        QUALIDADE.update(direcoes=20, pontos=60_000)
    prioridade_baixa()
    escolhidos = [n for n in MODELOS if not a.nomes or any(fnmatch.fnmatch(n, p) for p in a.nomes)]
    total = [gravar(n, a.saida) for n in escolhidos]
    print(f"{len(total)} modelos, {sum(t[0] for t in total)} / {sum(t[1] for t in total)} triângulos")
