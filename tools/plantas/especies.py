"""As espécies do planeta recém-verde. Metros, +Y para cima, origem no chão."""

from __future__ import annotations

import math

import numpy as np

from malha import Planta, carta, fita, polar, tubo, unit

ESPECIES = {}


def especie(nome, tri):
    """`tri`: limite de triângulos em cada nível."""
    def registrar(f):
        ESPECIES[nome] = (f, tri)
        return f
    return registrar


def _arco(pe, angulo, comprimento, abre0, abre1, pontos):
    """Eixo de uma lâmina: sai com a inclinação `abre0` e chega à ponta com `abre1`."""
    t = np.linspace(0, 1, 25)
    inclina = abre0 + (abre1 - abre0) * t ** 1.5
    d = np.stack([polar(angulo, i) for i in inclina])
    eixo = np.asarray(pe, float) + np.concatenate([[[0, 0, 0]], np.cumsum(d[1:] * comprimento / 24, 0)])
    return eixo[np.linspace(0, 24, pontos).round().astype(int)]


def _lamina(p, pe, angulo, comprimento, largura, abre0, abre1, casa, tamanhos, tom, altura, segmentos=(4, 3, 2), balanco=1.0):
    vira = angulo + math.pi / 2 + p.sorte.uniform(-0.5, 0.5)
    lado = np.array([math.cos(vira), 0, math.sin(vira)])
    malhas = []
    for n in segmentos:
        eixo = _arco(pe, angulo, comprimento, abre0, abre1, n)
        t = np.linspace(0, 1, n)
        # A normal puxa para o céu: um tufo recebe luz como o chão em volta, não como lâminas soltas.
        malhas.append(fita(eixo, lado, largura * np.clip(1.15 - t ** 2.2, 0.35, 1), casa, 0.1, 0.9, frente=polar(angulo, 0.45) * 1.3))
    for nivel, (P, N, UV, F, eixo) in enumerate(malhas):
        so = [None] * 3
        so[nivel] = (P, N, UV, F)
        p.soma(so, lambda _, e=eixo: e, tamanhos, balanco=lambda P: (P[:, 1] / altura).clip(0, 1) ** 1.6 * balanco, tom=tom,
               ao=lambda P: 0.34 + 0.66 * (P[:, 1] / altura).clip(0, 1) ** 0.75)


def _tufo(semente, laminas, altura, abre, raio, casas, espigas=0):
    p = Planta(semente)
    s = p.sorte
    for i in range(laminas):
        fica1, fica2 = i % 5 < 2, i % 10 in (0, 5, 6)
        tamanhos = (1.7 if fica1 else 0, 4.2 if fica1 and fica2 else 0)
        angulo = i * 2.39996 + s.uniform(-0.4, 0.4)
        r = raio * math.sqrt((i + 0.5) / laminas)
        c = altura * s.uniform(0.62, 1.12) * (1.08 - 0.30 * r / raio)
        abre0 = 0.10 + 0.40 * r / raio
        _lamina(p, (math.cos(angulo) * r, -0.02, math.sin(angulo) * r), angulo + s.uniform(-0.5, 0.5), c, 0.0125 * s.uniform(0.8, 1.25),
                abre0, abre0 + abre * s.uniform(0.7, 1.25), casas[int(s.random() * len(casas))], tamanhos, s.random(), altura)
    for i in range(espigas):
        angulo, c = s.uniform(0, 6.28), altura * s.uniform(1.25, 1.55)
        eixo = _arco((s.uniform(-0.04, 0.04), 0, s.uniform(-0.04, 0.04)), angulo, c, 0.05, 0.45, 4)
        P, N, UV, F, meio = fita(eixo, polar(angulo + 1.57, 1.57), [0.004, 0.004, 0.004, 0.004], "palha", ponta=False, frente=(0, 1, 0))
        so = [(P, N, UV, F), None, None]
        p.soma(so, lambda _, e=meio: e, (1, 0), balanco=lambda P: (P[:, 1] / altura).clip(0, 1.4) ** 1.6 / 1.6, tom=0.8)
        P, N, UV, F, meio = fita([eixo[-1] + (eixo[-1] - eixo[-2]) * k for k in (-0.25, 0.1, 0.5)], polar(angulo + 1.57, 1.57),
                                 [0.007, 0.017, 0.0], "palha", frente=(0, 1, 0))
        p.soma([(P, N, UV, F)] * 2 + [None], lambda _, e=meio: e, (0, 0), balanco=0.9, tom=0.9)
    return p


@especie("grass_01", (260, 80, 16))
def capim_fino():
    return _tufo(1, 34, 0.34, 0.95, 0.15, ("lamina",)*6 + ("palha",))


@especie("grass_02", (260, 80, 16))
def capim_espigado():
    return _tufo(2, 30, 0.46, 0.75, 0.13, ("lamina",)*5 + ("palha",), 4)


@especie("grass_03", (260, 80, 16))
def capim_baixo():
    return _tufo(3, 36, 0.20, 1.25, 0.21, ("lamina",))


def _almofadas(semente, quantas, espalha, raio, altura, casa):
    """Musgo e líquen: calotas irregulares que se encostam."""
    p = Planta(semente)
    s = p.sorte
    from folhas import uv
    for i in range(quantas):
        a, d = i * 2.4 + s.uniform(-0.4, 0.4), espalha * math.sqrt(i / quantas)
        c = np.array([math.cos(a) * d, 0, math.sin(a) * d])
        r, h = raio * s.uniform(0.7, 1.15) * (1 - 0.35 * i / quantas), altura * s.uniform(0.6, 1.2) * (1 - 0.3 * i / quantas)
        ondas = s.uniform(0, 6.28, 3)
        malhas = []
        for faces, aneis in ((11, (0.42, 0.78, 1.0)), (7, (0.62, 1.0)), (5, (1.0,))):
            ang = np.linspace(0, 2 * np.pi, faces, endpoint=False)
            borda = r * (1 + 0.16 * np.sin(2 * ang + ondas[0]) + 0.10 * np.sin(3 * ang + ondas[1]) + 0.07 * np.sin(5 * ang + ondas[2]))
            P, N = [c + [0, h * (0.45 if faces == 5 else 1), 0]], [[0, 1, 0]]     # sem anel do meio, a calota viraria pirâmide
            for k in aneis:
                y = h * math.sqrt(max(0.0, 1 - k * k)) - 0.03 * (k == 1.0)
                for g, b in zip(ang, borda):
                    P.append(c + [math.cos(g) * b * k, y, math.sin(g) * b * k])
                    N.append(unit([math.cos(g) * k * h / r * 1.6, 1.05 - 0.55 * k, math.sin(g) * k * h / r * 1.6]))
            F = [(0, 1 + (k + 1) % faces, 1 + k) for k in range(faces)]
            for n in range(len(aneis) - 1):
                for k in range(faces):
                    u, v = 1 + n * faces + k, 1 + n * faces + (k + 1) % faces
                    F += [(u, v, u + faces), (v, v + faces, u + faces)]
            P = np.array(P)
            malhas.append((P, np.array(N, float), uv(casa, 0.5 + P[:, 0] * 0.95, 0.5 + P[:, 2] * 0.95), np.array(F)))
        p.soma(malhas, c, (1.0, 1.25 if i < 3 else 0), tom=s.random(), ao=lambda P: 0.78 + 0.22 * (P[:, 1] / altura).clip(0, 1), folha=0.55)
    return p


@especie("moss_01", (460, 180, 16))
def musgo():
    return _almofadas(4, 8, 0.30, 0.15, 0.040, "musgo")


@especie("moss_02", (400, 150, 16))
def liquen():
    return _almofadas(5, 7, 0.24, 0.11, 0.014, "liquen")


@especie("fern_01", (260, 90, 20))
def samambaia():
    return _samambaia(6, 11, 0.66, "fronde_a", 0.50)


@especie("fern_02", (260, 90, 20))
def samambaia_aberta():
    return _samambaia(7, 9, 0.52, "fronde_b", 0.72)


def _samambaia(semente, frondes, comprimento, casa, abre):
    p = Planta(semente)
    s = p.sorte
    from folhas import uv
    for i in range(frondes):
        angulo = i * 2 * math.pi / frondes * 1.0 + s.uniform(-0.25, 0.25) + (0.3 if i % 2 else 0)
        dentro = i % 3 == 2                 # as do meio são mais novas e mais em pé
        c = comprimento * s.uniform(0.85, 1.12) * (0.78 if dentro else 1)
        a0, a1 = (0.12, 0.95) if dentro else (abre, abre + s.uniform(1.0, 1.25))
        lado = polar(angulo + math.pi / 2, math.pi / 2)
        malhas = []
        for n in (6, 4, 3):
            eixo = _arco((0, 0.0, 0), angulo, c, a0, a1, n)
            cima = unit(np.cross(lado, np.gradient(eixo, axis=0)))
            cima = np.where(cima[:, 1:2] < 0, -cima, cima)
            P, N, UV = [], [], []
            for k in range(n):
                v, meia = k / (n - 1), 0.215 * c
                for u in ((-1, 0, 1) if n > 3 else (-1, 1)):    # em V: as duas metades caem um pouco
                    P.append(eixo[k] + lado * u * meia - cima[k] * abs(u) * meia * 0.30)
                    N.append(cima[k] + lado * u * 0.25 + [0, 0.5, 0])
                    UV.append(uv(casa, 0.5 + 0.5 * u, v))
            m = 3 if n > 3 else 2
            F = [t for k in range(n - 1) for u in range(m - 1)
                 for t in ((k * m + u, k * m + u + 1, (k + 1) * m + u), (k * m + u + 1, (k + 1) * m + u + 1, (k + 1) * m + u))]
            malhas.append((np.array(P), np.array(N), np.array(UV), np.array(F)))
        tamanhos = (1.12 if i % 3 != 1 else 0, 1.25 if i % 3 == 0 else 0)
        raio = lambda P: np.hypot(P[:, 0], P[:, 2]) / comprimento  # noqa: E731
        p.soma(malhas, (0, 0, 0), tamanhos, balanco=lambda P: raio(P).clip(0, 1) ** 1.5, tom=0.2 + 0.6 * s.random() + 0.2 * dentro,
               ao=lambda P: 0.38 + 0.62 * (raio(P) * 1.3).clip(0, 1))
    return p


def _copa(p, centro, raios, cartas, tamanho, casas, fica1, fica2, cheio=0.72, cresce=(1.45, 1.75), balanco=(0.4, 0.9), chao=None, dobra=0.16):
    """Cartas de ramo em volta de um elipsoide, apontando para fora e para cima. As normais seguem o elipsoide: a copa
    recebe luz como um volume só."""
    s = p.sorte
    centro, raios = np.asarray(centro, float), np.asarray(raios, float)
    for i in range(cartas):
        y = 1 - 1.72 * (i + 0.5) / cartas
        a = i * 2.39996 + s.uniform(-0.3, 0.3)
        d = np.array([math.cos(a) * math.sqrt(max(0, 1 - y * y)), y, math.sin(a) * math.sqrt(max(0, 1 - y * y))])
        fundo = cheio + (1 - cheio) * s.random() ** 0.6
        c = centro + d * raios * fundo
        if chao is not None:
            c[1] = max(c[1], chao)
        cima = unit(d * np.array([1, 0.75, 1]) + [0, 0.38, 0] + s.normal(0, 0.24, 3))
        frente = unit(np.cross(cima, s.normal(0, 1, 3)))
        if frente @ (d + [0, 0.4, 0]) < 0:
            frente = -frente
        t = tamanho * s.uniform(0.82, 1.2)
        casa, malhas = casas[int(s.random() * len(casas))], []
        for d_ in (dobra, dobra, 0):
            P, _, UV, F = carta(c, cima, frente, t, t, casa, d_, 0.45)
            malhas.append((P, unit((P - centro) / raios) + 0.35 * d + [0, 0.18, 0], UV, F))
        def ao(P):
            dentro = np.linalg.norm((P - centro) / raios, axis=1)
            return (0.30 + 0.62 * dentro.clip(0, 1.1) ** 1.6) * (0.74 + 0.26 * ((P[:, 1] - centro[1]) / raios[1] * 0.5 + 0.5).clip(0, 1))
        um = i % fica1 == 0
        p.soma(malhas, c, (cresce[0] if um else 0, cresce[1] if um and (i // fica1) % fica2 == 0 else 0),
               balanco=balanco[0] + (balanco[1] - balanco[0]) * float(np.clip(d[1] * 0.5 + 0.5, 0, 1)), tom=s.random(), ao=ao)


def _arbusto(semente, casas, raio, altura, cartas, tamanho, hastes=6, fica=(3, 2)):
    p = Planta(semente)
    s = p.sorte
    for i in range(hastes):
        a = i * 2 * math.pi / hastes + s.uniform(-0.3, 0.3)
        fim = np.array([math.cos(a) * raio * 0.55, altura * s.uniform(0.6, 0.8), math.sin(a) * raio * 0.55])
        eixo = [(0, -0.04, 0), fim * [0.35, 0.45, 0.35], fim]
        p.soma([tubo(eixo, [0.017, 0.011, 0.005], 4, "casca"), None, None], (0, 0, 0), (0, 0), balanco=lambda P: (P[:, 1] / altura).clip(0, 1) * 0.5, tom=0.3, ao=0.5, folha=0)
    _copa(p, (0, altura * 0.50, 0), (raio, altura * 0.52, raio), cartas, tamanho, casas, *fica, chao=tamanho * 0.30)
    return p


@especie("shrub_01", (290, 90, 24))
def arbusto():
    return _arbusto(8, ("ramo_miudo",), 0.46, 0.62, 46, 0.42)


@especie("shrub_02", (290, 90, 24))
def arbusto_esguio():
    return _arbusto(9, ("ramo_fino",), 0.42, 0.88, 44, 0.48)


@especie("harvest_01", (290, 90, 24))
def arbusto_colhivel():
    return _arbusto(10, ("colheita",), 0.40, 0.72, 36, 0.46, fica=(2, 3))


def _arvore(semente, altura, casas, copas, cartas, tamanho, raio_tronco, curva, inicio=0.34):
    """Tronco curvo, galhos até cada bola de folhas e as folhas em volta delas."""
    p = Planta(semente)
    s = p.sorte
    t = np.linspace(0, 1, 7)
    fase = s.uniform(0, 6.28)
    tronco = np.stack([curva * np.sin(2.4 * t + fase) - curva * math.sin(fase), -0.12 + t * altura * 0.86,
                       curva * np.cos(2.0 * t + fase) - curva * math.cos(fase)], 1)
    raios = raio_tronco * (1.02 - 0.86 * t) * (1 + 0.55 * np.exp(-t * 14))
    def verga(P):
        return ((P[:, 1] / altura).clip(0, 1) ** 1.7) * 0.55
    pega = [0, 1, 3, 6]
    p.soma([tubo(tronco, raios, 8, "casca"), tubo(tronco[pega], raios[pega], 6, "casca"),
            tubo(tronco[[0, 3, 6]], raios[[0, 3, 6]] * 1.1, 4, "casca")],
           (0, 0, 0), balanco=verga, tom=0.4, ao=lambda P: 0.55 + 0.45 * (P[:, 1] / 0.6).clip(0, 1), folha=0)
    for i, (sobe, sai, r) in enumerate(copas):
        a = i * 2.39996 + fase
        nasce = inicio + (0.92 - inicio) * min(1.0, max(0.0, sobe - 0.22))
        k = nasce * 6
        pe = tronco[int(k)] + (tronco[min(int(k) + 1, 6)] - tronco[int(k)]) * (k % 1)
        centro = np.array([pe[0] + math.cos(a) * sai, sobe * altura, pe[2] + math.sin(a) * sai])
        meio = (pe + centro) / 2 + [0, -0.10 * sai, 0]
        grosso = raio_tronco * 0.42 * (1.1 - 0.6 * nasce)
        if sai > 0.05:
            p.soma([tubo([pe, meio, centro], [grosso, grosso * 0.7, grosso * 0.3], 4, "casca"),
                    tubo([pe, centro], [grosso, grosso * 0.4], 3, "casca", 0.5), None], pe, (1.0, 0), balanco=verga, tom=0.4, ao=0.6, folha=0)
        n = round(cartas * r * r)
        _copa(p, centro, (r, r * 0.78, r), n, tamanho, casas, 3, 2, 0.55, (1.55, 1.75), (0.45, 0.85))
    return p


@especie("tree_01", (960, 360, 130))
def arvore_jovem():
    return _arvore(11, 3.6, ("ramo_a", "ramo_a", "ramo_b"), [(0.92, 0.0, 0.62), (0.74, 0.62, 0.66), (0.66, 0.74, 0.62), (0.78, 0.55, 0.60),
                                                          (0.56, 0.70, 0.52), (0.60, 0.62, 0.50)], 66, 0.62, 0.075, 0.16)


@especie("tree_02", (960, 360, 130))
def arvore_esguia():
    return _arvore(12, 4.6, ("ramo_fino", "ramo_fino", "ramo_a"), [(0.95, 0.0, 0.46), (0.84, 0.30, 0.52), (0.74, 0.42, 0.56), (0.64, 0.50, 0.56),
                                                                (0.54, 0.52, 0.54), (0.45, 0.46, 0.46), (0.70, 0.30, 0.5)], 78, 0.62, 0.070, 0.10, 0.22)


@especie("tree_03", (960, 360, 130))
def arvore_nova():
    return _arvore(13, 2.5, ("ramo_b",), [(0.90, 0.0, 0.48), (0.72, 0.36, 0.50), (0.66, 0.44, 0.48), (0.58, 0.40, 0.42)], 84, 0.50, 0.045, 0.12)


@especie("log_01", (120, 60, 24))
def tora():
    """Madeira cortada: ocupa a coluna inteira, que é a colisão dela."""
    p = Planta(14)
    eixo = [(0, -0.12, 0), (0, 0.08, 0), (0.01, 0.55, 0), (0, 1.0, 0.01)]
    p.soma([tubo(eixo, [0.52, 0.45, 0.41, 0.40], 12, "casca", 2, "topo"), tubo([eixo[0], eixo[1], eixo[3]], [0.52, 0.45, 0.40], 8, "casca", 2, "topo"),
            tubo([eixo[0], eixo[3]], [0.48, 0.40], 6, "casca", 1, "topo")], (0, 0, 0), tom=0.45,
           ao=lambda P: 0.45 + 0.55 * (P[:, 1] / 0.35).clip(0, 1), folha=0)
    return p


def _margem(semente, laminas, altura, espigas):
    p = Planta(semente)
    s = p.sorte
    for i in range(laminas):
        fica1, fica2 = i % 2 == 0, i % 4 == 0
        angulo, r = i * 2.39996, 0.17 * math.sqrt((i + 0.5) / laminas)
        c = altura * s.uniform(0.7, 1.1)
        _lamina(p, (math.cos(angulo) * r, -0.06, math.sin(angulo) * r), angulo + s.uniform(-0.6, 0.6), c, 0.021 * s.uniform(0.8, 1.2), 0.04,
                0.30 + 0.75 * s.random() ** 2, "junco", (1.6 if fica1 else 0, 3.0 if fica2 else 0), s.random(), altura, (5, 4, 3), 0.8)
    for i in range(espigas):
        a, r = s.uniform(0, 6.28), 0.12 * s.random()
        eixo = _arco((math.cos(a) * r, -0.06, math.sin(a) * r), a, altura * s.uniform(1.0, 1.18), 0.02, 0.16, 5)
        def verga(P):
            return (P[:, 1] / altura).clip(0, 1.2) ** 1.6 * 0.7
        p.soma([tubo(eixo[[0, 2, 4]], [0.006, 0.005, 0.003], 3, "junco"), fita(eixo[[0, 2, 4]], polar(a + 1.57, 1.57), [0.011, 0.010, 0.008], "junco", ponta=False)[:4], None], (0, 0, 0), (0, 0), balanco=verga, tom=0.5)
        alto = unit(eixo[-1] - eixo[-2])
        topo = eixo[-1] - alto * 0.05
        cabeca = [topo - alto * 0.17, topo - alto * 0.15, topo - alto * 0.02, topo]
        p.soma([tubo(cabeca, [0.004, 0.0145, 0.0145, 0.003], 6, "espiga"), tubo([cabeca[0], cabeca[3]], [0.013, 0.012], 3, "espiga"), None], topo, (0, 0),
               balanco=verga, tom=0.5, folha=0.1)
    return p


@especie("reed_01", (340, 90, 24))
def taboa():
    return _margem(15, 18, 1.15, 4)


@especie("reed_02", (340, 90, 24))
def junco():
    return _margem(16, 24, 0.80, 0)


@especie("lily_01", (120, 60, 12))
def ninfeia():
    """Folhas boiando: o que sobrou, em mundo salvo, da folhagem que nascia sobre a água."""
    p = Planta(17)
    s = p.sorte
    from folhas import uv
    for i, (x, z, r) in enumerate([(-0.20, -0.17, 0.25), (0.24, -0.08, 0.21), (0.02, 0.26, 0.23), (-0.31, 0.19, 0.14), (0.31, 0.27, 0.13), (0.12, -0.34, 0.13)]):
        giro, c = s.uniform(0, 6.28), np.array([x, 0.012 + 0.004 * i, z])
        malhas = []
        for lados in (8, 8, 4):
            a = np.linspace(0, 2 * np.pi, lados, endpoint=False) + math.pi / lados
            k = 0.5 / math.cos(math.pi / lados)
            borda = np.stack([np.cos(a), np.zeros(lados), np.sin(a)], 1)
            P = np.concatenate([[c], c + borda * r * 2 * k + [0, 0.006, 0]])
            volta = np.stack([np.cos(a - giro), np.sin(a - giro)], 1) * k + 0.5
            UV = uv("ninfeia", np.concatenate([[0.5], volta[:, 0]]).clip(0, 1), np.concatenate([[0.5], volta[:, 1]]).clip(0, 1))
            N = np.concatenate([[[0, 1, 0]], borda * 0.12 + [0, 1, 0]])
            malhas.append((P, N, UV, np.array([(0, 1 + (j + 1) % lados, 1 + j) for j in range(lados)])))
        p.soma(malhas, c, (1.0, 1.15 if i < 3 else 0), balanco=0.0, tom=s.random(), folha=0.4)
    return p
