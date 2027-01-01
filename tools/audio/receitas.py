"""De qual gravacao sai cada som, e com que recorte. Lido por montar.py.

Campos: de (pasta do original), arquivo (parte do nome, se houver varios), trecho (segundos), entrada/saida (rampas),
graves/agudos (cortes em Hz), tom (1 = original), esticar (vezes), mono, grupo (volume-alvo), qualidade (Vorbis).
"""

# Volume medio de cada grupo, em LUFS. A musica fica embaixo do mundo: e' trilha, nao radio.
ALVO = {
    "musica": -23.0,
    "laco": -26.0,
    "toque": -20.0,
    "passo": -27.0,
    "interface": -26.0,
    "forte": -15.0,
}

# Os cortes caem em pausas da propria execucao (ver lufs_blocos), nunca no meio de uma frase.
MUSICA = {
    "music/explora_estepes": dict(de="mk_estepes", trecho=(0.4, 139.9), entrada=0.5, saida=2.5),
    "music/noite_canone": dict(de="fma_65667", entrada=0.05, saida=1.5),
    "music/base_aria": dict(de="fma_65682", trecho=(1.6, 299.4), entrada=0.05, saida=1.5),
    "music/base_variacao13": dict(de="fma_65669", entrada=0.05, saida=1.5),
    "music/vivo_lento": dict(de="mk_dvorak_lento", trecho=(0.2, 237.3), entrada=0.3, saida=2.0),
    "music/vivo_noturno": dict(de="mk_borodin_noturno", trecho=(0.2, 155.2), entrada=0.2, saida=2.0),
    "music/tensao_quarteto1": dict(de="mk_mendel80_1", trecho=(0.35, 163.0), entrada=0.05, saida=1.2),
    "music/tensao_quarteto2": dict(de="mk_mendel80_2", trecho=(0.2, 132.1), entrada=0.05, saida=1.0),
    "music/marco_missao": dict(de="fma_65682", trecho=(1.6, 38.5), entrada=0.05, saida=1.5),
    "music/marco_farol": dict(de="mk_estepes", trecho=(188.0, 237.1), entrada=0.05, saida=4.0, alvo=-20.0),
    "music/marco_creditos": dict(de="fma_65651", entrada=0.05, saida=2.0),
}

LACOS = {}

TOQUES = {}
