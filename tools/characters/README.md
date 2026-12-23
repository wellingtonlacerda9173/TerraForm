# Gerador de personagens

Cada personagem é um script que descreve o corpo com formas matemáticas (campos de distância) e gera
malha, pesos de esqueleto, oclusão e níveis de detalhe. Nada é modelado à mão nem baixado.

    python -m venv venv && venv\Scripts\pip install -r tools/characters/requirements.txt
    venv\Scripts\python -I tools/characters/astronauta.py --saida <pasta>

Leva cerca de 7 minutos na primeira vez. O resultado vai para `assets/models/characters/`.

## Arquivos
- `forja/`: biblioteca (formas `sdf`, malha, anéis de tecido, dizimação, oclusão, esqueleto, GLB, montagem).
- `astronauta.py`: o jogador. `vistas/`: câmeras e poses de conferência do `tools/model_viewer`.

## Convenção do GLB (o jogo depende dela)
- Metros, Y para cima, frente em +Z, origem entre os pés. Astronauta: 1,80 m.
- Malhas `lod0` (até 28 mil triângulos) e `lod1` (até 6 mil), com o mesmo esqueleto.
- `COLOR_0.rgb` = cor base em sRGB; `COLOR_0.a` = oclusão de ambiente.
- `TEXCOORD_0.x` = (material + 0,5) / 16; `TEXCOORD_0.y` = desgaste.
  Materiais: 0 tecido, 1 plástico, 2 metal, 3 vidro, 4 borracha, 5 emissivo, 6 quitina, 7 carne, 8 osso.
- Desenhar com as duas faces: ombreiras e solas são placas abertas por dentro.
- `<nome>.sockets.json`: pontos de encaixe (osso, posição, rotação) para arma, luzes e chama do jato.
