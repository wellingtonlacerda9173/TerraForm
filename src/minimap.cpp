#include "raylib_platform.h"
#include "minimap.h"

#include "blocks.h"              // Block, is_base_structure
#include "config_types.h"        // MapConfig, MiniMapRuntime, MapWaypoint
#include "world.h"
#include "player_physics.h"      // Player, g_player
#include "modules_building.h"   // base_annex_contains, kDomeWallRadius
#include "interiors.h"        // interior_at (o distrito nao gera POI)
#include "game_state.h"          // set_toast
#include "session_state.h"
#include "ui/map_screen.h"
#include "ui/menu_state.h"       // escala_menu

#include <algorithm>
#include <string>
#include <cmath>

// Globais de estado de jogo ainda definidas em main.cpp (dono continua sendo main.cpp -
// nao fazem parte desta etapa de extracao). g_base_x/g_base_y/g_day_time ja eram
// nao-static em main.cpp (expostas em fases anteriores); so precisamos da declaracao aqui
// tambem, mesmo padrao de g_physics_cfg em camera.cpp / g_terrain_cfg em world.cpp.
extern int g_base_x;
extern int g_base_y;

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
            add_alert("Destroço encontrado. Registro anotado.", 0.55f, 0.85f, 1.0f);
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
        set_toast("Você chegou: " + nome + ".", 2.5f);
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
        set_toast("Scanner recarregando.", 1.5f);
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
            add_waypoint(lava_x, lava_y, "Atividade vulcânica");
            add_alert("Scanner: vulcão ativo por perto.", 1.0f, 0.5f, 0.1f);
            return true;
        }
    }

    if (found_poi) {
        add_waypoint(poi_x, poi_y, "Sinal detectado");
        add_alert("Scanner: estrutura por perto.", 0.3f, 1.0f, 0.5f);
        return true;
    }
    if (found_metal) {
        add_waypoint(metal_x, metal_y, "Veio de metal");
        add_alert("Scanner: metal por perto.", 0.3f, 1.0f, 0.5f);
        return true;
    }
    if (found_copper) {
        add_waypoint(copper_x, copper_y, "Veio de cobre");
        add_alert("Scanner: cobre por perto.", 0.3f, 1.0f, 0.5f);
        return true;
    }
    set_toast("Nada por perto.", 2.0f);
    return false;
}

// Adicionar waypoint na posicao especificada
void add_waypoint(int x, int y, const char* label) {
    // Verificar limite de waypoints
    if ((int)g_minimap.waypoints.size() >= g_map_cfg.max_waypoints) {
        set_toast("Limite de marcadores. Remova um.", 2.0f);
        return;
    }

    // Verificar se ja existe waypoint proximo
    for (const auto& wp : g_minimap.waypoints) {
        float dx = (float)(wp.x - x);
        float dy = (float)(wp.y - y);
        if (std::sqrt(dx * dx + dy * dy) < g_map_cfg.waypoint_pick_radius) {
            set_toast("Já há um marcador aí.", 1.5f);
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

    set_toast("Marcador colocado.", 2.0f);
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
    // Fora do mapa (obra concluida) quem pede conhece a coluna exata.
    if (!g_world || !g_minimap.world_map_open) return g_map_cfg.waypoint_pick_radius;
    const ui::VistaMapa v = ui::vista_do_mapa(GetScreenWidth(), GetScreenHeight(), ui::escala_menu());
    static constexpr float kPickPixels = 18.0f;
    return std::max(1.0f, kPickPixels / (v.k * v.s));
}

void remove_nearest_waypoint(int x, int y) {
    const bool no_mapa = g_minimap.world_map_open;
    if (g_minimap.waypoints.empty()) {
        if (no_mapa) set_toast("Não há marcadores.", 1.5f);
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
        set_toast("Marcador removido.", 1.5f);
    } else if (no_mapa) {
        // Antes esta falha era MUDA: apertar R longe de um marcador nao fazia nada e nao dizia
        // nada, indistinguivel de "a tecla nao funciona".
        set_toast("Aponte mais perto do marcador.", 2.0f);
    }
}

// Limpar todos os waypoints
void clear_all_waypoints() {
    g_minimap.waypoints.clear();
    set_toast("Marcadores apagados.", 2.0f);
}
