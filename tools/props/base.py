"""A base: domo central, módulos, corredores, tanques e mastros de kExterior (src/base_exterior.cpp).

Raio, altura do corpo e proporção do domo são os da tabela do jogo, de onde sai a colisão: mudou lá, muda aqui.
Origem no chão, no centro da peça; a porta e o corredor ficam em +Z e -Z."""

from __future__ import annotations

import math

from kit.detalhes import (alca, aletas, aro_de_parafusos, cabo_solto, corrimao, escada, janela, lampada, letreiro, listras,
                          mangueira, na_curva, parabolica, parafuso, parede, refletor, respiro, vigia)
from kit.malha import (ACO, AMARELO, BORRACHA_PRETA, BRANCO, BRANCO_USADO, CINZA, COBRE, ESCURO, FERRO, FOLHA, FOLHA_CLARA, GRAFITE,
                       JANELA, LARANJA, LUZ_QUENTE, LUZ_VERDE, LUZ_VERMELHA, OURO, TERRA, TITANIO, VISOR, cilindro_y, cilindro_z,
                       domo, girada, girar, retangulo)
from kit.saida import modelo

FUNDO = GRAFITE._replace(cor=(48, 49, 52))          # o casco que aparece nas juntas
POEIRA = dict(base=0.13, baixo=0.62, altura=0.55, topo=0.16, fresta=0.34)


def casco(k, raio, altura, razao, gomos, faixas, fileiras, destaque=lambda i, j: None, porta=None, vao=0.0, nu=2):
    """Parede em chapas, domo em gomos e a viga em anel entre os dois. `fileiras`: divisões da parede; `faixas`:
    latitudes do domo, com o número de gomos de cada uma. A parede abre `vao` graus em volta de `porta`."""
    esp = 0.055
    r = raio - esp
    k.torno([(r - 0.02, -0.5), (r - 0.02, altura)], lados=gomos * nu, mat=FUNDO, ch=0)
    parede_, cupula = cilindro_y(r), domo(r, raio * razao, altura)
    passo = 360 / gomos
    for j, (y0, y1) in enumerate(zip(fileiras, fileiras[1:])):
        for i in range(gomos):
            a = i * passo
            if porta is not None and abs((a + passo / 2 - porta + 180) % 360 - 180) < vao:
                continue
            k.chapa(parede_, (a, a + passo), (y0, y1), esp, destaque(i, j) or BRANCO, nu, 1, folga=0.012, ch=0.018)
    k.superficie(cupula, (0, 360), (0, 90), FUNDO, gomos * nu, 8)
    k.torno([(raio - 0.10, altura - 0.16), (raio + 0.10, altura - 0.16), (raio + 0.13, altura - 0.05), (raio + 0.13, altura + 0.05),
             (raio + 0.10, altura + 0.16), (raio - 0.16, altura + 0.20)], lados=gomos * nu, mat=CINZA, ch=0.02)
    for j, (v0, v1, n) in enumerate(faixas):
        p = 360 / n
        for i in range(n):
            mat = destaque(i, 10 + j) or BRANCO
            k.chapa(cupula, (i * p, (i + 1) * p), (v0, v1), esp, mat, max(2, gomos * nu // n), 2, folga=0.014, ch=0.018)


def nervura(k, raio, altura, razao, azimute, ate=78.0, larg=0.13, alt=0.12, mat=GRAFITE, desde=0.35):
    """Viga que sobe a parede e acompanha o domo."""
    S = domo(raio, raio * razao, altura)
    a = math.radians(azimute)
    fora = (math.sin(a), 0.0, math.cos(a))
    pts = [(fora[0] * raio, y, fora[2] * raio) for y in (desde, altura * 0.98)]
    pts += [tuple(na_curva(S, azimute, v)[0]) for v in (5, 14, 23, 32, 41, 50, 59, 68, ate) if v <= ate]
    if k.nivel:
        pts = pts[::2] + ([] if len(pts) % 2 else [pts[-1]])
    k.tubo(pts, 0.1, mat, curva=0, perfil=[(-0.05, -larg / 2), (alt, -larg / 2), (alt, larg / 2), (-0.05, larg / 2)], frente=fora)


def sapatas(k, raio, n, inicio=0.0, pula=()):
    """Anel de fundação enterrado e os pés parafusados."""
    k.torno([(raio - 0.10, -0.6), (raio + 0.26, -0.6), (raio + 0.24, 0.16), (raio + 0.12, 0.30), (raio - 0.10, 0.34)], lados=max(24, int(raio * 5)),
            mat=GRAFITE, ch=0.03)
    for i in k.em_volta(n, inicio, raio + 0.22):
        if i in pula:
            continue
        k.caixa((0.62, 0.50, 0.40), (0, 0.05, 0.05), CINZA, ch=0.04, afina=(0.72, 0.62))
        k.caixa((0.80, 0.10, 0.58), (0, -0.02, 0.08), FERRO, ch=0.02)
        for x in (-0.32, 0.32):
            parafuso(k, (x, 0.03, 0.27), (0, 1, 0), 0.032)


def gola(k, raio, saida, altura, mat=CINZA):
    """Colar onde o corredor entra na parede, virado para +Z."""
    k.torno([(raio - 0.14, -0.9), (raio + 0.24, -0.9), (raio + 0.24, saida - 0.10), (raio + 0.16, saida), (raio - 0.14, saida)],
            (0, altura, 0), "z", 24, mat, 0.025)
    k.torno([(raio + 0.24, saida - 0.42), (raio + 0.30, saida - 0.40), (raio + 0.30, saida - 0.28), (raio + 0.24, saida - 0.26)],
            (0, altura, 0), "z", 24, LARANJA, 0.01)


def comporta(k, raio_parede):
    """A escotilha redonda da eclusa. Mesma leitura da porta de dentro (render_airlock_hatch_3d): chapa clara com aro de
    aço, disco interno escuro e barras em cruz. Pedido do jogador: "a porta de saida" tem de parecer "a de entrada"."""
    z = raio_parede + 0.05
    y = 2.05
    # Vestíbulo que tira a escotilha da parede curva.
    k.torno([(1.60, z - 1.0), (2.02, z - 1.0), (2.02, z + 0.02), (1.92, z + 0.12), (1.60, z + 0.12)], (0, y, 0), "z", 32, BRANCO_USADO, 0.03)
    k.torno([(2.02, z - 0.34), (2.07, z - 0.32), (2.07, z - 0.14), (2.02, z - 0.12)], (0, y, 0), "z", 32, LARANJA, 0.01)
    with k.em((0, y, z)):
        k.torno([(1.52, -0.1), (1.89, -0.1), (1.89, 0.17), (1.82, 0.22), (1.60, 0.22), (1.52, 0.12)], eixo="z", lados=36, mat=ACO, ch=0.02)
        aro_de_parafusos(k, 1.71, 16, 0.22, 0.042, FERRO)
        # Folha: oito gomos claros em volta do disco escuro.
        k.cilindro(1.54, -0.08, 0.02, eixo="z", lados=36, mat=FUNDO, ch=0)
        for i in range(8):
            a0, a1 = math.radians(45 * i + 1.6), math.radians(45 * i + 43.4)
            fora = [(1.49 * math.cos(a0 + (a1 - a0) * t / 4), 1.49 * math.sin(a0 + (a1 - a0) * t / 4)) for t in range(5)]
            dentro = [(1.16 * math.cos(a1 + (a0 - a1) * t / 4), 1.16 * math.sin(a1 + (a0 - a1) * t / 4)) for t in range(5)]
            k.extrusao(fora + dentro, 0.0, 0.09, BRANCO, ch=0.016)
        k.torno([(1.03, 0.0), (1.17, 0.0), (1.17, 0.13), (1.13, 0.16), (1.05, 0.16), (1.03, 0.12)], eixo="z", lados=32, mat=ACO, ch=0.012)
        aro_de_parafusos(k, 1.10, 12, 0.16, 0.022, FERRO, 15)
        k.cilindro(1.05, 0.0, 0.05, eixo="z", lados=32, mat=JANELA, ch=0)
        for g in (0, 90):
            k.caixa((2.10, 0.13, 0.08), (0, 0, 0.09), ESCURO, ch=0.015, giro=("z", g))
        k.torno([(0.20, 0.05), (0.30, 0.05), (0.30, 0.15), (0.26, 0.18), (0, 0.18)], eixo="z", lados=20, mat=GRAFITE, ch=0.012)
        k.anel(0.22, 0.024, (0, 0, 0.26), "z", 20, LARANJA, 6)
        for g in (0, 60, 120):
            k.caixa((0.42, 0.03, 0.03), (0, 0, 0.25), FERRO, ch=0.004, giro=("z", g))
        for s in (-1, 1):                                   # braços da dobradiça
            k.caixa((0.62, 0.17, 0.10), (1.62, s * 0.62, 0.20), GRAFITE, ch=0.02)
            k.cilindro(0.085, -0.16, 0.16, (1.92, s * 0.62, 0.16), lados=10, mat=FERRO)
    # Comando da porta e as duas lâmpadas.
    with k.em((-2.32, 1.55, z - 0.26)):
        k.caixa((0.34, 0.52, 0.42), (0, 0, 0), GRAFITE, ch=0.03)
        k.caixa((0.24, 0.17, 0.02), (0, 0.10, 0.215), LUZ_VERDE._replace(cor=(96, 214, 190)), ch=0)
        k.caixa((0.10, 0.10, 0.04), (0, -0.12, 0.22), LARANJA, ch=0.01)
        k.tubo([(0, -0.24, 0), (0, -0.85, 0.02), (0.05, -1.62, -0.05)], 0.028, BORRACHA_PRETA, 6)
    for x in (-1.0, 1.0):
        with k.em((x, 4.02, z + 0.02), ("x", 38)):
            refletor(k, LUZ_QUENTE, 0.36, 0.17, 0.16)
    # Soleira: chapa antiderrapante com a faixa amarela que marca a entrada.
    k.caixa((3.3, 0.24, 2.7), (0, -0.05, z + 1.12), GRAFITE, ch=0.03)
    k.caixa((2.6, 0.02, 2.1), (0, 0.078, z + 1.10), FERRO, ch=0.006)
    if not k.nivel:
        for i in range(7):
            k.caixa((2.5, 0.016, 0.05), (0, 0.093, z + 0.26 + 0.28 * i), TITANIO, ch=0.004)
    for s in (-1, 1):
        with k.em((s * 1.47, 0.07, z + 1.12), [("x", -90), ("z", 90)]):
            listras(k, 2.6, 0.24, 10)
        with k.em((s * 1.80, 0, z + 1.0)):
            corrimao(k, [(0, 0.02, -0.9), (0, 0.02, 1.35)], 1.02, passo=1.1)


def exaustor(k, w=0.7):
    """Caixa de ar com ventoinha por cima."""
    k.caixa((w, w * 0.8, w), (0, w * 0.4, 0), BRANCO_USADO, ch=0.035)
    k.torno([(w * 0.36, w * 0.78), (w * 0.43, w * 0.78), (w * 0.43, w * 0.90), (w * 0.38, w * 0.93), (w * 0.36, w * 0.88)], lados=16, mat=GRAFITE, ch=0.008)
    k.cilindro(w * 0.37, w * 0.75, w * 0.81, lados=16, mat=ESCURO, ch=0)
    for i in range(4):
        k.caixa((w * 0.70, 0.014, w * 0.10), (0, w * 0.88, 0), FERRO, ch=0.002, giro=("y", 45 * i))
    with k.em((0, w * 0.4, w / 2)):
        respiro(k, w * 0.74, w * 0.5, 4)


def tubulacao(k, raio, a0, a1, y, r=0.055, mat=ACO, n=6):
    """Cano que contorna a parede entre dois azimutes, preso por abraçadeiras."""
    pts = [(math.sin(math.radians(a0 + (a1 - a0) * t / n)) * (raio + 0.13), y, math.cos(math.radians(a0 + (a1 - a0) * t / n)) * (raio + 0.13))
           for t in range(n + 1)]
    k.tubo(pts, r, mat, 8, curva=0.4, passo=2)
    for p in pts[1:-1:2]:
        a = math.atan2(p[0], p[2])
        k.caixa((0.06, r * 3.2, 0.22), (p[0], y, p[2]), FERRO, ch=0.008, giro=("y", math.degrees(a)))


@modelo("base_dome", (15000, 4200), 0.75, POEIRA)
def domo_central(k):
    R, H, Z = 10.0, 4.0, 0.85

    def destaque(i, j):
        if j == 0 and i % 6 in (2, 3):
            return CINZA
        if j == 10 and i % 6 == 0:
            return CINZA
        if j == 12 and i % 6 == 1:
            return BRANCO_USADO
        return LARANJA if j == 11 and i in (5, 6) else BRANCO_USADO if (i * 7 + j * 3) % 11 == 0 else None

    casco(k, R, H, Z, 24, [(1.5, 20, 24), (20, 39, 24), (39, 57, 12), (57, 74, 12)], [0.3, 2.0, 3.86], destaque)
    sapatas(k, R, 16, 11.25)
    for i in range(12):
        nervura(k, R, H, Z, 30 * i + 15, 74)
    k.torno([(R + 0.13, H - 0.045), (R + 0.145, H - 0.04), (R + 0.145, H + 0.04), (R + 0.13, H + 0.045)], lados=48, mat=LARANJA, ch=0)
    for a in (0, 90, 180, 270):
        with k.em(giro=("y", a)):
            gola(k, 1.9, R + 0.62, 1.43)
    # Janelas do saguão, entre os corredores.
    for i, a in enumerate((32, 58, 122, 148, 212, 238, 302, 328)):
        with k.em(giro=("y", a)), k.em((0, 2.28, R + 0.02)):
            k.caixa((2.62, 1.46, 0.36), (0, 0, -0.10), GRAFITE, ch=0.05)
            with k.em((0, 0, 0.08)):
                janela(k, 2.10, 0.96, CINZA, JANELA, 0.16, 0.10, 0.12, 0.06, 2)
            k.caixa((2.5, 0.07, 0.30), (0, 0.76, 0.10), GRAFITE, ch=0.015)
    # Cúpula de observação no alto.
    topo = H + R * Z
    k.torno([(2.75, topo - 0.62), (2.85, topo - 0.52), (2.85, topo - 0.34), (2.45, topo - 0.20), (1.7, topo - 0.12)], lados=32, mat=GRAFITE, ch=0.03)
    with k.em((0, topo - 0.16, 0)):
        k.torno([(1.72, 0), (1.72, 0.14), (1.62, 0.20), (1.62, 0.26)], lados=24, mat=CINZA, ch=0.02)
        for i in k.em_volta(8, 22.5, 0):
            t = 1.62 * math.tan(math.radians(22.5))
            with k.em((0, 0.24, 1.50), ("x", -34)):
                k.moldura([(-t, 0), (t, 0), (t * 0.55, 1.02), (-t * 0.55, 1.02)], [(-t * 0.82, 0.09), (t * 0.82, 0.09), (t * 0.45, 0.93), (-t * 0.45, 0.93)],
                          -0.05, 0.05, CINZA)
                k.extrusao([(-t * 0.86, 0.06), (t * 0.86, 0.06), (t * 0.48, 0.96), (-t * 0.48, 0.96)], -0.03, 0.0, JANELA, ch=0)
        k.torno([(0, 1.02), (0.98, 1.02), (0.98, 1.10), (0.80, 1.20), (0, 1.20)], lados=16, mat=BRANCO, ch=0.02)
        k.cilindro(0.05, 1.2, 2.5, (0.35, 0, 0), lados=8, mat=ACO)
        k.cilindro(0.035, 1.2, 2.0, (-0.3, 0, 0.25), lados=6, mat=ACO)
        with k.em((-0.35, 1.2, -0.3)):
            k.cilindro(0.18, 0, 0.32, lados=14, mat=BRANCO)
            k.esfera(0.18, (0, 0.32, 0), BRANCO, 14)
    # Passarela de manutenção em volta da cúpula e a escada que chega nela.
    S = domo(R, R * Z, H)
    volta = []
    for a in range(0, 360, 30):
        p, n = na_curva(S, a, 72)
        volta.append(p)
    corrimao(k, volta + [volta[0]], 0.62, AMARELO, 0.02, meio=False, passo=2)
    with k.em(giro=("y", 45)):
        with k.em((0, 0.1, R + 0.10)):
            escada(k, H + 0.35)
        degraus = [na_curva(S, 0, v, 0.10) for v in range(6, 72, 5)]
        for x in (-0.24, 0.24):
            k.tubo([p + (x, 0, 0) for p, _ in degraus], 0.018, ACO, 5, curva=0)
        for p, _ in degraus:
            k.tubo([p + (-0.24, 0, 0), p + (0.24, 0, 0)], 0.014, ACO, 5, tampas=False)
    # Máquinas em volta: ar, canos e quadros de força.
    for a, w in ((75, 1.0), (105, 0.8), (195, 1.0), (285, 0.9)):
        with k.em(giro=("y", a)), k.em((0, 0.05, R + 0.72)):
            exaustor(k, w)
            mangueira(k, [(w * 0.3, w * 0.55, -w * 0.45), (w * 0.3, w * 1.3, -w * 0.5), (w * 0.3, w * 1.5, -0.80)], 0.06)
    for a0, a1, y in ((14, 80, 0.62), (100, 172, 0.62), (190, 262, 0.62), (280, 346, 0.62), (100, 172, 0.80), (280, 346, 0.80)):
        tubulacao(k, R, a0, a1, y, 0.06 if y < 0.7 else 0.04, ACO if y < 0.7 else COBRE)
    for a in (20, 160, 200, 340):
        with k.em(giro=("y", a)), k.em((0, 1.35, R + 0.02)):
            k.caixa((0.62, 0.86, 0.34), (0, 0, 0.05), CINZA, ch=0.03)
            k.caixa((0.50, 0.70, 0.03), (0, 0, 0.225), BRANCO_USADO, ch=0.01)
            with k.em((0, 0, 0.24)):
                alca(k, 0.2, 0.04)
    # Radiadores deitados no domo.
    for a in (75, 255):
        for v0 in (22.5, 30.5):
            k.chapa(domo(R + 0.10, (R + 0.10) * Z, H), (a - 12, a + 12), (v0, v0 + 6.6), 0.05, TITANIO, 6, 1, ch=0.012)
            if not k.nivel:
                for i in range(13):
                    b = a - 11 + 22 * i / 12
                    k.chapa(domo(R + 0.14, (R + 0.14) * Z, H), (b - 0.12, b + 0.12), (v0 + 0.5, v0 + 6.1), 0.07, ACO, 1, 1, ch=0)
    P = domo(R, R * Z, H)
    letreiro(k, "AURORA", 1.15, GRAFITE, 0.012, lambda x, y: na_curva(P, 0 + math.degrees(x / 9.4), 27 + math.degrees(y / 9.6)))
    letreiro(k, "AURORA", 1.15, GRAFITE, 0.012, lambda x, y: na_curva(P, 180 + math.degrees(x / 9.4), 27 + math.degrees(y / 9.6)))


def modulo(k, altura, razao, gomos=16, destaque=lambda i, j: None, corredor=180, raio=5.0, faixas=None, janelas=(), sigla="", rc=1.9, yc=1.43,
           saida=0.5, corpo=True):
    """O que todo módulo tem: casco, comporta, colar do corredor, janelas, escada e canos."""
    meio = altura * 0.5
    fileiras = [0.3, meio, altura - 0.14]
    if corpo:
        casco(k, raio, altura, razao, gomos, faixas or [(2.5, 27, gomos), (27, 51, gomos), (51, 73, gomos // 2)], fileiras, destaque, 0.0, 14.0)
    sapatas(k, raio, 10, 18, pula=(0, 9))
    comporta(k, raio)
    with k.em(giro=("y", corredor)):
        gola(k, rc, raio + saida, yc)
    for a in janelas:
        with k.em(giro=("y", a)), k.em((0, altura * 0.56, raio - 0.01)):
            vigia(k, 0.46, CINZA, 20, 10, 0.12, saida=0.12)
    if sigla and corpo:
        P = cilindro_y(raio)
        for a in (68, 292):
            letreiro(k, sigla, 0.62, GRAFITE, 0.012, lambda x, y, a=a: na_curva(P, a + math.degrees(x / raio), altura - 0.75 + y))


def tampa_do_domo(k, raio, altura, razao, r=1.25):
    """Fecho no alto do domo."""
    y = altura + raio * razao
    k.torno([(r + 0.25, y - 0.34), (r + 0.25, y - 0.12), (r, y + 0.02), (r, y + 0.12), (r - 0.12, y + 0.18), (0, y + 0.18)], lados=24, mat=GRAFITE, ch=0.025)
    return y + 0.18


def escada_no_modulo(k, raio, altura, azimute):
    with k.em(giro=("y", azimute)), k.em((0, 0.1, raio + 0.08)):
        escada(k, altura + 0.25)
        for y in (altura * 0.55, altura * 0.75, altura * 0.95):         # gaiola de segurança
            k.tubo([(-0.21, y, 0.16), (-0.34, y, 0.5), (0, y, 0.78), (0.34, y, 0.5), (0.21, y, 0.16)], 0.013, AMARELO, 5, curva=0.2)


@modelo("base_control", (9000, 2700), 0.6, POEIRA)
def controle(k):
    """Torre: faixa de janelas em volta e antena no alto."""
    R, H, Z = 5.0, 6.5, 0.55
    modulo(k, H, Z, destaque=lambda i, j: GRAFITE if j == 1 else LARANJA if j == 10 and i % 8 == 2 else CINZA if j == 0 and i % 5 == 2 else None,
           janelas=(75, 285), sigla="", corredor=180)
    S = cilindro_y(R)
    for i in range(16):
        a = 22.5 * i + 11.25
        if abs((a + 180) % 360 - 180) < 14:
            continue
        with k.em(giro=("y", a)), k.em((0, 4.95, R + 0.0)):
            janela(k, 1.36, 0.92, CINZA, JANELA, 0.10, 0.09, 0.10, 0.09, 0, parafusos=False)
    k.torno([(R + 0.02, 5.62), (R + 0.46, 5.66), (R + 0.46, 5.74), (R + 0.02, 5.94)], lados=32, mat=GRAFITE, ch=0.02)
    for a in range(0, 360, 45):
        nervura(k, R, H, Z, a + 22.5 - 11.25, 70, 0.11, 0.10)
    y = tampa_do_domo(k, R, H, Z)
    k.cilindro(0.16, y, y + 1.1, lados=12, mat=ACO)
    with k.em((0, y + 1.3, 0), [("y", 200), ("x", -42)]):
        parabolica(k, 1.05)
        k.caixa((0.3, 0.3, 0.3), (0, 0, -0.18), GRAFITE)
    for x in (-0.75, 0.8):
        k.cilindro(0.03, y - 0.05, y + 2.3 + x * 0.4, (x, 0, 0.4), lados=6, mat=ACO)
    escada_no_modulo(k, R, H, 128)
    tubulacao(k, R, 40, 110, 0.62)
    letreiro(k, "A1", 0.9, GRAFITE, 0.012, lambda x, y: na_curva(S, 40 + math.degrees(x / R), 2.35 + y))
    letreiro(k, "A1", 0.9, GRAFITE, 0.012, lambda x, y: na_curva(S, 320 + math.degrees(x / R), 2.35 + y))


@modelo("base_lab", (9000, 2700), 0.6, POEIRA)
def laboratorio(k):
    """Cápsulas de amostra na parede e um coletor de ar no alto."""
    R, H, Z = 5.0, 4.5, 0.60
    modulo(k, H, Z, destaque=lambda i, j: CINZA if (j == 0 and i % 4 == 1) or (j == 11 and i % 4 == 0) else LARANJA if j == 1 and i in (4, 11) else None,
           janelas=(48, 108, 232, 312), sigla="A2")
    for a in range(0, 360, 60):
        nervura(k, R, H, Z, a + 30, 70, 0.12, 0.11)
    for a in (80, 140, 220, 262):
        with k.em(giro=("y", a)), k.em((0, 1.5, R + 0.30)):
            k.torno([(0, -0.72), (0.26, -0.66), (0.36, -0.48), (0.36, 0.48), (0.26, 0.66), (0, 0.72)], lados=16, mat=BRANCO_USADO, ch=0.01)
            for y in (-0.34, 0.34):
                k.anel(0.365, 0.026, (0, y, 0), lados=16, mat=GRAFITE, gomos=5)
                k.caixa((0.2, 0.09, 0.4), (0, y, -0.25), GRAFITE, ch=0.015)
            mangueira(k, [(0, 0.66, 0), (0, 1.05, 0), (0.0, 1.15, -0.42)], 0.045)
    y = tampa_do_domo(k, R, H, Z, 1.0)
    k.torno([(0.42, y), (0.42, y + 0.5), (0.62, y + 0.62), (0.62, y + 0.95), (0, y + 1.05)], lados=20, mat=CINZA, ch=0.02)
    for i in k.em_volta(8, 0, 0.625):
        k.caixa((0.30, 0.20, 0.03), (0, y + 0.78, 0), ESCURO, ch=0.005)
    escada_no_modulo(k, R, H, 160)
    tubulacao(k, R, 200, 262, 0.62)
    tubulacao(k, R, 200, 262, 0.80, 0.04, COBRE)
    with k.em(giro=("y", 118)), k.em((0, 0.05, R + 0.75)):
        exaustor(k, 0.85)


@modelo("base_airlock", (9500, 2800), 0.6, POEIRA)
def eclusa(k):
    """A entrada principal: refletores, faixas e a marca da missão."""
    R, H, Z = 5.0, 4.5, 0.60
    modulo(k, H, Z, destaque=lambda i, j: LARANJA if (j == 1 and i in (1, 2, 13, 14)) else CINZA if j == 0 and i in (2, 3, 12, 13) else
           BRANCO_USADO if j == 11 and i % 3 == 0 else None, janelas=(44, 100, 260, 316), sigla="")
    for a in range(0, 360, 60):
        nervura(k, R, H, Z, a + 30, 70, 0.12, 0.11)
    # Marquise sobre a porta com quatro refletores.
    k.caixa((4.3, 0.14, 1.1), (0, 4.42, R + 0.20), GRAFITE, ch=0.03)
    k.caixa((4.4, 0.24, 0.10), (0, 4.42, R + 0.74), LARANJA, ch=0.02)
    letreiro(k, "AURORA", 0.17, BRANCO, 0.8, None) if False else None
    for x in (-1.65, -0.55, 0.55, 1.65):
        with k.em((x, 4.26, R + 0.62), ("x", 62)):
            refletor(k, LUZ_QUENTE, 0.42, 0.18, 0.12)
    for x in (-1.9, 1.9):
        k.tubo([(x, 4.36, R + 0.62), (x, 5.4, R - 0.62)], 0.035, FERRO, 6)
    P = domo(R, R * Z, H)
    letreiro(k, "AURORA", 0.72, GRAFITE, 0.012, lambda x, y: na_curva(P, math.degrees(x / 4.6), 24 + math.degrees(y / 4.4)))
    y = tampa_do_domo(k, R, H, Z, 1.0)
    with k.em((0, y, 0)):
        exaustor(k, 0.9)
    for s in (-1, 1):                                       # garrafas de ar da eclusa
        with k.em(giro=("y", s * 62)):
            for x in (-0.42, 0.0, 0.42):
                k.torno([(0, 0.28), (0.13, 0.30), (0.19, 0.42), (0.19, 1.55), (0.12, 1.72), (0.05, 1.76), (0.05, 1.86), (0, 1.86)], (x, 0, R + 0.34),
                        lados=14, mat=BRANCO if x else LARANJA, ch=0.008)
            k.caixa((1.35, 0.07, 0.46), (0, 0.24, R + 0.32), FERRO, ch=0.012)
            for yy in (0.62, 1.32):
                k.caixa((1.32, 0.06, 0.05), (0, yy, R + 0.55), GRAFITE, ch=0.01)
            mangueira(k, [(0, 1.86, R + 0.34), (0, 2.15, R + 0.34), (0, 2.3, R - 0.05)], 0.04)
    escada_no_modulo(k, R, H, 128)
    tubulacao(k, R, 200, 250, 0.62)


@modelo("base_dorm", (9000, 2700), 0.6, POEIRA)
def dormitorio(k):
    """Duas fileiras de vigias e a manta térmica dourada na base do domo."""
    R, H, Z = 5.0, 4.5, 0.60
    modulo(k, H, Z, destaque=lambda i, j: OURO if j == 10 and i % 4 in (1, 2) else CINZA if j == 0 and i % 4 == 2 else LARANJA if j == 1 and i in (3, 12) else None,
           janelas=(38, 66, 94, 122, 238, 266, 294, 322), sigla="")
    for a in range(0, 360, 60):
        nervura(k, R, H, Z, a + 30, 70, 0.12, 0.11)
    y = tampa_do_domo(k, R, H, Z, 1.0)
    vigia_alta = [(0, y - 0.02, 0)]
    for p in vigia_alta:
        with k.em(p, ("x", -90)):
            vigia(k, 0.55, CINZA, 20, 10, 0.12, saida=0.12)
    P = cilindro_y(R)
    for a in (80, 280):
        letreiro(k, "A4", 0.66, GRAFITE, 0.012, lambda x, y, a=a: na_curva(P, a + math.degrees(x / R), 1.35 + y))
    escada_no_modulo(k, R, H, 160)
    tubulacao(k, R, 196, 256, 0.62)
    for a in (142, 214):
        with k.em(giro=("y", a)), k.em((0, 0.05, R + 0.75)):
            exaustor(k, 0.85)


@modelo("base_greenhouse", (8500, 2600), 0.55, POEIRA)
def estufa(k):
    """Domo de vidro sobre mureta, com os canteiros à vista."""
    R, H, Z = 4.0, 3.8, 0.70
    y0 = 1.35
    casco_baixo = cilindro_y(R - 0.055)
    k.torno([(R - 0.08, -0.5), (R - 0.08, y0)], lados=32, mat=FUNDO, ch=0)
    for i in range(16):
        a = 22.5 * i
        if abs((a + 11.25 + 180) % 360 - 180) < 25:
            continue
        k.chapa(casco_baixo, (a, a + 22.5), (0.3, y0 - 0.05), 0.055, VERDE_CASCO if i % 4 == 2 else BRANCO, 2, 1, folga=0.012, ch=0.018)
    sapatas(k, R, 10, 18, pula=(0, 9))
    k.torno([(R - 0.30, y0 - 0.12), (R + 0.09, y0 - 0.12), (R + 0.09, y0 + 0.04), (R - 0.30, y0 + 0.08)], lados=32, mat=CINZA, ch=0.02)
    # Vidro e a gaiola que o segura.
    parede_, cupula = cilindro_y(R - 0.06), domo(R - 0.06, R * Z, H)
    vidro = VISOR._replace(cor=(92, 128, 118))
    for i in range(16):
        a = 22.5 * i
        porta = abs((a + 11.25 + 180) % 360 - 180) < 25
        if not porta:
            k.chapa(parede_, (a, a + 22.5), (y0 + 0.06, H - 0.05), 0.03, ESTUFA, 2, 1, folga=0.02, ch=0.006, enterra=0.0)
        else:
            k.chapa(casco_baixo, (a, a + 22.5), (3.55, H - 0.10), 0.055, BRANCO, 2, 1, folga=0.012)
        for v0, v1 in ((2, 24), (24, 47)):
            k.chapa(cupula, (a, a + 22.5), (v0, v1), 0.03, ESTUFA if (i * 5 + int(v0)) % 7 else vidro, 2, 2, folga=0.02, ch=0.006)
    for i in range(8):
        k.chapa(cupula, (45 * i, 45 * i + 45), (47, 70), 0.03, ESTUFA, 4, 2, folga=0.02, ch=0.006)
        nervura(k, R - 0.03, H, Z, 45 * i + 22.5, 70, 0.10, 0.09, BRANCO, y0)
        nervura(k, R - 0.05, H, Z, 45 * i, 50, 0.06, 0.06, CINZA, y0 if i else 3.6)
    for v in (24, 47):
        p, _ = na_curva(cupula, 0, v)
        k.anel(p[2] + 0.02, 0.05, (0, p[1], 0), lados=32, mat=BRANCO, gomos=6)
    k.torno([(R - 0.10, H - 0.10), (R + 0.07, H - 0.10), (R + 0.07, H + 0.10), (R - 0.12, H + 0.12)], lados=32, mat=BRANCO, ch=0.02)
    comporta(k, R)
    with k.em(giro=("y", 270)):
        gola(k, 1.6, R + 0.5, 1.32)
    y = tampa_do_domo(k, R, H, Z, 0.95)
    with k.em((0, y, 0)):
        exaustor(k, 0.75)
    for a in (110, 160, 215):
        with k.em(giro=("y", a)), k.em((0, 0.0, R + 0.62)):     # tanque de nutriente
            k.torno([(0, 0.18), (0.30, 0.18), (0.30, 1.05), (0.20, 1.20), (0, 1.22)], lados=16, mat=AZULADO, ch=0.02)
            k.caixa((0.7, 0.2, 0.62), (0, 0.08, 0), FERRO, ch=0.02)
            mangueira(k, [(0, 1.2, 0), (0, 1.5, 0), (0, 1.55, -0.55)], 0.04)
    tubulacao(k, R, 100, 225, 0.45, 0.045, COBRE, 8)


VERDE_CASCO = BRANCO._replace(cor=(92, 142, 108))
AZULADO = BRANCO._replace(cor=(72, 112, 140))
ESTUFA = JANELA._replace(cor=(236, 214, 236))


@modelo("base_workshop", (8500, 2600), 0.55, dict(POEIRA, base=0.2))
def oficina(k):
    """O módulo mais surrado: guindaste, chaminé e peças de reserva do lado de fora."""
    R, H, Z = 4.0, 3.8, 0.70
    modulo(k, H, Z, 12, lambda i, j: AMARELO if j == 1 and i in (2, 3, 8, 9) else CINZA if j == 0 or (j == 10 and i % 3 == 1) else BRANCO_USADO if i % 2 else None,
           corredor=270, raio=R, faixas=[(2.5, 27, 12), (27, 51, 12), (51, 72, 6)], janelas=(60, 128, 228, 316), rc=1.6, yc=1.32)
    for a in range(0, 360, 60):
        nervura(k, R, H, Z, a + 30, 70, 0.12, 0.11)
    y = tampa_do_domo(k, R, H, Z, 0.95)
    k.torno([(0.30, y - 0.05), (0.30, y + 0.9), (0.40, y + 0.96), (0.40, y + 1.2), (0.30, y + 1.2)], (0.35, 0, 0), lados=16, mat=FULIGEM_, ch=0.012)
    k.cilindro(0.29, y + 1.05, y + 1.1, (0.35, 0, 0), lados=16, mat=ESCURO, ch=0)
    # Guindaste de coluna.
    with k.em(giro=("y", 90)), k.em((0, 0, R + 0.55)):
        k.cilindro(0.34, -0.1, 0.16, lados=16, mat=FERRO)
        k.cilindro(0.16, 0.1, 4.7, lados=14, mat=AMARELO)
        with k.em((0, 4.55, 0), ("y", 24)):
            k.caixa((0.22, 0.26, 2.7), (0, 0.05, 0.85), AMARELO, ch=0.03)
            k.caixa((0.42, 0.40, 0.55), (0, 0.05, -0.62), GRAFITE, ch=0.04)
            k.tubo([(0, 0.62, 0), (0, 0.18, 1.95)], 0.02, FERRO, 5)
            k.tubo([(0, 0.62, 0), (0, 0.18, -0.6)], 0.02, FERRO, 5)
            k.cilindro(0.07, 0.1, 0.7, lados=10, mat=AMARELO)
            k.caixa((0.2, 0.2, 0.24), (0, -0.16, 1.8), GRAFITE, ch=0.03)
            k.cilindro(0.012, -1.7, -0.2, (0, 0, 1.8), lados=5, mat=FERRO)
            k.caixa((0.14, 0.2, 0.1), (0, -1.78, 1.8), AMARELO, ch=0.02)
            k.anel(0.07, 0.018, (0, -1.95, 1.8), "x", 12, FERRO, 5)
    # Tambores, chapas e um pneu encostados.
    with k.em(giro=("y", 150)):
        for x, m in ((-0.72, LARANJA), (0.0, CINZA), (0.70, LARANJA)):
            k.torno([(0, 0), (0.30, 0), (0.30, 0.28), (0.315, 0.30), (0.30, 0.32), (0.30, 0.58), (0.315, 0.60), (0.30, 0.62), (0.30, 0.9), (0.27, 0.9), (0.26, 0.87), (0, 0.87)],
                    (x, 0.02, R + 0.72), lados=18, mat=m, ch=0.008)
    with k.em(giro=("y", 208)):
        k.caixa((1.5, 1.1, 0.05), (0, 0.55, R + 0.52), TITANIO, ch=0.01, giro=("x", -14))
        k.anel(0.38, 0.13, (1.05, 0.50, R + 0.55), "z", 24, BORRACHA_PRETA, 8, giro=("x", -10))
    with k.em(giro=("y", 45)), k.em((0, 0.05, R + 0.7)):
        exaustor(k, 0.8)
    tubulacao(k, R, 118, 178, 0.62)


FULIGEM_ = FERRO._replace(cor=(64, 56, 52), sujo=0.1)


def corredor(k, comp, raio, eixo_y, janelas):
    """Tubo ao longo de Z: chapas entre cavernas, calha de cabos em cima, canos de lado e berços no chão."""
    esp = 0.05
    r = raio - esp
    S = cilindro_z(r, (0, eixo_y, 0))
    k.torno([(r - 0.02, -comp / 2), (r - 0.02, comp / 2)], (0, eixo_y, 0), "z", 24, FUNDO, 0)
    baixo = math.degrees(math.acos(max(-1.0, -(eixo_y + 0.3) / raio)))       # o que passa disto está enterrado
    n = int(round(comp / 2.4))
    passo = comp / n
    for j in range(n):
        z0 = -comp / 2 + passo * j
        partes = 6
        for i in range(partes):
            a0, a1 = -baixo + 2 * baixo * i / partes, -baixo + 2 * baixo * (i + 1) / partes
            tom = CINZA if i in (0, partes - 1) else LARANJA if j == n // 2 and i in (1, 4) else BRANCO_USADO if (i + j) % 4 == 1 else BRANCO
            k.chapa(S, (a0, a1), (z0 + 0.10, z0 + passo - 0.10), esp, tom, 4, 1, folga=0.012, ch=0.016)
    for j in range(n + 1):
        z = -comp / 2 + passo * j
        z = min(max(z, -comp / 2 + 0.12), comp / 2 - 0.12)
        k.torno([(raio - 0.06, z - 0.12), (raio + 0.09, z - 0.12), (raio + 0.09, z + 0.12), (raio - 0.06, z + 0.12)], (0, eixo_y, 0), "z", 28, GRAFITE, 0.02)
        for s in (-1, 1):                                                   # berço
            k.caixa((0.42, eixo_y + 0.35, 0.34), (s * raio * 0.80, (eixo_y - 0.95) / 2, z), CINZA, ch=0.03, afina=(0.7, 0.8))
            k.caixa((0.70, 0.10, 0.52), (s * raio * 0.84, 0.0, z), FERRO, ch=0.02)
    for s in (-1, 1):
        for z in janelas:
            with parede(k, (s * (raio * 0.965), eixo_y + 0.45, z), (s, 0.24, 0)):
                janela(k, 0.86, 0.44, GRAFITE, JANELA, 0.12, 0.08, 0.08, 0.06)
        k.tubo([(s * (raio + 0.10), eixo_y - 0.42, -comp / 2 + 0.2), (s * (raio + 0.10), eixo_y - 0.42, comp / 2 - 0.2)], 0.05, ACO if s > 0 else COBRE, 8)
        k.tubo([(s * (raio + 0.06), eixo_y - 0.62, -comp / 2 + 0.2), (s * (raio + 0.06), eixo_y - 0.62, comp / 2 - 0.2)], 0.034, BORRACHA_PRETA, 6)
    # Calha de cabos em cima.
    topo = eixo_y + raio + 0.10
    k.caixa((0.42, 0.06, comp - 0.5), (0, topo, 0), GRAFITE, ch=0.012)
    for x, rr, m in ((-0.12, 0.035, BORRACHA_PRETA), (-0.03, 0.03, LARANJA), (0.07, 0.042, BORRACHA_PRETA), (0.15, 0.022, ACO)):
        k.tubo([(x, topo + 0.03 + rr, -comp / 2 + 0.3), (x, topo + 0.03 + rr, comp / 2 - 0.3)], rr, m, 6)
    for j in range(n):
        z = -comp / 2 + passo * (j + 0.5)
        k.caixa((0.46, 0.13, 0.08), (0, topo + 0.05, z), FERRO, ch=0.012)


@modelo("base_corridor", (3600, 1100), 0.45, POEIRA)
def corredor_principal(k):
    corredor(k, 12.0, 1.9, 2.6 * 0.55, (-3.6, 0.0, 3.6))


@modelo("base_corridor_side", (3600, 1100), 0.45, POEIRA)
def corredor_lateral(k):
    corredor(k, 13.0, 1.6, 2.4 * 0.55, (-2.6, 2.6))


@modelo("base_tank", (2600, 800), 0.4, dict(POEIRA, topo=0.28))
def tanque(k):
    """Vaso de pressão sobre saia, com escada e válvulas."""
    R, H, Z = 2.4, 3.0, 0.95
    r = R - 0.06
    d = R * Z
    t = [math.radians(x) for x in (8, 20, 32, 44, 56, 68, 80, 90)]
    k.torno([(r - 0.30, -0.4), (r - 0.30, 0.55), (r, 0.70), (r, H)] + [(r * math.cos(a), H + d * math.sin(a)) for a in t], lados=40, mat=BRANCO, ch=0.03,
            liso=24)
    for y0, y1, m in ((0.62, 0.78, GRAFITE), (1.62, 2.02, LARANJA), (H - 0.10, H + 0.10, CINZA)):
        k.torno([(r - 0.02, y0), (r + 0.045, y0), (r + 0.045, y1), (r - 0.02, y1)], lados=40, mat=m, ch=0.012)
    for i in k.em_volta(6, 30, r - 0.10):
        k.caixa((0.30, 0.95, 0.30), (0, 0.32, 0), GRAFITE, ch=0.03, afina=(0.75, 0.8))
        k.caixa((0.56, 0.12, 0.52), (0, 0.0, 0.05), FERRO, ch=0.02)
        parafuso(k, (0.2, 0.06, 0.2), (0, 1, 0), 0.03)
        parafuso(k, (-0.2, 0.06, 0.2), (0, 1, 0), 0.03)
    topo = H + d
    k.torno([(0.42, topo - 0.10), (0.42, topo + 0.10), (0.34, topo + 0.14), (0.16, topo + 0.14), (0.16, topo + 0.36), (0, topo + 0.36)], lados=16, mat=ACO, ch=0.012)
    with k.em((0, topo + 0.46, 0)):
        k.anel(0.16, 0.022, eixo="y", lados=16, mat=LARANJA, gomos=6)
        k.cilindro(0.03, -0.12, 0.03, lados=8, mat=FERRO)
    S = domo(r, d, H)
    with k.em((0, 0.1, r + 0.03)):
        escada(k, H - 0.1, 0.40)
    for x in (-0.2, 0.2):
        k.tubo([na_curva(S, 0, v, 0.12)[0] + (x, 0, 0) for v in (0, 14, 28, 42, 56, 70)], 0.018, ACO, 5, curva=0)
    for v in (8, 20, 32, 44, 56):
        p, _ = na_curva(S, 0, v, 0.12)
        k.tubo([p + (-0.2, 0, 0), p + (0.2, 0, 0)], 0.013, ACO, 5, tampas=False)
    with k.em(giro=("y", 90)):                               # conjunto de válvulas
        k.tubo([(0.0, 0.42, r - 0.4), (0.0, 0.42, r + 0.42), (0.55, 0.42, r + 0.42), (0.55, 0.06, r + 0.42)], 0.07, ACO, 10, curva=0.16)
        k.cilindro(0.13, r + 0.10, r + 0.26, (0, 0.42, 0), "z", 12, FERRO)
        k.anel(0.13, 0.018, (0, 0.72, r + 0.18), "y", 14, LARANJA, 5)
        k.cilindro(0.025, 0.45, 0.72, (0, 0, r + 0.18), lados=6, mat=FERRO)
        k.caixa((0.40, 0.55, 0.18), (-0.75, 1.15, r + 0.02), CINZA, ch=0.02)
        k.caixa((0.22, 0.14, 0.02), (-0.75, 1.25, r + 0.12), LUZ_VERDE, ch=0)
    P = cilindro_y(r + 0.05)
    for a in (150, 270):
        letreiro(k, "O2" if a == 150 else "H2O", 0.5, GRAFITE, 0.01, lambda x, y, a=a: na_curva(P, a + math.degrees(x / r), 2.42 + y))


def mastro(k, altura):
    """Torre treliçada de três pernas, com estais, antenas e a baliza vermelha no alto (a mesma altura do halo do jogo)."""
    base_, cima = 0.42, 0.22
    passos = int(round(altura / 1.15))

    def perna(i, y):
        r = base_ + (cima - base_) * y / altura
        a = math.radians(120 * i + 60)
        return (math.sin(a) * r, y, math.cos(a) * r)

    k.torno([(0, -0.4), (0.95, -0.4), (0.95, 0.10), (0.85, 0.20), (0, 0.20)], lados=6, mat=GRAFITE, ch=0.03)
    for i in range(3):
        k.tubo([perna(i, 0.1), perna(i, altura)], 0.042, CINZA, 8)
        k.cilindro(0.11, 0.18, 0.26, perna(i, 0), lados=8, mat=FERRO)
    for j in range(passos):
        y0, y1 = 0.2 + (altura - 0.25) * j / passos, 0.2 + (altura - 0.25) * (j + 1) / passos
        faixa = LARANJA if j % 3 == 2 else CINZA
        for i in range(3):
            k.tubo([perna(i, y1), perna((i + 1) % 3, y1)], 0.02, faixa, 5, tampas=False)
            a, b = (i, (i + 1) % 3) if j % 2 else ((i + 1) % 3, i)
            k.tubo([perna(a, y0), perna(b, y1)], 0.018, faixa, 5, tampas=False)
    for i in range(3):                                      # estais, nos mesmos pontos de antes
        a = 2 * math.pi * i / 3
        pe_ = (math.cos(a) * altura * 0.35, 0.0, math.sin(a) * altura * 0.35)
        alto = (math.cos(a) * 0.3, altura * 0.75, math.sin(a) * 0.3)
        k.tubo(cabo_solto(alto, pe_, 0.12, 5), 0.016 if not k.nivel else 0.03, FERRO, 4, curva=0)
        k.caixa((0.34, 0.3, 0.34), pe_, GRAFITE, ch=0.03, afina=(0.6, 0.6))
    k.cilindro(0.30, altura - 0.05, altura + 0.06, lados=12, mat=GRAFITE)
    k.cilindro(0.045, altura, altura + 1.30, lados=8, mat=ACO)
    with k.em((0, altura + 1.36, 0)):
        k.cilindro(0.10, -0.10, 0.0, lados=12, mat=GRAFITE)
        k.torno([(0.085, 0.0), (0.085, 0.12), (0.05, 0.18), (0, 0.19)], lados=12, mat=LUZ_VERMELHA, ch=0, liso=60)
    with k.em((0, altura + 0.50, 0.12), ("x", -14)):
        parabolica(k, 0.72, n=24)
        k.caixa((0.22, 0.22, 0.24), (0, 0, -0.13), GRAFITE)
    for g in (60, 180, 300):                                # painéis de setor
        with k.em(giro=("y", g)):
            k.caixa((0.20, 0.92, 0.08), (0, altura - 0.75, 0.42), BRANCO, ch=0.02)
            k.caixa((0.06, 0.06, 0.2), (0, altura - 0.5, 0.30), FERRO)
    with k.em((0, 1.35, 0.42)):
        k.caixa((0.42, 0.56, 0.22), (0, 0, 0), BRANCO_USADO, ch=0.025)
        k.tubo([(0, -0.25, 0.05), (0, -0.9, 0.08), (0.1, -1.2, 0.3)], 0.025, BORRACHA_PRETA, 6)


for _h in (9, 10, 11, 13):
    modelo(f"base_mast_{_h:02d}", (2200, 700), 0.35, POEIRA)(lambda k, h=_h: mastro(k, float(h)))

_ = (TERRA, FOLHA, FOLHA_CLARA, aletas, lampada, girada, girar, retangulo)
