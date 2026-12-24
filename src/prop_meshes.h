#pragma once

#include "gfx/gfx.h"

#include "blocks.h"   // Block

// ============= PROPS DE MALHA (PEDRAS E MINERIO) =============
//
// Primeiro consumidor do canal tools/gen_props.py -> src/generated_props.h: malhas
// construidas fora do jogo (numpy + trimesh) e assadas em arrays C++, para o executavel
// continuar autocontido - nao ha carregador de modelo no projeto e nenhum arquivo de malha
// no repositorio.
//
// Sao DECORACAO PURA: nao existem na camada de blocos, nao colidem, nao sao mineraveis e
// nao vao para o save. A posicao de cada pedra sai de um hash da coordenada do tile, entao
// e' estavel entre frames e entre sessoes sem custar um byte de mundo. Essa foi a escolha
// deliberada em vez de um Block novo: um bloco de pedregulho exigiria bump de kBlockTypeCount,
// regra de mineracao, cor de minimapa e Novo Jogo, para um ganho que e' visual.

// Sobe as malhas para a GPU. Idempotente. Exige o atlas ja inicializado
// (init_texture_atlas()), porque as UV geradas sao em espaco de tile e sao remapeadas aqui
// para o retangulo do atlas.
void prop_meshes_init();

// Pedras em volta do jogador.
void prop_meshes_draw(gfx::Pass pass);

void prop_meshes_shutdown();


// ============= MINERIO COMO MASSA ROCHOSA =============
//
// Substitui o cubo texturizado de minerio (main.cpp, bloco de objeto) por uma malha craggy
// de 20 triangulos que preenche o tile. Ao contrario das pedras acima, isto NAO e' decoracao:
// o bloco continua existindo na camada de objeto e a mineracao/colisao nao mudam nada - so'
// o desenho. Por isso a malha respeita medidas duras (pegada 1.02, topo perto de 1.0); ver
// as notas em tools/gen_props.py.
//
// POR QUE FILA, E NAO DESENHO DIRETO: o laco de terreno emite tudo em RL_QUADS. Cada
// rlBegin(RL_TRIANGLES) intercalado abriria uma entrada de draw nova E gravaria a textura
// PADRAO nela (rlgl.h:1477) - ou seja, centenas de draw calls a mais por frame e o terreno
// seguinte perdendo o atlas. Acumulando e emitindo tudo de uma vez ha UMA troca de modo no
// frame inteiro.

// Verdade para os blocos que tem malha propria: os 5 minerios, Block::Stone e os blocos de
// destroco dos pontos de interesse (foguete, antena, tubo, vidro).
bool ore_mesh_supported(Block b);

// Enfileira uma instancia. `base_y` e' o topo do terreno do tile (o mesmo
// height_at(tx,tz) * kHeightScale que o cubo usava).
// `far_lod` escolhe a malha de 20 faces em vez da de 80. Quem decide e' o chamador, porque so'
// ele tem a distancia. Medido num campo de carvao denso: 333 instancias a 80 faces custavam
// 1,9 ms/frame A MAIS que o cubo original - a qualidade de perto e' o que importa, e a 18+
// tiles as duas versoes sao indistinguiveis.
void ore_mesh_queue(Block ore, int tx, int tz, float base_y,
                    float tr, float tg, float tb, float ta, bool far_lod);

// Emite tudo que foi enfileirado num unico rlBegin(RL_TRIANGLES) e esvazia a fila. Deixa o lote de
// volta em RL_QUADS com o atlas ligado, entao quem desenha depois nao precisa saber que isto existiu.
void ore_mesh_flush();
