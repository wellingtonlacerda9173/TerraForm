"""Da frase escrita ao arquivo pronto: fonemas, Kokoro, radio, volume, OGG e as medidas."""
import json

import numpy as np
import onnxruntime
import soundfile
from misaki.espeak import EspeakG2P
from scipy import signal
from scipy.ndimage import minimum_filter1d, uniform_filter1d

TAXA = 24000                    # a do Kokoro
ALVO = -18.0                    # LUFS, mono contado nos dois lados como em sinal.py: e' assim que o jogo toca
PICO = -1.5                     # dB, no arquivo pronto
QUALIDADE = 0.3


class Locutor:
    """Kokoro-82M em ONNX. O vetor de estilo tem 256 numeros: 128 dizem de quem e' a voz, 128 como ela entoa."""

    def __init__(self, pasta, linhas=3):
        opcoes = onnxruntime.SessionOptions()
        opcoes.intra_op_num_threads, opcoes.inter_op_num_threads = linhas, 1
        opcoes.add_session_config_entry("session.intra_op.allow_spinning", "0")     # com a maquina ocupada, girar em falso e' perder a vez
        self.pasta = pasta
        self.rede = onnxruntime.InferenceSession(str(pasta / "model.onnx"), opcoes, providers=["CPUExecutionProvider"])
        self.simbolos = json.loads((pasta / "tokenizer.json").read_text(encoding="utf8"))["model"]["vocab"]
        self.fonemas = EspeakG2P("pt-br")       # o mesmo caminho de texto a fonema usado no treino

    def mistura(self, pesos):
        partes = [np.fromfile(self.pasta / "voices" / f"{nome}.bin", np.float32).reshape(-1, 256) * p for nome, p in pesos.items()]
        return sum(partes) / sum(pesos.values())

    def dizer(self, texto, voz, ritmo):
        fonemas = self.fonemas(texto)[0]
        estranhos = sorted(set(fonemas) - set(self.simbolos))
        if estranhos:
            raise SystemExit(f"{texto!r}: o Kokoro nao conhece {estranhos}")
        simbolos = [self.simbolos[f] for f in fonemas]
        estilo = np.hstack([self.mistura(voz["timbre"])[len(simbolos), :128], self.mistura(voz["prosodia"])[len(simbolos), 128:]])
        # Mudar o tom estica o tempo junto; o ritmo pedido 'a rede desconta isso.
        tom = 2 ** (voz.get("tom", 0) / 12)
        onda = self.rede.run(None, {"input_ids": np.array([[0, *simbolos, 0]], np.int64), "style": estilo[None].astype(np.float32),
                                    "speed": np.array([ritmo / tom], np.float32)})[0].reshape(-1).astype(np.float64)
        return signal.resample_poly(onda, 1000, round(1000 * tom)) if tom != 1 else onda


# ---- radio ----

def filtrar(x, graves, agudos, ordem=2):
    return signal.sosfilt(signal.butter(ordem, (graves, agudos), "bp", fs=TAXA, output="sos"), x)


def envelope(x, passo=0.005):
    """Volume (RMS) a cada `passo` segundos."""
    n = int(passo * TAXA)
    return np.sqrt(np.mean(x[:len(x) // n * n].reshape(-1, n) ** 2, axis=1)), n


def aparar(x, antes=0.035, depois=0.08, limiar=-40):
    """Deixa so' um respiro antes da primeira silaba e depois da ultima."""
    nivel, n = envelope(x)
    soa = np.nonzero(nivel > nivel.max() * 10 ** (limiar / 20))[0]
    return rampas(x[max(soa[0] * n - int(antes * TAXA), 0):(soa[-1] + 1) * n + int(depois * TAXA)], 0.01, 0.03)


def rampas(x, entrada, saida):
    x = x.copy()
    a, b = int(entrada * TAXA), int(saida * TAXA)
    x[:a] *= np.linspace(0, 1, a)
    x[-b:] *= np.linspace(1, 0, b)
    return x


def comprimir(x, abaixo=10.0, razao=2.5, ataque=0.005, soltura=0.12):
    """O que passa de `abaixo` dB sob o volume medio da fala sobe `razao` vezes menos."""
    nivel, n = envelope(x, 0.002)
    db = 20 * np.log10(nivel + 1e-6)
    limiar = np.percentile(db, 90) - abaixo
    alvo = np.minimum(0.0, (limiar - db) * (1 - 1 / razao))
    sobe, desce = np.exp(-0.002 / ataque), np.exp(-0.002 / soltura)
    ganho, atual = np.empty_like(alvo), 0.0
    for i, a in enumerate(alvo):
        k = sobe if a < atual else desce
        atual = ganho[i] = a + (atual - a) * k
    return x * 10 ** (np.interp(np.arange(len(x)), np.arange(len(ganho)) * n + n / 2, ganho) / 20)


def oscilar(x, atraso, quanto, ciclos):
    """A mesma onda `atraso` s depois, com esse atraso indo e vindo `quanto` s: afina e desafina de leve."""
    t = np.arange(len(x)) / TAXA
    return np.interp(t - atraso - quanto * np.sin(2 * np.pi * ciclos * t), t, x, left=0.0, right=0.0)


def radio_de_capacete(x, sorte):
    return comprimir(filtrar(x, 180, 6000))


def radio_de_sistema(x, sorte):
    """LIA nao tem capacete: a voz dela sai da base, com uma copia quase junto que nenhuma garganta faria."""
    return radio_de_capacete(x + 0.30 * oscilar(x, 0.011, 0.0012, 0.6) + 0.14 * oscilar(x, 0.019, 0.0016, 0.43), sorte)


def gravacao_antiga(x, sorte, cortada=False):
    """Fita de bordo: faixa estreita, rotacao que oscila, chiado, estalos e duas ou tres falhas curtas."""
    x = oscilar(oscilar(x, 0.002, 0.0009, 1.1), 0.0005, 0.00006, 7.3)
    x = comprimir(filtrar(x, 300, 3800), razao=3.0)
    x = np.tanh(1.6 * x / np.abs(x).max()) / np.tanh(1.6)
    tempo = np.arange(len(x)) / TAXA
    for onde in sorte.uniform(0.15, 0.95, 3) * tempo[-1]:
        x *= 1 - 0.65 * np.exp(-((tempo - onde) / 0.018) ** 4)
    fala = np.sqrt(np.mean(x ** 2))
    chiado = filtrar(sorte.standard_normal(len(x)), 500, 7000)
    x += chiado / chiado.std() * fala * 10 ** (-27 / 20)
    estalos = np.zeros(len(x))
    onde = sorte.integers(0, len(x), int(3 * tempo[-1]))
    estalos[onde] = sorte.uniform(-1, 1, len(onde)) * 14 * fala
    x += filtrar(estalos, 700, 6000)
    if cortada:                                 # o texto acaba em reticencias: a transmissao cai no meio da palavra
        n = int(0.16 * TAXA)
        estouro = filtrar(sorte.standard_normal(n), 400, 7000)
        x = np.concatenate([x[:-int(0.07 * TAXA)], estouro / estouro.std() * 1.3 * fala * np.linspace(1, 0.05, n) ** 2])
    return x


RADIOS = {"capacete": radio_de_capacete, "sistema": radio_de_sistema, "antiga": gravacao_antiga}


# ---- volume e arquivo ----

def lufs(x):
    """ITU-R BS.1770 com as duas portas. O filtro K e' refeito para 24 kHz a partir dos polos da norma."""
    def prateleira(f0=1681.974450955533, ganho=3.999843853973347, q=0.7071752369554196):
        k, vh = np.tan(np.pi * f0 / TAXA), 10 ** (ganho / 20)
        vb, a0 = vh ** 0.4996667741545416, 1 + k / q + k * k
        return ([(vh + vb * k / q + k * k) / a0, 2 * (k * k - vh) / a0, (vh - vb * k / q + k * k) / a0],
                [1, 2 * (k * k - 1) / a0, (1 - k / q + k * k) / a0])

    def passa_alta(f0=38.13547087602444, q=0.5003270373238773):
        k = np.tan(np.pi * f0 / TAXA)
        a0 = 1 + k / q + k * k
        return [1, -2, 1], [1, 2 * (k * k - 1) / a0, (1 - k / q + k * k) / a0]

    y = signal.lfilter(*passa_alta(), signal.lfilter(*prateleira(), x))
    n, passo = int(0.4 * TAXA), int(0.1 * TAXA)
    soma = np.concatenate([[0.0], np.cumsum(y * y)])
    inicios = np.arange(0, max(len(x) - n, 0) + 1, passo)
    energia = 2 * (soma[np.minimum(inicios + n, len(x))] - soma[inicios]) / min(n, len(x))
    blocos = -0.691 + 10 * np.log10(np.maximum(energia, 1e-12))
    media = lambda b: 10 * np.log10(np.mean(10 ** (b / 10)))
    vivos = blocos[blocos > -70]
    return float(media(vivos[vivos > media(vivos) - 10])) if len(vivos) else -99.0


def no_volume(x, teto):
    """Sobe ao alvo e segura os picos com um limitador que olha 3 ms 'a frente; repete porque um muda o outro."""
    n = int(0.003 * TAXA) | 1
    for _ in range(6):
        x = x * 10 ** ((ALVO - lufs(x)) / 20)
        ganho = np.minimum(1.0, 10 ** (teto / 20) / np.maximum(np.abs(x), 1e-9))
        x = x * uniform_filter1d(minimum_filter1d(ganho, 2 * n + 1), n)
    return x


def gravar_ogg(caminho, x):
    """Em pedacos: a libsndfile estoura a pilha do Windows com um bloco grande de Vorbis."""
    with soundfile.SoundFile(str(caminho), "w", TAXA, 1, format="OGG", subtype="VORBIS", compression_level=1.0 - QUALIDADE) as saida:
        for inicio in range(0, len(x), 8192):
            saida.write(x[inicio:inicio + 8192])


def ler(caminho):
    return soundfile.read(str(caminho), dtype="float64")[0]


def medidas(x):
    """Silencio das pontas contado onde a fala passa de -34 dB do proprio pico: o chiado da gravacao antiga nao e' fala."""
    nivel, n = envelope(x)
    soa = np.nonzero(nivel > nivel.max() * 10 ** (-34 / 20))[0]
    return dict(segundos=len(x) / TAXA, lufs=lufs(x), pico=20 * np.log10(np.abs(signal.resample_poly(x, 4, 1)).max()),
                antes=1000 * soa[0] * n / TAXA, depois=1000 * (len(x) - (soa[-1] + 1) * n) / TAXA)


def defeitos(m):
    return [nome for nome, ruim in ((f"{m['lufs']:.1f} LUFS", abs(m["lufs"] - ALVO) > 0.5), (f"pico {m['pico']:.1f} dB", m["pico"] > PICO),
                                    (f"{m['antes']:.0f} ms mudos no comeco", m["antes"] > 60),
                                    (f"{m['depois']:.0f} ms mudos no fim", m["depois"] > 120)) if ruim]


def gravar(locutor, caminho, dito, voz, ritmo, semente, cortada):
    """Uma fala inteira, do texto ao OGG."""
    x = aparar(locutor.dizer(dito, voz, ritmo))
    extra = {"cortada": cortada} if voz["radio"] == "antiga" else {}
    x = RADIOS[voz["radio"]](x, np.random.default_rng(semente), **extra)
    x, teto = rampas(x, 0.004, 0.02), PICO - 0.4
    for _ in range(4):                          # o Vorbis devolve picos maiores que os que recebeu, e o quanto so' se sabe lendo de volta
        gravar_ogg(caminho, no_volume(x, teto))
        m = medidas(ler(caminho))
        if m["pico"] <= PICO:
            break
        teto -= m["pico"] - PICO + 0.1
    return m
