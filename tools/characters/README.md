# Gerador de personagens

Cada personagem é um script que descreve o corpo com formas matemáticas (campos de distância) e gera
malha, pesos de esqueleto, oclusão e níveis de detalhe. Nada é modelado à mão nem baixado.

    python -m venv venv && venv\Scripts\pip install -r tools/characters/requirements.txt
    venv\Scripts\python -I tools/characters/astronauta.py --saida <pasta>

Leva cerca de 7 minutos na primeira vez. O resultado vai para `assets/models/characters/`.

## Arquivos
- `forja/`: biblioteca (formas `sdf`, malha, anéis de tecido, dizimação, oclusão, esqueleto, GLB, montagem).
- `astronauta.py`: o jogador. `vistas/`: câmeras e poses de conferência do `tools/model_viewer`.
- `helena.py`: recolore o GLB pronto do astronauta. Rode de novo sempre que ele mudar; leva um segundo.
- `crawler.py`, `stalker.py`, `brute.py`, `alpha.py` e `guardian.py` (o chefe): as criaturas, 1 a 5 minutos cada.
  `forja/bicho.py` é o kit comum: paleta, varreduras (garra, corno, membro), placas de quitina e linha de comando.
  Com `--rascunho` sai só o `lod0`, com voxel grosso, em menos de um minuto: é assim que se acerta a forma.

## Convenção do GLB (o jogo depende dela)
- Metros, Y para cima, frente em +Z, origem entre os pés. Astronauta: 1,80 m.
- Malhas `lod0` (até 28 mil triângulos) e `lod1` (até 6 mil), com o mesmo esqueleto.
- `COLOR_0.rgb` = cor base em sRGB; `COLOR_0.a` = oclusão de ambiente.
- `TEXCOORD_0.x` = (material + 0,5) / 16; `TEXCOORD_0.y` = desgaste.
  Materiais: 0 tecido, 1 plástico, 2 metal, 3 vidro, 4 borracha, 5 emissivo, 6 quitina, 7 carne, 8 osso.
- Desenhar com as duas faces: ombreiras e solas são placas abertas por dentro.
- `<nome>.sockets.json`: pontos de encaixe (osso, posição, rotação) para arma, luzes e chama do jato.

## Criaturas
Desenhadas perto do tamanho de uma pessoa (as folgas da forja foram calibradas nele) e levadas à medida real na
exportação (`FATOR`). Mesma convenção acima, mais:

| Modelo | lod0 / lod1 (mil triângulos) | Pernas | Ossos próprios |
|---|---|---|---|
| `crawler` | 8 / 2 | 6 | `fan_l/r` (leque da carapaça), `tail0..1` |
| `stalker` | 18 / 4 | 2 | `arm_*`, `blade_l/r`, `leg<N>_toe` |
| `brute` | 22 / 5 | 4 | `gland` (morteiro das costas), `tail0` |
| `alpha` | 26 / 6 | 4 | `neck1`, `tail0..3`, `leg<N>_toe` |
| `guardian` | 60 / 14 | 4 | `petal0..3`, `plate0..5`, `tail0..1` |

- Pernas: `leg<N>_hip/_upper/_lower/_foot`, N par à esquerda (+X), ímpar à direita, da frente para trás.
  Pétalas e placas seguem a mesma regra de par e ímpar.
- Eixo X de todo osso é o de flexão, com o mesmo sinal nos dois lados. Abrir mandíbula ou girar quadril em Z inverte.
- `socket_muzzle` (de onde sai o disparo, Z para a frente), `socket_core` (ponto fraco, com `radius`),
  `socket_hit` (mira automática, com `radius`), `socket_eye*`.
- Guardião: `petal<N>` abre com 110 graus em X; `plate<N>` é rígida e solta inteira, com a carne modelada por baixo.
- O visualizador aceita `--with outro.glb@x,z[,giro]` para comparar tamanhos na mesma cena.
