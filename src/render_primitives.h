#pragma once

#include "textures.h"    // Tile, UvRect, atlas_uv - used by the *_tex primitive signatures
#include "math_core.h"   // Vec3

#include <cstdint>

// ============= Render Primitives (2D quads/bars/circles + 3D cubes/walls/sphere) =============
// Extracted verbatim from main.cpp (original lines ~697-1033, plus the wall-texture cluster
// at ~2065-2187 that sat right after the sky functions): the basic immediate-mode drawing
// helpers used by HUD, menus, minimap and the 3D world renderer. render_quad() had already
// lost its "static" in an earlier stage (minimap.cpp needs it); the rest lose it now for the
// same reason - main.cpp's render_world()/update_game()/HUD code (out of scope for this
// stage) all call these from another translation unit now.
//
// render_player.cpp (a sibling module extracted in the same stage) includes this header
// too: render_player_topdown() draws itself out of render_circle()/render_ellipse()/
// render_quad().
void render_quad(float x, float y, float w, float h, float r, float g, float b, float a = 1.0f);
void render_quad_tex(float x, float y, float w, float h, Tile tile, float tint_r, float tint_g, float tint_b, float a = 1.0f);
void render_bar(float x, float y, float w, float h, float pct, float r, float g, float b);
void render_circle(float cx, float cy, float radius, float r, float g, float b, float a, int segments = 16);
void render_ellipse(float cx, float cy, float rx, float ry, float r, float g, float b, float a, int segments = 16);
void render_rounded_rect(float x, float y, float w, float h, float radius, float r, float g, float b, float a);

void render_cube_outline_3d(float x, float y, float z, float size, float line_width = 1.5f);
void render_cube_3d(float x, float y, float z, float size, float r, float g, float b, float a = 1.0f, bool outline = false);
// Segmento de linha 3D simples (RL_LINES) - substituido pelo render_beam_3d abaixo como
// origem do traco do tiro da pistola de laser (linha de 1px nao tinha espessura/brilho
// nenhum - feedback do jogador). Mantido pra quem mais usar (nenhum call site hoje).
void render_line_3d(Vec3 a, Vec3 b, float r, float g, float b_col, float alpha = 1.0f);
// Faixa (quad) esticada de `a` ate `b`, largura `width` - usada pro feixe da pistola de
// laser (creatures.cpp), 2 chamadas por tiro (nucleo fino + brilho largo, RL_BLEND_ADDITIVE).
// "Vertical" (perpendicular = normalize(cross(beam_dir, up)), fallback {1,0,0} se o feixe
// for quase vertical) - NAO billboard-pra-camera: com a camera atras do jogador olhando
// quase na mesma direcao do tiro (o caso mais comum), cross(beam_dir, to_camera) encolhe
// pra perto de zero na maior parte do tempo, piscando. Uma faixa vertical fixa e' o padrao
// certo pra tracos/lasers.
void render_beam_3d(Vec3 a, Vec3 b, float width, float r, float g, float b_col, float alpha = 1.0f);
// Disco brilhante billboard-pra-camera (aditivo, alpha cai pra 0 na borda) - usado pro
// flash de disparo/impacto da pistola de laser (creatures.cpp, main.cpp). Duplica de
// proposito a tecnica de render_billboard_disc (sky.cpp, static/nao exposto) em vez de
// acoplar creatures.cpp/main.cpp aos internals do ceu - mesmo raciocinio de nao reusar
// render_line_3d/render_plane_3d entre arquivos sem promove-los primeiro.
void render_glow_disc_3d(Vec3 center, float radius, float r, float g, float b_col, float alpha, int segments = 20);
// Plano horizontal simples (chao/agua/decais) - lido/escrito por main.cpp desde sempre;
// perdeu o "static" que tinha la (creatures.cpp precisa dele agora pra marca de queimado da
// pistola de laser - render_cube_3d le como "bloco flutuando", nao decal de chao).
void render_plane_3d(float x, float y, float z, float size, float r, float g, float b, float a = 1.0f);
// Esfera solida pequena e barata (capacete/juntas do jogador - "personagem muito quadrado",
// pedido do jogador), em faixas de latitude/longitude com normal por vertice.
// scale_y/scale_z (padrao 1.0 = esfera perfeita, mesmo comportamento de antes) deixam
// esticar em elipsoide - usado pro torso do jogador ("corpo muito quadrado", pedido do
// jogador: um torso e' mais alto/fundo que largo, nao uma bola perfeita).
void render_sphere_3d(float x, float y, float z, float radius, float r, float g, float b, float a = 1.0f,
                       int lat_seg = 6, int lon_seg = 10, float scale_y = 1.0f, float scale_z = 1.0f);

// Escotilha/vigia de vidro (estilo submarino) numa parede CILINDRICA: disco de vidro + aro metalico
// grosso com degrau + parafusos no aro + 2 barras cruzadas (mullion). O disco fica no plano TANGENTE
// ao cilindro no angulo `wall_angle_rad` (normal radial pra fora) - NAO e' billboard-pra-camera, de
// proposito: mesmo raciocinio de render_beam_3d, uma janela e' parte da estrutura e tem que girar
// junto com ela, senao ela "desliza" pela parede conforme a camera orbita.
//   center       - centro do vidro no mundo (o chamador ja empurra pra fora do raio da parede)
//   glass_radius - raio do vidro; frame_width - espessura do aro em volta dele
//   bolts        - quantos parafusos ao redor do aro (0 = nenhum)
//   glow         - 0..1, "interior aceso visto de fora": o vidro passa a emitir, na cor quente da luz.
void render_porthole_3d(Vec3 center, float wall_angle_rad, float glass_radius, float frame_width,
                        float gr, float gg, float gb, float galpha,
                        float fr, float fg, float fb,
                        int segments = 16, int bolts = 10, float glow = 0.0f);

// ============= Escotilha de eclusa (a MESMA nos dois lados da porta) =============
// Monta o portao redondo completo: chapa externa clara com aro metalico e parafusos, e por cima um
// disco interno ESCURO com aro proprio e as barras cruzadas. O contraste claro-fora / escuro-dentro e'
// o que faz o conjunto ler como porta; sem ele o disco desaparece numa parede clara.
//
// Existe como funcao unica porque o jogador reportou "a porta de saida nao parece com a porta de
// entrada": o exterior (base_exterior.cpp) e o interior (base_interior.cpp) tinham cada um a sua
// receita, e a de dentro estava com as cores invertidas (folha clara sobre parede clara) - a porta
// simplesmente nao aparecia. Com uma funcao so', elas nao podem divergir de novo.
//   center     - centro do portao, no plano da parede (o chamador ja poe na altura certa)
//   wall_angle - normal da parede (0 = +X, pi/2 = +Z), mesma convencao de render_porthole_3d
//   radius     - raio da chapa externa; todo o resto e' proporcional a ele
//   glow       - brilho do disco interno (usado pra "acender" a porta de noite)
void render_airlock_hatch_3d(Vec3 center, float wall_angle_rad, float radius, float glow);

// Caixa com as 3 dimensoes INDEPENDENTES e girada em torno de Y. render_cube_3d so' faz cubos (um
// unico `size`), e quase nada de equipamento e' cubico: a mochila a jato, por exemplo, tinha o
// comentario "corpo achatado, nao um cubo" mas era literalmente um cubo de 0.30, porque nao havia
// outra opcao. Pior: cubos posicionados com sin/cos do jogador continuam ALINHADOS AOS EIXOS, entao
// uma peca larga ficava torta quando o personagem olhava na diagonal.
//   center  - centro geometrico da caixa
//   sx      - largura (eixo "direita" do objeto)   sy - altura   sz - profundidade (eixo "frente")
//   yaw_rad - rotacao: a frente do objeto fica em (sin yaw, cos yaw), a MESMA convencao de
//             Player::rotation e do resto do corpo do personagem
// Caixa CHANFRADA: mesma assinatura e mesma silhueta de render_box_oriented_3d, mas com as quinas cortadas. E' uma troca direta no ponto de chamada.
//
// Por que isto existe: o personagem, a arma e os modelos dos modulos sao feitos de dezenas de
// caixas de quina viva, e e' a quina viva que faz tudo ler como LEGO. Chanfrada, a mesma peca
// ganha um realce fino na aresta e le como equipamento moldado, sem mexer em uma linha da
// animacao - o chamador continua passando centro, dimensoes e yaw.
//
// Custo: 26 faces contra 6. Todas emitidas como RL_QUADS (as 8 triangulares vao como quad de
// vertice repetido) - de proposito, para NAO trocar o modo de desenho do lote: uma troca de
// modo abre entrada de draw nova e reseta a textura (rlgl.h:1477). Backface culling esta
// desligado no renderizador (main.cpp), entao o sentido da volta dos vertices nao importa.
//
// O chanfro e' proporcional a MENOR dimensao da caixa e limitado por um teto absoluto: numa
// placa fina, um chanfro proporcional as outras duas dimensoes comeria a espessura inteira.
void render_chamfered_box_3d(Vec3 center, float sx, float sy, float sz, float yaw_rad,
                             float r, float g, float b, float a = 1.0f);

void render_box_oriented_3d(Vec3 center, float sx, float sy, float sz, float yaw_rad,
                            float r, float g, float b, float a = 1.0f);
// HORIZONTE DE TERRENO deste frame, em tiles: o mesmo view_radius que o laco de terreno usa para
// cortar tiles. Preenchido por render_world() logo depois de calcular view_radius, e lido por quem
// desenha estrutura FIXA fora do laco (base_exterior.cpp, base_interior.cpp).
//
// Por que existe: esses modelos cortavam por uma distancia FIXA (190/150 tiles), mas view_radius e'
// DINAMICO (110 a 380, conforme zoom da camera, altitude e g_render_quality). Com a camera rente ao
// chao ele fica em 110 - ou seja, o terreno para em 110 e a base continuava sendo desenhada a 160.
// Sem terreno na frente para ocluir, e totalmente enevoada, ela virava manchas claras contra o CEU
// acima da crista do vulcao ("estou vendo a base do outro lado do vulcao"). Estrutura nao pode ser
// desenhada mais longe do que o mundo que a esconde.
extern float g_frame_terrain_horizon;

// Parede vertical texturizada (para diferenca de altura entre tiles vizinhos). Antes eram 4
// funcoes quase identicas (render_wall_3d_tex_xpos/xneg/zpos/zneg), uma por face/eixo
// extrudado - colapsadas aqui numa unica funcao parametrizada por face (Fase 1b do plano de
// refatoracao: unica mudanca de call-site deste estagio). A ordem de vertices/winding de cada
// caso do switch (em render_primitives.cpp) e uma copia exata da funcao original
// correspondente - so a selecao de eixo/sinal virou um parametro.
enum class WallFace { XPos, XNeg, ZPos, ZNeg };
// flat=true amostra um UNICO ponto da textura (o centro do tile) nos 4 vertices em vez de
// esticar o retangulo inteiro - usado pra paredes bem baixas (diferenca de altura pequena
// entre tiles vizinhos, comum em relevo com ridge forte tipo montanha/neve): esticar a
// textura inteira numa faixa fina de poucos pixels de altura na tela causa aliasing/shimmer
// visivel (minificacao sem mipmap) que lia como "chao piscando" - amostrar um ponto so' e'
// uma cor solida de verdade, sem gradiente nenhum pra "tremer" com o movimento da camera.
void render_wall_3d_tex(WallFace face, float x, float z, float y0, float y1, Tile tile,
                         float tint_r, float tint_g, float tint_b, float a, float shade,
                         bool flat = false, float glow = 0.0f);

// Caixa orientada com YAW **e PITCH**. render_box_oriented_3d so' gira no eixo Y, o que basta pra
// tronco/braco/cano, mas nao pra nada INCLINADO - e um painel solar sem inclinacao nao le como
// painel solar (era o defeito: todo modulo era um cubo texturizado, e o painel virava "caixa azul
// listrada"). Usado pelos modelos de modulo (module_models.cpp): mesa do painel solar, aletas de
// radiador, telhado da oficina, prato de antena.
//
// pitch_rad > 0 levanta a borda da FRENTE (a face +Z local). Mesma base local de
// render_box_oriented_3d, entao as duas casam lado a lado.
void render_box_tilted_3d(Vec3 center, float sx, float sy, float sz, float yaw_rad, float pitch_rad,
                          float r, float g, float b, float a = 1.0f);

// Quais faces de render_cube_3d_tex desenhar: numa pilha construida so' a casca aparece.
enum : uint8_t {
    kFaceTop    = 1 << 0,
    kFaceBottom = 1 << 1,
    kFaceZPos   = 1 << 2,
    kFaceZNeg   = 1 << 3,
    kFaceXNeg   = 1 << 4,
    kFaceXPos   = 1 << 5,
    kFaceAll    = 0x3F,
};

// Cubo e plano com tiles do atlas: pedem rlSetTexture(g_tex_atlas) antes. `glow` > 0 faz o plano
// emitir a propria cor (nivel de gfx::emissive_u).
void render_cube_3d_tex(float x, float y, float z, float size, Tile top, Tile side, Tile bottom,
                        float tint_r, float tint_g, float tint_b, float a = 1.0f, uint8_t faces = kFaceAll);
void render_plane_3d_tex(float x, float y, float z, float size, Tile tile,
                         float tint_r, float tint_g, float tint_b, float a = 1.0f, float glow = 0.0f);

// Coluna de luz com halo no chao (farol da base, marcador do mapa). Dentro de begin_glow/end_glow.
void render_light_column_3d(Vec3 base, float height, float half_width, float halo_radius,
                            float r, float g, float b, float a);
