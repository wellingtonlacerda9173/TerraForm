# TERRAFORMA

Sobrevivência e terraformação em Marte, em 3D e em terceira pessoa. A nave Aurora caiu com 312 pessoas em
hibernação na outra metade, ainda em órbita: você acorda perto de uma base apagada e precisa tornar o planeta
habitável antes que a energia delas acabe.

Hoje o jogo tem:

- **campanha** em atos, com rádio, escolhas, chefes e pontos de retorno; quem prefere pode jogar livre;
- **base**: painéis, água, oxigênio, estufa, oficina, habitat, fábrica de CO₂ e terraformador, cada módulo com um aprimoramento;
- **planeta** de 3072 × 1536 m gerado por semente, com dia e noite, clima e cinco fases, de *Congelado* a *Terraformado*;
- **rover** com física própria, mineração, pistola de laser em três níveis e criaturas que caçam em grupo;
- **teclado e mouse ou controle** (Xbox, PlayStation e compatíveis). As dicas na tela seguem o último usado.

## Controles

| A pé | Teclado e mouse | Controle (Xbox / PlayStation) |
|---|---|---|
| Andar · correr | `W A S D` · `Shift` | analógico esquerdo · clique nele |
| Girar a vista · distância da câmera | botão do meio · roda do mouse | analógico direito · clique nele |
| Pular; segurar: jato | `Espaço` | A / ✕ |
| Descer (na água e com o jato) | `Ctrl` | B / ○ |
| Interagir | `E` | X / □ |
| Entrar e sair, também do rover | `V` | Y / △ |
| Minerar ou atirar | botão esquerdo | RT / R2 |
| Carregar o tiro da pistola | segurar o botão esquerdo e soltar | segurar RT / R2 e soltar |
| Mirar com a pistola | botão direito | LT / L2 |
| Colocar o elemento em mãos | botão direito | segurar LT / L2, colocar com RT / R2 |
| Ferramenta ou pistola | `P` | RB / R1 |
| Escolher elemento | `1` a `6` · roda sobre a barra | direcional para os lados |
| Pulso: estado do traje e da base | `Q` | direcional para cima |
| Scanner | `T` | direcional para baixo |
| Construção · mapa · pausa | `B` · `M` · `Esc` | B / ○ no chão · View / Create · Menu / Options |
| Ações raras | `F` reparar o traje · `G` refinar · `N` componentes · `R` aprimorar módulo · `U` aprimorar a pistola · `H` voltar à base | segurar LB / L1, apontar com o analógico direito e soltar |

| No rover | Teclado | Controle (Xbox / PlayStation) |
|---|---|---|
| Acelerar · frear e dar ré | `W` · `S` | RT / R2 · LT / L2 |
| Virar | `A` `D` | analógico esquerdo |
| Freio de mão | `Espaço` | A / ✕ |
| Farol | `L` | RB / R1 |
| Desvirar · reparar o casco | `R` · `F` | segurar LB / L1 |

Nos menus: `W A S D` ou setas, `Enter` e `Esc`; no controle, direcional ou analógico esquerdo, A / ✕ e B / ○.
Sensibilidade, zona morta, vibração e símbolos dos botões ficam em **Configurações > Controle**; a aba **Botões** mostra
o controle inteiro. Se o controle se desligar no meio da partida, o jogo pausa e avisa.

**Foco no alvo** (com mouse ou controle): ao mirar, a vista vai até a criatura mais perto da mira e a acompanha.
Movimentos pequenos ajustam o ponto dentro dela; um movimento forte para um lado passa à próxima criatura daquele lado.
Em **Configurações > Jogo** dá para escolher Leve (só vira ao mirar) ou Desligado.

**Tiro carregado**: cada aperto do gatilho dispara na hora. Continuar apertando junta carga, e soltar com o anel da mira
aceso dispara com ela: cheia em cerca de um segundo, rende o mesmo que clicar nesse tempo, mas a carapaça desconta uma
vez só e as criaturas pequenas são empurradas e perdem o golpe.

## Como compilar (Windows)

Precisa de MSVC (Visual Studio 2022 ou mais novo) e CMake. Na primeira vez é preciso rede: o CMake baixa a raylib 5.5 e
o Jolt Physics 5.7.

O `build.bat` faz tudo (configura, compila e copia os arquivos do jogo) e o deixa pronto em `Jogo\TerraForma.exe`.
À mão:

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

O jogo sai em `build/TerraForma.exe`. Saves, configurações e `log.txt` ficam em `%APPDATA%\TerraForm\`; com
`--data-dir PASTA`, em outro lugar.

## Testes e verificação

```bash
cd build
ctest --output-on-failure        # tudo
./terraforma_tests controle/     # só os testes com este trecho no nome; --list mostra todos
```

`--verify` monta cenas numa janela oculta e sem som, grava uma imagem por cena e mede o tempo por quadro em
`report.json`. A mesma versão gera sempre as mesmas imagens, byte a byte.

```powershell
build\TerraForma.exe --verify lago,base_dia --out C:\temp\cenas --size 1920x1080 | Out-Host
```

`--verify all` faz todas as de foto e `--list` mostra quais existem; `--seed N`, `--load ARQUIVO` e `--no-hud` completam.

Shader novo ou mudado passa também pelas cenas `varre_*`, pedidas pelo nome: centenas de quadros rente a tudo, em que um
pixel sem valor (NaN, infinito ou negativo) reprova a cena. `barreira` estraga pixels de propósito e confere que a tela
sai limpa. Um pixel desses, sem a barreira de `bloom_down.fs` e `composite.fs`, vira um quadrado preto de 700 pixels; as
contas que os evitam estão em `assets/shaders/valid.glsl`.

Para quem mexe no código:

- arquivo novo em `src/`, `tests/` ou `assets/` entra no build sozinho; `tests/test_<grupo>.cpp` vira um grupo do `ctest`;
- cena nova: uma função de preparo e uma linha na tabela de um `src/verify_*.cpp`;
- estado mutável do jogo leva `SESSION_STATE(variavel);` ao lado da declaração, o relógio é o de `src/game_clock.h` e a
  entrada passa por `src/actions.h`, que pergunta pela ação de um jogador, nunca pela tecla;
- nome e versão do jogo vêm só do `project()` do `CMakeLists.txt`.

O desenho do jogo está em `docs/design/`: campanha, interface e controle.

## Créditos

- Jogo, interface, ícones, criaturas e módulos: projeto TerraForma.
- Música: gravações do [Musopen](https://musopen.org/) e de Kimiko Ishizaka (Open Goldberg Variations), em domínio público
  (CC0).
- Sons: gravações de 24 autores do [OpenGameArt](https://opengameart.org/), também CC0, misturadas a alguns sons sintetizados
  pelo projeto.
- [raylib](https://www.raylib.com/) 5.5, de Ramon Santamaria e colaboradores (licença zlib).
- [Jolt Physics](https://github.com/jrouwe/JoltPhysics) 5.7, de Jorrit Rouwe (licença MIT).
- Texturas de terreno, pedras e objetos de [Poly Haven](https://polyhaven.com/) e [ambientCG](https://ambientcg.com/), em
  domínio público (CC0). A lista com autores e endereços está em [`assets/CREDITS.md`](assets/CREDITS.md).
