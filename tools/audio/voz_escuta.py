"""O Whisper ouve o arquivo pronto e diz quantas palavras da fala chegaram."""
import re

import numpy as np
from faster_whisper import WhisperModel
from scipy import signal

UNIDADES = "zero um dois três quatro cinco seis sete oito nove dez onze doze treze quatorze quinze dezesseis dezessete dezoito dezenove".split()
DEZENAS = "- - vinte trinta quarenta cinquenta sessenta setenta oitenta noventa".split()
CENTENAS = "- cento duzentos trezentos quatrocentos quinhentos seiscentos setecentos oitocentos novecentos".split()
# O que soa igual e se escreve diferente nao e' erro de pronuncia.
IGUAIS = {"uma": "um", "duas": "dois", "trezentas": "trezentos", "catorze": "quatorze", "mk": "mark", "marque": "mark", "mark": "mark",
          "ii": "dois", "iii": "três", "c": "cê", "escâner": "scanner", "à": "a", "às": "as", "há": "a"}


def por_extenso(n):
    if n < 20:
        return UNIDADES[n]
    if n < 100:
        return DEZENAS[n // 10] + (f" e {UNIDADES[n % 10]}" if n % 10 else "")
    return "cem" if n == 100 else CENTENAS[n // 100] + (f" e {por_extenso(n % 100)}" if n % 100 else "")


def palavras(texto):
    texto = re.sub(r"\d{1,3}", lambda n: f" {por_extenso(int(n[0]))} ", texto.lower())
    return [IGUAIS.get(p, p) for p in re.findall(r"[a-zà-ü]+", texto)]


def acerto(dito, ouvido):
    """1 menos os erros (trocadas, perdidas e inventadas) por palavra dita."""
    a, b = palavras(dito), palavras(ouvido)
    linha = list(range(len(b) + 1))
    for i, x in enumerate(a, 1):
        diagonal, linha[0] = linha[0], i
        for j, y in enumerate(b, 1):
            diagonal, linha[j] = linha[j], min(linha[j] + 1, linha[j - 1] + 1, diagonal + (x != y))
    return max(0.0, 1 - linha[-1] / len(a))


class Ouvinte:
    def __init__(self, pasta, linhas=3):
        self.rede = WhisperModel(str(pasta), device="cpu", compute_type="int8", cpu_threads=linhas)

    def ouvir(self, x, taxa):
        """Sem dica nenhuma do texto: o modelo so' sabe que e' portugues."""
        x = signal.resample_poly(x, 16000 // 8000, taxa // 8000)
        x = np.concatenate([np.zeros(4800), x, np.zeros(4800)]).astype(np.float32)
        trechos, _ = self.rede.transcribe(x, language="pt", beam_size=5, temperature=0.0, condition_on_previous_text=False)
        return " ".join(t.text.strip() for t in trechos)
