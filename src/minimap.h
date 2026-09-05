#pragma once

// ============= Minimap / World Map / Waypoints =============
// Extracted verbatim from main.cpp (original lines ~846-1399): fog-of-war tracking,
// waypoint management, and the two minimap renderers (corner HUD minimap + fullscreen
// world map). All six functions lost "static": main.cpp's update_game()/render_world()
// (out of scope for this stage) still call all of them - same pattern as g_world/g_camera
// in earlier extraction stages. get_minimap_color() is NOT declared here on purpose - it
// is only ever used internally by render_minimap()/render_world_map() (both moved here
// too), so it stays file-local (static) to minimap.cpp.
// Tick por frame do mapa: cooldown do scanner, latch da missao de exploracao e remocao automatica
// do marcador ao chegar nele. Chamava-se update_fog_of_war ate a nevoa ser removida - o nome virou
// mentira e o resto do trabalho ficou, entao o nome mudou junto.
void update_map_tick(float dt);
void add_waypoint(int x, int y, const char* label = nullptr);
void remove_nearest_waypoint(int x, int y);
void clear_all_waypoints();
void render_minimap(int win_w, int win_h);
void render_world_map(int win_w, int win_h);

// Scanner (tecla T, main.cpp) - varre uma area ao redor do jogador por POI/minerio raro
// e cria um waypoint apontando pro achado mais proximo. Ver comentario completo em
// minimap.cpp. Retorna false se ja estava em cooldown (nao consome de novo) ou se a
// varredura nao achou nada (consome o cooldown normalmente) - o toast/alert ja avisa o
// jogador em qualquer caso.
bool scan_for_points_of_interest();

// ============= Descoberta de destroco (missao de exploracao) =============
// True depois que o jogador chegou perto de um sitio de destroco (POI) real - fora do disco da base,
// fora da pegada do exterior e fora do distrito de interiores (as mesmas 3 exclusoes que
// scan_for_points_of_interest usa). Latch: nunca volta a false, entao a missao nao desfaz.
// Detectado dentro de update_map_tick (unico ponto que ja roda 1x/frame com todo o estado
// necessario a mao); a varredura para de custar assim que o latch liga.
bool poi_ever_found();
void poi_discovery_load(bool found);   // save/load (bloco v11)
void reset_poi_discovery();            // novo jogo

// ============= Geometria do minimapa (fonte unica) =============
// Borda DIREITA do minimapa em pixels. Existe pelo mesmo motivo de hud_right_panel_right_x/
// bottom_y (ui_hud.h): o minimapa passou pro canto inferior esquerdo e o texto de "Alvo:"/debug
// ficava por cima dele. Quem precisa desviar do mapa pergunta aqui, em vez de recalcular o
// tamanho (que e' clampado por largura/altura da janela) e divergir na primeira mudanca.
float minimap_right_edge_x(int win_w, int win_h);

// ============= Debug de distribuicao geologica (SO' desenvolvimento) =============
// Sobrepoe o mapa completo (M) com uma leitura da distribuicao, pra facilitar o balanceamento das
// regras de resource_geology.cpp sem precisar recompilar e medir por instrumentacao.
//   0 = desligado (o mapa normal)
//   1 = RECURSOS: cada minerio em cor forte sobre terreno acinzentado - mostra os depositos
//   2 = ALTITUDE: rampa de cor pelo heightmap - mostra as faixas que as regras usam
//
// Ciclado pela tecla F4. Nao aparece de forma nenhuma no jogo normal: sem apertar F4 o modo e' 0
// e nem um pixel muda. Le apenas dados JA armazenados (tiles e heightmap), entao nao recalcula
// nenhum ruido - um overlay de temperatura/umidade exigiria refazer fbm em 4.7M tiles por frame.
extern int g_geo_debug_mode;
constexpr int kGeoDebugModeCount = 3;

// Converte uma posicao de TELA (pixels) para o TILE do mundo sob ela, no mapa-mundi aberto.
// Devolve false se o ponto cai fora da area do mapa ou fora do mundo.
//
// Existe porque main.cpp re-derivava toda a geometria do mapa a mao para tratar o clique, uma
// segunda copia do calculo de render_world_map - e as duas ja tinham divergido em dois pontos:
// a copia do clique omitia o fallback "se o pan esta em ~0, centraliza no jogador" e nao usava a
// convencao de centro de tile (+0.5) que o desenho usa. Resultado: o marcador caia num tile
// diferente do que estava sob o cursor. Uma funcao so', no arquivo que e' dono da geometria.
bool world_map_screen_to_tile(float screen_x, float screen_y, int& out_tile_x, int& out_tile_y);
