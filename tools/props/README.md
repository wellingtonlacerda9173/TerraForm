# Objetos de engenharia

Todo objeto feito pelo homem (base, módulos, equipamento, campanha, rover) nasce aqui, em Python, e vira um GLB em
`assets/models/props`. Nada é baixado: a arte é o código.

    python -I tools/props/gerar.py              # todos
    python -I tools/props/gerar.py mod_* rover  # só alguns

Usa o mesmo ambiente dos personagens (`numpy`, `numba`; a `forja` de `tools/characters`). A mesma entrada dá sempre o
mesmo arquivo, byte a byte.

| Arquivo | O que tem |
|---|---|
| `kit/malha.py` | primitivas com chanfro (caixa, torno, extrusão, tubo, chapa curva), partes móveis e encaixes |
| `kit/detalhes.py` | parafuso, corrimão, escada, respiro, vigia, mangueira, letreiro |
| `kit/saida.py` | oclusão, poeira, os dois níveis de detalhe e o GLB |
| `base.py` | as peças de `kExterior` e a escotilha |
| `modulos.py` | os 9 módulos e o andaime da obra |
| `equipamento.py` | pistolas e ferramenta |
| `campanha.py` | Aurora, caixa-preta, cápsulas, caixas, painel e poste |
| `posto.py` | antena, Posto Vésper, bancada, carga, disparador e fenda |
| `ruinas.py` | obelisco, parede dos símbolos, altar, Semente, pilares, arco e laje |
| `rover.py` | o rover (só o modelo) |

Convenções: metros, +Y para cima, +Z é a frente, origem no chão no centro da peça (na mão, a palma). Uma parte móvel é
um osso rígido sem giro no repouso, então o jogo a gira nos eixos do modelo (`PropPart` em `src/prop_models.h`).

Peça nova: uma função com `@modelo(...)` e uma linha em `prop_list()` (`src/prop_models.cpp`), que diz o tamanho e o
limite de triângulos. `tests/test_objetos.cpp` confere o resto.
