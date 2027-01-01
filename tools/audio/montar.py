"""Gera assets/sounds a partir das gravacoes originais e confere cada arquivo.

    python -I montar.py <pasta dos originais> <pasta assets> [filtro]

As receitas ficam em receitas.py. Cada original mora numa pasta propria com um info.json (titulo, autor, url, licenca);
so' entra o que diz CC0. Reescreve tambem a secao de sons de assets/CREDITS.md.
"""
import json
import pathlib
import sys

# Os originais vem da rede: isolado, nada que esteja na pasta deles ou na corrente e' importado.
if not sys.flags.isolated:
    raise SystemExit("rode com python -I")
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))

import numpy as np
from scipy import signal

import sinal
from receitas import ALVO, LACOS, MUSICA, TOQUES

TETO = 10 ** (-1.5 / 20)
MARCA = "## Sons e musica"


def original(raiz, pasta, trecho=""):
    """O audio da pasta cujo nome contem `trecho`; exige um so' candidato."""
    tipos = (".wav", ".ogg", ".flac", ".mp3")
    achados = sorted(p for p in (raiz / pasta).rglob("*") if p.suffix.lower() in tipos and trecho.lower() in p.name.lower())
    exatos = [p for p in achados if p.stem.lower() == trecho.lower()]
    achados = exatos or achados
    if not achados or (len({p.stem for p in achados}) > 1):
        raise SystemExit(f"{pasta}: '{trecho}' casa com {[p.name for p in achados][:6]}")
    return achados[0]


def credito(raiz, pasta):
    info = json.loads((raiz / pasta / "info.json").read_text(encoding="utf8"))
    if "CC0" not in info["licenca"].upper().replace(" ", ""):
        raise SystemExit(f"{pasta}: licenca {info['licenca']!r} nao e' CC0")
    return info


def rampas(x, entrada, saida):
    """Cosseno: some sem degrau nas pontas."""
    x = x.copy()
    for n, fim in ((int(entrada * sinal.TAXA), False), (int(saida * sinal.TAXA), True)):
        n = min(n, len(x))
        if n:
            r = (0.5 - 0.5 * np.cos(np.linspace(0, np.pi, n)))[:, None]
            if fim:
                x[-n:] *= r[::-1]
            else:
                x[:n] *= r
    return x


def filtrar(x, graves, agudos):
    if graves:
        x = signal.sosfiltfilt(signal.butter(2, graves, "hp", fs=sinal.TAXA, output="sos"), x, axis=0)
    if agudos:
        x = signal.sosfiltfilt(signal.butter(2, agudos, "lp", fs=sinal.TAXA, output="sos"), x, axis=0)
    return x


def no_volume(x, alvo):
    """Leva ao alvo do grupo; pico que passaria do teto desce por um limitador lento, sem achatar a onda."""
    x = x * 10 ** ((alvo - sinal.lufs(x)) / 20)
    pico = np.abs(x).max(axis=1)
    if pico.max() <= TETO:
        return x
    n = int(0.005 * sinal.TAXA) | 1
    from scipy.ndimage import minimum_filter1d, uniform_filter1d
    ganho = np.minimum(1.0, TETO / np.maximum(pico, 1e-9))
    ganho = uniform_filter1d(minimum_filter1d(ganho, 2 * n + 1), n)
    return x * ganho[:, None]


def esticar(x, vezes, janela=0.35):
    """Paulstretch: a nota vira textura. Cada janela guarda o espectro e sorteia a fase (semente fixa)."""
    sorte = np.random.default_rng(312)
    n = int(janela * sinal.TAXA) // 2 * 2
    w = (1 - np.linspace(-1, 1, n) ** 2) ** 1.25
    passo = n // 2
    total = int(len(x) * vezes) // passo
    fora = np.zeros((total * passo + n, x.shape[1]))
    for k in range(total):
        a = int(k * passo / vezes)
        p = x[a:a + n]
        if len(p) < n:
            break
        for c in range(x.shape[1]):
            e = np.abs(np.fft.rfft(p[:, c] * w))
            fora[k * passo:k * passo + n, c] += np.fft.irfft(e * np.exp(2j * np.pi * sorte.random(len(e))), n) * w
    return fora[:total * passo]


def fechar_laco(x, cruzamento):
    """O fim se mistura ao comeco com potencia constante: a volta nao tem emenda."""
    n = int(cruzamento * sinal.TAXA)
    r = np.linspace(0, np.pi / 2, n)[:, None]
    corpo = x[:-n].copy()
    corpo[:n] = x[:n] * np.sin(r) + x[-n:] * np.cos(r)
    return corpo


def sem_silencio(x, limiar=0.02):
    forte = np.nonzero(np.abs(x).max(axis=1) > limiar * np.abs(x).max())[0]
    return x[max(forte[0] - int(0.002 * sinal.TAXA), 0):forte[-1] + 1]


def preparar(raiz, r):
    x = sinal.ler(original(raiz, r["de"], r.get("arquivo", "")))
    a, b = r.get("trecho", (0, len(x) / sinal.TAXA))
    x = x[int(a * sinal.TAXA):int(b * sinal.TAXA)]
    if r.get("tom", 1.0) != 1.0:
        x = signal.resample(x, int(len(x) / r["tom"]), axis=0)
    if r.get("esticar"):
        x = esticar(x, r["esticar"])
    x = filtrar(x, r.get("graves", 25), r.get("agudos"))
    if r.get("mono"):
        x = x.mean(axis=1, keepdims=True)
    return x


def acusar(nome, m, laco, longo):
    falhas = []
    if m["pico_db"] > -0.5:
        falhas.append(f"pico {m['pico_db']:.1f} dB")
    if m["amostras_no_teto"] > 3:
        falhas.append(f"{m['amostras_no_teto']} amostras achatadas")
    if not laco and not longo and m["silencio_inicio_ms"] > 15:
        falhas.append(f"{m['silencio_inicio_ms']:.0f} ms mudos no inicio")
    if laco and m["emenda"] > 4:
        falhas.append(f"emenda {m['emenda']:.1f}")
    if m["agudo"] > 0.35:
        falhas.append(f"agudo {100 * m['agudo']:.0f}%")
    if m["dc"] > 0.01:
        falhas.append("fora do zero")
    return falhas


def main():
    raiz, assets = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
    filtro = sys.argv[3] if len(sys.argv) > 3 else ""
    usados, problemas, bytes_total = {}, 0, 0
    for tipo, tabela in (("musica", MUSICA), ("laco", LACOS), ("toque", TOQUES)):
        for nome, r in tabela.items():
            usados.setdefault(r["de"], []).append(nome)
            info = credito(raiz, r["de"])
            destino = assets / "sounds" / (nome + ".ogg")
            if filtro in nome:
                destino.parent.mkdir(parents=True, exist_ok=True)
                x = preparar(raiz, r)
                if tipo == "toque":
                    x = sem_silencio(x)
                if tipo == "laco":
                    x = fechar_laco(x, r.get("cruzamento", 1.0))
                else:
                    x = rampas(x, r.get("entrada", 0.001), r.get("saida", 0.02))
                x = no_volume(x, r.get("alvo", ALVO[r.get("grupo", tipo)]))
                sinal.gravar_ogg(destino, x, r.get("qualidade", 0.3))
                m = sinal.medidas(sinal.ler(destino))
                falhas = acusar(nome, m, tipo == "laco", tipo == "musica")
                problemas += bool(falhas)
                print(f"{nome:34s} {m['segundos']:6.1f}s {m['lufs']:6.1f} LUFS pico {m['pico_db']:5.1f} agudo {100 * m['agudo']:3.0f}% "
                      f"{destino.stat().st_size // 1024:5d} KB  {info['titulo'][:40]}  {'<< ' + ', '.join(falhas) if falhas else ''}", flush=True)
            bytes_total += destino.stat().st_size if destino.exists() else 0
    creditos(raiz, assets / "CREDITS.md", usados)
    print(f"total {bytes_total / 1e6:.1f} MB, {problemas} arquivo(s) com defeito")
    return 1 if problemas else 0


def creditos(raiz, caminho, usados):
    """Troca so' a secao de sons; o resto do arquivo pertence a build_environment.py."""
    linhas = [MARCA, "", "Gerada por `tools/audio/montar.py`. Recortes, volume e emenda de laco sobre gravacoes reais.", "",
              "| Arquivo final (sounds/) | Nome original | Autor | URL | Licenca |", "|---|---|---|---|---|"]
    for pasta, nomes in usados.items():
        info = credito(raiz, pasta)
        linhas.append(f"| {', '.join(n + '.ogg' for n in nomes)} | {info['titulo']} | {info['autor']} | {info['url']} | CC0 1.0 |")
    fim_de_linha = "\r\n" if b"\r\n" in caminho.read_bytes() else "\n"
    texto = caminho.read_text(encoding="utf8")
    inicio = texto.find(MARCA)
    bibliotecas = texto.find("## Bibliotecas")
    if inicio >= 0:
        texto = texto[:inicio] + texto[bibliotecas:]
        bibliotecas = inicio
    caminho.write_text(texto[:bibliotecas] + "\n".join(linhas) + "\n\n" + texto[bibliotecas:], encoding="utf8", newline=fim_de_linha)


if __name__ == "__main__":
    sys.exit(main())
