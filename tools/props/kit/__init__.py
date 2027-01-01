"""Kit dos objetos de engenharia: malha dura com chanfro, detalhes comuns e saída em GLB. Ver ../README.md."""

import sys
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "characters"))        # a forja dos personagens
