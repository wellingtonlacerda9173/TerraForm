"""Forja: gerador de personagens por campos de distância. Ver ../README.md."""

import os
import tempfile

# O cache do numba iria para __pycache__ dentro do projeto; fora dele não suja o repositório.
os.environ.setdefault("NUMBA_CACHE_DIR", os.path.join(tempfile.gettempdir(), "forja_numba"))


def prioridade_baixa():
    """Cede a vez a quem estiver usando a máquina."""
    if os.name == "nt":
        import ctypes
        abaixo_do_normal = 0x4000
        ctypes.windll.kernel32.SetPriorityClass(ctypes.windll.kernel32.GetCurrentProcess(), abaixo_do_normal)
    else:
        os.nice(10)
