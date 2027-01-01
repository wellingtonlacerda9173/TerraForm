"""Mede o que ja' esta' pronto: assets/sounds por grupo, ou as misturas que o teste som/mistura_de_conferencia grava.

    python -I medir.py <pasta com .ogg ou .wav> [pasta dos espectrogramas]

Volume em LUFS (BS.1770), pico, silencio no inicio, emenda dos lacos (1 e' comum, 8 estala) e quanto da energia passa de
6 kHz. Sai com erro se algum arquivo estourar, estalar na volta ou chiar.
"""
import pathlib
import sys

if not sys.flags.isolated:
    raise SystemExit("rode com python -I")
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))

import numpy as np

import sinal


def grupo(caminho):
    nome = caminho.stem
    if caminho.parent.name == "music":
        return "musica: " + nome.split("_")[0]
    for inicio, qual in (("loop_", "laco"), ("mistura", "mistura"), ("step", "passo"), ("land", "passo"), ("ui_", "interface"), ("radio", "interface"),
                         ("creature", "criatura"), ("guardian", "criatura"), ("laser", "arma"), ("rover", "rover")):
        if nome.startswith(inicio):
            return qual
    return "mundo e corpo"


def main():
    pasta = pathlib.Path(sys.argv[1])
    figuras = pathlib.Path(sys.argv[2]) if len(sys.argv) > 2 else None
    grupos, falhas = {}, []
    for caminho in sorted(p for p in pasta.rglob("*") if p.suffix in (".ogg", ".wav")):
        dados = sinal.ler(caminho)
        m = sinal.medidas(dados)
        qual = grupo(caminho)
        grupos.setdefault(qual, []).append(m)
        defeitos = [d for d, sim in (("estoura", m["pico_db"] > -0.1), ("achatado", m["amostras_no_teto"] > 25), ("chia", m["agudo"] > 0.35),
                                     ("estala na volta", qual == "laco" and m["emenda"] > 4)) if sim]
        falhas += [f"{caminho.name}: {', '.join(defeitos)}"] if defeitos else []
        if qual == "mistura":
            blocos = sinal.lufs_blocos(dados, janela=3.0, passo=1.0)
            print(f"{caminho.name}: {m['lufs']:.1f} LUFS, trechos de 3 s entre {blocos.min():.1f} e {blocos.max():.1f}, pico {m['pico_db']:.1f} dB, "
                  f"agudo {100 * m['agudo']:.0f}%, maior salto entre amostras {np.abs(np.diff(dados, axis=0)).max():.2f}")
        if figuras:
            figuras.mkdir(parents=True, exist_ok=True)
            sinal.espectrograma(dados, figuras / (caminho.stem + ".png"), f"{caminho.name}  {m['lufs']:.1f} LUFS  pico {m['pico_db']:.1f} dB")
    print(f"{'grupo':22s} {'n':>3s} {'LUFS min/media/max':>24s} {'pico':>6s} {'agudo':>6s} {'emenda':>7s} {'segundos':>9s}")
    for qual, ms in sorted(grupos.items()):
        v = [m["lufs"] for m in ms]
        emenda = f"{max(m['emenda'] for m in ms):.1f}" if qual == "laco" else "-"
        print(f"{qual:22s} {len(ms):3d} {min(v):8.1f}{np.mean(v):8.1f}{max(v):8.1f} {max(m['pico_db'] for m in ms):6.1f} {100 * max(m['agudo'] for m in ms):5.0f}% "
              f"{emenda:>7s} {sum(m['segundos'] for m in ms):9.1f}")
    print("\n".join(falhas) or "nenhum defeito")
    return 1 if falhas else 0


if __name__ == "__main__":
    sys.exit(main())
