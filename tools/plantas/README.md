# Plantas

`python -I tools/plantas/gerar.py [nome...] [--saida pasta/assets] [--sem-atlas]` (numpy e Pillow) refaz
`assets/models/plants/*.glb` e `assets/textures/plants/leaves.png`. Tudo é desenhado por código.

- `folhas.py`: o atlas, um só para todas as espécies. Casa nova: uma linha em `CASAS` e uma em `desenhar()`.
- `malha.py`: montagem e exportador. Cada folha, lâmina ou caule diz o tamanho que terá no fim de cada nível de
  detalhe (0 = some); `assets/shaders/plant.glsl` faz a passagem pela distância.
- `especies.py`: as espécies e o limite de triângulos de cada nível.

Formato do vértice, no alto de `malha.py`. Espécie nova: `@especie` aqui e uma linha em `kPlants`
(`src/terrain/plants.cpp`) e em `enum class Plant`.
