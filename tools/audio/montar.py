"""Gera assets/sounds a partir das gravacoes originais e confere cada arquivo.

    python -I montar.py <pasta dos originais> <pasta assets> [expressao regular dos nomes]

As receitas ficam em receitas.py. Cada original mora numa pasta propria com um info.json (titulo, autor, url, licenca);
so' entra o que diz CC0. Reescreve tambem a secao de sons de assets/CREDITS.md.
"""
import json
import pathlib
import re
import sys
from fractions import Fraction

# Os originais vem da rede: isolado, nada que esteja na pasta deles ou na corrente e' importado.
if not sys.flags.isolated:
    raise SystemExit("rode com python -I")
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))

import numpy as np
from scipy import signal
from scipy.ndimage import minimum_filter1d, uniform_filter1d

import sinal
import sintese
from receitas import ALVO, LACOS, MUSICA, TOQUES

TETO = 10 ** (-1.5 / 20)
QUALIDADE = {"musica": 0.15, "laco": 0.2, "toque": 0.3}
MARCA = "## Sons e musica"
SINTESE = "sintese"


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
    if pasta == SINTESE:
        return dict(titulo="Sintese propria (tools/audio/sintese.py)", autor="TERRAFORMA", url="", licenca="CC0")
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


def resposta_da_sala(segundos):
    """Um salao so' para a trilha inteira: ruido que morre, o agudo antes do grave, diferente em cada lado."""
    sorte = np.random.default_rng(2001)
    n = int(1.2 * segundos * sinal.TAXA)
    t = np.arange(n)[:, None] / sinal.TAXA
    soma = np.zeros((n, 2))
    for centro, dura in ((180, 1.05), (360, 1.1), (720, 1.0), (1440, 0.85), (2880, 0.6), (5760, 0.35)):
        faixa = signal.butter(2, (centro / 2 ** 0.5, centro * 2 ** 0.5), "bp", fs=sinal.TAXA, output="sos")
        soma += signal.sosfilt(faixa, sorte.standard_normal((n, 2)), axis=0) * 10 ** (-3 * t / (segundos * dura))
    soma[:int(0.004 * sinal.TAXA)] = 0
    atraso = np.zeros((int(0.028 * sinal.TAXA), 2))     # as paredes estao longe
    soma = np.vstack([atraso, soma])
    return soma / np.sqrt((soma ** 2).sum(axis=0))


def por_na_sala(x, segundos, quanto):
    """`quanto` 0..1: energia que volta das paredes contra a que chega direto. A cauda fica no arquivo."""
    if x.shape[1] == 1:
        x = np.repeat(x, 2, axis=1)
    x = np.vstack([x, np.zeros((int(0.9 * segundos * sinal.TAXA), 2))])
    volta = signal.oaconvolve(x, resposta_da_sala(segundos), axes=0)[:len(x)]
    return x + quanto * volta


def nivelar(x, quanto):
    """Aproxima o fraco do forte sem achatar: quem mexe e' a media de 3 s. Orquestra gravada varia 30 dB, e o jogo tem vento."""
    blocos = sinal.lufs_blocos(x, janela=3.0, passo=0.5)
    soa = blocos > -48
    ganho = np.where(soa, -quanto * (blocos - np.median(blocos[soa])), 0.0).clip(-9, 9)
    ganho = uniform_filter1d(ganho, 9, mode="nearest")
    tempo = (np.arange(len(blocos)) * 0.5 + 1.5) * sinal.TAXA
    return x * 10 ** (np.interp(np.arange(len(x)), tempo, ganho) / 20)[:, None]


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


def granular(x, segundos, grao):
    """Textura continua a partir de gravacao curta: graos sorteados, todos no mesmo volume, que se cruzam pela metade."""
    sorte = np.random.default_rng(77)
    n = int(grao * sinal.TAXA) // 2 * 2
    if len(x) <= n:
        x = np.vstack([x] * (n // len(x) + 2))
    w = np.sin(np.linspace(0, np.pi, n))[:, None]
    quantos = int(segundos * sinal.TAXA) // (n // 2)
    fora = np.zeros(((quantos + 1) * (n // 2), x.shape[1]))
    corte = 0.3 * np.sqrt(np.mean(x ** 2))
    for k in range(quantos):
        for _ in range(20):                             # pausa no meio da gravacao nao serve
            a = int(sorte.integers(0, len(x) - n))
            forca = np.sqrt(np.mean(x[a:a + n] ** 2))
            if forca > corte:
                break
        fora[k * (n // 2):k * (n // 2) + n] += x[a:a + n] * w / max(forca, 1e-6)
    return fora * 0.1


def somar(raiz, r, tipo):
    """Camadas de volume igualado; `ganho` (dB) e `atraso` (s) de cada uma dizem o resto."""
    camadas = []
    for c in r["camadas"]:
        x = preparar(raiz, c)
        if tipo == "toque":
            x = sem_silencio(x)
        x = rampas(x, c.get("entrada", 0.0), c.get("saida", 0.01 if tipo == "toque" else 0.0))
        x = x * 10 ** ((c.get("ganho", 0) - 20 - sinal.lufs(x)) / 20)
        camadas.append((int(c.get("atraso", 0) * sinal.TAXA), np.repeat(x, 2, axis=1) if x.shape[1] == 1 else x))
    if tipo == "laco":
        n = min(len(x) for _, x in camadas)
    else:
        n = max(a + len(x) for a, x in camadas)
    soma = np.zeros((n, 2))
    for a, x in camadas:
        x = x[:n - a]
        soma[a:a + len(x)] += x
    return tratar(soma, r)


def preparar(raiz, r):
    x = sintese.voz(r["arquivo"]) if r["de"] == SINTESE else sinal.ler(original(raiz, r["de"], r.get("arquivo", "")))
    partes = r.get("partes") or [r.get("trecho", (0, len(x) / sinal.TAXA))]
    x = np.vstack([rampas(x[int(a * sinal.TAXA):int(b * sinal.TAXA)], 0.01, 0.01) if len(partes) > 1
                   else x[int(a * sinal.TAXA):int(b * sinal.TAXA)] for a, b in partes])
    if r.get("tom", 1.0) != 1.0:
        razao = Fraction(r["tom"]).limit_denominator(100)   # fita mais lenta: desce o tom junto, sem artefato nenhum
        x = signal.resample_poly(x, razao.denominator, razao.numerator, axis=0)
    if r.get("esticar"):
        x = esticar(x, r["esticar"])
    if r.get("graos"):
        x = granular(x, *r["graos"])
    return tratar(x, r)


def tratar(x, r):
    x = filtrar(x, r.get("graves", 25), r.get("agudos"))
    if r.get("nivelar"):
        x = nivelar(x, r["nivelar"])
    if r.get("sala"):
        x = por_na_sala(rampas(x, 0.0, 0.05), *r["sala"])
    if r.get("mono"):
        x = x.mean(axis=1, keepdims=True)
    return x


def acusar(m, laco, longo, entrada):
    falhas = []
    if m["pico_db"] > -0.5:
        falhas.append(f"pico {m['pico_db']:.1f} dB")
    if m["amostras_no_teto"] > 25:       # o topo de um grave puro ja' tem umas dez
        falhas.append(f"{m['amostras_no_teto']} amostras achatadas")
    if not laco and not longo and m["silencio_inicio_ms"] > 15 + 500 * entrada:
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
            camadas = r.get("camadas", [r])
            infos = [credito(raiz, de) for de in dict.fromkeys(c["de"] for c in camadas)]
            for c in camadas:
                dela = credito(raiz, c["de"])
                feitos, gravacoes = usados.setdefault((dela["titulo"], dela["autor"], dela["url"]), (set(), set()))
                feitos.add(nome + ".ogg")
                if c["de"] != SINTESE:
                    gravacoes.add(original(raiz, c["de"], c.get("arquivo", "")).name)
            destino = assets / "sounds" / (nome + ".ogg")
            if re.search(filtro, nome):
                destino.parent.mkdir(parents=True, exist_ok=True)
                x = somar(raiz, r, tipo) if "camadas" in r else preparar(raiz, r)
                if tipo == "toque":
                    x = sem_silencio(x)
                    if not r.get("estereo"):
                        x = x.mean(axis=1, keepdims=True)
                if tipo == "laco":
                    x = fechar_laco(x, r.get("cruzamento", 1.0))
                else:
                    x = rampas(x, r.get("entrada", 0.001), r.get("saida", 0.02))
                x = no_volume(x, r.get("alvo", ALVO[r.get("grupo", tipo)]))
                sinal.gravar_ogg(destino, x, r.get("qualidade", QUALIDADE[tipo]))
                m = sinal.medidas(sinal.ler(destino))
                falhas = acusar(m, tipo == "laco", tipo == "musica", r.get("entrada", 0))
                problemas += bool(falhas)
                print(f"{nome:34s} {m['segundos']:6.1f}s {m['lufs']:6.1f} LUFS pico {m['pico_db']:5.1f} agudo {100 * m['agudo']:3.0f}% "
                      f"{destino.stat().st_size // 1024:5d} KB  {' + '.join(i['titulo'][:24] for i in infos)[:70]}  {'<< ' + ', '.join(falhas) if falhas else ''}", flush=True)
            bytes_total += destino.stat().st_size if destino.exists() else 0
    creditos(assets / "CREDITS.md", usados)
    print(f"total {bytes_total / 1e6:.1f} MB, {problemas} arquivo(s) com defeito")
    return 1 if problemas else 0


def creditos(caminho, usados):
    """Troca so' a secao de sons; o resto do arquivo pertence a build_environment.py."""
    linhas = [MARCA, "", "Gerada por `tools/audio/montar.py`: recortes, soma de camadas, volume e emenda sobre gravacoes reais.", "",
              "| Arquivo final (sounds/) | Obra ou pacote | Gravacoes usadas | Autor | URL | Licenca |", "|---|---|---|---|---|---|"]
    for (titulo, autor, url), (feitos, gravacoes) in usados.items():
        usadas = ", ".join(sorted(gravacoes)).replace("faixa.mp3", "a propria faixa") or "nenhuma"
        linhas.append(f"| {', '.join(sorted(feitos))} | {titulo} | {usadas} | {autor} | {url or 'deste repositorio'} | {'CC0 1.0' if url else 'do projeto'} |")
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
