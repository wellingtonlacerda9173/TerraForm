#include "raylib_platform.h"
#include "minimap.h"

#include "math_core.h"           // kPi, compute_daylight, Vec2
#include "blocks.h"              // Block, is_module, is_base_structure
#include "config_types.h"        // MapConfig, MiniMapRuntime, MapWaypoint
#include "world.h"                // World, g_world
#include "player_physics.h"      // Player, g_player
#include "modules_building.h"   // Module, g_modules, base_annex_contains, kDomeWallRadius
#include "camera.h"            // g_camera.yaw (direcao do icone do jogador no mapa)
#include "interiors.h"        // interior_at (o distrito nao revela mapa nem gera POI)
#include "game_state.h"          // set_toast
#include "font.h"                // draw_text
#include "creatures.h"            // g_creatures / enemy_archetype (pontos de ameaca no mapa)
#include "render_primitives.h"   // render_quad, render_circle (render_primitives extraction stage)
#include "ui_hud.h"              // hud_right_panel_right_x/bottom_y (ancora o minimapa sem duplicar geometria)
#include "session_state.h"

#include <algorithm>
#include <string>
#include <cmath>
#include <cstdio>
#include <cstdlib>

// Globais de estado de jogo ainda definidas em main.cpp (dono continua sendo main.cpp -
// nao fazem parte desta etapa de extracao). g_base_x/g_base_y/g_day_time ja eram
// nao-static em main.cpp (expostas em fases anteriores); so precisamos da declaracao aqui
// tambem, mesmo padrao de g_physics_cfg em camera.cpp / g_terrain_cfg em world.cpp.
extern int g_base_x;
extern int g_base_y;
extern float g_day_time;

// g_map_cfg lost its "static" in main.cpp specifically because the minimap/waypoint
// functions below (moved to this other translation unit) need to read it - same pattern as
// g_shooting_stars losing "static" for save_load.cpp's load_game().
extern MapConfig g_map_cfg;

// g_minimap was already non-static in main.cpp (player_physics.cpp's spawn_player_new_game()
// already reads/writes it via its own extern declaration); this file needs its own extern
// too, same pattern.
extern MiniMapRuntime g_minimap;

// add_alert() fica definida em main.cpp (sistema de alertas, fora do escopo desta etapa) -
// scan_for_points_of_interest() abaixo precisa dela, mesmo padrao de forward declaration ja
// usado em modules_building.cpp.
void add_alert(const std::string& msg, float r, float g, float b, float duration = 3.0f, float cooldown = 5.0f);

// kDayLength agora vem de game_state.h (era uma copia local aqui).

// Cooldown do scanner (tecla T, ver scan_for_points_of_interest() abaixo) - declarado aqui
// (antes de update_map_tick) porque o decremento roda la, reaproveitando o unico ponto
// de update incondicional 1x/frame que ja existia, em vez de criar outro.
static float g_scan_cooldown = 0.0f;

int g_geo_debug_mode = 0;   // ver comentario em minimap.h - so' desenvolvimento (F4)

// Atualizar fog of war baseado na posicao do jogador. Recebe dt agora (nao recebia antes)
// so pra decrementar o cooldown do scanner (g_scan_cooldown, abaixo) - reaproveita a unica
// chamada incondicional 1x/frame ja existente em vez de criar outro ponto de update.

// ============= DESCOBERTA DE DESTROCO (missao de exploracao) =============
// Latch persistente: true depois que o jogador chegou perto de um sitio de destroco (POI) de verdade.
//
// Por que aqui e nao em objectives.cpp: os POIs NAO existem como lista depois de World::gen() - o
// vetor poi_centers e local do bloco de geracao e morre com ele, e nao ha flag de "visitado" em
// lugar nenhum. Sobram apenas os TILES. Este arquivo ja roda 1x por frame (update_map_tick) e ja
// tem g_world, g_player, is_base_structure, base_annex_contains e interior_at - exatamente o
// predicado triplo que scan_for_points_of_interest() usa pra distinguir POI da propria base. Colocar
// a deteccao em objectives.cpp exigiria replicar todos esses externs.
static bool g_poi_found = false;
SESSION_STATE(g_scan_cooldown);
SESSION_STATE(g_geo_debug_mode);
SESSION_STATE(g_poi_found);

bool poi_ever_found() { return g_poi_found; }
void poi_discovery_load(bool found) { g_poi_found = found; }
// Zera tambem o cooldown do scanner: sem isso, apertar T pouco antes de trocar de mundo deixava o
// scanner "recarregando" no mundo novo, sem nenhuma razao visivel pro jogador.
void reset_poi_discovery() { g_poi_found = false; g_scan_cooldown = 0.0f; }

namespace {

// Varredura local barata (11x11) em volta do jogador. Roda so' enquanto o latch esta desligado, ou
// seja: para de custar qualquer coisa assim que a missao de exploracao e' cumprida.
void poi_discovery_tick() {
    if (g_poi_found || !g_world) return;

    constexpr int kNearRadius = 5;
    const float base_excl = 2.0f * kDomeWallRadius;   // mesmo raio de exclusao do scanner
    const float base_excl2 = base_excl * base_excl;

    int px = (int)g_player.pos.x;
    int py = (int)g_player.pos.y;
    for (int dy = -kNearRadius; dy <= kNearRadius; ++dy) {
        for (int dx = -kNearRadius; dx <= kNearRadius; ++dx) {
            int x = px + dx, y = py + dy;
            if (!g_world->in_bounds(x, y)) continue;
            Block b = g_world->get(x, y);
            if (!is_base_structure(b)) continue;
            // As 3 exclusoes do scanner: o disco da base, a pegada do exterior (kExterior) e o
            // distrito de interiores. Sem elas, o jogador cumpriria a missao parado na propria base -
            // o piso e a casca da instalacao tambem sao is_base_structure.
            float bx = (float)(x - g_base_x), by = (float)(y - g_base_y);
            if (bx * bx + by * by <= base_excl2) continue;
            if (base_annex_contains(bx, by)) continue;
            if (interior_at((float)x, (float)y) >= 0) continue;
            g_poi_found = true;
            add_alert("Destroco encontrado - registrado no diario da colonia.", 0.55f, 0.85f, 1.0f);
            return;
        }
    }
}

} // namespace

void update_map_tick(float dt) {
    if (!g_world) return;

    if (g_scan_cooldown > 0.0f) g_scan_cooldown = std::max(0.0f, g_scan_cooldown - dt);

    // Deteccao de destroco (missao de exploracao) - antes do early-return de interior abaixo por
    // clareza: ela tem a propria exclusao do distrito, nao depende dessa.
    poi_discovery_tick();

    // (Aqui havia um early-return quando o jogador estava numa sala do distrito de interiores, para
    // nao revelar aquele canto do mapa. Sem nevoa nao ha nada para revelar, e retornar antes
    // impediria o resto da funcao de rodar - hoje nao ha resto, mas amarrar um return a uma razao
    // que deixou de existir e' como se perde tempo depois.)

    // NEVOA REMOVIDA. Aqui ficava um laco que revelava um disco de raio 15 em volta do jogador,
    // marcando g_minimap.explored, e os dois renderizadores de mapa pintavam de escuro tudo que
    // nao estivesse marcado.
    //
    // Por que saiu: a revelacao inicial e' um disco de raio 20 na base, ou seja 0,027% do mundo, e
    // um disco de raio 15 andando revela ~707 tiles. Cobrir 3072x1536 exigiria ~157 mil tiles de
    // caminhada. Na pratica o mapa era uma tela preta, e o jogador nao tinha como escolher para
    // onde ir - que e' justamente para o que serve um mapa neste jogo.
    //
    // O vetor g_minimap.explored deixa de ser lido por qualquer coisa (grep confirma: so' os dois
    // gates de desenho o liam). Ele continua sendo gravado no save por ora, porque parar de gravar
    // exige bump de formato e o leitor precisa continuar LENDO o bloco em saves antigos - o formato
    // e' sequencial, e apenas pular a leitura tiraria o stream de sincronia. Isso entra junto do
    // v13 dos slots, e ali o save encolhe 4,5 MiB (20%).
    //
    // ATENCAO: esta funcao NAO e' so' nevoa. Ela tambem decrementa o cooldown do scanner (acima) e
    // roda poi_discovery_tick(), que e' o latch da missao de exploracao. Continua sendo chamada uma
    // vez por frame; apagar a funcao quebraria a tecla T e uma missao.

    // CHEGOU NO MARCADOR: remove sozinho.
    // Pedido do jogador ("quando chegar no local marcado pode remover o ponto"). Fica aqui e nao no
    // HUD porque o HUD e' desenho, nao dono de estado - e este tick ja roda 1x por frame com tudo o
    // que a checagem precisa. 3 tiles: perto o bastante para ser inequivoco, e o facho de luz no
    // mundo ja desvanece nos ultimos 3, entao os dois somem juntos em vez de piscar um contra o outro.
    for (int i = (int)g_minimap.waypoints.size() - 1; i >= 0; --i) {
        const MapWaypoint& wp = g_minimap.waypoints[i];
        if (!wp.visible) continue;
        float adx = (float)wp.x - g_player.pos.x;
        float ady = (float)wp.y - g_player.pos.y;
        if (adx * adx + ady * ady > 9.0f) continue;
        std::string nome = wp.label.empty() ? std::string("Marcador") : wp.label;
        g_minimap.waypoints.erase(g_minimap.waypoints.begin() + i);
        set_toast(nome + " alcancado - marcador removido", 2.5f);
    }
}
// Scanner (tecla T, main.cpp) - segue exatamente o precedente de upgrade/reparo/refino
// (tecla + checagem, sem item de inventario novo). Varredura circular avulsa (nao por
// frame, custo desprezivel) ao redor do jogador procurando, em ordem de prioridade: (1)
// qualquer tile is_base_structure() fora de um raio de exclusao da propria base (senao o
// scanner "acha" a propria pista/anel de slots/wreck do foguete) = um POI; (2) na falta de
// POI, o Metal mais proximo (minerio mais raro do jogo - 2 limiares de ruido em AND,
// world.cpp); (3) na falta de Metal, Copper (2o mais raro). Crystal fica de fora de
// proposito - e gerado como campo continuo de bioma, ja facil de achar sozinho, nao um
// veio esparso que precise de ajuda pra localizar. O que for encontrado vira um waypoint
// (add_waypoint ja desenha no minimapa/mapa cheio de graca, zero renderizacao nova).
bool scan_for_points_of_interest() {
    if (!g_world) return false;
    if (g_scan_cooldown > 0.0f) {
        set_toast("Scanner recarregando...", 1.5f);
        return false;
    }

    static constexpr int kScanRadius = 70;
    // 2x kDomeWallRadius (~31) cobre a pista (raio 20), o anel de slots (raio 14) e o
    // wreck do foguete (~25.5 do centro, modules_building.cpp) com folga.
    static constexpr float kScanBaseExclusionRadius = 2.0f * kDomeWallRadius;
    static constexpr float kScanCooldownSeconds = 35.0f;

    g_scan_cooldown = kScanCooldownSeconds;

    int px = (int)g_player.pos.x;
    int py = (int)g_player.pos.y;
    float base_excl2 = kScanBaseExclusionRadius * kScanBaseExclusionRadius;
    float radius2 = (float)(kScanRadius * kScanRadius);

    bool found_poi = false;    int poi_x = 0, poi_y = 0;       float poi_d2 = 0.0f;
    bool found_metal = false;  int metal_x = 0, metal_y = 0;   float metal_d2 = 0.0f;
    bool found_copper = false; int copper_x = 0, copper_y = 0; float copper_d2 = 0.0f;

    for (int dy = -kScanRadius; dy <= kScanRadius; ++dy) {
        for (int dx = -kScanRadius; dx <= kScanRadius; ++dx) {
            float d2 = (float)(dx * dx + dy * dy);
            if (d2 > radius2) continue;
            int x = px + dx, y = py + dy;
            if (!g_world->in_bounds(x, y)) continue;
            Block b = g_world->get(x, y);

            if (is_base_structure(b)) {
                float bx = (float)(x - g_base_x), by = (float)(y - g_base_y);
                // O anexo (corredor/estufa) se estende bem alem do disco de exclusao da base, e
                // suas paredes/piso sao is_base_structure - sem base_annex_contains() o scanner
                // "descobriria" a propria estufa do jogador como ponto de interesse. Um predicado
                // geometrico, nao um raio maior: aumentar o disco mataria o scanner (o raio de
                // varredura inteiro nao e' muito maior que isso).
                if (bx * bx + by * by > base_excl2 && !base_annex_contains(bx, by) &&
                    interior_at((float)x, (float)y) < 0 &&
                    (!found_poi || d2 < poi_d2)) {
                    found_poi = true; poi_x = x; poi_y = y; poi_d2 = d2;
                }
            } else if (b == Block::Metal) {
                if (!found_metal || d2 < metal_d2) { found_metal = true; metal_x = x; metal_y = y; metal_d2 = d2; }
            } else if (b == Block::Copper) {
                if (!found_copper || d2 < copper_d2) { found_copper = true; copper_x = x; copper_y = y; copper_d2 = d2; }
            }
        }
    }

    // Busca de VULCAO/LAVA num raio bem maior que o resto do scanner. Motivo medido: o
    // vulcao/lava mais proximo da base fica tipicamente a 150+ tiles, enquanto TODOS os
    // canais de descoberta do jogo sao menores que isso - o fog-of-war revela raio 15, o
    // scanner varria 70, o alcance de visao no chao e' ~110. Ou seja: nao existia nenhuma
    // forma de o jogador saber que ha um vulcao, e' por isso que ele reportou 3x que nao
    // achava nenhum. Passo de 2 tiles porque um rio de lava tem 3 tiles de largura (nunca
    // escapa da amostragem) - mantem a varredura barata mesmo com raio 4x maior.
    {
        static constexpr int kLavaScanRadius = 340;
        float lava_r2 = (float)(kLavaScanRadius * kLavaScanRadius);
        bool found_lava = false; int lava_x = 0, lava_y = 0; float lava_d2 = 0.0f;
        for (int dy = -kLavaScanRadius; dy <= kLavaScanRadius; dy += 2) {
            for (int dx = -kLavaScanRadius; dx <= kLavaScanRadius; dx += 2) {
                float d2 = (float)(dx * dx + dy * dy);
                if (d2 > lava_r2) continue;
                if (found_lava && d2 >= lava_d2) continue;
                int x = px + dx, y = py + dy;
                if (!g_world->in_bounds(x, y)) continue;
                // get_ground (nao get): lava vive na camada de solo; a camada de tiles pode
                // ter sido alterada por mineracao/terraformacao.
                if (g_world->get_ground(x, y) == Block::Lava) {
                    found_lava = true; lava_x = x; lava_y = y; lava_d2 = d2;
                }
            }
        }
        if (found_lava) {
            add_waypoint(lava_x, lava_y, "Atividade vulcanica");
            add_alert("Scanner: atividade vulcanica detectada!", 1.0f, 0.5f, 0.1f);
            return true;
        }
    }

    if (found_poi) {
        add_waypoint(poi_x, poi_y, "Sinal detectado");
        add_alert("Scanner: sinal de estrutura detectado!", 0.3f, 1.0f, 0.5f);
        return true;
    }
    if (found_metal) {
        add_waypoint(metal_x, metal_y, "Veio de metal");
        add_alert("Scanner: veio de metal detectado!", 0.3f, 1.0f, 0.5f);
        return true;
    }
    if (found_copper) {
        add_waypoint(copper_x, copper_y, "Veio de cobre");
        add_alert("Scanner: veio de cobre detectado!", 0.3f, 1.0f, 0.5f);
        return true;
    }
    set_toast("Nada de interessante por perto.", 2.0f);
    return false;
}

// Adicionar waypoint na posicao especificada
void add_waypoint(int x, int y, const char* label) {
    // Verificar limite de waypoints
    if ((int)g_minimap.waypoints.size() >= g_map_cfg.max_waypoints) {
        set_toast("Limite de waypoints atingido!", 2.0f);
        return;
    }

    // Verificar se ja existe waypoint proximo
    for (const auto& wp : g_minimap.waypoints) {
        float dx = (float)(wp.x - x);
        float dy = (float)(wp.y - y);
        if (std::sqrt(dx * dx + dy * dy) < g_map_cfg.waypoint_pick_radius) {
            set_toast("Waypoint ja existe nessa area", 1.5f);
            return;
        }
    }

    MapWaypoint wp;
    wp.x = x;
    wp.y = y;
    // Cor aleatoria para cada waypoint
    // Paleta fixa de alto contraste, em vez de uma cor QUENTE ALEATORIA.
    // A versao anterior sorteava r em [0.5,1.0] e g/b em [0.3,0.7] - ou seja, sempre um tom
    // marrom/laranja, exatamente a familia de cor do terreno marciano sobre o qual o marcador e'
    // desenhado. Com a nevoa removida e o mapa mostrando o mundo todo, o marcador simplesmente
    // sumia no fundo. Estas cinco cores foram escolhidas para brigar com marrom, areia e gelo, e
    // sao ciclicas para que marcadores vizinhos nunca saiam iguais.
    static const float kPalette[5][3] = {
        {1.00f, 0.85f, 0.15f},   // ambar
        {0.35f, 0.95f, 1.00f},   // ciano
        {1.00f, 0.35f, 0.85f},   // magenta
        {0.45f, 1.00f, 0.45f},   // verde-limao
        {1.00f, 0.55f, 0.20f},   // laranja forte
    };
    const float* col = kPalette[g_minimap.waypoints.size() % 5];
    wp.r = col[0];
    wp.g = col[1];
    wp.b = col[2];
    wp.label = label ? label : "";
    wp.visible = true;

    g_minimap.waypoints.push_back(wp);

    char msg[64];
    snprintf(msg, sizeof(msg), "Waypoint adicionado em (%d, %d)", x, y);
    set_toast(msg, 2.0f);
}

// Remover waypoint mais proximo da posicao
// Tolerancia de remocao em PIXELS DE TELA, convertida para tiles pelo zoom atual do mapa.
//
// Antes era `best_dist < waypoint_pick_radius * 3.0f`, ou seja 6,6 TILES fixos. Mas quem remove
// mira com o mouse, em pixels - e no zoom 1.0 o mapa desenha o mundo inteiro em ~1180 px, isto e'
// 0,37 px por tile. Os 6,6 tiles viravam 2,4 PIXELS de tolerancia: era preciso acertar o marcador
// com precisao de 2 px para conseguir apaga-lo. Por isso "nao estou conseguindo remover os
// marcadores". Com a conversao, a tolerancia e' sempre ~18 px na tela, em qualquer zoom.
static float waypoint_pick_tolerance_tiles() {
    if (!g_world) return g_map_cfg.waypoint_pick_radius * 3.0f;

    float win_w = (float)GetScreenWidth();
    float win_h = (float)GetScreenHeight();
    float map_w = win_w - 100.0f;
    float map_h = win_h - 150.0f;
    float zoom = g_minimap.world_zoom;
    if (map_w <= 0.0f || map_h <= 0.0f || zoom <= 0.0f) return g_map_cfg.waypoint_pick_radius * 3.0f;

    float tiles_visible_x = (float)g_world->w / zoom;
    float tiles_visible_y = (float)g_world->h / zoom;
    float map_aspect = map_w / map_h;
    float world_aspect = tiles_visible_x / tiles_visible_y;
    if (map_aspect > world_aspect) tiles_visible_x = tiles_visible_y * map_aspect;
    else                           tiles_visible_y = tiles_visible_x / map_aspect;

    float px_per_tile = map_w / tiles_visible_x;
    if (px_per_tile <= 1e-4f) return g_map_cfg.waypoint_pick_radius * 3.0f;

    static constexpr float kPickPixels = 18.0f;
    // Piso em 1 tile: no zoom maximo 18 px chegam a ser menos de 3 tiles, e exigir precisao
    // sub-tile seria trocar um extremo pelo outro.
    return std::max(1.0f, kPickPixels / px_per_tile);
}

void remove_nearest_waypoint(int x, int y) {
    if (g_minimap.waypoints.empty()) {
        set_toast("Nenhum marcador para remover", 1.5f);
        return;
    }

    float best_dist = 999999.0f;
    int best_idx = -1;

    for (int i = 0; i < (int)g_minimap.waypoints.size(); ++i) {
        float dx = (float)(g_minimap.waypoints[i].x - x);
        float dy = (float)(g_minimap.waypoints[i].y - y);
        float dist = std::sqrt(dx * dx + dy * dy);
        if (dist < best_dist) {
            best_dist = dist;
            best_idx = i;
        }
    }

    if (best_idx >= 0 && best_dist < waypoint_pick_tolerance_tiles()) {
        g_minimap.waypoints.erase(g_minimap.waypoints.begin() + best_idx);
        set_toast("Marcador removido", 1.5f);
    } else {
        // Antes esta falha era MUDA: apertar R longe de um marcador nao fazia nada e nao dizia
        // nada, indistinguivel de "a tecla nao funciona".
        set_toast("Aponte mais perto de um marcador (ou C para limpar todos)", 2.0f);
    }
}

// Limpar todos os waypoints
void clear_all_waypoints() {
    g_minimap.waypoints.clear();
    set_toast("Todos os waypoints removidos", 2.0f);
}

// Obter cor do minimapa para um tile especifico
static void get_minimap_color(int x, int y, float& r, float& g, float& b) {
    if (!g_world || !g_world->in_bounds(x, y)) {
        r = 0.1f; g = 0.1f; b = 0.1f;
        return;
    }

    Block ground = g_world->get_ground(x, y);
    Block tile = g_world->get(x, y);
    int h = g_world->height_at(x, y);

    // Prioridade: base > modulos > tiles > terreno
    if (x == g_base_x && y == g_base_y) {
        // Base central - cor especial azul brilhante
        r = 0.3f; g = 0.7f; b = 1.0f;
        return;
    }

    if (is_base_structure(tile)) {
        r = 0.4f; g = 0.6f; b = 0.9f;
        return;
    }

    if (is_module(tile)) {
        // Modulos - amarelo/laranja
        r = 1.0f; g = 0.8f; b = 0.2f;
        return;
    }

    // Recursos especiais
    if (tile == Block::Crystal) { r = 0.8f; g = 0.3f; b = 0.9f; return; }
    if (tile == Block::Coal) { r = 0.2f; g = 0.2f; b = 0.2f; return; }
    // Ferro e cobre eram (0.7,0.5,0.4) e (0.9,0.6,0.3) - dois laranja-marrom quase iguais, e no
    // minimapa (1 pixel por tile) ficavam identicos: "no mapa aparece metal e ferro, mas nao tem
    // cobre". Agora ferro e' cinza-marrom dessaturado e cobre e' laranja saturado.
    if (tile == Block::Iron) { r = 0.52f; g = 0.42f; b = 0.38f; return; }
    if (tile == Block::Copper) { r = 1.0f; g = 0.48f; b = 0.12f; return; }
    // Metal e Organico faltavam nesta lista - eram desenhados com a cor do SOLO embaixo deles, ou
    // seja, invisiveis no mapa. As cores acompanham as do mundo (block_color, textures.cpp): metal
    // e' cinza-claro e organico e' o ciano-teal do liquen alienigena.
    if (tile == Block::Metal)   { r = 0.78f; g = 0.82f; b = 0.88f; return; }
    if (tile == Block::Organic) { r = 0.12f; g = 0.70f; b = 0.72f; return; }

    // Terreno
    switch (ground) {
        case Block::Lava:
            // Lava nao tinha caso nenhum aqui: caia no default e vulcoes/rios de lava
            // apareciam no mapa com a mesma cor de terra qualquer. Laranja forte pra um
            // vulcao ja explorado ficar obvio no mapa e o jogador conseguir voltar nele.
            r = 1.0f; g = 0.42f; b = 0.05f;
            break;
        case Block::Water:
            r = 0.2f; g = 0.4f; b = 0.8f;
            break;
        case Block::Ice:
            r = 0.7f; g = 0.9f; b = 1.0f;
            break;
        case Block::Snow:
            r = 0.95f; g = 0.95f; b = 1.0f;
            break;
        case Block::Sand:
            r = 0.9f; g = 0.8f; b = 0.5f;
            break;
        case Block::Stone:
            r = 0.5f; g = 0.5f; b = 0.55f;
            break;
        case Block::Grass:
            r = 0.35f; g = 0.65f; b = 0.3f;
            break;
        case Block::Dirt:
            r = 0.5f; g = 0.4f; b = 0.3f;
            break;
        // Basalto NAO tinha caso e caia no `default` - a rampa de altura ESVERDEADA. Campos de
        // basalto vulcanico apareciam verde-acinzentados no mapa enquanto no mundo sao quase
        // pretos (block_color: 0.20/0.19/0.21). Aqui fica um cinza-quente escuro em vez do preto
        // exato do carvao, para os dois nao se confundirem: carvao e' jazida pontual, basalto e'
        // campo extenso em volta de vulcao.
        case Block::Basalt: r = 0.28f; g = 0.25f; b = 0.26f; break;
        default:
            // Variar cor por altura para dar profundidade
            {
                float hf = std::clamp((float)h / 30.0f, 0.0f, 1.0f);
                r = 0.35f - hf * 0.15f;
                g = 0.55f - hf * 0.15f;
                b = 0.25f + hf * 0.1f;
            }
            break;
    }

    // Ajuste de altura para dar sensacao de profundidade
    float height_mod = 1.0f + (float)h * 0.008f;
    r = std::clamp(r * height_mod, 0.0f, 1.0f);
    g = std::clamp(g * height_mod, 0.0f, 1.0f);
    b = std::clamp(b * height_mod, 0.0f, 1.0f);
}

// Renderizar minimapa no HUD
void render_minimap(int win_w, int win_h) {
    if (!g_world) return;

    float map_size = g_map_cfg.minimap_size;
    // CANTO INFERIOR ESQUERDO (pedido do jogador: "coloque no canto inferior esquerdo, como e'
    // padrao em games"). Antes ficava no canto superior direito, ancorado no painel de Fase.
    //
    // Nao colide com nada: o painel TRAJE termina em y~338 e o minimapa comeca bem abaixo; a
    // hotbar e' centralizada horizontalmente (comeca a ~win_w*0.5 - 190) e o minimapa tem 20px de
    // margem a esquerda. Em janela estreita o teto de largura abaixo evita a sobreposicao.
    float margin = 20.0f;
    // Em janela pequena o minimapa encolhe pra nao cobrir metade da tela nem invadir a hotbar.
    float max_by_w = (float)win_w * 0.30f;
    float max_by_h = (float)win_h * 0.34f;
    if (map_size > max_by_w) map_size = max_by_w;
    if (map_size > max_by_h) map_size = max_by_h;
    float map_x = margin;
    float map_y = (float)win_h - margin - map_size;
    float map_radius = map_size * 0.5f;
    float map_cx = map_x + map_radius;
    float map_cy = map_y + map_radius;

    // Moldura: anel externo escuro + anel de borda + 4 marcas cardeais finas. As marcas dao
    // orientacao (norte pra cima) sem precisar de texto - detalhe que faltava.
    render_circle(map_cx, map_cy, map_radius + 4.0f, 0.06f, 0.07f, 0.10f, 0.95f, 36);
    render_circle(map_cx, map_cy, map_radius + 2.0f, 0.22f, 0.30f, 0.38f, 0.92f, 36);

    // Calcular viewport do mapa (tiles visiveis)
    // ALCANCE DO MINIMAPA: 128 tiles de lado (era 64).
    //
    // O jogador reportou que "o marcador demora muito para entrar no mini mapa": com 64 tiles de
    // lado, um marcador so' aparecia como losango dentro do circulo quando estava a menos de 32
    // tiles - antes disso so' havia a seta na borda. Dobrando o alcance, ele entra a 64 tiles, e
    // da tempo de ver a aproximacao em vez de o icone brotar quase em cima do destino.
    //
    // Custo do dobro de alcance: 2,94 -> 1,47 px por tile. Fica mais grosso, mas com a nevoa
    // removida o terreno ainda le (agua, gelo, areia sao manchas grandes) - e o minimapa e' para
    // orientacao, nao para escolher tile. Quem precisa de detalhe abre o M.
    //
    // Nota: g_map_cfg.minimap_zoom multiplica isto, mas e' codigo morto - grep confirma que nunca
    // e' escrito em lugar nenhum, entao vale sempre 1.0 (o "Zoom: 1.0x" desenhado no rodape do
    // minimapa e, por isso, sempre 1.0). Nao removi porque o clamp abaixo depende dele.
    int view_tiles = (int)(g_map_cfg.minimap_zoom * 128.0f);
    if (view_tiles < 16) view_tiles = 16;
    if (view_tiles > 192) view_tiles = 192;

    int start_x = (int)g_player.pos.x - view_tiles / 2;
    int start_y = (int)g_player.pos.y - view_tiles / 2;

    float tile_px = map_size / (float)view_tiles;

    // Renderizar tiles do minimapa
    float map_radius2 = map_radius * map_radius;
    for (int ty = 0; ty < view_tiles; ++ty) {
        for (int tx = 0; tx < view_tiles; ++tx) {
            int wx = start_x + tx;
            int wy = start_y + ty;

            float px = map_x + (float)tx * tile_px;
            float py = map_y + (float)ty * tile_px;

            // Recorte circular: pula tiles cujo centro caia fora do circulo do minimapa
            // (antes desenhava o quadrado inteiro - os 4 cantos ficavam pra fora da borda
            // circular de fundo, um dos motivos do visual "estranho" reportado).
            float cdx = (px + tile_px * 0.5f) - map_cx;
            float cdy = (py + tile_px * 0.5f) - map_cy;
            if (cdx * cdx + cdy * cdy > map_radius2) continue;

            // Fora dos limites do mundo
            if (!g_world->in_bounds(wx, wy)) {
                render_quad(px, py, tile_px + 0.5f, tile_px + 0.5f, 0.05f, 0.05f, 0.08f, 1.0f);
                continue;
            }

            // SEM NEVOA - ver a nota no mapa cheio e em update_map_tick().

            // Obter cor do tile
            float r, g, b;
            get_minimap_color(wx, wy, r, g, b);

            // RELEVO: modula o brilho pela altura relativa do tile. Sem isso o minimapa era um
            // mosaico de cores planas e nao dava pra ler morro, vale nem cratera - so' bioma.
            // Barato: le o heightmap que ja esta em memoria.
            {
                int16_t hh = g_world->height_at(wx, wy);
                int16_t hn = g_world->height_at(wx, wy - 1);
                // Diferenca com o vizinho ao norte = encosta virada pra luz. Clareia subida,
                // escurece descida - o mesmo truque de hillshade de mapa topografico.
                float slope = (float)(hh - hn) * 0.06f;
                slope = std::clamp(slope, -0.28f, 0.28f);
                r = std::clamp(r * (1.0f + slope), 0.0f, 1.0f);
                g = std::clamp(g * (1.0f + slope), 0.0f, 1.0f);
                b = std::clamp(b * (1.0f + slope), 0.0f, 1.0f);
            }

            // Ajustar brilho para ciclo dia/noite
            float day_phase = std::fmod(g_day_time, kDayLength) / kDayLength;
            float daylight = compute_daylight(day_phase);
            float brightness = 0.5f + daylight * 0.5f;
            r *= brightness;
            g *= brightness;
            b *= brightness;

            render_quad(px, py, tile_px + 0.5f, tile_px + 0.5f, r, g, b, 1.0f);
        }
    }

    // Icone do jogador (centro do minimapa)
    {
        float player_px = map_x + map_size * 0.5f;
        float player_py = map_y + map_size * 0.5f;
        float icon_size = 4.0f;

        // Triangulo indicando direcao do jogador
        // DIRECAO DO ICONE: yaw da CAMERA, nao g_player.rotation.
        //
        // Dois defeitos no mesmo lugar, e os dois somavam para o "nao vira conforme ele vira e fica
        // dificil se orientar":
        //   1. g_player.rotation e' a rotacao do CORPO, e ela so' muda quando ha input de movimento
        //      (player_physics.cpp: `if (input.has_move) target_rotation = atan2(...)`). Girando so'
        //      a camera, parado, o icone do mapa nao mexia - que e' justamente quando se olha o mapa
        //      para se orientar.
        //   2. A formula usa `-sin` e `-cos` para a ponta. A direcao de visao da camera e'
        //      (-sin(yaw), -cos(yaw)) - a camera fica em +(sin,cos)*dist e olha PARA o jogador -
        //      entao os sinais negativos estao certos PARA O YAW. Alimentada com a rotacao do corpo
        //      (cuja direcao e' +(sin,cos)), a ponta saia invertida: no spawn, rotation 180 = norte,
        //      e o icone desenhava apontando para BAIXO no mapa.
        // Trocar a fonte do angulo corrige os dois de uma vez.
        float facing_rad = g_camera.yaw * (kPi / 180.0f);
        float cos_f = std::cos(facing_rad);
        float sin_f = std::sin(facing_rad);

        float p0x = player_px - sin_f * icon_size * 1.5f, p0y = player_py - cos_f * icon_size * 1.5f;
        float p1x = player_px + sin_f * icon_size - cos_f * icon_size, p1y = player_py + cos_f * icon_size + sin_f * icon_size;
        float p2x = player_px + sin_f * icon_size + cos_f * icon_size, p2y = player_py + cos_f * icon_size - sin_f * icon_size;

        render_circle(player_px, player_py, icon_size * 1.35f, 0.04f, 0.04f, 0.06f, 0.85f, 14);
        rlBegin(RL_TRIANGLES);
        rlColor4f(0.15f, 1.0f, 0.45f, 1.0f);   // mesma cor do mapa cheio
        rlVertex2f(p0x, p0y);
        rlVertex2f(p1x, p1y);
        rlVertex2f(p2x, p2y);
        rlEnd();

        // Contorno (GL_LINE_LOOP -> segmentos RL_LINES consecutivos + segmento de fechamento)
        rlSetLineWidth(1.5f);
        rlBegin(RL_LINES);
        rlColor4f(0.0f, 0.0f, 0.0f, 0.8f);
        rlVertex2f(p0x, p0y); rlVertex2f(p1x, p1y);
        rlVertex2f(p1x, p1y); rlVertex2f(p2x, p2y);
        rlVertex2f(p2x, p2y); rlVertex2f(p0x, p0y);
        rlEnd();
    }

    // Icone da base (se visivel no viewport)
    {
        int base_rel_x = g_base_x - start_x;
        int base_rel_y = g_base_y - start_y;

        if (base_rel_x >= 0 && base_rel_x < view_tiles && base_rel_y >= 0 && base_rel_y < view_tiles) {
            float base_px = map_x + ((float)base_rel_x + 0.5f) * tile_px;
            float base_py = map_y + ((float)base_rel_y + 0.5f) * tile_px;

            // Nao desenha se cair fora do circulo (mesmo recorte da grade de tiles acima) -
            // senao o icone "vaza" pra fora da borda circular nos cantos.
            float bdx = base_px - map_cx, bdy = base_py - map_cy;
            if (bdx * bdx + bdy * bdy <= map_radius2) {

            // Icone de casa/base
            float house_size = 5.0f;

            // Telhado (triangulo)
            rlBegin(RL_TRIANGLES);
            rlColor4f(0.3f, 0.7f, 1.0f, 1.0f);
            rlVertex2f(base_px, base_py - house_size);
            rlVertex2f(base_px - house_size, base_py);
            rlVertex2f(base_px + house_size, base_py);
            rlEnd();

            // Base (quadrado)
            render_quad(base_px - house_size * 0.7f, base_py, house_size * 1.4f, house_size, 0.3f, 0.6f, 0.9f, 1.0f);
            }
        }
    }

    // ---- MARCADORES NO MINIMAPA ----
    // O minimapa mostra 64 tiles de lado. Um marcador cravado no mapa-mundi esta, quase sempre,
    // MUITO fora dessa janela - entao o desenho anterior (um losango de 3 px, so' quando o
    // waypoint caia dentro da janela) na pratica nunca aparecia. Era o "o marcador nao ta legal no
    // minimapa e nao apareceu nada indicando o caminho".
    //
    // Agora ha dois casos. Dentro da janela: losango maior, com contorno escuro para ler sobre
    // qualquer terreno, e um pulso. Fora da janela: uma seta grudada na BORDA circular, apontando
    // na direcao do marcador - e' isso que transforma o minimapa em bussola em vez de so' um
    // retrato do chao em volta.
    //
    // O ultimo marcador colocado e' o ATIVO: desenhado maior e mais brilhante. Nao precisa de campo
    // novo em MapWaypoint (que e' serializado campo a campo e forcaria bump de formato) - "ativo" e'
    // simplesmente o ultimo do vetor.
    {
        float center_wx = (float)start_x + (float)view_tiles * 0.5f;
        float center_wy = (float)start_y + (float)view_tiles * 0.5f;
        float map_radius = std::sqrt(map_radius2);
        float pulse = 0.75f + 0.25f * std::sin(g_day_time * 4.0f);

        for (int wi = 0; wi < (int)g_minimap.waypoints.size(); ++wi) {
            const MapWaypoint& wp = g_minimap.waypoints[wi];
            if (!wp.visible) continue;
            bool active = (wi == (int)g_minimap.waypoints.size() - 1);

            float dx_px = ((float)wp.x + 0.5f - center_wx) * tile_px;
            float dy_px = ((float)wp.y + 0.5f - center_wy) * tile_px;
            float d2 = dx_px * dx_px + dy_px * dy_px;

            float base = active ? 5.0f : 3.5f;
            float a = active ? 1.0f : 0.80f;

            if (d2 <= map_radius2) {
                // --- dentro da janela: losango com contorno ---
                float cx = map_cx + dx_px, cy = map_cy + dy_px;
                float s = base * (active ? pulse + 0.25f : 1.0f);
                rlBegin(RL_QUADS);
                rlColor4f(0.05f, 0.05f, 0.07f, a);            // contorno
                rlVertex2f(cx, cy - s - 1.5f);
                rlVertex2f(cx + s + 1.5f, cy);
                rlVertex2f(cx, cy + s + 1.5f);
                rlVertex2f(cx - s - 1.5f, cy);
                rlColor4f(wp.r, wp.g, wp.b, a);               // corpo
                rlVertex2f(cx, cy - s);
                rlVertex2f(cx + s, cy);
                rlVertex2f(cx, cy + s);
                rlVertex2f(cx - s, cy);
                rlEnd();
            } else {
                // --- fora da janela: seta na borda, apontando para la ---
                float len = std::sqrt(d2);
                if (len < 1e-4f) continue;
                float nx = dx_px / len, ny = dy_px / len;
                float rim = map_radius - base - 2.0f;
                float cx = map_cx + nx * rim, cy = map_cy + ny * rim;
                float s = base * (active ? pulse + 0.25f : 1.0f);
                // Ponta na direcao do marcador, base perpendicular.
                float px2 = -ny, py2 = nx;
                rlBegin(RL_TRIANGLES);
                rlColor4f(0.05f, 0.05f, 0.07f, a);            // contorno
                rlVertex2f(cx + nx * (s + 1.8f), cy + ny * (s + 1.8f));
                rlVertex2f(cx + px2 * (s + 1.8f) - nx * s, cy + py2 * (s + 1.8f) - ny * s);
                rlVertex2f(cx - px2 * (s + 1.8f) - nx * s, cy - py2 * (s + 1.8f) - ny * s);
                rlColor4f(wp.r, wp.g, wp.b, a);               // corpo
                rlVertex2f(cx + nx * s, cy + ny * s);
                rlVertex2f(cx + px2 * s * 0.8f - nx * s * 0.7f, cy + py2 * s * 0.8f - ny * s * 0.7f);
                rlVertex2f(cx - px2 * s * 0.8f - nx * s * 0.7f, cy - py2 * s * 0.8f - ny * s * 0.7f);
                rlEnd();
            }
        }
    }

    // Titulo do minimapa
    draw_text(map_x + 4.0f, map_y + map_size + 14.0f, "MAPA [M]", 0.7f, 0.75f, 0.8f, 0.8f);

    // Mostrar zoom atual
    char zoom_str[32];
    snprintf(zoom_str, sizeof(zoom_str), "Zoom: %.1fx", g_map_cfg.minimap_zoom);
    draw_text(map_x + map_size - 60.0f, map_y + map_size + 14.0f, zoom_str, 0.6f, 0.65f, 0.7f, 0.7f);
    // ---- MARCAS CARDEAIS ----
    // 4 tracos finos na moldura (N em cima). Da orientacao sem texto - o mapa e' sempre
    // alinhado ao norte (nao gira com a camera), entao a marca e' fixa e confiavel.
    for (int k = 0; k < 4; ++k) {
        float ang = (float)k * (kPi * 0.5f);
        float ox = std::sin(ang), oy = -std::cos(ang);
        float r0 = map_radius + 1.0f, r1 = map_radius + (k == 0 ? 7.0f : 4.5f);
        render_quad(map_cx + ox * r0 - 1.0f, map_cy + oy * r0 - 1.0f,
                    2.0f + std::fabs(ox) * (r1 - r0), 2.0f + std::fabs(oy) * (r1 - r0),
                    k == 0 ? 0.95f : 0.45f, k == 0 ? 0.85f : 0.50f, k == 0 ? 0.45f : 0.58f, 0.9f);
    }

    // ---- CRIATURAS ----
    // Pontos vermelhos, com anel maior nas elites. Era a informacao que mais faltava: dava pra ser
    // perseguido por um Alpha e nao ter nenhuma pista no mapa.
    for (const Creature& c : g_creatures) {
        float rx = (c.x - (float)start_x) * tile_px;
        float ry = (c.z - (float)start_y) * tile_px;
        float ddx = map_x + rx - map_cx, ddy = map_y + ry - map_cy;
        if (ddx * ddx + ddy * ddy > map_radius2) continue;
        const EnemyArchetype& ca = enemy_archetype(c.type);
        bool hostile = (c.state == Creature::State::Chasing);
        float dot = ca.elite ? 3.4f : (ca.scale > 1.4f ? 2.8f : 2.0f);
        if (ca.elite) {
            render_circle(map_x + rx, map_y + ry, dot + 2.2f, 1.0f, 0.82f, 0.30f, 0.55f, 10);
        }
        render_circle(map_x + rx, map_y + ry, dot,
                      hostile ? 1.0f : 0.85f, hostile ? 0.24f : 0.45f, hostile ? 0.20f : 0.30f,
                      0.95f, 8);
    }

    // ---- MODULOS DA COLONIA ----
    // Quadradinhos cianos: mostram onde a infraestrutura ja foi erguida. Antes so' o icone da base
    // aparecia, entao os modulos do anel eram invisiveis no mapa.
    for (const Module& m : g_modules) {
        float rx = ((float)m.x - (float)start_x) * tile_px;
        float ry = ((float)m.y - (float)start_y) * tile_px;
        float ddx = map_x + rx - map_cx, ddy = map_y + ry - map_cy;
        if (ddx * ddx + ddy * ddy > map_radius2) continue;
        bool ok = (m.status != ModuleStatus::Damaged && m.status != ModuleStatus::NoPower);
        render_quad(map_x + rx - 2.0f, map_y + ry - 2.0f, 4.0f, 4.0f,
                    ok ? 0.35f : 0.95f, ok ? 0.85f : 0.55f, ok ? 0.95f : 0.25f, 0.95f);
    }

    // ---- ESCALA + COORDENADA ----
    // Duas linhas discretas abaixo da moldura: quantos tiles o raio cobre e a posicao do jogador.
    {
        char sc[48];
        snprintf(sc, sizeof(sc), "%d tiles", view_tiles);
        // ACIMA da moldura: map_y + map_size + 14 caia praticamente no rodape da janela e era
        // cortado, alem de brigar com a linha de debug.
        draw_text(map_x, map_y - 8.0f, sc, 0.50f, 0.54f, 0.62f, 0.85f);
        char co[48];
        snprintf(co, sizeof(co), "%d, %d", (int)g_player.pos.x, (int)g_player.pos.y);
        float cw = estimate_text_w_px(co);
        draw_text(map_x + map_size - cw, map_y - 8.0f, co, 0.50f, 0.54f, 0.62f, 0.85f);
    }
}

// Renderizar mapa grande (tela cheia, tecla M)
void render_world_map(int win_w, int win_h) {
    if (!g_world || !g_minimap.world_map_open) return;

    // Fundo escuro semi-transparente
    render_quad(0.0f, 0.0f, (float)win_w, (float)win_h, 0.0f, 0.0f, 0.0f, 0.85f);

    // Dimensoes do mapa
    float map_margin = 50.0f;
    float map_w = (float)win_w - map_margin * 2.0f;
    float map_h = (float)win_h - map_margin * 2.0f - 50.0f;  // Espaco para legenda
    float map_x = map_margin;
    float map_y = map_margin;

    // Borda do mapa
    render_quad(map_x - 3.0f, map_y - 3.0f, map_w + 6.0f, map_h + 6.0f, 0.15f, 0.18f, 0.22f, 0.95f);
    render_quad(map_x - 1.0f, map_y - 1.0f, map_w + 2.0f, map_h + 2.0f, 0.25f, 0.28f, 0.32f, 0.9f);

    // Calcular viewport baseado em zoom e pan
    float zoom = g_minimap.world_zoom;
    float center_x = g_minimap.world_pan_x;
    float center_y = g_minimap.world_pan_y;

    // Se pan esta em 0, centralizar no jogador
    if (std::fabs(center_x) < 0.1f && std::fabs(center_y) < 0.1f) {
        center_x = g_player.pos.x;
        center_y = g_player.pos.y;
    }

    // Tiles visiveis
    float tiles_visible_x = (float)g_world->w / zoom;
    float tiles_visible_y = (float)g_world->h / zoom;

    // Ajustar para aspect ratio
    float map_aspect = map_w / map_h;
    float world_aspect = tiles_visible_x / tiles_visible_y;

    if (map_aspect > world_aspect) {
        tiles_visible_x = tiles_visible_y * map_aspect;
    } else {
        tiles_visible_y = tiles_visible_x / map_aspect;
    }

    float start_world_x = center_x - tiles_visible_x * 0.5f;
    float start_world_y = center_y - tiles_visible_y * 0.5f;

    // Pixels por tile
    float px_per_tile_x = map_w / tiles_visible_x;
    float px_per_tile_y = map_h / tiles_visible_y;

    // Renderizar tiles (com resolucao adaptativa para performance)
    int step = std::max(1, (int)(1.0f / zoom));

    for (float wy = 0.0f; wy < tiles_visible_y; wy += (float)step) {
        for (float wx = 0.0f; wx < tiles_visible_x; wx += (float)step) {
            int world_x = (int)(start_world_x + wx);
            int world_y = (int)(start_world_y + wy);

            float px = map_x + wx * px_per_tile_x;
            float py = map_y + wy * px_per_tile_y;
            float tile_w = px_per_tile_x * (float)step + 1.0f;
            float tile_h = px_per_tile_y * (float)step + 1.0f;

            // Fora do mundo
            if (!g_world->in_bounds(world_x, world_y)) {
                render_quad(px, py, tile_w, tile_h, 0.05f, 0.05f, 0.08f, 1.0f);
                continue;
            }

            // SEM NEVOA: o mapa mostra o mundo inteiro desde o inicio (pedido do jogador - "o mapa
            // nao precisa ficar mais todo oculto ... assim poderei achar regioes que quero ir").
            // O gate de fog_of_war que ficava aqui pintava um quad escuro e dava `continue`, e como
            // a revelacao era um disco de raio 15 em volta do jogador (0.027% do mundo no inicio),
            // na pratica o mapa era uma tela preta. Ver a nota em update_map_tick().

            // Cor do tile
            float r, g, b;
            get_minimap_color(world_x, world_y, r, g, b);

            // ---- OVERLAY DE DEBUG GEOLOGICO (F4, so' desenvolvimento) ----
            // Ver g_geo_debug_mode em minimap.h. Com o modo em 0 este bloco nao faz nada.
            if (g_geo_debug_mode == 1) {
                // RECURSOS: terreno dessaturado, minerio em cor forte. Mostra de relance se os
                // depositos estao aglomerados e em que faixa de relevo cada um caiu.
                float lum = (r + g + b) * 0.333f * 0.35f;
                r = g = b = lum;
                Block o = g_world->get(world_x, world_y);
                switch (o) {
                    case Block::Iron:       r = 0.95f; g = 0.55f; b = 0.35f; break;
                    case Block::Coal:       r = 0.20f; g = 0.20f; b = 0.24f; break;
                    case Block::Copper:     r = 1.00f; g = 0.35f; b = 0.05f; break;
                    case Block::Crystal:    r = 0.75f; g = 0.30f; b = 1.00f; break;
                    case Block::Metal:      r = 0.30f; g = 1.00f; b = 1.00f; break;
                    case Block::Components: r = 0.30f; g = 1.00f; b = 0.40f; break;
                    default: break;
                }
                Block gr = g_world->get_ground(world_x, world_y);
                if (o != Block::Iron && o != Block::Coal && o != Block::Copper &&
                    o != Block::Crystal && o != Block::Metal && o != Block::Components) {
                    if (gr == Block::Ice)   { r = 0.55f; g = 0.85f; b = 1.00f; }
                    else if (gr == Block::Sand) { r = 0.85f; g = 0.75f; b = 0.35f; }
                    else if (gr == Block::Lava) { r = 1.00f; g = 0.40f; b = 0.10f; }
                }
            } else if (g_geo_debug_mode == 2) {
                // ALTITUDE: rampa azul -> verde -> amarelo -> branco. E' a mesma variavel que as
                // faixas alt_lo/alt_hi das regras usam, entao da pra ver onde cada faixa cai.
                int16_t hh = g_world->height_at(world_x, world_y);
                float t = clamp01((float)hh / 160.0f);   // max_height do terrain_config
                if (t < 0.33f)      { float k = t / 0.33f;        r = 0.10f; g = 0.20f + k * 0.45f; b = 0.75f - k * 0.35f; }
                else if (t < 0.66f) { float k = (t - 0.33f) / 0.33f; r = 0.10f + k * 0.85f; g = 0.65f + k * 0.25f; b = 0.40f - k * 0.30f; }
                else                { float k = (t - 0.66f) / 0.34f; r = 0.95f; g = 0.90f; b = 0.10f + k * 0.85f; }
            }

            render_quad(px, py, tile_w, tile_h, r, g, b, 1.0f);
        }
    }

    // Legenda do overlay de debug (so' aparece com F4 ligado).
    if (g_geo_debug_mode != 0) {
        const char* t = (g_geo_debug_mode == 1)
            ? "[F4] DEBUG RECURSOS  Fe laranja  C escuro  Cu laranja-forte  Cristal roxo  Metal ciano  Comp verde"
            : "[F4] DEBUG ALTITUDE  azul=baixo  verde=medio  amarelo=alto  branco=pico";
        draw_text(map_x, map_y - 8.0f, t, 1.0f, 0.85f, 0.35f, 0.95f);
    }

    // Converter coordenadas do mundo para coordenadas do mapa
    auto world_to_map = [&](float wx, float wy, float& mx, float& my) {
        mx = map_x + (wx - start_world_x) * px_per_tile_x;
        my = map_y + (wy - start_world_y) * px_per_tile_y;
    };

    // Icone da base
    {
        float base_mx, base_my;
        world_to_map((float)g_base_x + 0.5f, (float)g_base_y + 0.5f, base_mx, base_my);

        if (base_mx >= map_x && base_mx <= map_x + map_w && base_my >= map_y && base_my <= map_y + map_h) {
            float house_size = 10.0f;

            // Telhado
            rlBegin(RL_TRIANGLES);
            rlColor4f(0.3f, 0.7f, 1.0f, 1.0f);
            rlVertex2f(base_mx, base_my - house_size * 1.5f);
            rlVertex2f(base_mx - house_size, base_my);
            rlVertex2f(base_mx + house_size, base_my);
            rlEnd();

            // Base
            render_quad(base_mx - house_size * 0.8f, base_my, house_size * 1.6f, house_size, 0.3f, 0.6f, 0.9f, 1.0f);

            // Label
            draw_text(base_mx - 15.0f, base_my + house_size + 15.0f, "BASE", 0.3f, 0.7f, 1.0f, 1.0f);
        }
    }

    // Icone do jogador
    {
        float player_mx, player_my;
        world_to_map(g_player.pos.x, g_player.pos.y, player_mx, player_my);

        if (player_mx >= map_x && player_mx <= map_x + map_w && player_my >= map_y && player_my <= map_y + map_h) {
            float icon_size = 11.0f;
            float facing_rad = g_camera.yaw * (kPi / 180.0f);   // ver nota no minimapa de canto
            float cos_f = std::cos(facing_rad);
            float sin_f = std::sin(facing_rad);

            // Disco escuro por baixo. O icone do jogador e' branco, e o ponto do mapa onde ele
            // quase sempre esta e' o aglomerado AZUL CLARO da base - branco sobre azul claro
            // sumia ("o identificador do personagem nao se destaca bem, quase nao acho ele").
            // Um disco escuro atras garante contraste sobre qualquer coisa.
            render_circle(player_mx, player_my, icon_size * 1.25f, 0.04f, 0.04f, 0.06f, 0.85f, 18);
            render_circle(player_mx, player_my, icon_size * 1.25f + 1.5f, 0.15f, 0.95f, 0.45f, 0.55f, 18);

            float p0x = player_mx - sin_f * icon_size * 1.5f, p0y = player_my - cos_f * icon_size * 1.5f;
            float p1x = player_mx + sin_f * icon_size - cos_f * icon_size, p1y = player_my + cos_f * icon_size + sin_f * icon_size;
            float p2x = player_mx + sin_f * icon_size + cos_f * icon_size, p2y = player_my + cos_f * icon_size - sin_f * icon_size;

            rlBegin(RL_TRIANGLES);
            rlColor4f(0.15f, 1.0f, 0.45f, 1.0f);   // verde-limao: nao existe no terreno nem na base
            rlVertex2f(p0x, p0y);
            rlVertex2f(p1x, p1y);
            rlVertex2f(p2x, p2y);
            rlEnd();

            rlSetLineWidth(2.0f);
            rlBegin(RL_LINES);
            rlColor4f(0.0f, 0.0f, 0.0f, 0.95f);
            rlVertex2f(p0x, p0y); rlVertex2f(p1x, p1y);
            rlVertex2f(p1x, p1y); rlVertex2f(p2x, p2y);
            rlVertex2f(p2x, p2y); rlVertex2f(p0x, p0y);
            rlEnd();
        }
    }

    // ---- MARCADORES NO MAPA CHEIO ----
    // Anel escuro por baixo + losango na cor do marcador + nucleo claro. As tres camadas existem
    // porque o mapa de fundo e' predominantemente marrom/areia: so' o losango colorido (como era
    // antes) desaparecia contra o terreno. O rotulo ganha uma tarja escura pelo mesmo motivo.
    // O ultimo marcador colocado e' o ATIVO - maior e pulsando - e e' ele que a seta do HUD e o
    // facho de luz no mundo seguem.
    {
        float wpulse = 0.75f + 0.25f * std::sin(g_day_time * 4.0f);
        for (int wi = 0; wi < (int)g_minimap.waypoints.size(); ++wi) {
            const MapWaypoint& wp = g_minimap.waypoints[wi];
            if (!wp.visible) continue;
            bool active = (wi == (int)g_minimap.waypoints.size() - 1);

            float wp_mx, wp_my;
            world_to_map((float)wp.x + 0.5f, (float)wp.y + 0.5f, wp_mx, wp_my);
            if (wp_mx < map_x || wp_mx > map_x + map_w || wp_my < map_y || wp_my > map_y + map_h) continue;

            float s = (active ? 8.0f * wpulse : 6.0f);

            rlBegin(RL_QUADS);
            // anel escuro
            rlColor4f(0.04f, 0.04f, 0.06f, 0.85f);
            rlVertex2f(wp_mx, wp_my - s - 2.5f);
            rlVertex2f(wp_mx + s + 2.5f, wp_my);
            rlVertex2f(wp_mx, wp_my + s + 2.5f);
            rlVertex2f(wp_mx - s - 2.5f, wp_my);
            // corpo na cor do marcador
            rlColor4f(wp.r, wp.g, wp.b, 1.0f);
            rlVertex2f(wp_mx, wp_my - s);
            rlVertex2f(wp_mx + s, wp_my);
            rlVertex2f(wp_mx, wp_my + s);
            rlVertex2f(wp_mx - s, wp_my);
            // nucleo claro
            rlColor4f(1.0f, 1.0f, 1.0f, active ? 0.95f : 0.75f);
            rlVertex2f(wp_mx, wp_my - s * 0.40f);
            rlVertex2f(wp_mx + s * 0.40f, wp_my);
            rlVertex2f(wp_mx, wp_my + s * 0.40f);
            rlVertex2f(wp_mx - s * 0.40f, wp_my);
            rlEnd();

            if (!wp.label.empty()) {
                float tw = estimate_text_w_px(wp.label);
                float tx = wp_mx + s + 5.0f, ty = wp_my + 4.0f;
                render_quad(tx - 3.0f, ty - 11.0f, tw + 6.0f, 15.0f, 0.04f, 0.04f, 0.06f, 0.70f);
                draw_text(tx, ty, wp.label, 1.0f, 1.0f, 1.0f, 0.95f);
            }
        }
    }

    // Modulos no mapa
    for (const auto& mod : g_modules) {
        float mod_mx, mod_my;
        world_to_map((float)mod.x + 0.5f, (float)mod.y + 0.5f, mod_mx, mod_my);

        if (mod_mx >= map_x && mod_mx <= map_x + map_w && mod_my >= map_y && mod_my <= map_y + map_h) {
            float mod_size = 4.0f;
            render_quad(mod_mx - mod_size, mod_my - mod_size, mod_size * 2.0f, mod_size * 2.0f, 1.0f, 0.8f, 0.2f, 0.9f);
        }
    }

    // Titulo e controles
    draw_text(map_x, map_y - 25.0f, "MAPA DO MUNDO", 0.9f, 0.92f, 0.95f, 1.0f);

    // Legenda na parte inferior
    float legend_y = map_y + map_h + 15.0f;
    draw_text(map_x, legend_y, "Controles: WASD=Mover | Scroll=Zoom | Esq=Marcar | Dir=Remover | C=Limpar | M/ESC=Fechar",
              0.7f, 0.75f, 0.8f, 0.85f);

    // Info de posicao
    char pos_str[64];
    snprintf(pos_str, sizeof(pos_str), "Posicao: (%.0f, %.0f) | Zoom: %.1fx | Waypoints: %d/%d",
             g_player.pos.x, g_player.pos.y, zoom, (int)g_minimap.waypoints.size(), g_map_cfg.max_waypoints);
    draw_text(map_x + map_w - 350.0f, legend_y, pos_str, 0.6f, 0.65f, 0.7f, 0.8f);

    // Legenda de cores
    float legend_x = map_x;
    float legend_item_y = legend_y + 20.0f;

    // Base
    render_quad(legend_x, legend_item_y, 12.0f, 12.0f, 0.3f, 0.7f, 1.0f, 1.0f);
    draw_text(legend_x + 16.0f, legend_item_y + 10.0f, "Base", 0.7f, 0.75f, 0.8f, 0.9f);

    // Modulos
    legend_x += 70.0f;
    render_quad(legend_x, legend_item_y, 12.0f, 12.0f, 1.0f, 0.8f, 0.2f, 1.0f);
    draw_text(legend_x + 16.0f, legend_item_y + 10.0f, "Modulos", 0.7f, 0.75f, 0.8f, 0.9f);

    // Jogador
    legend_x += 90.0f;
    render_quad(legend_x, legend_item_y, 12.0f, 12.0f, 0.15f, 1.0f, 0.45f, 1.0f);
    draw_text(legend_x + 16.0f, legend_item_y + 10.0f, "Jogador", 0.7f, 0.75f, 0.8f, 0.9f);

    // Agua
    legend_x += 90.0f;
    render_quad(legend_x, legend_item_y, 12.0f, 12.0f, 0.2f, 0.4f, 0.8f, 1.0f);
    draw_text(legend_x + 16.0f, legend_item_y + 10.0f, "Agua", 0.7f, 0.75f, 0.8f, 0.9f);

    // Gelo
    legend_x += 70.0f;
    render_quad(legend_x, legend_item_y, 12.0f, 12.0f, 0.7f, 0.9f, 1.0f, 1.0f);
    draw_text(legend_x + 16.0f, legend_item_y + 10.0f, "Gelo", 0.7f, 0.75f, 0.8f, 0.9f);

    // Marcador (waypoint) - substitui a legenda "Inexplorado", que deixou de existir junto da nevoa
    legend_x += 70.0f;
    render_quad(legend_x, legend_item_y, 12.0f, 12.0f, 1.0f, 0.85f, 0.25f, 1.0f);
    draw_text(legend_x + 16.0f, legend_item_y + 10.0f, "Marcador", 0.7f, 0.75f, 0.8f, 0.9f);

    // Carvao - as "linhas pretas curvas" do mapa. Nao sao um artefato de desenho: sao FENDAS de
    // carvao (world.cpp, ramo `fissure < 0.008f`), uma faixa fina de um campo de ruido, que por
    // isso desenha linhas longas e sinuosas. Foram feitas assim de proposito, para o carvao ser
    // reconhecivel no mapa - mas sem entrada na legenda ninguem tinha como saber o que eram.
    legend_x += 78.0f;
    render_quad(legend_x, legend_item_y, 12.0f, 12.0f, 0.2f, 0.2f, 0.2f, 1.0f);
    draw_text(legend_x + 16.0f, legend_item_y + 10.0f, "Carvao", 0.7f, 0.75f, 0.8f, 0.9f);
}

// Ver comentario da declaracao em minimap.h. Repete o MESMO clamp de render_minimap - mantido
// junto dele de proposito: os dois estao neste arquivo, lado a lado.
float minimap_right_edge_x(int win_w, int win_h) {
    float s = g_map_cfg.minimap_size;
    float max_by_w = (float)win_w * 0.30f;
    float max_by_h = (float)win_h * 0.34f;
    if (s > max_by_w) s = max_by_w;
    if (s > max_by_h) s = max_by_h;
    return 20.0f + s;
}

bool world_map_screen_to_tile(float screen_x, float screen_y, int& out_tile_x, int& out_tile_y) {
    if (!g_world) return false;

    float win_w = (float)GetScreenWidth();
    float win_h = (float)GetScreenHeight();
    float map_margin = 50.0f;
    float map_w = win_w - map_margin * 2.0f;
    float map_h = win_h - map_margin * 2.0f - 50.0f;   // espaco da legenda
    float map_x = map_margin;
    float map_y = map_margin;
    if (map_w <= 0.0f || map_h <= 0.0f) return false;

    if (screen_x < map_x || screen_x > map_x + map_w ||
        screen_y < map_y || screen_y > map_y + map_h) return false;

    float zoom = g_minimap.world_zoom;
    if (zoom <= 0.0f) return false;

    // MESMO fallback de render_world_map: com o pan em ~0 o mapa e' centrado no jogador. Sem isto
    // o clique e o desenho discordam exatamente nesse caso.
    float center_x = g_minimap.world_pan_x;
    float center_y = g_minimap.world_pan_y;
    if (std::fabs(center_x) < 0.1f && std::fabs(center_y) < 0.1f) {
        center_x = g_player.pos.x;
        center_y = g_player.pos.y;
    }

    float tiles_visible_x = (float)g_world->w / zoom;
    float tiles_visible_y = (float)g_world->h / zoom;
    float map_aspect = map_w / map_h;
    float world_aspect = tiles_visible_x / tiles_visible_y;
    if (map_aspect > world_aspect) tiles_visible_x = tiles_visible_y * map_aspect;
    else                           tiles_visible_y = tiles_visible_x / map_aspect;

    float start_world_x = center_x - tiles_visible_x * 0.5f;
    float start_world_y = center_y - tiles_visible_y * 0.5f;
    float px_per_tile_x = map_w / tiles_visible_x;
    float px_per_tile_y = map_h / tiles_visible_y;

    // floor, nao truncamento: start_world_* pode ser negativo perto da borda do mundo, e (int)
    // trunca em direcao ao zero - o que fazia a coluna 0 ser coberta duas vezes.
    float wx = start_world_x + (screen_x - map_x) / px_per_tile_x;
    float wy = start_world_y + (screen_y - map_y) / px_per_tile_y;
    out_tile_x = (int)std::floor(wx);
    out_tile_y = (int)std::floor(wy);

    return g_world->in_bounds(out_tile_x, out_tile_y);
}
