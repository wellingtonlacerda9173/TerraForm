"""O atlas de folhas: tudo o que tem recorte (ramo, fronde, folha) desenhado por código em um PNG só.

Cada casa do atlas é desenhada quatro vezes maior e reduzida com o alfa pré-multiplicado, para a borda não puxar
a cor do fundo. O fundo transparente leva a cor média da casa pelo mesmo motivo, nos níveis menores."""

from __future__ import annotations

import math

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

LADO, AMPLIA = 1024, 4
# nome: x, y, largura, altura em pixels do atlas
CASAS = {
    "ramo_a": (0, 0, 256, 256), "ramo_b": (256, 0, 256, 256), "ramo_fino": (512, 0, 256, 256), "ramo_miudo": (768, 0, 256, 256),
    "colheita": (0, 256, 256, 256), "ninfeia": (256, 256, 256, 256), "musgo": (512, 256, 256, 256), "liquen": (768, 256, 256, 256),
    "fronde_a": (0, 512, 256, 512), "fronde_b": (256, 512, 256, 512), "casca": (512, 512, 256, 256), "lamina": (768, 512, 128, 256),
    "espiga": (896, 512, 128, 256), "junco": (512, 768, 128, 256), "palha": (640, 768, 128, 256), "topo": (768, 768, 256, 256),
}
FOLGA = 5       # pixels vazios em volta de cada casa: a casa vizinha não vaza nos níveis menores


def uv(casa, u, v):
    """(0, 0) é o pé e a esquerda da casa; v cresce para cima."""
    x, y, w, h = CASAS[casa]
    u, v = np.asarray(u, float), np.asarray(v, float)
    return np.stack([(x + FOLGA + u * (w - 2 * FOLGA)) / LADO, (y + h - FOLGA - v * (h - 2 * FOLGA)) / LADO], -1)


def _cor(rgb, claro=1.0):
    return tuple(int(np.clip(c * claro, 0, 255)) for c in rgb)


class Tela:
    """Uma casa em desenho. Coordenadas de 0 a 1, com y para cima."""

    def __init__(self, casa):
        _, _, w, h = CASAS[casa]
        self.w, self.h = (w - 2 * FOLGA) * AMPLIA, (h - 2 * FOLGA) * AMPLIA
        self.img = Image.new("RGBA", (self.w, self.h), (0, 0, 0, 0))
        self.d = ImageDraw.Draw(self.img)

    def p(self, pontos):
        return [(float(x) * self.w, (1 - float(y)) * self.h) for x, y in pontos]

    def poligono(self, pontos, cor):
        self.d.polygon(self.p(pontos), fill=(*cor, 255))

    def linha(self, pontos, cor, largura):
        self.d.line(self.p(pontos), fill=(*cor, 255), width=max(1, round(largura * self.w)), joint="curve")

    def folha(self, pe, rumo, comprimento, largura, cor, ponta=1.0, curva=0.0, aspecto=1.0):
        """Folha com duas metades de tons diferentes, nervura e borda mais escura. `rumo` em graus, 90 = para cima."""
        t = np.linspace(0, 1, 15)
        meia = largura * np.sin(np.pi * t ** (0.62 * ponta)) ** 0.85
        meia[-1] = 0
        a = math.radians(rumo) + curva * (t - 0.2)
        passo = comprimento / 14
        eixo = np.array(pe, float) + np.concatenate([[[0, 0]], np.cumsum(np.stack([np.cos(a), np.sin(a) * aspecto], 1)[1:] * passo, 0)])
        lado = np.stack([-np.sin(a), np.cos(a) * aspecto], 1)
        esq, dir_ = eixo + lado * meia[:, None], eixo - lado * meia[:, None]
        self.poligono(np.concatenate([esq, dir_[::-1]]), _cor(cor, 0.70))
        for borda, tom in ((esq, 1.10), (dir_, 0.90)):
            dentro = eixo + (borda - eixo) * 0.86
            self.poligono(np.concatenate([eixo, dentro[::-1]]), _cor(cor, tom))
        for k in range(3, 12, 2):       # nervuras laterais
            for borda in (esq, dir_):
                q = min(k + 2, 14)
                self.linha([eixo[k], eixo[k] + (borda[q] - eixo[k]) * 0.75], _cor(cor, 1.18), largura * 0.035)
        self.linha(eixo[:-1], _cor((cor[0] * 1.25 + 12, cor[1] * 1.18 + 10, cor[2] * 1.1 + 8)), largura * 0.10)
        return eixo


def _varia(sorte, cor, forca=0.16):
    """Tom de uma folha: mais clara ou escura, e às vezes puxando para o amarelo ou o ocre."""
    c = np.array(cor, float) * (1 + forca * sorte.uniform(-1, 1))
    k = sorte.random()
    if k > 0.90:
        c = c * 0.6 + np.array([150, 112, 58]) * 0.4
    elif k > 0.70:
        c = c * 0.8 + np.array([132, 134, 66]) * 0.2
    return tuple(c)


def _ramo(casa, semente, cor, folhas, comprimento, largura, galhos=5, madeira=(92, 74, 56), ponta=1.0, abre=46):
    """Ramo com galhinhos alternados, folhas em volta de cada um e as de cima por último."""
    t, sorte = Tela(casa), np.random.default_rng(semente)
    eixo = np.array([[0.5 + 0.05 * math.sin(3 * y + semente), y * 0.79] for y in np.linspace(0, 1, 12)])
    hastes = [(eixo, 90.0)]
    for i in range(galhos):
        y = 0.10 + 0.62 * i / max(galhos - 1, 1)
        lado = 1 if i % 2 else -1
        pe = eixo[int(y * 11)]
        rumo = 90 - lado * (abre + sorte.uniform(-8, 8))
        c = (0.42 - 0.20 * y) * sorte.uniform(0.85, 1.1)
        a = np.radians(rumo + lado * np.linspace(0, 18, 8))
        hastes.append((pe + np.concatenate([[[0, 0]], np.cumsum(np.stack([np.cos(a), np.sin(a)], 1)[1:] * c / 7, 0)]), rumo))
    lista = []
    for haste, rumo in hastes:
        n = max(3, round(folhas * np.linalg.norm(np.diff(haste, axis=0), axis=1).sum()))
        for i in range(n):
            f = 0.18 + 0.82 * (i + 0.5) / n
            k = f * (len(haste) - 1)
            pe = haste[int(k)] + (haste[min(int(k) + 1, len(haste) - 1)] - haste[int(k)]) * (k % 1)
            lado = 1 if i % 2 else -1
            lista.append((sorte.random(), pe, rumo - lado * sorte.uniform(24, 62) * (1.15 - 0.8 * f), sorte.uniform(0.78, 1.15)))
        lista.append((2.0, haste[-1], rumo + sorte.uniform(-12, 12), 1.05))
    for haste, _ in hastes:
        t.linha(haste, madeira, 0.012)
    for _, pe, rumo, tam in sorted(lista, key=lambda f: f[0]):
        t.folha(pe, rumo, comprimento * tam, largura * tam, _varia(sorte, cor), ponta, sorte.uniform(-0.5, 0.5))
    return t, sorte


def _fronde(casa, semente, cor, pares, recuo):
    """Fronde de samambaia: ráquis e pinas que afinam para a ponta, cada pina com lóbulos."""
    t, sorte = Tela(casa), np.random.default_rng(semente)
    aspecto = t.w / t.h
    for i in range(pares):
        y = 0.03 + 0.93 * (i / pares) ** 0.92
        cheio = min(1.0, (y + 0.03) / recuo) ** 0.7 * (1 - y) ** 0.72
        for lado in (-1, 1):
            c = 0.47 * cheio * sorte.uniform(0.92, 1.05) + 0.02
            rumo = 90 - lado * (74 - 26 * y)
            a = math.radians(rumo)
            tom = _varia(sorte, cor, 0.10)
            n = max(3, int(12 * c / 0.47))
            for k in range(n):          # lóbulos, do pé para a ponta
                f = (k + 0.6) / n
                pe = np.array([0.5 + math.cos(a) * c * f, y + math.sin(a) * c * f * aspecto])
                for s in (-1, 1):
                    t.folha(pe, rumo + s * 52, 0.075 * (1 - 0.72 * f) * (0.5 + 0.6 * cheio) + 0.008, 0.017 * (1 - 0.5 * f), tom, 0.8, 0, aspecto)
            t.linha([(0.5, y), (0.5 + math.cos(a) * c, y + math.sin(a) * c * aspecto)], _cor(tom, 0.86), 0.010)
    t.linha([(0.5, 0), (0.5, 0.97)], (112, 96, 58), 0.018)
    return t


def _lamina(casa, semente, pe, meio, ponta, veios):
    """Folha comprida: a forma vem da malha, aqui só a cor ao longo dela e os veios."""
    t, sorte = Tela(casa), np.random.default_rng(semente)
    y = np.linspace(1, 0, t.h)[:, None, None]
    pe, meio, ponta = (np.array(c, float) for c in (pe, meio, ponta))
    cor = np.where(y < 0.55, pe + (meio - pe) * (y / 0.55), meio + (ponta - meio) * ((y - 0.55).clip(0) / 0.45) ** 1.6)
    x = np.linspace(-1, 1, t.w)[None, :, None]
    ondas = sum(np.sin(x * f + sorte.uniform(0, 6)) for f in (veios, veios * 1.7, veios * 2.9)) / 3
    cor = cor * (1 + 0.10 * ondas + 0.20 * np.exp(-(x / 0.10) ** 2) - 0.06 * np.sign(x))
    t.img = Image.fromarray(np.dstack([cor.clip(0, 255), np.full((t.h, t.w), 255)]).astype(np.uint8), "RGBA")
    return t


def _ruido(sorte, h, w, celulas, oitavas=4):
    """Ruído suave que emenda na horizontal, de 0 a 1."""
    soma, peso, total = np.zeros((h, w)), 1.0, 0.0
    for k in range(oitavas):
        n = celulas * 2 ** k
        g = sorte.random((max(2, n * h // w) + 2, n))
        g = np.concatenate([g, g[:, :1]], 1)
        yy, xx = np.linspace(0, g.shape[0] - 1.001, h), np.linspace(0, n - 1e-3, w)
        y0, x0 = yy.astype(int), xx.astype(int)
        fy, fx = (yy - y0)[:, None], (xx - x0)[None, :]
        fy, fx = fy * fy * (3 - 2 * fy), fx * fx * (3 - 2 * fx)
        a = g[y0][:, x0] * (1 - fx) + g[y0][:, x0 + 1] * fx
        b = g[y0 + 1][:, x0] * (1 - fx) + g[y0 + 1][:, x0 + 1] * fx
        soma += peso * (a * (1 - fy) + b * fy)
        total += peso
        peso *= 0.55
    return soma / total


def _superficie(casa, semente, cores, celulas, estica=1.0, contraste=1.0):
    """Musgo, líquen e casca: ruído em várias escalas passado por uma escala de cores."""
    t, sorte = Tela(casa), np.random.default_rng(semente)
    n = _ruido(sorte, int(t.h * estica), t.w, celulas, 5)
    n = np.asarray(Image.fromarray((n * 255).astype(np.uint8)).resize((t.w, t.h), Image.BICUBIC), float) / 255
    grao = _ruido(sorte, t.h, t.w, celulas * 14, 2)
    v = np.clip(0.5 + contraste * (n - 0.5) * 2.2 + 0.55 * (grao - 0.5), 0, 1)
    escala = np.array(cores, float)
    k = v * (len(escala) - 1.001)
    i = k.astype(int)
    cor = escala[i] + (escala[i + 1] - escala[i]) * (k - i)[..., None]
    t.img = Image.fromarray(np.dstack([cor, np.full((t.h, t.w), 255)]).astype(np.uint8), "RGBA")
    return t


def _tapete(casa, semente, cores, celulas, cheio, contraste=1.0):
    """Musgo e líquen: a superfície acima, recortada numa mancha que se desfaz em ilhas para a borda. `cheio`: até que
    fração do raio ela é contínua."""
    t = _superficie(casa, semente, cores, celulas, contraste=contraste)
    sorte = np.random.default_rng(semente + 100)
    y, x = np.mgrid[0:t.h, 0:t.w]
    r = np.hypot(x / t.w - 0.5, y / t.h - 0.5) * 2
    largo, miudo = _ruido(sorte, t.h, t.w, 5, 3), _ruido(sorte, t.h, t.w, 22, 3)
    falta = np.clip((r - cheio) / (0.97 - cheio), 0, None)      # 0 no meio, 1 na borda
    dentro = (0.45 * largo + 0.55 * miudo - 0.5) * 3.4 + 0.42 - 1.05 * falta
    cor = np.asarray(t.img, float)[..., :3]
    # Tufinhos: claros em cima, escuros nos vãos e na beira de cada ilha.
    cor = cor * (0.62 + 0.55 * miudo + 0.25 * np.clip(dentro * 1.6, 0, 1))[..., None]
    t.img = Image.fromarray(np.dstack([cor.clip(0, 255), np.where((dentro > 0) & (r < 0.98), 255, 0)]).astype(np.uint8), "RGBA")
    return t


def _ninfeia():
    t = Tela("ninfeia")
    a = np.radians(np.linspace(14, 346, 60))
    r = 0.485 * (1 + 0.012 * np.sin(9 * a))
    borda = np.stack([0.5 + r * np.cos(a), 0.5 + r * np.sin(a)], 1)
    centro = np.array([[0.53, 0.5]])
    t.poligono(np.concatenate([centro, borda]), (74, 66, 46))
    t.poligono(np.concatenate([centro, 0.5 + (borda - 0.5) * 0.955]), (58, 74, 48))
    t.poligono(np.concatenate([centro, 0.5 + (borda - 0.5) * 0.62]), (65, 82, 53))
    for g in np.radians(np.linspace(24, 336, 15)):
        t.linha([(0.53, 0.5), (0.5 + 0.45 * math.cos(g), 0.5 + 0.45 * math.sin(g))], (88, 100, 68), 0.007)
    return t


def _colheita():
    """O arbusto que se colhe: folha larga e cachos de frutos cor de creme, que nenhuma outra planta tem."""
    t, sorte = _ramo("colheita", 41, (84, 108, 60), 17, 0.155, 0.048, 7, ponta=1.15, abre=52)
    for cx, cy in ((0.33, 0.44), (0.69, 0.56), (0.50, 0.80), (0.60, 0.27)):
        for _ in range(8):
            x, y, r = cx + sorte.normal(0, 0.034), cy + sorte.normal(0, 0.034), sorte.uniform(0.019, 0.027)
            for k, cor in ((1.0, (140, 96, 58)), (0.84, (212, 164, 98)), (0.42, (240, 212, 158))):
                q = t.p([(x - r * k - 0.004 * (1 - k), y + r * k), (x + r * k, y - r * k)])
                t.d.ellipse([q[0], q[1]], fill=(*cor, 255))
    return t


def _espiga():
    t = Tela("espiga")
    y = np.linspace(1, 0, t.h)[:, None, None]
    x = np.linspace(-1, 1, t.w)[None, :, None]
    grao = _ruido(np.random.default_rng(5), t.h, t.w, 24, 2)[..., None]
    cor = np.array([98, 64, 38.0]) * (1.05 - 0.35 * x ** 2) * (0.72 + 0.56 * grao) * (0.9 + 0.2 * y)
    t.img = Image.fromarray(np.dstack([cor.clip(0, 255), np.full((t.h, t.w), 255)]).astype(np.uint8), "RGBA")
    return t


def desenhar():
    telas = {
        "ramo_a": _ramo("ramo_a", 11, (82, 104, 55), 30, 0.112, 0.030, 9)[0],
        "ramo_b": _ramo("ramo_b", 12, (92, 110, 58), 27, 0.106, 0.034, 8, ponta=0.9, abre=54)[0],
        "ramo_fino": _ramo("ramo_fino", 13, (98, 114, 74), 33, 0.132, 0.0145, 9, ponta=0.85, abre=36)[0],
        "ramo_miudo": _ramo("ramo_miudo", 14, (92, 106, 62), 40, 0.078, 0.024, 10, (106, 72, 52), 1.1)[0],
        "colheita": _colheita(),
        "ninfeia": _ninfeia(),
        "musgo": _tapete("musgo", 21, [(54, 52, 36), (68, 68, 43), (82, 81, 52), (100, 94, 66)], 5, 0.10),
        "liquen": _tapete("liquen", 22, [(78, 72, 60), (92, 87, 72), (104, 99, 82), (110, 98, 76)], 4, 0.0, 1.2),
        "fronde_a": _fronde("fronde_a", 31, (80, 106, 52), 30, 0.22),
        "fronde_b": _fronde("fronde_b", 32, (98, 112, 58), 26, 0.34),
        "casca": _superficie("casca", 23, [(48, 38, 31), (84, 68, 54), (112, 94, 76), (140, 124, 104)], 9, 0.28, 1.25),
        "lamina": _lamina("lamina", 24, (92, 88, 48), (90, 108, 52), (138, 134, 74), 9),
        "espiga": _espiga(),
        "junco": _lamina("junco", 25, (104, 104, 62), (84, 106, 60), (126, 122, 70), 14),
        "palha": _lamina("palha", 26, (98, 96, 54), (118, 116, 68), (138, 130, 84), 7),
        "topo": _superficie("topo", 27, [(96, 74, 50), (134, 106, 74), (156, 128, 92), (120, 94, 66)], 3, contraste=0.8),
    }
    atlas = np.zeros((LADO, LADO, 4), np.uint8)
    for nome, (x, y, w, h) in CASAS.items():
        img = np.asarray(telas[nome].img, float) / 255
        lh, lw = h - 2 * FOLGA, w - 2 * FOLGA
        pre = np.dstack([img[..., :3] ** 2.2 * img[..., 3:], img[..., 3:]])
        pre = pre.reshape(lh, AMPLIA, lw, AMPLIA, 4).mean((1, 3))
        alfa = pre[..., 3:]
        media = pre[..., :3].sum((0, 1)) / alfa.sum()
        # Onde é transparente, a cor da folha mais próxima, e longe dela a média.
        solto = Image.fromarray((np.dstack([pre[..., :3], alfa]) * 255).clip(0, 255).astype(np.uint8), "RGBA").filter(ImageFilter.GaussianBlur(4))
        solto = np.asarray(solto, float) / 255
        perto = np.where(solto[..., 3:] > 0.02, solto[..., :3] / np.maximum(solto[..., 3:], 0.02), media)
        cor = np.where(alfa > 0.02, pre[..., :3] / np.maximum(alfa, 0.02), perto)
        casa = np.empty((h, w, 4))
        casa[..., :3], casa[..., 3] = media, 0
        casa[FOLGA:-FOLGA, FOLGA:-FOLGA] = np.dstack([cor, alfa])
        if alfa.min() > 0.99:           # superfície cheia: a folga repete a borda
            casa = np.pad(np.dstack([cor, alfa]), ((FOLGA, FOLGA), (FOLGA, FOLGA), (0, 0)), "edge")
        casa[..., :3] = casa[..., :3].clip(0, 1) ** (1 / 2.2)
        atlas[y:y + h, x:x + w] = (casa * 255).round().clip(0, 255).astype(np.uint8)
    return Image.fromarray(atlas, "RGBA")
