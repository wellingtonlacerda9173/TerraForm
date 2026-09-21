# TERRAFORMA

Sobrevivência e terraformação em Marte, em voxel. Você chega num planeta congelado a −60 °C,
levanta uma base, minera, se defende e leva o mundo de **Congelado** a **Terraformado** — a
progressão de fases que dá nome ao jogo.

> Este README já esteve errado em três pontos ao mesmo tempo (dizia "Win32 + OpenGL", "2D" e
> "sem assets externos"). Ficam corrigidos abaixo, porque um README que mente custa mais caro
> que um README que falta.

## Build (Windows)

Precisa de MSVC e CMake. O raylib 5.5 é baixado por `FetchContent`, então a primeira
configuração exige rede.

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

O executável sai como `build/TerraForma.exe`.

Para regenerar o ícone (`assets/icon.ico`, gerado proceduralmente como o resto da arte —
esfera raytraçada por pixel, com relevo em fBm 3D, oceanos, calotas e nuvens):

```bash
python tools/make_icon.py
```

## Identidade

Nome, versão e metadados do executável têm **uma fonte só**: o `project(TerraForma VERSION ...)`
do `CMakeLists.txt`. Dele saem `src/version.h` (título da janela, logo do menu, rodapé) e
`src/version_rc.h` (o `VERSIONINFO` que aparece em Propriedades → Detalhes). Não há como o menu
dizer uma versão e o executável dizer outra.

## Controles

| | |
|---|---|
| Mover / correr | `WASD` · `Shift` |
| Pular, nadar, subir na água | `Space` (segurar) |
| Descer na água | `Ctrl` |
| Minerar | `LMB` · `E` |
| Colocar bloco ou módulo | `RMB` |
| Menu de construção | `B` · `Tab` |
| Mapa-múndi | `M` |
| Marcar no mapa | clique esquerdo · remover: clique direito · limpar: `C` |
| Scanner de pontos de interesse | `T` |
| Aprimorar módulo | `R` |
| Reparar traje | `F` |
| Refinar na Oficina | `G` |
| Fabricar componentes na Oficina | `N` |
| Fabricar pistola de laser | `P` |
| Aprimorar a pistola | `U` |
| Voltar à base | `H` |
| Entrar/sair de ambiente | `V` |
| Salvar / carregar | `F5` / `F9` (no menu de pausa) |
| Pausar | `Esc` |

## Objetivo

Erguer os módulos de energia, água e oxigênio, construir o **Farol Terraformador** e subir o
indicador `Terraform` no HUD até o planeta ficar habitável. São 10 objetivos principais mais 3
de legado depois da vitória.

## Notas técnicas

- **Arte, áudio e malhas são procedurais** — texturas geradas em `src/textures.cpp`, som
  sintetizado em `src/audio.cpp`, nenhum arquivo de imagem ou de áudio no repositório. A única
  exceção é a fonte, hoje carregada de `C:\Windows\Fonts\consola.ttf` com fallback para a fonte
  padrão do raylib.
- **raylib 5.5 sobre rlgl.** O `src/win32_platform.cpp` mantém o nome por herança, mas o Win32
  bruto (WinMain, WindowProc, WGL) foi removido na migração.
- **Dados do jogador ficam em `%APPDATA%\TerraForm\`** (a pasta ainda usa o nome antigo; renomear
  exige migrar os saves de quem ja jogou, e isso entra na rodada de empacotamento): saves em `saves\`, configurações e
  `log.txt`. Os JSONs de tuning são lidos do diretório do executável, então o jogo funciona
  lançado de qualquer lugar.
- O mundo tem 3072×1536 tiles e um save ocupa ~22 MiB.
