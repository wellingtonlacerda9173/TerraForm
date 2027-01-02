"""Leitura, medidas e espectrograma de audio. Usado por montar.py, medir.py e mistura.py."""
import numpy as np
import soundfile as sf
from PIL import Image, ImageDraw
from scipy import signal

TAXA = 44100


def ler(caminho):
    """Amostras em float, sempre (quadros, canais), na taxa do jogo."""
    dados, taxa = sf.read(str(caminho), dtype="float64", always_2d=True)
    if taxa != TAXA:
        mdc = np.gcd(taxa, TAXA)
        dados = signal.resample_poly(dados, TAXA // mdc, taxa // mdc, axis=0)
    return dados


def gravar_ogg(caminho, dados, qualidade):
    """Em pedacos: a libsndfile estoura a pilha do Windows com um bloco grande de Vorbis."""
    with sf.SoundFile(str(caminho), "w", TAXA, dados.shape[1], format="OGG", subtype="VORBIS",
                      compression_level=1.0 - qualidade) as saida:
        for inicio in range(0, len(dados), 8192):
            saida.write(dados[inicio:inicio + 8192])


def db(valor):
    return 20.0 * np.log10(max(float(valor), 1e-9))


def _peso_k(dados):
    """Filtros da ITU-R BS.1770 refeitos para 44,1 kHz."""
    def prateleira(f0, ganho, q):
        k = np.tan(np.pi * f0 / TAXA)
        vh, vb = 10 ** (ganho / 20), 10 ** (ganho / 20 * 0.4996667741545416)
        a0 = 1 + k / q + k * k
        return ([(vh + vb * k / q + k * k) / a0, 2 * (k * k - vh) / a0, (vh - vb * k / q + k * k) / a0],
                [1, 2 * (k * k - 1) / a0, (1 - k / q + k * k) / a0])

    def passa_alta(f0, q):
        k = np.tan(np.pi * f0 / TAXA)
        a0 = 1 + k / q + k * k
        return [1, -2, 1], [1, 2 * (k * k - 1) / a0, (1 - k / q + k * k) / a0]

    for b, a in (prateleira(1681.974450955533, 3.999843853973347, 0.7071752369554196),
                 passa_alta(38.13547087602444, 0.5003270373238773)):
        dados = signal.lfilter(b, a, dados, axis=0)
    return dados


def lufs_blocos(dados, janela=0.4, passo=0.1):
    """Volume de cada bloco de 400 ms. Mono conta como os dois lados, que e' como o jogo o toca."""
    if dados.shape[1] == 1:
        dados = np.repeat(dados, 2, axis=1)
    energia = np.cumsum(np.vstack([np.zeros((1, dados.shape[1])), _peso_k(dados) ** 2]), axis=0)
    n, salto = int(janela * TAXA), int(passo * TAXA)
    if len(dados) <= n:
        blocos = (energia[-1] - energia[0])[None] / max(len(dados), 1)
    else:
        inicios = np.arange(0, len(dados) - n + 1, salto)
        blocos = (energia[inicios + n] - energia[inicios]) / n
    return -0.691 + 10 * np.log10(np.maximum(blocos.sum(axis=1), 1e-12))


def lufs(dados):
    """Integrado, com as duas portas da norma. Som mais curto que 400 ms vira um bloco so'."""
    blocos = lufs_blocos(dados)
    vivos = blocos[blocos > -70]
    if not len(vivos):
        return -99.0
    media = lambda b: 10 * np.log10(np.mean(10 ** (b / 10)))
    vivos = vivos[vivos > media(vivos) - 10]
    return float(media(vivos))


def medidas(dados):
    """O que acusa defeito num arquivo pronto."""
    mono = dados.mean(axis=1)
    pico = float(np.abs(dados).max()) if len(dados) else 0.0
    quarto = signal.resample_poly(dados, 4, 1, axis=0) if len(dados) < 20 * TAXA else dados
    no_teto = np.abs(dados) >= 0.999 * max(pico, 1e-9)
    corridas = int((no_teto[2:] & no_teto[1:-1] & no_teto[:-2]).sum()) if pico > 0.5 else 0
    audivel = np.nonzero(np.abs(mono) > max(pico * 0.01, 1e-4))[0]
    espectro = np.abs(np.fft.rfft(mono * np.hanning(len(mono)))) ** 2 if len(mono) > 64 else np.zeros(1)
    freq = np.fft.rfftfreq(len(mono), 1 / TAXA) if len(mono) > 64 else np.zeros(1)
    total = espectro.sum() + 1e-20
    return dict(
        segundos=len(dados) / TAXA,
        lufs=lufs(dados),
        pico_db=db(np.abs(quarto).max() if len(quarto) else 0),
        amostras_no_teto=corridas,
        silencio_inicio_ms=1000 * (audivel[0] / TAXA) if len(audivel) else 0.0,
        emenda=emenda(mono),
        agudo=float(espectro[freq > 6000].sum() / total),
        centroide=float((espectro * freq).sum() / total),
        dc=float(abs(mono.mean())),
    )


def emenda(mono):
    """Salto do fim para o comeco, medido contra os saltos normais do proprio som: 1 e' comum, 8 estala."""
    if len(mono) < 2048:
        return 0.0
    passos = np.abs(np.diff(np.concatenate([mono[-1024:], mono[:1024]])))
    comum = np.percentile(np.abs(np.diff(mono)), 99) + 1e-6
    return float(passos[1015:1032].max() / comum)


def espectrograma(dados, caminho, titulo="", largura=1400, altura=520, minimo=30, marcas=()):
    """PNG com frequencia em escala logaritmica, volume por bloco embaixo e marcas de tempo opcionais."""
    mono = dados.mean(axis=1)
    n = 4096
    salto = max(len(mono) // largura, 1)
    mono = np.concatenate([np.zeros(n // 2), mono, np.zeros(n)])
    janela = np.hanning(n)
    colunas = []
    eixo = np.geomspace(minimo, 18000, altura)
    bins = np.fft.rfftfreq(n, 1 / TAXA)
    for c in range(min(largura, max((len(mono) - n) // salto, 1))):
        e = np.abs(np.fft.rfft(mono[c * salto:c * salto + n] * janela)) / (n / 4)
        colunas.append(np.interp(eixo, bins, e))
    m = 20 * np.log10(np.array(colunas).T[::-1] + 1e-7)
    v = np.clip((m + 100) / 85, 0, 1)
    rgb = np.stack([np.clip(v * 2.2 - 0.5, 0, 1), np.clip(v * 2.2 - 1.1, 0, 1), np.clip(np.where(v < 0.5, v * 1.6, 1.4 - v * 1.2), 0, 1)], -1)
    img = Image.new("RGB", (largura + 60, altura + 130), (12, 12, 16))
    img.paste(Image.fromarray((rgb * 255).astype(np.uint8)), (60, 20))
    d = ImageDraw.Draw(img)
    d.text((64, 4), titulo, fill=(235, 235, 235))
    for f in (50, 100, 200, 500, 1000, 2000, 5000, 10000):
        y = 20 + altura - 1 - int(np.interp(np.log(f), np.log(eixo), np.arange(altura)))
        d.text((4, y - 6), f"{f} Hz" if f < 1000 else f"{f // 1000} kHz", fill=(170, 170, 170))
        d.line([(60, y), (66, y)], fill=(170, 170, 170))
    total = len(dados) / TAXA
    passo = next((p for p in (0.1, 0.25, 0.5, 1, 2, 5, 10, 20, 30, 60) if total / p <= 16), 120)
    for k in range(int(total / passo) + 1):
        x = 60 + int(k * passo / total * largura)
        d.line([(x, 20 + altura), (x, 26 + altura)], fill=(170, 170, 170))
        d.text((x + 2, 24 + altura), f"{k * passo:g}", fill=(170, 170, 170))
    blocos = lufs_blocos(dados)
    base = altura + 125
    for alvo in (-40, -30, -20, -10):
        y = base - (alvo + 50) * 2
        d.line([(60, y), (60 + largura, y)], fill=(45, 45, 55))
        d.text((10, y - 6), f"{alvo} LU", fill=(120, 120, 120))
    pontos = [(60 + int((i * 0.1 + 0.2) / total * largura), base - float(np.clip(b + 50, 0, 50)) * 2) for i, b in enumerate(blocos)]
    if len(pontos) > 1:
        d.line(pontos, fill=(120, 220, 140))
    for t, nome in marcas:
        x = 60 + int(t / total * largura)
        d.line([(x, 20), (x, 20 + altura)], fill=(255, 255, 255))
        d.text((x + 3, 22), nome, fill=(255, 255, 255))
    img.save(str(caminho))
