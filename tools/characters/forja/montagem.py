"""Montagem do personagem: cascas -> malhas -> orçamento único -> atributos por vértice.

Casca é uma malha fechada feita de peças unidas. Uma peça carrega forma, osso, material e cor. O que
se move ou se destaca de forma independente vira casca própria; o que é o mesmo pano ou o mesmo
bloco de plástico fica na mesma casca. Aresta entre cascas é sempre nítida, e é isso que separa um
traje de um boneco de massa.

A malha de uma peça nasce de dois jeitos: extraída do campo e simplificada (`peca`), ou tecida em anéis
(`sanfona`, `cos`, `torno`, `cano`, `tira`, `camadas`, `chapa`, `dedo`), que no nível principal sai como
foi desenhada. Peça que dobra, borda reta e coisa redonda pequena pedem anéis.
"""

from __future__ import annotations

import hashlib
import math
import os
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass, field

import numpy as np
from numba import njit

from . import aneis
from .dizimacao import dizimar
from .esqueleto import Esqueleto, matriz_de_pesos, outro_lado, quatro_maiores
from .malha import cortar, compactar, extrair, limpar_rotulos, remover_ilhas, semear
from .oclusao import CampoTotal, escondidos, oclusao
from .sdf import (Campo, Eixo, _avaliar_perto, _sig, dist_caixa, extrusao, faixa, fita, gomos, gradiente,
                  placa, revolucao, suave_max, suave_min, tubo, vec)

TECIDO, PLASTICO, METAL, VIDRO, BORRACHA, EMISSIVO, QUITINA, CARNE, OSSO = range(9)
VERSAO_CACHE = 7
VERSAO_ROTULOS = 1


@dataclass
class Peca:
    campo: Campo
    osso: object
    material: int
    cor: object
    k: float
    sujeira: float
    grade: tuple | None = None  # (V, F) pronta, em vez de extraída do campo


@dataclass
class Corte:
    campo: Campo
    k: float
    material: int | None
    cor: object
    sujeira: float


@dataclass
class Pintura:
    mascara: Campo
    material: int | None
    cor: object
    pecas: tuple | None
    lado: int
    sujeira: float
    fina: bool = False


@dataclass
class Malha:
    """Malha final, pronta para exportar."""
    nome: str
    P: np.ndarray
    N: np.ndarray
    UV: np.ndarray
    cor: np.ndarray
    J: np.ndarray
    W: np.ndarray
    I: np.ndarray


@dataclass
class Casca:
    """Modos: `unico` (como desenhada), `lado` (desenhada em +X e copiada para -X, trocando `_l` por
    `_r`), `centro` (simétrica: só a metade +X é gerada, e as metades são soldadas em X = 0)."""
    nome: str
    voxel: float
    modo: str
    osso: object
    material: int
    cor: object
    peso: float
    lod_max: int
    esconder: float | None
    quina: float
    eps: float
    minimo: int = 0
    minimo_tecida: int = 0
    ilha: float = 4e-6  # m²: pedaço solto menor que isto é sobra de recorte
    ops: list = field(default_factory=list)
    pinturas: list = field(default_factory=list)

    def peca(self, campo, k=0.0, osso=None, material=None, cor=None, sujeira=0.0) -> "Casca":
        """Une uma peça às anteriores; `k` é o raio da união suave (0 = aresta viva)."""
        self.ops.append(Peca(campo, osso or self.osso, self.material if material is None else material,
                             self.cor if cor is None else cor, k, sujeira))
        return self

    def _tecida(self, campo, grade, **ap) -> "Casca":
        self.peca(campo, **ap)
        self.ops[-1].grade = grade
        return self

    def _no_meio(self, *pontos) -> bool:
        """Peça simétrica centrada em X = 0 é tecida pela metade."""
        return self.modo == "centro" and all(abs(p[0]) < 1e-9 for p in pontos)

    def torno(self, perfil, origem, eixo=(0, 1, 0), lados=16, **ap) -> "Casca":
        """Sólido de revolução: perfil fechado [(raio, altura)]."""
        meia = self._no_meio(vec(origem), vec(eixo))
        return self._tecida(revolucao(perfil, origem, eixo),
                            aneis.torneado(perfil, origem, eixo, lados, meia), **ap)

    def disco(self, a, b, r, lados=12, chanfro=0.0015, furo=0.0, **ap) -> "Casca":
        """Cilindro de `a` até `b`, chanfrado na ponta `b`; com `furo`, um anel."""
        a, b = vec(a), vec(b)
        h, c = float(np.linalg.norm(b - a)), chanfro
        perfil = [(furo, 0), (r, 0), (r, h - c), (r - c, h), (furo, h)] if c > 0 else [(furo, 0), (r, 0), (r, h), (furo, h)]
        return self.torno(perfil, a, b - a, lados, **ap)

    def sanfona(self, linha, raio, n, amp, lados=14, s0=0.0, s1=None, aneis_por_gomo=2, frente=None, corpo=None,
                **ap) -> "Casca":
        """Fole ao longo da linha: `n` gomos entre s0 e s1. raio: número, ou `corpo` com o relevo pronto."""
        p = aneis.Percurso(linha, frente)
        s1 = p.L if s1 is None else s1
        passo = (s1 - s0) / n
        campo = corpo or tubo(p.P, raio, gomos(s0, s1, n, amp), amp)
        lacos = [(s0, 0.0)]
        for i in range(n):
            meio = s0 + passo * (i + 0.5)
            lacos += [(meio, 0.0)] if aneis_por_gomo == 2 else [(meio - 0.24 * passo, 0.0), (meio + 0.24 * passo, 0.0)]
            lacos.append((s0 + passo * (i + 1), 0.0))
        meia = self._no_meio(*p.P)
        return self._tecida(campo, aneis.sobre(campo, linha, lacos, lados, frente, meia), **ap)

    def cos(self, corpo, linha, s0, s1, altura, lados=16, chanfro=0.0, fundo=0.008, frente=None, divisoes=(),
            **ap) -> "Casca":
        """Faixa em relevo em volta de `corpo` (cós, punho, cinto, abraçadeira): cobre a emenda de duas
        cascas com borda reta. Sem chanfro e com `quina` acima de 90 na casca, a borda sai arredondada só
        pela normal, com metade dos triângulos. `divisoes`: anéis a mais no topo, onde uma listra pintada
        começa ou termina."""
        p = aneis.Percurso(linha, frente)
        (c, R), c1 = p((s0 + s1) / 2), chanfro
        campo = placa(corpo, faixa(c, R[:, 1], (s1 - s0) / 2), altura, chanfro, fundo)
        lacos = [(s0, -fundo * 0.6), (s0, altura - c1), (s0 + c1, altura), (s1 - c1, altura), (s1, altura - c1), (s1, -fundo * 0.6)]
        lacos = lacos if chanfro > 0 else [lacos[i] for i in (0, 1, 4, 5)]
        lacos[-2:-2] = [(s, altura) for s in divisoes]
        meia = self._no_meio(*p.P)
        V, F = aneis.sobre(corpo, linha, lacos, lados, frente, meia)
        # A caixa do campo é a da faixa, não a do corpo inteiro: a oclusão descarta a peça mais cedo.
        lo, hi = V.min(axis=0) - 0.002, V.max(axis=0) + 0.002
        if meia:
            lo[0] = -hi[0]
        campo.lo, campo.hi = np.maximum(campo.lo, lo), np.minimum(campo.hi, hi)
        return self._tecida(campo, (V, F), **ap)

    def cano(self, linha, r, lados=8, passo=None, **ap) -> "Casca":
        """Mangueira ou haste de raio constante; `passo` é a distância entre anéis."""
        p = aneis.Percurso(linha)
        n = max(1, round(p.L / passo)) if passo else len(p.P) - 1
        campo = tubo(p.P, r)
        lacos = [(p.L * i / n, 0.0) for i in range(n + 1)]
        return self._tecida(campo, aneis.sobre(campo, linha, lacos, lados), **ap)

    def dedo(self, corpo, linha, lacos, lados=8, frente=None, **ap) -> "Casca":
        """Membro fino com ponta arredondada: anéis nas posições dadas, pousados em `corpo`."""
        return self._tecida(corpo, aneis.sobre(corpo, linha, [(s, 0.0) for s in lacos], lados, frente, ponta=True), **ap)

    def tira(self, pontos, normais, largura, espessura, chanfro=0.002, **ap) -> "Casca":
        """Alça ou correia chata sobre pontos já assentados (`assentar`)."""
        return self._tecida(fita(pontos, largura, espessura, normais),
                            aneis.tira(pontos, normais, largura, espessura, chanfro), **ap)

    def chapa(self, corpo, contorno, altura, onde, de=-0.003, chanfro=0.003, passo=0.018, aba=0.0, **ap) -> "Casca":
        """Placa de blindagem ou proteção sobre `corpo`, com borda, chanfro e curva limpos. contorno: polígono
        na prancheta `onde` (`Plano`, `Esfera` ou `Eixo.plano`). A parede vai da altura `de` até `altura`;
        placa sobre placa começa um pouco abaixo do topo da outra. aba: orla por baixo, para placa que
        descola do corpo em alguma pose. Não serve para contorno que cruza X = 0 no modo `centro`."""
        campo = placa(corpo, onde.mascara(contorno), altura, chanfro, -de)
        V, F = aneis.chapa(corpo, contorno, altura, onde, de, chanfro, passo, aba)
        campo.lo, campo.hi = V.min(axis=0) - 0.002, V.max(axis=0) + 0.002
        return self._tecida(campo, (V, F), **ap)

    def camadas(self, contorno, camadas, origem, rot, tampas=(True, True), **ap) -> "Casca":
        """Contorno empilhado: [(z, folga)] de baixo para cima (sola, tampa, chapa de borda trabalhada)."""
        z0, z1 = camadas[0][0], camadas[-1][0]
        R = np.asarray(rot, dtype=float)
        campo = extrusao(contorno, z1 - z0, vec(origem) + R[:, 2] * (z0 + z1) / 2, R)
        return self._tecida(campo, aneis.empilhar(contorno, camadas, origem, R, tampas), **ap)

    def corte(self, campo, k=0.0, material=None, cor=None, sujeira=0.0) -> "Casca":
        """Subtrai do que já foi unido (não alcança peça tecida em anéis). Com cor ou material, pinta a
        parede do corte."""
        self.ops.append(Corte(campo, k, material, cor, sujeira))
        return self

    def pintar(self, mascara, cor=None, material=None, pecas=None, lado=0, sujeira=0.0, fina=False) -> "Casca":
        """Troca cor/material dentro da máscara, com contorno exato e sem mudar a forma. lado: 0 pinta os
        dois lados; +1 só X > 0; -1 só X < 0. fina: risco ou letreiro que só existe no nível principal; de
        longe não se vê, e o contorno dele prenderia a malha."""
        self.pinturas.append(Pintura(mascara, material, cor, pecas, lado, sujeira, fina))
        return self

    # --- campo ---------------------------------------------------------------------------------------

    @property
    def pecas(self) -> list[Peca]:
        return [o for o in self.ops if isinstance(o, Peca)]

    def campo(self, ops=None) -> Campo:
        ops = list(self.ops) if ops is None else ops

        def f(P):
            d = None
            for o in ops:
                if isinstance(o, Corte):
                    perto = dist_caixa(o.campo.lo, o.campo.hi, P) <= o.k + 1e-6
                    if perto.any():
                        d = np.array(d, copy=True)
                        d[perto] = suave_max(d[perto], -o.campo.f(P[:, perto]), o.k)
                elif d is None:
                    d = _avaliar_perto(o.campo, P, max(0.03, 1.1 * o.k))
                else:
                    d = suave_min(d, _avaliar_perto(o.campo, P, d + o.k), o.k)
            return d

        pecas = [o for o in ops if isinstance(o, Peca)]
        return Campo(f, np.min([p.campo.lo - p.k * 0.25 for p in pecas], axis=0),
                     np.max([p.campo.hi + p.k * 0.25 for p in pecas], axis=0),
                     _sig("casca", *[_sig(type(o).__name__, o.campo, o.k) for o in ops]))

    # --- rótulos: cada região de cor/material ----------------------------------------------------------

    def _aparencia(self, i, j=None):
        """(material, cor, sujeira) da região: i é a operação de base e j a pintura por cima."""
        o = self.ops[i]
        m, c, s = o.material, o.cor, o.sujeira
        if isinstance(o, Corte):
            dono = next(p for p in reversed(self.ops[:i]) if isinstance(p, Peca))
            m, c = dono.material if m is None else m, dono.cor if c is None else c
        if j is not None:
            p = self.pinturas[j]
            m, c, s = m if p.material is None else p.material, c if p.cor is None else p.cor, s + p.sujeira
        return m, c, s

    def _tem_cor(self, o):
        return isinstance(o, Corte) and (o.cor is not None or o.material is not None)

    @property
    def _extraidas(self) -> list[int]:
        return [i for i, o in enumerate(self.ops) if isinstance(o, Peca) and o.grade is None]

    def _distancias(self, P):
        """Por peça extraída (linha) e ponto (coluna): distância à peça inteira e à peça já cortada pelos
        cortes que vêm depois dela. A segunda diz de quem é a superfície: a tela no fundo de um rebaixo
        está dentro da caixa original, mas fora da caixa cortada."""
        idx = self._extraidas
        inteira = np.stack([_avaliar_perto(self.ops[i].campo, P, 0.05) for i in idx])
        cortada = inteira.copy()
        for j, o in enumerate(self.ops):
            antes = [k for k, i in enumerate(idx) if i < j]
            if isinstance(o, Corte) and antes:
                cortada[antes] = np.maximum(cortada[antes], -_avaliar_perto(o.campo, P, 0.05))
        return inteira, cortada

    def _base(self, P):
        """Operação que gerou a superfície em cada ponto."""
        inteira, cortada = self._distancias(P)
        dono = np.argmin(cortada, axis=0)
        base, d = np.asarray(self._extraidas)[dono], inteira[dono, np.arange(P.shape[1])]
        for i, o in enumerate(self.ops):
            if self._tem_cor(o):
                base = np.where(np.abs(_avaliar_perto(o.campo, P, 0.05)) < np.abs(d), i, base)
        return base

    def _rotular(self, P, lado, op=None):
        base = self._base(P) if op is None else np.full(P.shape[1], op)
        tinta = np.full(P.shape[1], -1)
        for j, p in enumerate(self.pinturas):
            if p.lado and p.lado != lado:
                continue
            dentro = p.mascara(P) < 0
            if p.pecas is not None:
                pecas = [i for i, o in enumerate(self.ops) if isinstance(o, Peca)]
                dentro &= np.isin(base, [pecas[k] for k in p.pecas])
            tinta[dentro] = j
        return base * 64 + tinta + 1

    def _linhas(self):
        """Funções cujo zero é fronteira de cor: a malha ganha aresta exata nessas linhas."""
        idx = self._extraidas
        vistas = {i: self._aparencia(i)[:2] for i in range(len(self.ops))}
        if len({str(vistas[i]) for i in idx}) > 1:
            for k in range(len(idx)):
                def g(P, k=k):
                    inteira, cortada = self._distancias(P)
                    d = cortada[k] - np.delete(cortada, k, axis=0).min(axis=0)
                    # Na parede de um corte comum às duas peças a diferença é zero na área toda.
                    return np.where(d == 0, inteira[k] - np.delete(inteira, k, axis=0).min(axis=0), d)
                yield g
        for o in self.ops:
            if self._tem_cor(o):
                def g(P, c=o.campo):
                    inteira, cortada = self._distancias(P)
                    d = inteira[np.argmin(cortada, axis=0), np.arange(P.shape[1])]
                    return np.abs(_avaliar_perto(c, P, 0.05)) - np.abs(d)
                yield g
        for p in self.pinturas:
            yield p.mascara

    # --- malha de base (com cache) -----------------------------------------------------------------------

    def malha_base(self, cache, alvo, custo_max):
        """(V, F, rótulo +X, rótulo -X, tecida?) da casca inteira; o orçamento final vem depois, com
        todas as cascas juntas."""
        partes = []
        if self._extraidas:
            campo = self.campo([o for o in self.ops if isinstance(o, Corte) or o.grade is None])
            lo, hi = campo.lo.copy(), campo.hi.copy()
            if self.modo == "centro":
                lo[0] = 0.0
            ch = _sig(VERSAO_CACHE, campo, self.voxel, self.modo, lo, hi)
            V, F = _com_cache(cache, f"{self.nome}-a", ch, lambda: extrair(campo, lo, hi, self.voxel))
            tintas = [_sig(p.mascara, str(p.cor) if not callable(p.cor) else "f", p.material, p.pecas, p.lado)
                      for p in self.pinturas]
            aparencias = [str(self._aparencia(i)[:2]) if not callable(self._aparencia(i)[1]) else f"f{i}"
                          for i in range(len(self.ops))]
            ch2 = _sig(VERSAO_ROTULOS, ch, tintas, aparencias, alvo, custo_max, *([self.ilha] if self.ilha != Casca.ilha else []))
            partes.append(_com_cache(cache, f"{self.nome}-b", ch2, lambda: self._cortar_e_enxugar(V, F, alvo, custo_max)))
        for i, o in enumerate(self.ops):
            if isinstance(o, Peca) and o.grade is not None:
                partes.append(self._cortar_grade(i, *o.grade))
        campos = ([campo] if self._extraidas else []) + [o.campo for o in self.pecas if o.grade is not None]
        saida, n = [], 0
        for k, (V, F, r1, r2) in enumerate(partes):
            if len(partes) > 1:  # face enterrada em outra peça da mesma casca
                fica = ~escondidos(CampoTotal(c for j, c in enumerate(campos) if j != k), V, F, 0.0008)
                F, r1, r2 = F[fica], r1[fica], r2[fica]
            tecida = np.full(len(F), k > 0 or not self._extraidas)
            saida.append((V, F + n, r1, r2, tecida))
            n += len(V)
        return tuple(np.concatenate([p[i] for p in saida]) for i in range(5))

    def _cortar_grade(self, op, V, F):
        """Só pinta: a forma já nasceu pronta."""
        pecas = [i for i, o in enumerate(self.ops) if isinstance(o, Peca)]
        for p in self.pinturas:
            if p.pecas is None or op in [pecas[k] for k in p.pecas]:
                V, F = semear(V, F, p.mascara)
                V, F, _ = cortar(V, F, p.mascara(V.T.astype(np.float32)), refinar=p.mascara, encaixe=0.2)
                if self.modo == "centro":
                    V[np.abs(V[:, 0]) < 1e-7, 0] = 0.0
        C = V[F].mean(axis=1).T.astype(np.float32)
        return V, F, self._rotular(C, 1, op), self._rotular(C, -1, op)

    def _cortar_e_enxugar(self, V, F, alvo, custo_max):
        if self.modo == "centro":
            V, F, g = cortar(V, F, V[:, 0], encaixe=0.3)
            V[g == 0, 0] = 0.0
            V, F, _ = compactar(V, F[(g[F] >= 0).all(axis=1)])
        for linha in self._linhas():
            V, F, _ = cortar(V, F, linha(V.T.astype(np.float32)), refinar=linha)
            if self.modo == "centro":
                V[np.abs(V[:, 0]) < 1e-7, 0] = 0.0
        C = V[F].mean(axis=1).T.astype(np.float32)
        rot = [limpar_rotulos(F, self._rotular(C, s)) for s in (1, -1)]
        fica = remover_ilhas(V, F, self.ilha)
        V, F, _ = compactar(V, F[fica])
        rot = [r[fica] for r in rot]
        junto = np.unique(rot[0] * 1_000_000 + rot[1], return_inverse=True)[1]
        no_meio = V[:, 0] == 0.0
        V, F, orig, _ = dizimar(V, F, junto, alvo, custo_max=custo_max)
        if self.modo == "centro":
            V[no_meio & (np.abs(V[:, 0]) < self.voxel), 0] = 0.0
        V, F, _ = compactar(V, F)
        return V, F, rot[0][orig], rot[1][orig]

    def fator_de_tamanho(self, op) -> float:
        """Erro relativo ao tamanho da peça: botão e lanterna também precisam parecer redondos de perto."""
        c = self.ops[op].campo
        return float(np.clip((0.30 / max(np.linalg.norm(c.hi - c.lo), 1e-3)) ** 2, 0.6, 60.0))

    # --- pele ------------------------------------------------------------------------------------------

    def pesos(self, esq, P):
        """Mistura das regras das peças, na proporção da proximidade de cada uma."""
        pecas = self.pecas
        if len({id(p.osso) if callable(p.osso) else p.osso for p in pecas}) == 1:
            return matriz_de_pesos(esq, pecas[0].osso, P)
        D = np.stack([p.campo(P) for p in pecas])
        k = np.array([max(p.k, 0.0015) for p in pecas])[:, None]
        inf = np.clip(1.0 - (D - D.min(axis=0)) / k, 0.0, 1.0) ** 2
        inf /= inf.sum(axis=0)
        W = 0.0
        for p, w in zip(pecas, inf):
            if w.any():
                W = W + matriz_de_pesos(esq, p.osso, P) * w[:, None]
        return W


def _com_cache(pasta, nome, chave, f):
    caminho = os.path.join(pasta, f"{nome}-{hashlib.sha1(chave.encode()).hexdigest()[:16]}.npz")
    if os.path.exists(caminho):
        with np.load(caminho) as z:
            return tuple(z[k] for k in sorted(z.files))
    r = f()
    for velho in os.listdir(pasta):
        if velho.startswith(nome + "-"):
            os.remove(os.path.join(pasta, velho))
    np.savez(caminho, **{f"a{i}": a for i, a in enumerate(r)})
    return r


class Modelo:
    """Personagem completo: esqueleto + cascas."""

    def __init__(self, nome, esq: Esqueleto, sujeira=None, cache=None):
        self.nome, self.esq, self.cascas = nome, esq, []
        self.sujeira = sujeira or (lambda P, N, ao: np.zeros(P.shape[1]))
        self.cache = cache or os.path.join(tempfile.gettempdir(), "forja_malhas", nome)
        os.makedirs(self.cache, exist_ok=True)

    def casca(self, nome, voxel=0.003, modo="unico", osso="root", material=PLASTICO, cor=(200, 200, 200),
              peso=1.0, lod_max=9, esconder=0.004, quina=52.0, eps=6e-4, minimo=0) -> Casca:
        """voxel: resolução da extração (m). peso: importância no orçamento. minimo: triângulos garantidos
        no nível principal à parte extraída do campo, contando os dois lados (nos outros níveis, em
        proporção). lod_max: último nível em que a casca aparece. esconder: profundidade a partir da qual a
        face enterrada em casca do mesmo osso some (None = nunca; em casca de outro osso, no mínimo 14 mm).
        quina: ângulo que separa normais. eps: passo do gradiente das normais (maior = mais macio)."""
        c = Casca(nome, voxel, modo, osso, material, cor, peso, lod_max, esconder, quina, eps, minimo)
        self.cascas.append(c)
        return c

    def gerar(self, orcamentos, fios=3, detalhar=True) -> list[Malha]:
        """orcamentos: {"lod0": triângulos, "lod1": ...}, do mais detalhado ao mais simples."""
        t0 = time.time()

        def base(c):
            t = time.time()
            r = c.malha_base(self.cache, 7_000, 5e-14)
            if detalhar and time.time() - t > 0.5:
                print(f"  {c.nome:<22} {len(r[1]):>6} tri  {time.time() - t:5.1f} s", flush=True)
            return r

        with ThreadPoolExecutor(fios) as ex:
            bases = list(ex.map(base, self.cascas))
        campos = {c.nome: _campo_inteiro(c) for c in self.cascas}
        print(f"malhas de base: {time.time() - t0:.1f} s", flush=True)
        maior = max(orcamentos.values())
        return [self._nivel(nome, alvo, alvo / maior, i, bases, campos) for i, (nome, alvo) in enumerate(orcamentos.items())]

    def _aparentes(self, c, base, usadas, campos):
        """Tira de `base` o que está enterrado nas outras cascas."""
        if c.esconder is None:
            return base
        V, F, r1, r2, tecida = base
        # Enterrada em peça do mesmo osso nunca aparece; em peça de outro osso, a pose pode descobrir a
        # beirada, então só some o que está fundo.
        mesmo = [campos[o.nome] for o, _ in usadas if o is not c and isinstance(o.osso, str) and o.osso == c.osso]
        outro = [campos[o.nome] for o, _ in usadas if not (isinstance(o.osso, str) and o.osso == c.osso)]
        grupos = [(CampoTotal(g), m) for g, m in ((mesmo, c.esconder), (outro, max(c.esconder, 0.014))) if g]

        def folga(P):
            return np.min([total(P, 0.05) + margem for total, margem in grupos], axis=0)

        F0, idx = F[tecida], np.nonzero(tecida)[0]
        for total, margem in grupos:
            fica = ~escondidos(total, V, F0, margem)
            F0, idx = F0[fica], idx[fica]
        # Malha extraída é cortada na linha exata de profundidade. Tirar triângulo a triângulo deixaria a
        # beirada em serra, e serra não simplifica: comeria o orçamento da parte que aparece.
        F1, solto = F[~tecida], np.nonzero(~tecida)[0]
        if len(F1):
            V, F1, g, de = cortar(V, F1, folga(V.T.astype(np.float32)), refinar=folga, encaixe=0.3, origem=True)
            some = (g[F1] <= 0).all(axis=1)
            some[some] = folga(V[F1[some]].mean(axis=1).T.astype(np.float32)) < 0
            F1, solto = F1[~some], solto[de[~some]]
        idx = np.concatenate([idx, solto])
        return V, np.vstack([F0, F1]), r1[idx], r2[idx], tecida[idx]

    def _nivel(self, nome, alvo, escala, nivel, bases, campos):
        t0 = time.time()
        usadas = [(c, b) for c, b in zip(self.cascas, bases) if c.lod_max >= nivel]
        Vs, Fs, rots, mults, pesos, presos, peles, donos, grupos = [], [], [], [], [], [], [], [], []
        # Dois grupos por casca: o que veio do campo tem mínimo garantido; o tecido já nasce no tamanho certo.
        minimo = np.zeros(2 * len(usadas), np.int64)
        n = 0
        for i, (c, base) in enumerate(usadas):
            V, F, r1, r2, tecida = self._aparentes(c, base, usadas, campos)
            if len(F) == 0:
                print(f"  aviso: {c.nome} ficou inteira escondida")
                continue
            V, F, _ = compactar(V, F)
            if nivel > 0:
                finas = [j + 1 for j, p in enumerate(c.pinturas) if p.fina]
                r1, r2 = (np.where(np.isin(r % 64, finas), r // 64 * 64, r) for r in (r1, r2))
            minimo[2 * i], minimo[2 * i + 1] = round(c.minimo * escala), round(c.minimo_tecida * escala)
            grupo = np.full(len(V), 2 * i)
            grupo[F[tecida]] = 2 * i + 1
            grupos.append(grupo)
            preso, peso = np.zeros(len(V), bool), np.zeros(len(V))
            if nivel == 0:
                preso[F[tecida]] = True
            for op in np.unique(r1 // 64):
                de = np.unique(F[r1 // 64 == op])
                peso[de] = np.maximum(peso[de], c.peso * c.fator_de_tamanho(int(op)))
            Vs.append(V)
            Fs.append(F + n)
            rots.append(r1 * 1_000_000 + r2 + i * 10 ** 12)
            mults.append(np.full(len(F), 1 if c.modo == "unico" else 2))
            pesos.append(peso)
            presos.append(preso)
            peles.append(c.pesos(self.esq, V.T))
            donos.append(np.full(len(F), i))
            n += len(V)
        V, F, rot = np.vstack(Vs), np.vstack(Fs), np.concatenate(rots)
        mult, dono = np.concatenate(mults), np.concatenate(donos)
        meio = V[:, 0] == 0.0
        rotulo = np.unique(rot, return_inverse=True)[1]
        pele = np.vstack(peles)
        pele = pele[:, (pele > 1e-3).any(axis=0) & (pele.min(axis=0) < 0.999)]
        V, F, orig, custo = dizimar(V, F, rotulo, alvo, mult=mult, peso=np.concatenate(pesos),
                                    preso=np.concatenate(presos), pele=pele, dpele=0.27 if nivel == 0 else 0.5,
                                    grupo=np.concatenate(grupos), minimo=minimo)
        V[meio & (np.abs(V[:, 0]) < 0.004), 0] = 0.0
        rot, dono = rot[orig], dono[orig]

        partes = []
        for i, (c, _) in enumerate(usadas):
            m = dono == i
            if m.any():
                v, f, _ = compactar(V, F[m])
                r = rot[m] % 10 ** 12
                partes.append((c, v, f, r // 1_000_000, r % 1_000_000))
        malha = self._atributos(nome, partes, CampoTotal(campos[c.nome] for c, _ in usadas))
        self._relatorio(nome, malha, partes, custo, time.time() - t0)
        return malha

    def _atributos(self, nome, partes, total):
        blocos = []
        for c, V, F, r1, r2 in partes:
            Nc = _normais_de_canto(c, V, F)
            W = c.pesos(self.esq, V.T)
            for lado, rot in ((1, r1), (-1, r2)):
                if lado < 0 and c.modo == "unico":
                    break
                w = W
                if c.modo == "centro":
                    meio = np.abs(V[:, 0]) < 1e-9
                    w = W.copy()
                    w[meio] = 0.5 * (W[meio] + self._trocar(W[meio]))
                blocos.append(self._bloco(c, V, F, Nc, w, rot, lado))
        P, N, cor, mat, suj, W, I = _soldar(blocos)
        ao = oclusao(total, P, N)
        ao = _alisar(I, ao, P)
        sujeira = np.clip(self.sujeira(P.T, N.T, ao) + suj, 0.0, 1.0)
        J, w4 = quatro_maiores(W)
        UV = np.stack([(mat + 0.5) / 16.0, sujeira], axis=1).astype(np.float32)
        rgba = np.concatenate([cor, ao[:, None] * 255.0], axis=1)
        I, ordem = _ordenar_para_gpu(I, len(P))
        return Malha(nome, P[ordem].astype(np.float32), N[ordem].astype(np.float32), UV[ordem],
                     np.clip(np.round(rgba[ordem]), 0, 255).astype(np.uint8), J[ordem].astype(np.uint8),
                     w4[ordem].astype(np.float32), I)

    def _trocar(self, W):
        nomes = self.esq.nomes
        return W[:, [nomes.index(outro_lado(n)) for n in nomes]]

    def _bloco(self, c, V, F, Nc, W, rot, lado):
        """Um registro por canto de triângulo: posição, normal, cor, material, sujeira e pesos."""
        P, N = V[F].reshape(-1, 3), Nc.reshape(-1, 3).copy()
        w = W[F].reshape(-1, W.shape[1])
        if c.modo == "centro":
            meio = np.abs(P[:, 0]) < 1e-9
            comp = np.hypot(N[:, 1], N[:, 2])
            meio &= comp > 0.05  # face que olha para o lado, na linha do meio, mantém a normal
            N[meio, 0] = 0.0
            N[meio] /= comp[meio, None]
        if lado < 0:
            P, N, w = P * [-1, 1, 1], N * [-1, 1, 1], self._trocar(w)
        cor, mat, suj = np.empty((len(P), 3)), np.empty(len(P)), np.empty(len(P))
        for r in np.unique(rot):
            m = np.repeat(rot == r, 3)
            i, j = int(r) // 64, int(r) % 64 - 1
            material, tinta, sujeira = c._aparencia(i, j if j >= 0 else None)
            cor[m] = tinta(P[m].T).T if callable(tinta) else tinta
            mat[m], suj[m] = material, sujeira
        ordem = np.arange(len(P)).reshape(-1, 3)
        if lado < 0:
            ordem = ordem[:, ::-1]
        return P, N, cor, mat, suj, w, ordem

    def _relatorio(self, nome, malha, partes, custo, dt):
        print(f"{nome}: {len(malha.I)} triângulos, {len(malha.P)} vértices, custo final {custo:.2e}, {dt:.1f} s")
        linhas = sorted(((len(f) * (1 if c.modo == "unico" else 2), c.nome) for c, _, f, _, _ in partes), reverse=True)
        print("   " + "  ".join(f"{n}:{q}" for q, n in linhas), flush=True)


def _campo_inteiro(c: Casca) -> Campo:
    f = c.campo()
    return f if c.modo == "unico" else f.simetrico()


def _normais_de_canto(c: Casca, V, F):
    """Normal do campo em cada canto, colhida um pouco para dentro do triângulo: é o que mantém a
    quina viva sem precisar de geometria a mais."""
    T = V[F]
    centro = T.mean(axis=1, keepdims=True)
    d = centro - T
    comp = np.linalg.norm(d, axis=2, keepdims=True)
    Q = T + d * np.minimum(0.25, 0.003 / np.maximum(comp, 1e-9))
    G = gradiente(c.campo(), Q.reshape(-1, 3).T.astype(np.float64), c.eps).T
    G /= np.maximum(np.linalg.norm(G, axis=1, keepdims=True), 1e-9)
    face = np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0])
    area = np.linalg.norm(face, axis=1, keepdims=True)
    face = np.repeat(face / np.maximum(area, 1e-12), 3, axis=0)
    # Normal quase de costas para a face: amostra caiu em outra dobra; vale a geometria.
    torto = np.sum(G * face, axis=1, keepdims=True) < 0.25
    G = np.where(torto, face, G)
    lados = np.stack([np.roll(T, -1, axis=1) - T, np.roll(T, 1, axis=1) - T])
    lados /= np.maximum(np.linalg.norm(lados, axis=3, keepdims=True), 1e-12)
    ang = np.arccos(np.clip((lados[0] * lados[1]).sum(axis=2), -1, 1)).ravel()
    # Peso pela área: a face grande dita a normal e o chanfro faz a transição. Sai uma quina macia que
    # pega brilho, sem dividir vértice.
    ang = ang * np.repeat(area.ravel(), 3)
    return _agrupar(F.astype(np.int64), G, ang, math.cos(math.radians(c.quina)), len(V)).reshape(-1, 3, 3)


@njit(cache=True, nogil=True)
def _agrupar(F, N, ang, cos_lim, nv):
    """Funde as normais dos cantos de um vértice que diferem menos que o limite."""
    nc = F.size
    ini = np.zeros(nv + 1, np.int64)
    Fl = F.ravel()
    for i in range(nc):
        ini[Fl[i] + 1] += 1
    for v in range(nv):
        ini[v + 1] += ini[v]
    pos = ini.copy()
    cantos = np.empty(nc, np.int64)
    for i in range(nc):
        cantos[pos[Fl[i]]] = i
        pos[Fl[i]] += 1
    saida = np.empty_like(N)
    grupo = np.empty(nc, np.int64)
    for v in range(nv):
        a, b = ini[v], ini[v + 1]
        for i in range(a, b):
            grupo[i] = i
        for i in range(a, b):
            for j in range(i + 1, b):
                p, q = cantos[i], cantos[j]
                d = N[p, 0] * N[q, 0] + N[p, 1] * N[q, 1] + N[p, 2] * N[q, 2]
                if d > cos_lim and grupo[i] != grupo[j]:
                    velho, novo = grupo[j], grupo[i]
                    for m in range(a, b):
                        if grupo[m] == velho:
                            grupo[m] = novo
        for i in range(a, b):
            sx, sy, sz = 0.0, 0.0, 0.0
            for j in range(a, b):
                if grupo[j] == grupo[i]:
                    q = cantos[j]
                    sx += N[q, 0] * ang[q]
                    sy += N[q, 1] * ang[q]
                    sz += N[q, 2] * ang[q]
            l = np.sqrt(sx * sx + sy * sy + sz * sz)
            q = cantos[i]
            if l > 1e-9:
                saida[q, 0], saida[q, 1], saida[q, 2] = sx / l, sy / l, sz / l
            else:
                saida[q] = N[q]
    return saida


def _soldar(blocos):
    """Junta os cantos idênticos em vértices únicos."""
    n, partes = 0, []
    for P, N, cor, mat, suj, w, ordem in blocos:
        partes.append((P, N, cor, mat, suj, w, ordem + n))
        n += len(P)
    P, N, cor, mat, suj, W, I = (np.concatenate([p[k] for p in partes]) for k in range(7))
    chave = np.concatenate([np.round(P * 1e6), np.round(N * 256), np.round(cor), mat[:, None],
                            np.round(suj * 255)[:, None], np.round(W * 512)], axis=1).astype(np.int64)
    chave = np.ascontiguousarray(chave).view(np.dtype((np.void, chave.shape[1] * 8))).ravel()
    _, prim, inv = np.unique(chave, return_index=True, return_inverse=True)
    I = inv.ravel()[I]
    ok = (I[:, 0] != I[:, 1]) & (I[:, 1] != I[:, 2]) & (I[:, 0] != I[:, 2])
    return P[prim], N[prim], cor[prim], mat[prim], suj[prim], W[prim], I[ok]


def _alisar(I, valor, P, passadas=1):
    """Média com os vizinhos (posições iguais contam como um vértice só)."""
    _, inv = np.unique(np.round(P * 1e5).astype(np.int64), axis=0, return_inverse=True)
    inv = inv.ravel()
    n = inv.max() + 1
    E = inv[np.concatenate([I[:, [0, 1]], I[:, [1, 2]], I[:, [2, 0]]])]
    for _ in range(passadas):
        soma = np.bincount(E[:, 0], valor_por(inv, valor, n)[E[:, 1]], n) + np.bincount(
            E[:, 1], valor_por(inv, valor, n)[E[:, 0]], n)
        cont = np.maximum(np.bincount(E.ravel(), minlength=n), 1)
        valor = 0.65 * valor + 0.35 * (soma / cont)[inv]
    return valor


def valor_por(inv, valor, n):
    return np.bincount(inv, valor, n) / np.maximum(np.bincount(inv, minlength=n), 1)


@njit(cache=True, nogil=True)
def _tipsify(I, nv, cache):
    """Sander et al. (2007): ordem de triângulos que reaproveita o cache de vértices da GPU."""
    nt = len(I)
    vivo = np.zeros(nv, np.int64)
    for t in range(nt):
        for k in range(3):
            vivo[I[t, k]] += 1
    ini = np.zeros(nv + 1, np.int64)
    for v in range(nv):
        ini[v + 1] = ini[v] + vivo[v]
    pos = ini.copy()
    adj = np.empty(3 * nt, np.int64)
    for t in range(nt):
        for k in range(3):
            adj[pos[I[t, k]]] = t
            pos[I[t, k]] += 1
    tempo = np.zeros(nv, np.int64)
    feito = np.zeros(nt, np.bool_)
    saida = np.empty(nt, np.int64)
    pilha = np.empty(3 * nt + 1, np.int64)
    np_, ns, s, cursor, f = 0, 0, cache + 1, 0, 0
    while f >= 0:
        ini_p = np_
        for a in range(ini[f], ini[f + 1]):
            t = adj[a]
            if feito[t]:
                continue
            feito[t] = True
            saida[ns] = t
            ns += 1
            for k in range(3):
                v = I[t, k]
                pilha[np_] = v
                np_ += 1
                vivo[v] -= 1
                if s - tempo[v] > cache:
                    tempo[v] = s
                    s += 1
        melhor, m = -1, -1
        for i in range(ini_p, np_):
            v = pilha[i]
            if vivo[v] > 0:
                p = s - tempo[v] if s - tempo[v] + 2 * vivo[v] <= cache else 0
                if p > m:
                    m, melhor = p, v
        f = melhor
        while f < 0 and np_ > 0:
            np_ -= 1
            if vivo[pilha[np_]] > 0:
                f = pilha[np_]
        while f < 0 and cursor < nv:
            if vivo[cursor] > 0:
                f = cursor
            cursor += 1
    return saida


def _ordenar_para_gpu(I, nv):
    """Reordena triângulos e numera os vértices pela ordem de uso. Devolve (índices, ordem)."""
    I = I[_tipsify(I.astype(np.int64), nv, 24)]
    usados, prim = np.unique(I.ravel(), return_index=True)
    ordem = usados[np.argsort(prim)]
    novo = np.full(nv, -1, np.int64)
    novo[ordem] = np.arange(len(ordem))
    return novo[I], ordem
