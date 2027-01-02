"""O que nao existe para gravar: descarga da pistola, motor eletrico do rover, bipes do traje. Usado por montar.py.

So' entra como camada, quase sempre por baixo de uma gravacao. Semente fixa: o mesmo arquivo sai sempre igual.
"""
import numpy as np
from scipy import signal

TAXA = 44100


def _tempo(segundos):
    return np.arange(int(segundos * TAXA)) / TAXA


def _ruido(n, baixo, alto, semente):
    faixa = signal.butter(2, (baixo, alto), "bp", fs=TAXA, output="sos")
    x = signal.sosfilt(faixa, np.random.default_rng(semente).standard_normal(n + 2048))[2048:]
    return x / (np.abs(x).max() + 1e-9)


def _queda(t, ataque, meia):
    return np.minimum(t / ataque, 1.0) * 0.5 ** (np.maximum(t - ataque, 0) / meia)


def descarga(nivel):
    """Ar que estala e um corpo que desce ate' o grave em centesimos: pesa como ferramenta, nao apita como brinquedo.

    De 1 a 3, as pistolas; 4 e' o tiro carregado de qualquer uma delas."""
    de, ate, meia = ((620, 120, 0.030), (520, 85, 0.045), (430, 55, 0.075), (330, 42, 0.200))[nivel - 1]
    t = _tempo(0.35 + 0.15 * nivel)
    freq = ate + (de - ate) * np.exp(-t / (0.018 + 0.006 * nivel))
    corpo = np.tanh(2.2 * np.sin(2 * np.pi * np.cumsum(freq) / TAXA)) * _queda(t, 0.001, meia)
    estalo = _ruido(len(t), 700, 4200, 10 + nivel) * _queda(t, 0.0005, 0.007)
    rastro = _ruido(len(t), 250, 1800, 20 + nivel) * _queda(t, 0.004, 0.035 + 0.02 * nivel)
    return 0.8 * corpo + 0.7 * estalo + 0.45 * rastro


def carga(segundos=6.0, cruzamento=1.0):
    """Bobina da pistola enchendo: zumbido com os harmonicos dela e um tremor de 18 Hz. Quem sobe o tom e' o jogo.

    Cada parcial chega ao fim do laco um quarto de volta adiante do comeco: no cruzamento de potencia constante, duas
    ondas assim somam sempre o mesmo volume, e a volta nao incha nem falha."""
    t = _tempo(segundos)
    volta = segundos - cruzamento
    parcial = lambda f: np.sin(2 * np.pi * (round(f * volta) + 0.25) / volta * t)
    x = sum(peso * parcial(110 * h) for h, peso in ((1, 1.0), (2, 0.60), (3, 0.42), (4, 0.16), (5, 0.20), (7, 0.10), (10, 0.05)))
    return x * (1 + 0.18 * np.sin(2 * np.pi * 18 * t)) + 0.10 * _ruido(len(t), 500, 2400, 51)


def chiado(semente, segundos=0.35):
    """Rocha que ferve onde o tiro bateu."""
    t = _tempo(segundos)
    return _ruido(len(t), 900, 5200, semente) * _queda(t, 0.002, 0.05) * (0.6 + 0.4 * np.sin(2 * np.pi * 47 * t))


def faisca(semente, segundos=0.45):
    """Estalos soltos que rareiam, sobre o zumbido da rede."""
    sorte = np.random.default_rng(semente)
    t = _tempo(segundos)
    x = np.zeros(len(t))
    for quando in sorte.exponential(0.11, 26):
        a = int(quando * TAXA)
        if a >= len(t):
            continue
        n = min(int(sorte.uniform(0.002, 0.012) * TAXA), len(t) - a)
        x[a:a + n] += sorte.standard_normal(n) * np.exp(-np.arange(n) / (0.25 * n)) * sorte.uniform(0.3, 1.0)
    x = signal.sosfilt(signal.butter(2, (1100, 5200), "bp", fs=TAXA, output="sos"), x)
    zumbido = np.tanh(3 * np.sin(2 * np.pi * 100 * t)) * _queda(t, 0.002, 0.05)
    return x / (np.abs(x).max() + 1e-9) + 0.25 * zumbido


def motor(volta, segundos=14.0, agudo=0.12):
    """Motor de tracao com reducao: harmonicos de `volta` Hz, todos com ciclos inteiros no laco."""
    t = _tempo(segundos)
    inteiro = lambda f: round(f * segundos) / segundos
    sorte = np.random.default_rng(7)
    balanco = sum(np.sin(2 * np.pi * (k / segundos) * t + sorte.uniform(0, 6.28)) / k for k in range(2, 9))
    fase = 2 * np.pi * inteiro(volta) * t + 0.9 * balanco
    x = sum(np.sin(h * fase + sorte.uniform(0, 6.28)) * peso for h, peso in ((1, 1.0), (2, 0.55), (3, 0.4), (4, 0.2), (6, 0.12), (8, 0.06)))
    dentes = np.sin(11 * fase) + 0.5 * np.sin(22 * fase + 1.0)
    return (x + agudo * dentes) * (1 + 0.06 * balanco)


def motor_partida(liga):
    """O mesmo motor ganhando ou perdendo volta."""
    t = _tempo(1.9)
    curva = 1 - np.exp(-t / 0.45) if liga else np.exp(-t / 0.5)
    fase = 2 * np.pi * np.cumsum(62 * curva) / TAXA
    x = np.sin(fase) + 0.5 * np.sin(2 * fase) + 0.35 * np.sin(3 * fase) + 0.10 * np.sin(11 * fase)
    return x * curva * np.minimum((t[-1] - t) / 0.4, 1.0)


def bipe(notas, duracao=0.11, meia=0.05, brilho=0.12):
    """Notas em sequencia, redondas: um seno com um pouco da oitava e nenhum degrau."""
    partes = []
    for f in notas:
        t = _tempo(duracao)
        fim = np.minimum((t[-1] - t) / 0.02, 1.0)
        partes.append((np.sin(2 * np.pi * f * t) + brilho * np.sin(4 * np.pi * f * t)) * _queda(t, 0.006, meia) * fim)
    return np.concatenate(partes)


def sonar():
    t = _tempo(1.3)
    freq = 310 + 330 * (1 - np.exp(-t / 0.10))
    fase = 2 * np.pi * np.cumsum(freq) / TAXA
    return (np.sin(fase) + 0.2 * np.sin(2.01 * fase)) * _queda(t, 0.03, 0.16)


VOZES = {
    "laser_1": lambda: descarga(1), "laser_2": lambda: descarga(2), "laser_3": lambda: descarga(3),
    "laser_carregado": lambda: descarga(4), "carga": carga,
    "chiado_1": lambda: chiado(31), "chiado_2": lambda: chiado(32), "chiado_3": lambda: chiado(33),
    "faisca_1": lambda: faisca(41), "faisca_2": lambda: faisca(42, 0.35), "faisca_3": lambda: faisca(43, 0.55),
    "motor_parado": lambda: motor(38, agudo=0.03), "motor_andando": lambda: motor(62),
    "motor_liga": lambda: motor_partida(True), "motor_desliga": lambda: motor_partida(False),
    "alerta": lambda: bipe((587, 440, 587, 440), 0.17, 0.09), "bateria": lambda: bipe((392, 311), 0.24, 0.12),
    "pavio": lambda: bipe((880,), 0.12, 0.05), "canal": lambda: bipe((1180,), 0.07, 0.05, 0.05),
    "sonar": sonar,
}


def voz(nome):
    return VOZES[nome]()[:, None]
