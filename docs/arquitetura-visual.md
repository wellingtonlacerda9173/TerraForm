# Arquitetura da reforma visual

Documento de referência para quem for mexer no jogo durante a reforma. Define o destino, os
contratos entre módulos, as metas e as regras do dono. Em conflito com comentários antigos do
código sobre *como* desenhar, vale este documento; sobre *o que o dono pediu*, valem as regras da
seção 2.

## 1. Destino

Um jogo de exploração, sobrevivência e campanha em Marte com visual semirrealista. Sai o mundo de
blocos: entra relevo contínuo, luz e sombra por pixel, materiais, céu e clima físicos, personagens
com esqueleto e física de corpos rígidos. A terraformação tem de ser **vista**: o mesmo lugar começa
congelado e avermelhado e termina com água, nuvens, chuva e vegetação.

Fica: C++17, raylib 5.5, OpenGL 3.3, mundo de 3072x1536 colunas com altura em `int16`
(`kHeightScale` = 0,25 m), save compatível com os mundos existentes.

## 2. Regras do dono (não regredir)

- Câmera só gira com o botão do meio pressionado. Girar sozinha com o mouse solto foi testado e
  rejeitado. Exceção permitida: enquanto o jogador segura a mira. Outra forma só como opção
  desligada por padrão.
- A câmera pode ficar baixa e olhar para cima, mas nunca ver por baixo do chão.
- Minimapa embaixo à esquerda. Botões de ação redondos e sem rótulo. Sem tela inteira vermelha ao
  tomar dano. Barra de vida de inimigo só em combate. Volume em passos de 2%.
- Nada de vegetação antes da terraformação.
- Nenhum vulcão perto da base; meteoro nunca cai na base e cai dentro do campo de visão.
- Fumaça só no pico do vulcão e na ponta do rio de lava. Lava ilumina no escuro e endurece na água.
- Água sem manchas claras piscando na superfície. Reflexo tem de ser suave e contínuo.
- Água flui e enche buracos; dá para nadar e sair da água em qualquer margem.
- Voando alto, tem de se ver muito longe.
- Frio não mata. Meteorito rende ferro. Criatura não larga itens.
- A noite acompanha o sol visível no céu.
- Chão não pode piscar (z-fighting) nem ter frestas.
- Desempenho importa: já houve travamento por custo de desenho do terreno.

## 3. Metas

- Máquina de referência: Intel Iris Xe (i5-1145G7). Qualidade Média em 1920x1080, com escala de
  resolução interna: no mínimo 30 quadros/s em qualquer cena, alvo de 40.
- Orçamento por quadro (Média): sombras 3 ms, terreno 7, céu 1, cenário 3, personagens 2,
  efeitos 1, pós 4, CPU do jogo 5.
- Nenhuma cena do modo de verificação pode ficar abaixo da meta sem registro do motivo.

## 4. Unidades e coordenadas

- 1 unidade = 1 metro. Y para cima. A coluna (tx, tz) do mundo ocupa [tx-0,5; tx+0,5] em X e Z.
- Atenção: `Player::pos` e `Vec2` guardam (x, z) nos campos (x, y); a altura é `pos_y`.
- `uSunDir` aponta PARA o sol. Cores de luz em espaço linear; cores de textura e de vértice em sRGB,
  convertidas no shader.

## 5. Superfície do solo: uma fonte só

`src/terrain_surface.h` é a única verdade sobre onde está o chão, para desenho, física, câmera,
criaturas, mira, itens e efeitos. Ninguém mais lê `height_at * kHeightScale` para posicionar algo no
solo.

```cpp
float terrain_surface_y(const World&, float x, float z);        // solo sólido (inclui leito sob a água)
Vec3  terrain_surface_normal(const World&, float x, float z);
bool  terrain_water_level(const World&, float x, float z, float& out_y); // superfície da água, se houver
float terrain_grid_y(const World&, int hx, int hz);             // vértice da meia-grade (x = hx * 0,5)
bool  terrain_tile_is_rigid(const World&, int tx, int tz);      // coluna que precisa ser plana e exata
```

- Meia-grade: vértices a cada 0,5 m (centros, arestas e cantos das colunas). O triângulo usado pelo
  desenho é o mesmo usado pela física: o pé toca onde o olho vê.
- Centro da coluna: altura do mapa com filtro que preserva bordas (média ponderada dos vizinhos em
  que o peso cai com a diferença de altura). Tira os degraus de 0,25 m das encostas suaves sem apagar
  buraco escavado nem penhasco.
- Arestas e cantos: média das colunas vizinhas. Se alguma for rígida (estrutura da base, módulo,
  bloco empilhado, piso), vale a altura exata dela. Coluna rígida é plana de borda a borda.
- Água: o mapa guarda a altura da **superfície**. O leito é derivado: desce com a distância até a
  margem, formando praia natural.
- Função pura do mundo. Nada de estado que só exista após gerar mundo novo: já causou defeito sério ao
  carregar jogo salvo.

## 6. Desenho (`src/gfx/`)

Ordem do quadro: sombras -> cena em HDR (opacos, céu, transparentes, efeitos) -> pós -> interface.

- Cada módulo desenhável expõe `void <nome>_draw(gfx::Pass pass)` com `Pass::Shadow`, `Pass::Opaque`,
  `Pass::Transparent`. Na sombra, só geometria que projeta sombra, sem efeitos.
- Shaders em `assets/shaders/`, com `#include`. `frame.glsl` traz as variáveis do quadro e
  `lighting.glsl` a função única de iluminação:

```glsl
struct Surface { vec3 albedo; float roughness; float metallic; vec3 normal; float ao; vec3 emissive; };
vec3 shade(Surface s, vec3 world_pos);   // sol + sombra + ambiente + luzes pontuais + névoa
```

- Todo material passa por `shade()`. Nenhum módulo aplica névoa, hora do dia ou sombra na CPU.
- Geometria em modo imediato (rlBegin/rlVertex) continua válida para peças pequenas e efeitos, com o
  shader de lote iluminado. Normal ausente é reconstruída por derivadas. Sombreamento por face
  embutido na cor (`side_shade`, `dark_shade`) deixa de existir.
- Terreno: malha estática por bloco de 32x32 colunas, níveis de detalhe com saia, reconstruída só
  quando o solo muda. Pesos de material por vértice, projeção triplanar em encosta, materiais de
  `assets/textures/terrain/`.
- Se um shader não compilar: registrar no log e cair num caminho simples, nunca tela preta.

## 7. Personagens

GLB com esqueleto gerado por `tools/characters/`. Convenção por vértice em
`tools/characters/README.md`. Animação procedural em C++ (ciclo de marcha por distância percorrida,
cinemática inversa para os pés no relevo), GPU skinning.

## 8. Física

O controlador do jogador continua próprio. Corpos rígidos (pedras, caixas, destroços, corpos de
inimigos, rover) usam Jolt Physics, com o relevo vindo de `terrain_surface`.

## 9. Como validar

Modo de verificação do executável (`--verify`, ver README) gera capturas determinísticas e tempos por
cena; `ctest` roda os testes. Toda mudança visual é avaliada **olhando** a captura. Nunca rodar com a
pasta de dados real do jogador: usar `--data-dir`.
