#include "world.h"

#include "math_core.h"   // clamp01, smoothstep01, kHeightScale
#include "noise.h"
#include "terrain_mesh.h"   // kTerrainChunkTiles
#include "worldgen/generator.h"
#include "config_types.h" // TerrainConfig, MiningConfig (types of the extern globals below)
#include "game_state.h"  // rng_next_u32, rng_next_f01, set_toast
#include "render_primitives.h"  // render_plane_3d/render_glow_disc_3d (efeitos de agua/vapor)
#include "raylib_platform.h"    // rlSetTexture/rlSetBlendMode (efeitos)
#include "audio.h"              // play_steam_hiss_sound (chiado ao apagar lava)
#include "session_state.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <thread>
#include <utility>
#include <vector>

// Globais de estado de jogo ainda definidas em main.cpp (extracao completa para
// game_state/config_io/camera/player_physics e uma fase posterior ou paralela do plano de
// refatoracao). Removido o "static" delas em main.cpp para dar linkage externo, ja que
// World::gen()/update_phase()/terraform_step()/recompute_terraform_score()/
// melt_ice_around() abaixo precisam le-las/escreve-las de outra unidade de traducao.
// Mesmo padrao de g_oxygen/g_water_res/g_temperature/g_atmosphere em textures.cpp e de
// g_terrain_cfg/g_mining_cfg em config_io.cpp.
extern TerrainConfig g_terrain_cfg;
extern MiningConfig g_mining_cfg;
extern TerraPhase g_phase;
extern float g_terraform;
extern bool g_victory;
extern float g_co2_level;
extern bool g_surface_dirty;
extern float g_temperature;
extern float g_atmosphere;
extern float g_oxygen;
extern float g_water_res;

// Limiares de temperatura usados por update_phase()/melt_ice_around() abaixo.
// kTempHabitable/kTempTarget vieram de main.cpp (eram "static constexpr float" la, so
// usados por update_phase(), que se mudou para ca). kTempThawing tambem era static la,
// mas main.cpp ainda tem sua propria copia identica (o timer global de degelo em
// update_modules() a usa diretamente) - como e um literal em tempo de compilacao, e nao
// estado mutavel, duplicar a constante file-local em vez de compartilhar via extern.
static constexpr float kTempThawing = 0.0f;     // Water can be liquid
static constexpr float kTempHabitable = 15.0f;  // Can plant outside
static constexpr float kTempTarget = 22.0f;     // Ideal Earth-like

// O unico World do jogo (ver comentario em world.h).
World* g_world = nullptr;

// O mundo em si nasce em src/worldgen/.
void World::gen() {
    init_permutation(seed);   // o ruido de noise.h ainda decide onde a vegetacao brota (terraform_step)

    const int workers = std::max(1, (int)std::thread::hardware_concurrency());
    worldgen::generate(*this, g_terrain_cfg, workers);

    // O gerador grava direto nos vetores; sem isto a malha do mundo anterior continuaria na tela.
    for (int z = 0; z < h; z += kTerrainChunkTiles)
        for (int x = 0; x < w; x += kTerrainChunkTiles) terrain_mesh_mark_dirty(x, z);
    rebuild_surface_cache();
}

// Altura adicional de um bloco acima do terreno (para colisao/ground height).
float get_block_height(Block b) {
    if (b == Block::Air) return 0.0f;
    if (is_ground_like(b)) return 0.0f; // Solo (inclui agua/gelo), sem volume acima
    if (b == Block::Leaves) return 0.0f; // Folhagem e tratada como plano

    // Colisao de mobilia: ANTES dos testes genericos abaixo (que devolvem 1.0 pra tudo). E' o unico
    // lugar do motor com altura sub-1.0, e e' exatamente por isso que a mobilia mora na slot de
    // OBJETO e nao numa camada de pilha: camada de pilha e' fixa em 1.0 em render E colisao, entao
    // o jogador pisaria 1.0 acima do movel (flutuando sobre a cama). Aqui a altura de colisao casa
    // com a altura desenhada em base_interior.cpp.
    if (b == Block::FurnitureLow) return 0.70f;   // cama, caixas, bancos
    if (b == Block::FurnitureMid) return 1.10f;   // mesa, bancada, console, pia
    if (b == Block::FurnitureTall) return 2.10f;  // armario, tanque, prateleira
    if (b == Block::FurnitureHuge) return 4.20f;  // maquinario/reator/tanque industrial

    // Objetos (rochas/minerios/modulos/estruturas): cubo 1x1x1 sobre o solo.
    // Se quiser modulos mais altos no futuro, troque por um box/prisma (nao cubo uniforme).
    if (is_module(b)) return 1.0f;
    if (is_base_structure(b)) return 1.0f;
    if (is_solid(b)) return 1.0f;
    return 0.0f;
}

Block surface_block_at(const World& world, int tx, int tz) {
    Block top = world.get(tx, tz);
    if (top != Block::Air && is_ground_like(top)) return top;
    return world.get_ground(tx, tz);
}

Block object_block_at(const World& world, int tx, int tz) {
    Block top = world.get(tx, tz);
    if (top != Block::Air && !is_ground_like(top)) return top;
    return Block::Air;
}

float surface_height_at(const World& world, int tx, int tz) {
    float h = (float)world.height_at(tx, tz) * kHeightScale;
    Block obj = object_block_at(world, tx, tz);
    if (obj != Block::Air) h += get_block_height(obj);
    return h;
}

float stack_top_height_at(const World& world, int tx, int tz) {
    return surface_height_at(world, tx, tz) + (float)world.stack_height_at(tx, tz) * 1.0f;
}

Block stack_top_block_at(const World& world, int tx, int tz) {
    int sh = world.stack_height_at(tx, tz);
    if (sh > 0) return world.stack_block_at(tx, tz, sh - 1);
    // Sem pilha: mesma regra original de surface_block_at (ignora objetos soltos como
    // rochas/minerios e retorna o tipo de solo/bioma) - preserva o comportamento de
    // terrain_type_from_block (gelo/areia/lama) que ja existia antes do empilhamento.
    return surface_block_at(world, tx, tz);
}

bool is_mineable(Block b) {
    // LAVA e' mineravel: o jogador pediu pra poder coleta-la. Agua continua fora - nao ha recipiente
    // nem uso pra ela no inventario, e "minerar agua" leria como bug.
    if (b == Block::Air || b == Block::Water) return false;
    if (is_base_structure(b)) return false;
    return true;
}

int block_hits_required(Block b) {
    switch (b) {
        case Block::Sand:
            return g_mining_cfg.hits_sand;
        case Block::Grass:
        case Block::Dirt:
        case Block::Organic:
        case Block::Leaves:
        case Block::BuildSlot:
            return g_mining_cfg.hits_dirt;
        case Block::Ice:
            return g_mining_cfg.hits_ice;
        case Block::Snow:
            return g_mining_cfg.hits_snow;
        case Block::Stone:
            return g_mining_cfg.hits_stone;
        case Block::Basalt:
            // Crosta de lava resfriada: um pouco mais duro que pedra comum.
            return g_mining_cfg.hits_stone + 1;
        case Block::Lava:
            // Mais golpes que pedra: recolher lava e' lento e perigoso (o dano por contato ja existe,
            // ver a queimadura em main.cpp) - nao pode ser mais barato que cavar terra.
            return g_mining_cfg.hits_stone + 2;
        case Block::Coal:
        case Block::Iron:
        case Block::Copper:
            return g_mining_cfg.hits_ore;
        case Block::Metal:
        case Block::Components:
            return g_mining_cfg.hits_metal;
        case Block::Crystal:
            return g_mining_cfg.hits_crystal;
        case Block::Wood:
            return g_mining_cfg.hits_wood;
        default:
            break;
    }
    if (is_module(b)) return g_mining_cfg.hits_modules;
    return std::max(2, g_mining_cfg.hits_stone);
}

// ============= Terraforming Simulation =============
void try_spawn_tree(World& world, int x, int y) {
    // Planeta inospito no comeco: so gera vegetacao em fase habitavel/terraformed.
    if (g_phase < TerraPhase::Habitable) return;
    if (x < 2 || x >= world.w - 2 || y < 2 || y >= world.h - 2) return;

    // Apenas em grama e sem objetos/estruturas/modulos.
    if (world.get_ground(x, y) != Block::Grass) return;
    if (is_base_structure(world.get_ground(x, y))) return;
    if (object_block_at(world, x, y) != Block::Air) return;

    // Evitar encostar em modulos/base (mantem legibilidade e evita conflito com construcoes).
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            Block t = world.get(x + dx, y + dy);
            if (is_module(t) || is_base_structure(t)) return;
        }
    }

    // Arvore simples estilo Minicraft: tronco (cubo) + copa (folhas em volta).
    world.set(x, y, Block::Wood);
    for (int oy = -2; oy <= 2; ++oy) {
        for (int ox = -2; ox <= 2; ++ox) {
            if (std::abs(ox) + std::abs(oy) > 3) continue;
            int tx = x + ox;
            int ty = y + oy;
            if (!world.in_bounds(tx, ty)) continue;
            if (tx == x && ty == y) continue;

            Block cur = world.get(tx, ty);
            if (is_module(cur) || is_base_structure(cur)) continue;
            if (object_block_at(world, tx, ty) != Block::Air) continue;

            world.set(tx, ty, Block::Leaves);
        }
    }
}

void terraform_step(World& world, int cx, int cy) {
    int radius = 10;
    for (int i = 0; i < 3; ++i) {
        float ang = rng_next_f01() * 6.2831853f;
        float rr = rng_next_f01() * radius;
        int x = cx + (int)std::round(std::cos(ang) * rr);
        int y = cy + (int)std::round(std::sin(ang) * rr);
        if (!world.in_bounds(x, y)) continue;

        Block top = world.get(x, y);
        if (is_module(top) || is_base_structure(top)) continue;
        if (is_base_structure(world.get_ground(x, y))) continue;

        auto set_ground_surface = [&](int tx, int ty, Block nb) {
            world.set_ground(tx, ty, nb);
            Block t = world.get(tx, ty);
            if (t != Block::Air && is_ground_like(t) && !is_base_structure(t) && !is_module(t)) {
                world.set(tx, ty, nb);
            }
        };

        Block g = world.get_ground(x, y);

        if (g == Block::Sand && g_atmosphere >= 15.0f && g_temperature >= 0.0f) {
            set_ground_surface(x, y, Block::Dirt);
            g_surface_dirty = true;
        } else if (g == Block::Dirt && g_phase >= TerraPhase::Habitable &&
            g_atmosphere >= 60.0f) {
            set_ground_surface(x, y, Block::Grass);
            g_surface_dirty = true;
        } else if (g == Block::Grass && g_phase >= TerraPhase::Habitable &&
            g_atmosphere >= 70.0f) {
            // FLORA POR AMBIENTE E POR FASE. Antes era 2% fixo em qualquer tile de grama: arvore
            // nascia igual num vale umido e numa encosta arida, e a fase Terraformado nao adensava
            // nada. Agora a chance vem de umidade + temperatura + um campo de bosque, e a fase
            // multiplica - e' o "Habitavel -> flora comeca / Terraformado -> flora abundante"
            // pedido. Madeira e Organico continuam vindo exclusivamente daqui.
            float fx = (float)x, fy = (float)y;
            // Campo de bosque (escala baixa = manchas grandes): agrupa as arvores em bosques em vez
            // de espalhar unidades soltas pelo mapa.
            float grove = fbm(fx * 0.024f + 6100.0f, fy * 0.024f + 6100.0f, 3);
            // Umidade e temperatura amenas favorecem; extremos nao. Manchas largas, de centenas de
            // metros, para o bosque ter regiao e nao aparecer salpicado.
            constexpr float kMoistureScale = 0.0019f, kTemperatureScale = 0.0016f;
            float moist = fbm(fx * kMoistureScale + 1300.0f,
                              fy * kMoistureScale + 1300.0f, 4);
            float temp = fbm(fx * kTemperatureScale + 900.0f,
                             fy * kTemperatureScale + 900.0f, 4);
            float env = clamp01((moist - 0.34f) / 0.36f) * clamp01(1.0f - std::fabs(temp - 0.58f) / 0.34f);
            float phase_mult = (g_phase >= TerraPhase::Terraformed) ? 2.6f : 1.0f;
            float chance = env * clamp01((grove - 0.42f) / 0.38f) * 5.0f * phase_mult;
            if (chance > 0.0f && (float)(rng_next_u32() % 1000u) < chance * 10.0f) {
                try_spawn_tree(world, x, y);
                g_surface_dirty = true;
            }
        }
    }
}

void recompute_terraform_score(World& world) {
    (void)world;
    // Global habitability depends on climate, independently of map size and suit
    // reserves. Local vegetation remains a visible consequence of the climate.
    float warmth = clamp01((g_temperature + 60.0f) / (kTempTarget + 60.0f));
    float air = clamp01(g_atmosphere / 80.0f);
    float greenhouse = clamp01(g_co2_level / 85.0f);
    g_terraform = 35.0f * warmth + 40.0f * air + 25.0f * greenhouse;
}

void update_phase() {
    // Update terraforming phase based on temperature
    TerraPhase old_phase = g_phase;

    if (g_temperature >= kTempHabitable && g_atmosphere >= 60.0f) {
        g_phase = TerraPhase::Habitable;
    } else if (g_temperature >= kTempThawing) {
        g_phase = TerraPhase::Thawing;
    } else if (g_co2_level > 10.0f) {
        g_phase = TerraPhase::Warming;
    } else {
        g_phase = TerraPhase::Frozen;
    }

    // Terraformed is the final phase; objectives.cpp watches for it and sets g_victory
    // once (see recompute_terraform_score()'s comment above for why this replaced the
    // old inline g_victory/toast side effects here).
    if (g_temperature >= kTempTarget && g_atmosphere >= 80.0f && g_terraform >= 70.0f) {
        g_phase = TerraPhase::Terraformed;
    }

    // Notify phase changes
    if (old_phase != g_phase && !g_victory) {
        set_toast(std::string("Fase: ") + phase_name(g_phase), 4.0f);
    }
}

void melt_ice_around(World& world, int cx, int cy, int radius) {
    if (g_temperature < kTempThawing) return; // Too cold to melt

    for (int dy = -radius; dy <= radius; ++dy) {
        for (int dx = -radius; dx <= radius; ++dx) {
            if (dx*dx + dy*dy > radius*radius) continue;
            int x = cx + dx;
            int y = cy + dy;
            if (!world.in_bounds(x, y)) continue;

            // Derreter gelo do SOLO (ground). O topo (tiles) pode estar Air/objeto.
            if (world.get_ground(x, y) == Block::Ice && !is_base_structure(world.get_ground(x, y))) {
                world.set_ground(x, y, Block::Water);
                Block t = world.get(x, y);
                if (t != Block::Air && is_ground_like(t) && !is_base_structure(t) && !is_module(t)) {
                    world.set(x, y, Block::Water);
                }
                g_surface_dirty = true;
            }
        }
    }
}


// ============= AGUA FLUIDA (ver comentarios em world.h) =============
namespace {

struct WaterFlowCell {
    int x, z;
    int16_t level;   // cota (heightmap) da superficie da agua que esta enchendo este tile
};

// Lava a ser apagada: tile de lava encostado em agua.
struct LavaQuenchCell {
    int x, z;
    // Quantos tiles esta frente JA avancou dentro da agua. A lava so endurece quando este
    // contador alcanca kLavaWaterPenetration - antes disso ela empurra a agua e avanca.
    // Ver a nota longa no consumo da fila (update_water_flow).
    int depth;
};

// Filas de espalhamento. Duplicatas sao inofensivas de proposito: cada tile e' REVALIDADO no momento
// em que sai da fila, entao processar o mesmo duas vezes nao faz nada na segunda - o que dispensa um
// conjunto de visitados (que teria custo de memoria e precisaria ser limpo).
std::vector<WaterFlowCell> g_water_flow;
size_t g_water_head = 0;
std::vector<LavaQuenchCell> g_lava_quench;

// ---- Resfriamento de lava sem fonte (ver lava_cool_enqueue em world.h) ----
struct LavaCoolCell { int x, z; };
std::vector<LavaCoolCell> g_lava_cooling;
size_t g_lava_cool_head = 0;
float g_lava_cool_timer = 0.0f;
// 2.4s por ANEL de borda (nao por tile - ver o bloco de resfriamento em update_water_flow). Um
// nucleo de meteoro de raio 2.6 (~21 tiles) tem ~3 aneis, entao solidifica por completo em ~7s.
// Antes era 1.1s POR TILE = ~23s pro mesmo nucleo, um bloco de cada vez. Devagar de proposito: da
// tempo de ver a crosta fechando pro centro e de COLETAR a lava antes que endureca
// (is_mineable(Lava) continua valendo).
constexpr float kLavaCoolTick = 2.4f;

float g_water_flow_timer = 0.0f;
float g_lava_quench_timer = 0.0f;

constexpr size_t kWaterFlowMaxQueue = 8192;   // teto de memoria
// 0.09s por CAMADA da frente (~11 tiles de profundidade por segundo). Era 18 tiles por 0.07s
// (~257/s) e um buraco de poucos tiles enchia num piscar - reclamacao antiga do jogador ("faz isso
// muito rapido sem efeito de que esta preenchendo"). O que da a leitura de fluido e o RITMO de
// avanco, e ele continua igual: o que mudou (ver fluid_pop_front) e que a camada agora tem a
// largura da frente exposta em vez de um tile so.
constexpr float  kWaterFlowTick     = 0.09f;
// ---- ORCAMENTO POR EVENTO DE AGUA (mesmo padrao e mesma razao do kLavaSpillBudget) ----
// Sem teto, um unico evento de agua podia inundar o mapa. Medido neste mundo (seed 1337): semeando
// fluxo num tile seco vizinho de GELO DE GELEIRA, a bacia alcancavel tinha em media 177.310 tiles,
// 164 de 185 pontos amostrados passavam de 10.000, e o pior batia no teto de medicao de 200.000.
// Foi o bug relatado: "agua esta dominando tudo" depois de um meteoro cair perto da agua e do gelo.
//
// A causa de fundo e' que o enchimento assume uma invariante do world-gen - "toda bacia e' nivelada,
// entao o terreno em volta de um corpo d'agua esta na cota dele ou acima, e o enchimento para
// sozinho". Isso vale pra mar/lago (medido: exposicao ZERO) e pra leito de rio (que e' escavado
// ABAIXO do terreno em volta), mas NAO vale pra agua/gelo que a regra de bioma pousa numa ENCOSTA:
// ali o corpo esta acima de meio continente e vira reservatorio infinito.
//
// Um orcamento nao depende de identificar todos os casos - e' o que torna isto robusto em vez de
// remendo. Volume por evento e' finito: um buraco cavado gasta poucos tiles, e a cratera de meteoro
// mais generosa possivel (raio de borda 10.5) tem ~346 tiles. 1200 da 3.5x de folga sobre o maior
// caso legitimo e mata qualquer estouro.
constexpr int kWaterSpillBudget = 1200;
int g_water_spill_left = 0;   // tiles restantes no evento ATUAL
// Lava apaga BEM mais devagar que a agua enche: e' o momento dramatico, precisa ser visto tile a tile.
constexpr float  kLavaQuenchTick    = 0.40f;

// ---- Efeitos visuais (respingo ao encher, vapor ao apagar lava) ----
// Lista propria, desenhada por render_water_fx(). NAO usa spawn_block_particles: o vetor g_particles
// e' atualizado mas NUNCA desenhado em lugar nenhum (sobra da era pre-3D), entao qualquer efeito
// jogado nele fica invisivel.
struct WaterFx {
    float x, y, z;
    float timer, dur;
    uint8_t kind;    // 0 = respingo de agua, 1 = vapor de lava apagada, 2 = lava escorrendo
};
std::vector<WaterFx> g_water_fx;
constexpr size_t kWaterFxMax = 96;

void spawn_water_fx(float x, float y, float z, bool steam) {
    if (g_water_fx.size() >= kWaterFxMax) return;
    float d = steam ? 1.6f : 0.55f;
    g_water_fx.push_back({x, y, z, d, d, (uint8_t)(steam ? 1 : 0)});
}

void spawn_lava_fx(float x, float y, float z) {
    if (g_water_fx.size() >= kWaterFxMax) return;
    g_water_fx.push_back({x, y, z, 1.1f, 1.1f, 2});
}

// Hash deterministico 0..1 - mesma tecnica das brasas de lava. Sem rand(): as gotas nao podem
// tremer de frame em frame.
float fx_hash01(int i, float salt) {
    float v = std::sin((float)i * 12.9898f + salt * 78.233f) * 43758.5453f;
    return v - std::floor(v);
}

// Barreira: o que a agua nunca invade.
bool water_flow_blocked(const World& world, int x, int z) {
    if (world.stack_height_at(x, z) > 0) return true;   // parede construida represa
    if (is_base_structure(world.get_ground(x, z))) return true;
    if (is_base_structure(world.get(x, z))) return true;
    return false;
}

bool water_flow_is_liquid(Block b) {
    return b == Block::Water || b == Block::Ice || b == Block::Lava;
}
// Este tile pode alimentar um enchimento de agua?
//
// Agua liquida: sempre. Gelo: SO' se estiver no nivel do mar ou abaixo.
//
// A distincao existe porque o world-gen coloca gelo por DOIS caminhos diferentes, com fisica
// diferente (World::gen, Passo 5):
//   1) `river_map[i] || th <= sea_h`  -> o tile E' um corpo d'agua (mar, lago, rio) que ficou
//      congelado por temperatura. Tem agua liquida embaixo da tampa, e o corpo foi NIVELADO pela
//      geracao, entao o terreno em volta esta na cota dele ou acima.
//   2) `ice_suitability(hn, temp)`    -> geleira/calota pousada numa MONTANHA por altitude x frio.
//      Nao tem agua embaixo, e nao e' nivelada: fica acima de meio continente.
//
// Medido neste mundo (seed 1337, sea_level = 20), varrendo tiles de gelo com vizinho seco mais
// baixo e medindo a bacia alcancavel:
//   gelo de corpo d'agua (cota <= 20):  ZERO pontos com vizinho seco mais baixo  -> exposicao nula
//   gelo de geleira      (cota 21..160): bacia MEDIA de 177.310 tiles, pior batendo em 200.000
// E planura local nao serve de criterio: gelo de geleira localmente plano tem bacia media de
// 176.773 tiles, praticamente a mesma coisa.
//
// Sem esta separacao, um meteoro caindo perto de agua e gelo semeava enchimento em ~346 tiles de
// cratera, um deles encostava numa geleira, e o mapa inundava - o bug relatado.
bool water_is_source(const World& world, int x, int y) {
    if (!world.in_bounds(x, y)) return false;
    Block g = world.get_ground(x, y);
    if (g == Block::Water) return true;
    if (g != Block::Ice) return false;
    return (int)world.height_at(x, y) <= world.sea_level;
}

void water_flow_enqueue(int x, int z, int16_t level) {
    if (g_water_flow.size() - g_water_head >= kWaterFlowMaxQueue) return;
    g_water_flow.push_back({x, z, level});
}


// ============= FRENTE DE PROPAGACAO (mecanismo compartilhado por agua e lava) =============
// A fila JA era FIFO/BFS - a ORDEM sempre esteve certa. O que estava errado era o CONSUMO: uma
// celula por tick (kWaterFlowPerTick = 1 na agua, `break` explicito na lava e no apagamento). Com
// uma abertura de 5 tiles de agua, os 5 tiles expostos estavam na fila lado a lado e enchiam UM por
// 0.09s, em fileira. E' o sintoma relatado - e era decisao minha de uma rodada anterior, feita pra
// desacelerar a animacao. Desacelerar o RITMO nao precisava custar o PARALELISMO.
//
// fluid_pop_front() consome so' ate `front_end`, o tamanho que a fila tinha quando o tick comecou.
// Tudo que esses tiles enfileirarem vai pra depois de front_end e entra na geracao SEGUINTE, no
// proximo tick. Isso e' BFS por camadas: a frente inteira avanca junta, N bordas expostas comecam
// simultaneamente, e a velocidade de AVANCO da frente (1 tile de profundidade por tick) fica
// independente da LARGURA dela.
//
// Consequencias que caem de graca e atendem o pedido:
//   - varias frentes coexistem (sao apenas mais celulas na mesma geracao);
//   - duas frentes chegando no mesmo tile nao processam em dobro: a revalidacao no momento do pop
//     descarta o segundo (era o que ja dispensava um set de visitados);
//   - chunk nao interrompe nada: a fila guarda coordenada global do mundo, nao ha chunk aqui.
//
// Agua e lava compartilham este mecanismo e mantem propriedades PROPRIAS (ritmo do tick, regras de
// entrada, orcamento de vazamento): o que se compartilha e' o AVANCO DA FRENTE, nao um tipo comum
// de fluido - uma hierarquia de classes aqui seria peso sem ganho, ja que o unico comportamento
// realmente igual e' esse laco de tres linhas.
template <typename T>
bool fluid_pop_front(std::vector<T>& q, size_t& head, size_t front_end, T& out) {
    if (head >= front_end || head >= q.size()) return false;
    out = q[head++];
    return true;
}

// Chamar ao fim de um tick: se a fila drenou, libera a memoria de uma vez (o cursor `head` evita
// erase() no comeco do vetor durante o tick).
template <typename T>
void fluid_compact(std::vector<T>& q, size_t& head) {
    if (head >= q.size()) { q.clear(); head = 0; }
}

// Teto de tiles processados por tick. Nao e' o ritmo (quem define ritmo e o intervalo do tick) - e'
// so' rede de seguranca contra um pico de custo num frame quando uma bacia enorme e aberta de uma
// vez. O excedente NAO e' descartado: fica na fila e sai no tick seguinte.
constexpr int kWaterFrontMax = 192;
constexpr int kLavaFrontMax  = 96;
constexpr int kQuenchFrontMax = 64;

// Quantos tiles de AGUA a lava invade antes de endurecer. Pedido do jogador: "a lava deve avancar
// pelo menos 3 blocos de agua antes de esfriar". Antes era 0 na pratica - a lava endurecia no
// instante do contato, entao a margem do lago era uma parede e nunca se via a lava entrar nela.
// O contador e o que garante que isso TERMINA: sem ele, permitir lava em agua faria uma frente
// atravessar um oceano inteiro.
constexpr int kLavaWaterPenetration = 3;
constexpr int kCoolRingMax   = 256;

// Fila de espalhamento da LAVA. Mesma mecanica da agua, ritmo MUITO mais lento: lava e' espessa.
// `head` = cota da FONTE do derramamento. E' o teto absoluto de acumulo: liquido nao sobe acima da
// propria carga (nao ha bomba). Sem isso, um tile de lava cercado de lava se considerava "sem saida"
// e subia indefinidamente - medido: 9 tiles acima da cota da borda, o "plato no ar" de volta.
struct LavaFlowCell { int x, z; int16_t level; int16_t head; int16_t budget; bool rise; };
std::vector<LavaFlowCell> g_lava_flow;
size_t g_lava_head = 0;
// ORCAMENTO por evento de vazamento: cada derramamento espalha no maximo este numero de tiles.
// Sem ele a lava seria ILIMITADA - num vulcao em crista ha encosta abaixo sem fim, e cavar perto
// dele iniciaria uma inundacao lenta que desceria a montanha inteira e nunca pararia. O terreno
// limita a agua (bacias sao niveladas na geracao), mas nao limita lava correndo ladeira abaixo.
// 24 -> 80 -> 190 -> 1200. O ultimo salto veio do pedido "a fisica da lava deveria ser parecida
// com a da agua e se espalhar da mesma forma": 1200 e' exatamente o kWaterSpillBudget, entao os
// dois fluidos passam a ter o mesmo alcance por evento.
//
// Medido numa encosta com fonte no topo: com 190, 110 tiles descendo apenas 10 e travando; com
// 1200, 516 tiles descendo 25 e abrindo 29 de largura. E' o orcamento que define a forma - a
// primeira hipotese, de que o filtro de maior declive e' que estreitava o escorrimento, foi
// REFUTADA pela medicao: remove-lo sozinho deu resultado identico, tile por tile.
constexpr int16_t kLavaSpillBudget = 1200;
int g_lava_spill_left = 0;   // tiles restantes no vazamento ATUAL (ver a nota do orcamento acima)
float g_lava_flow_timer = 0.0f;
SESSION_STATE(g_water_flow);
SESSION_STATE(g_water_head);
SESSION_STATE(g_water_flow_timer);
SESSION_STATE(g_water_spill_left);
SESSION_STATE(g_water_fx);
SESSION_STATE(g_lava_flow);
SESSION_STATE(g_lava_head);
SESSION_STATE(g_lava_flow_timer);
SESSION_STATE(g_lava_spill_left);
SESSION_STATE(g_lava_quench);
SESSION_STATE(g_lava_quench_timer);
SESSION_STATE(g_lava_cooling);
SESSION_STATE(g_lava_cool_head);
SESSION_STATE(g_lava_cool_timer);
// 1 tile a cada 0.85s contra 0.09s da agua - ~9x mais lenta. E' o que faz ela "escorrer" em vez de
// preencher. Pedido do jogador: "bem mais espessa que a agua".
constexpr float kLavaFlowTick = 0.42f;   // 0.85 -> 0.42 a pedido do jogador ("acelere um pouco"):
                                         // ainda ~4.7x mais lenta que a agua (0.09), continua lendo
                                         // como fluido espesso, sem a sensacao de travado.

// A lava pode entrar neste tile, vindo de uma poca na cota `level`?
bool lava_can_enter(const World& world, int x, int z, int16_t level) {
    if (!world.in_bounds(x, z)) return false;
    Block g = world.get_ground(x, z);
    if (g == Block::Lava) return false;                       // ja e' lava
    if (g == Block::Water || g == Block::Ice) return false;    // agua/gelo: quem reage e' o apagamento
    if (g == Block::Basalt) return false;                      // crosta resfriada REPRESA o fluxo
    if (water_flow_blocked(world, x, z)) return false;         // base e paredes represam igual
    // `<=`, nao `<`: lava atravessa terreno PLANO tambem (fluido espesso escorre e se espalha), so'
    // nunca SOBE. Era `>= level -> rejeita`, o que exigia degrau pra baixo em cada passo e travava a
    // lava na primeira borda plana.
    if (world.height_at(x, z) > level) return false;
    return true;
}

void lava_flow_enqueue(int x, int z, int16_t level, int16_t head, int16_t budget, bool rise) {
    if (budget <= 0) return;   // vazamento esgotou o orcamento: para de espalhar
    if (g_lava_flow.size() - g_lava_head >= kWaterFlowMaxQueue) return;
    g_lava_flow.push_back({x, z, level, head, budget, rise});
}

// Enfileira a lava vizinha de (x,z) pra ser apagada.
void lava_quench_enqueue_around(const World& world, int x, int z, int depth) {
    const int nx4[4] = {1, -1, 0, 0}, nz4[4] = {0, 0, 1, -1};
    for (int k = 0; k < 4; ++k) {
        int tx = x + nx4[k], tz = z + nz4[k];
        if (!world.in_bounds(tx, tz)) continue;
        if (world.get_ground(tx, tz) != Block::Lava) continue;
        if (g_lava_quench.size() >= kWaterFlowMaxQueue) return;
        g_lava_quench.push_back({tx, tz, depth});
    }
}

} // namespace

void water_flood_from(World& world, int x, int y) {
    if (!world.in_bounds(x, y)) return;
    const int nx4b[4] = {1, -1, 0, 0}, nz4b[4] = {0, 0, 1, -1};

    // Fila vazia = EVENTO NOVO: recarrega o orcamento (ver kWaterSpillBudget). Se ja ha um evento em
    // curso, ele continua com o que sobrou - senao cavar repetidamente recarregaria a cada golpe e o
    // limite nao limitaria nada. Mesmo raciocinio, e mesmo codigo, do lava_flood_from.
    // Uma cratera de meteoro semeia ~346 tiles num unico frame: todos entram no MESMO evento, o que
    // e' o que se quer (um impacto, um volume).
    if (g_water_flow.size() <= g_water_head) g_water_spill_left = kWaterSpillBudget;

    // SEMENTE EM CIMA DE AGUA: o tile em si e' a fonte, entao espalha pros VIZINHOS. Sem isto,
    // semear a partir de um tile que ja e' agua nao fazia nada (a revalidacao o descartava por ja
    // estar cheio) e nada mais era enfileirado - a agua nao saia do lugar. Isso importa porque quem
    // cava semeia o tile cavado E os 4 vizinhos, e vizinho de buraco costuma ser justamente agua.
    //
    // GELO CONTA COMO FONTE, mas SO' ATE O NIVEL DO MAR (ver water_ice_is_source). Um mar/lago
    // congelado e' agua com uma tampa de gelo - a agua esta ali embaixo, e cavar a beirada tem que
    // encher. Ja o gelo que a regra de bioma pousa numa MONTANHA (ice_suitability, altitude x frio)
    // nao tem agua nenhuma embaixo: e' geleira apoiada na encosta. Tratar aquilo como fonte era o
    // bug de "agua dominando tudo" - medido: bacia media de 177.310 tiles por ponto.
    //
    // O tile de gelo NAO e' convertido: a tampa continua sendo gelo (e mineravel, dando +25 de
    // agua), e so' o buraco vira agua - o que le exatamente como "o gelo derreteu onde eu cavei".
    if (water_is_source(world, x, y)) {
        lava_quench_enqueue_around(world, x, y, 0);   // contato novo: orcamento de avanco cheio
        int16_t lvl = world.height_at(x, y);
        for (int k = 0; k < 4; ++k) {
            int tx = x + nx4b[k], tz = y + nz4b[k];
            if (!world.in_bounds(tx, tz)) continue;
            if (water_flow_is_liquid(world.get_ground(tx, tz))) continue;
            if (water_flow_blocked(world, tx, tz)) continue;
            if (world.height_at(tx, tz) >= lvl) continue;
            water_flow_enqueue(tx, tz, lvl);
        }
        return;
    }

    // Nivel da agua mais ALTA entre os 4 vizinhos: a agua desce da fonte mais alta disponivel.
    const int nx4[4] = {1, -1, 0, 0}, nz4[4] = {0, 0, 1, -1};
    bool found = false;
    int16_t level = 0;
    for (int k = 0; k < 4; ++k) {
        int tx = x + nx4[k], tz = y + nz4[k];
        if (!water_is_source(world, tx, tz)) continue;
        int16_t h = world.height_at(tx, tz);
        if (!found || h > level) { level = h; found = true; }
    }
    if (!found) return;
    water_flow_enqueue(x, y, level);
}

void lava_flood_from(World& world, int x, int y) {
    if (!world.in_bounds(x, y)) return;
    const int nx4[4] = {1, -1, 0, 0}, nz4[4] = {0, 0, 1, -1};

    // SEMENTE EM CIMA DE LAVA: o tile e' a fonte, espalha pros vizinhos (mesmo raciocinio da agua -
    // quem cava semeia o tile cavado E os 4 vizinhos, e vizinho de buraco costuma ser a propria lava).
    // Fila vazia = VAZAMENTO NOVO: recarrega o orcamento. Se ja ha um vazamento em curso, ele
    // continua com o que sobrou - senao cavar repetidamente perto da lava recarregaria o orcamento
    // a cada golpe e o limite nao limitaria nada.
    if (g_lava_flow.size() <= g_lava_head) g_lava_spill_left = kLavaSpillBudget;

    // GELO VIZINHO DE LAVA: enfileira a lava pra REAGIR (derreter o gelo).
    //
    // Sem isto, lava encostada em gelo nao fazia absolutamente nada, e era o sintoma reportado
    // ("a lava nao se espalha corretamente quando tiro blocos de gelo do lado dela"). A causa sao
    // duas regras que se anulavam: lava_can_enter REJEITA gelo, dizendo que "quem reage e' o
    // apagamento" - mas o apagamento so' olhava para Block::Water. Gelo nao era invadivel NEM
    // reativo, entao a lava simplesmente parava.
    //
    // Piora com a mineracao: minerar gelo MANTEM o solo como Gelo (building_interaction.cpp
    // preserva o material de solo pra permitir mineracao sequencial), so' baixa a cota. Ou seja
    // cavar ao lado da lava criava um buraco que a lava tinha permissao de ignorar.
    //
    // A reacao correta e' derreter: o gelo vira agua, e dai a maquinaria que ja existe assume
    // sozinha (a agua escorre, a lava avanca kLavaWaterPenetration tiles dentro dela e endurece).
    {
        bool ice_here = (world.get_ground(x, y) == Block::Ice);
        for (int k = 0; k < 4; ++k) {
            int tx = x + nx4[k], tz = y + nz4[k];
            if (!world.in_bounds(tx, tz)) continue;
            if (ice_here) {
                // O tile semeado e' gelo: enfileira a LAVA vizinha dele.
                if (world.get_ground(tx, tz) == Block::Lava) lava_quench_enqueue_around(world, x, y, 0);
            } else if (world.get_ground(x, y) == Block::Lava &&
                       world.get_ground(tx, tz) == Block::Ice) {
                // O tile semeado e' lava com gelo ao lado: enfileira a propria lava.
                lava_quench_enqueue_around(world, tx, tz, 0);
            }
        }
    }

    if (world.get_ground(x, y) == Block::Lava) {
        int16_t lvl = world.height_at(x, y);
        for (int k = 0; k < 4; ++k) {
            int tx = x + nx4[k], tz = y + nz4[k];
            if (!lava_can_enter(world, tx, tz, lvl)) continue;
            lava_flow_enqueue(tx, tz, lvl, lvl, kLavaSpillBudget, false);
        }
        return;
    }

    bool found = false;
    int16_t level = 0;
    for (int k = 0; k < 4; ++k) {
        int tx = x + nx4[k], tz = y + nz4[k];
        if (!world.in_bounds(tx, tz)) continue;
        if (world.get_ground(tx, tz) != Block::Lava) continue;
        int16_t h = world.height_at(tx, tz);
        if (!found || h > level) { level = h; found = true; }
    }
    if (!found) return;
    if (!lava_can_enter(world, x, y, level)) return;
    lava_flow_enqueue(x, y, level, level, kLavaSpillBudget, false);
}

void update_water_flow(World& world, float dt) {
    // ---- Efeitos: envelhecem sempre, mesmo com as filas vazias ----
    for (size_t i = 0; i < g_water_fx.size();) {
        g_water_fx[i].timer -= dt;
        if (g_water_fx[i].timer <= 0.0f) {
            g_water_fx[i] = g_water_fx.back();
            g_water_fx.pop_back();
        } else {
            ++i;
        }
    }

    // ---- LAVA APAGANDO: A LINHA DE CONTATO INTEIRA POR kLavaQuenchTick ----
    // Antes: `break` no fim = 1 tile por 0.40s, e a fila era consumida por pop_back (LIFO). Duas
    // coisas erradas juntas: apagava em fileira, e o LIFO fazia a reacao vagar em profundidade por
    // um ramo da margem em vez de avancar por toda a linha de contato. Agora a geracao atual inteira
    // apaga no mesmo passo, em ordem de chegada - uma frente de lava encontrando um lago endurece
    // ao longo de TODA a margem simultaneamente, que e o que a fisica manda.
    if (!g_lava_quench.empty()) {
        g_lava_quench_timer += dt;
        if (g_lava_quench_timer >= kLavaQuenchTick) {
            g_lava_quench_timer = 0.0f;
            size_t quench_front_end = g_lava_quench.size();
            size_t qhead = 0;
            int quenched = 0;
            while (quenched < kQuenchFrontMax && qhead < quench_front_end && qhead < g_lava_quench.size()) {
                LavaQuenchCell c = g_lava_quench[qhead++];
                if (!world.in_bounds(c.x, c.z)) continue;
                if (world.get_ground(c.x, c.z) != Block::Lava) continue;   // revalidacao
                // Tem que continuar encostada em agua - senao a fila apagaria lava que ficou longe.
                //
                // A comparacao de altura e' ASSIMETRICA de proposito, e isso importa. A versao
                // anterior usava |h - lava_h| > 2, ou seja rejeitava tambem agua ACIMA da lava - e
                // era exatamente o caso do fundo de cratera: lava no fundo (cota 13) com a agua
                // enchendo o anel em volta (cota 17), diferenca 4, apagamento REJEITADO. Sintoma
                // reportado: "a parte com lava nao foi preenchida e apagada".
                //
                // Fisicamente: agua acima da lava DESPENCA sobre ela e apaga, em qualquer desnivel.
                // Agua abaixo nao a alcanca. A guarda que motivou o teste original continua valendo
                // com a regra assimetrica: um rio de lava correndo a meia encosta (cota 40) NAO e'
                // apagado por um lago no pe da serra (cota 20), porque ali a agua esta ABAIXO.
                bool touches_water = false;
                int16_t wlvl = 0;
                int16_t lava_h = world.height_at(c.x, c.z);
                const int nx4[4] = {1, -1, 0, 0}, nz4[4] = {0, 0, 1, -1};
                int reach_x[4], reach_z[4];
                int reach_n = 0;
                // ---- O QUE ESFRIA A LAVA, E O QUE ELA PODE INVADIR ----
                // Agua E GELO contam nos dois papeis. Sao dois alcances distintos, e a distincao
                // importa porque as duas coisas tem sentidos opostos de altura:
                //
                //   chills (para ENDURECER): no nivel da lava ou ate 2 abaixo. E' a regra
                //       assimetrica ja documentada acima - o que esta ACIMA despenca sobre a lava e
                //       a apaga; o que esta bem abaixo nao a alcanca.
                //   reach (para AVANCAR): no nivel da lava ou ABAIXO. Lava escorre para baixo,
                //       entao o alcance de avanco e' o espelho do de apagamento. Usar o teste de
                //       apagamento tambem para o avanco foi um erro medido: um buraco cavado no
                //       gelo fica 4 unidades abaixo da lava, e a lava nao entrava no buraco que ela
                //       mesma abriu.
                //
                // GELO E INVADIDO DIRETO, SEM VIRAR AGUA NO MEIO.
                //
                // A versao anterior derretia o gelo em agua e deixava a maquinaria de agua assumir.
                // Parecia mais fisico e foi um bug grave: neste motor a agua NAO E' CONSERVADA -
                // water_is_source devolve true para QUALQUER tile de agua, sem condicao, e o
                // orcamento de espalhamento (kWaterSpillBudget, 1200 tiles) e' RECARREGADO toda vez
                // que a fila esvazia. Entao cada tile de gelo derretido virava uma fonte infinita
                // no alto da geleira, o espalhamento enchia a bacia inteira, e cada tile preenchido
                // re-semeava a tempera com profundidade ZERO - o que zerava o contador de
                // penetracao e fazia a lava avancar e derreter de novo. Realimentacao sem fim: o
                // jogador reportou como "a agua se espalha como se a fonte dela fosse infinita".
                //
                // Invadir o gelo direto elimina a classe inteira do problema: nenhuma fonte de agua
                // nova e' criada, nada re-semeia o contador, e o limite de kLavaWaterPenetration
                // volta a valer igual para agua e para gelo.
                for (int k = 0; k < 4; ++k) {
                    int tx = c.x + nx4[k], tz = c.z + nz4[k];
                    if (!world.in_bounds(tx, tz)) continue;
                    Block ng = world.get_ground(tx, tz);
                    if (ng != Block::Water && ng != Block::Ice) continue;
                    int16_t h = world.height_at(tx, tz);
                    if ((int)h >= (int)lava_h - 2) {
                        if (!touches_water) { touches_water = true; wlvl = h; }
                    }
                    if ((int)h <= (int)lava_h + 2) {
                        reach_x[reach_n] = tx;
                        reach_z[reach_n] = tz;
                        ++reach_n;
                    }
                }

                // Nada alcancavel de nenhum dos dois jeitos: este tile nao tem o que fazer.
                if (!touches_water && reach_n == 0) continue;
                // ---- AVANCO DENTRO DE AGUA OU GELO, ANTES DE ENDURECER ----
                // Pedido do jogador: "a lava deve avancar pelo menos 3 blocos de agua antes de
                // esfriar". Antes deste ramo a lava endurecia no INSTANTE do contato, entao a
                // margem do lago era uma parede invisivel: nunca se via a lava entrar nela, so' uma
                // crosta aparecendo na linha de costa. E encostada em GELO ela nao fazia nada.
                //
                // A frente carrega um contador. Enquanto ele nao alcanca kLavaWaterPenetration, o
                // tile de lava CONVERTE os vizinhos alcancaveis - agua ou gelo - em lava, e
                // enfileira cada tile novo com depth + 1. Ao alcancar o limite, endurece (abaixo).
                //
                // O contador e' o que garante terminacao: sem ele uma frente atravessaria um oceano
                // ou uma calota inteira. Com ele, cada contato rende exatamente
                // kLavaWaterPenetration tiles de invasao e para.
                //
                // A cota do tile invadido e' PRESERVADA: lava entrando num lago fica na superficie
                // dele, e entrando num buraco cavado no gelo fica no fundo do buraco. A agua nao
                // volta por cima porque water_flow_is_liquid inclui Lava - a propagacao para em
                // tile de lava.
                if (c.depth < kLavaWaterPenetration && reach_n > 0) {
                    for (int k = 0; k < reach_n; ++k) {
                        if (g_lava_quench.size() >= kWaterFlowMaxQueue) break;
                        world.set_ground(reach_x[k], reach_z[k], Block::Lava);
                        world.set(reach_x[k], reach_z[k], Block::Lava);
                        g_lava_quench.push_back({reach_x[k], reach_z[k], c.depth + 1});
                        float sy = (float)world.height_at(reach_x[k], reach_z[k]) * kHeightScale;
                        spawn_water_fx((float)reach_x[k], sy, (float)reach_z[k], true);
                    }
                    g_surface_dirty = true;
                    play_steam_hiss_sound();
                    quenched++;
                    continue;
                }

                // Chegou aqui sem contato de apagamento (so tinha agua ABAIXO e o orcamento acabou):
                // nao ha o que endurecer contra.
                if (!touches_water) continue;

                // ENDURECE EM BASALTO, na PROPRIA cota. Duas mudancas em relacao a versao anterior:
                //
                //  1) Virava Dirt, porque nao havia bloco de rocha escura ground-like. Agora ha
                //     (Block::Basalt) - o pedido era "a lava deveria endurecer ao encostar na agua",
                //     e terra nao le como lava endurecida.
                //  2) NAO baixa mais a cota. Antes eu assentava a rocha 1 unidade abaixo da linha
                //     d'agua pra a agua correr por cima e a reacao continuar em cadeia - mas o
                //     resultado media 5 tiles virando AGUA e 0 virando rocha: a crosta desaparecia
                //     submersa. Endurecer quer dizer que a rocha FICA, visivel, na altura onde a lava
                //     estava.
                //
                // A cadeia agora se propaga pela LINHA DE CONTATO, nao por submersao: cada tile de
                // agua enfileira os vizinhos de lava dele, entao uma frente de lava chegando num lago
                // endurece tile a tile ao longo da margem. E a crosta REPRESA o que vem atras
                // (lava_can_enter rejeita Basalt), que e' o comportamento fisico e o limite natural.
                world.set_ground(c.x, c.z, Block::Basalt);
                if (world.get(c.x, c.z) == Block::Lava) world.set(c.x, c.z, Block::Basalt);
                (void)wlvl;   // a cota da agua nao e' mais usada: a rocha fica onde a lava estava
                g_surface_dirty = true;

                float wy = (float)world.height_at(c.x, c.z) * kHeightScale;
                spawn_water_fx((float)c.x, wy, (float)c.z, true);
                play_steam_hiss_sound();

                // A crosta nova E' reoferecida a simulacao de agua. A versao anterior NAO fazia isso
                // de proposito, com o raciocinio de que "a agua nao deve subir por cima da pedra" -
                // e isso produzia os dois sintomas relatados numa cratera de meteoro com nucleo
                // derretido: a propagacao da agua PARA em tile de lava (water_flow_is_liquid inclui
                // Lava), entao o primeiro anel de lava endurecia e a frente de agua morria ali -
                // "nao preencheu por completo" E "a parte com lava nao foi preenchida e apagada".
                //
                // Reoferecer resolve os dois de uma vez, e o caso que motivou a decisao antiga
                // continua correto de graca: o proprio teste de cota decide. Se a crosta ficou NA
                // OU ACIMA da linha d'agua (lava escorrendo pra dentro de um lago, margem), a agua
                // recusa e a pedra fica visivel como praia. Se ficou ABAIXO (fundo de cratera), ela
                // submerge - que e' o que a fisica manda e o que o jogador espera ver.
                water_flood_from(world, c.x, c.z);
                lava_quench_enqueue_around(world, c.x, c.z, c.depth);   // propaga o orcamento pela linha de contato
                quenched++;
            }
            // Remove a geracao consumida; o que os tiles desta camada enfileiraram (esta depois de
            // quench_front_end) sobra pro proximo tick, que e a camada seguinte da frente.
            if (qhead > 0) g_lava_quench.erase(g_lava_quench.begin(), g_lava_quench.begin() + (long)qhead);
            // UMA vez por tick, nao por tile: rebuild_surface_cache e O(w*h) = 1.18M iteracoes.
            if (quenched > 0) world.rebuild_surface_cache();
        }
    }


    // ---- LAVA ESFRIANDO SEM FONTE: UM ANEL DE BORDA INTEIRO POR TICK ----
    // Poca finita (nucleo de meteoro) solidificando. Reescrito: a versao anterior varria a fila
    // linearmente e convertia o PRIMEIRO tile de borda que encontrasse - um tile por 1.1s. Duas
    // consequencias, as duas reclamadas: (1) parecia uma fila animada, um bloco de cada vez;
    // (2) o padrao visual dependia da ORDEM DO ARRAY, porque entre varios tiles de borda igualmente
    // validos ganhava o de menor indice - ou seja, a ordem de memoria decidia o fenomeno fisico.
    //
    // Agora cada tick calcula a BORDA EXPOSTA de verdade - todo tile de lava da fila com ao menos um
    // vizinho-4 que nao e' lava (ou fora do mapa) - e converte o ANEL COMPLETO de uma vez. Removido
    // o anel, a geometria expoe sozinha o anel de dentro, que e' o proximo tick. E' distancia
    // topologica ate a borda, calculada de forma INCREMENTAL: nao ha campo de distancia global nem
    // varredura do mundo, so' os poucos tiles que ainda estao na fila.
    //
    //   tick 1: 🔥🔥🔥🔥🔥      tick 2: ❄️❄️❄️❄️❄️      tick 3: ❄️❄️❄️❄️❄️
    //           🔥🔥🔥🔥🔥              ❄️🔥🔥🔥❄️              ❄️❄️❄️❄️❄️
    //           🔥🔥🔥🔥🔥              ❄️🔥🔥🔥❄️              ❄️❄️🔥❄️❄️
    //
    // Como o anel inteiro muda no mesmo instante, a ordem DENTRO do anel deixa de ser observavel -
    // a dependencia da ordem de armazenamento desaparece por construcao, nao por sorteio.
    //
    // Numero de tiles convertidos por tick VARIA (e' o perimetro atual), que era o pedido: 16, 8,
    // 4, 1... conforme a frente fecha pro centro.
    if (g_lava_cooling.size() > g_lava_cool_head) {
        g_lava_cool_timer += dt;
        if (g_lava_cool_timer >= kLavaCoolTick) {
            g_lava_cool_timer = 0.0f;
            const int nx4[4] = {1, -1, 0, 0}, nz4[4] = {0, 0, 1, -1};

            // Passo 1: separa a fila em BORDA (converte agora) e INTERIOR (fica pro proximo anel).
            // Escreve o interior compactado de volta na propria fila - sem alocar vetor novo.
            std::vector<LavaCoolCell> ring;
            size_t write = 0;
            for (size_t i = g_lava_cool_head; i < g_lava_cooling.size(); ++i) {
                const LavaCoolCell q = g_lava_cooling[i];
                if (!world.in_bounds(q.x, q.z)) continue;
                if (world.get_ground(q.x, q.z) != Block::Lava) continue;   // ja virou pedra/agua
                bool edge = false;
                for (int k = 0; k < 4 && !edge; ++k) {
                    int tx = q.x + nx4[k], tz = q.z + nz4[k];
                    if (!world.in_bounds(tx, tz)) { edge = true; break; }
                    if (world.get_ground(tx, tz) != Block::Lava) edge = true;
                }
                if (edge && (int)ring.size() < kCoolRingMax) ring.push_back(q);
                else                                        g_lava_cooling[write++] = q;
            }
            g_lava_cool_head = 0;
            g_lava_cooling.resize(write);

            if (ring.empty()) {
                // Nenhuma borda e ainda ha tiles: so' acontece se a poca ficou totalmente cercada de
                // lava que NAO esta na fila (lava vulcanica encostando no nucleo). Solidifica o que
                // sobrou em vez de deixar a fila presa pra sempre.
                for (const LavaCoolCell& q : g_lava_cooling) ring.push_back(q);
                g_lava_cooling.clear();
            }

            for (const LavaCoolCell& c : ring) {
                if (world.get_ground(c.x, c.z) != Block::Lava) continue;
                world.set_ground(c.x, c.z, Block::Basalt);
                if (world.get(c.x, c.z) == Block::Lava) world.set(c.x, c.z, Block::Basalt);
                g_surface_dirty = true;
                // Brasa apagando, SEM chiado de vapor: esfriar no ar nao e' apagar na agua.
                spawn_lava_fx((float)c.x, (float)world.height_at(c.x, c.z) * kHeightScale, (float)c.z);
            }
            // UMA vez por anel, nao por tile: rebuild_surface_cache e O(w*h) = 1.18M iteracoes.
            if (!ring.empty()) world.rebuild_surface_cache();
            if (g_lava_cooling.empty()) g_lava_cool_head = 0;
        }
    }
    // ---- LAVA ESCORRENDO / ACUMULANDO: A FRENTE INTEIRA POR kLavaFlowTick ----
    // Antes: `break` no fim do laco = 1 acao por 0.42s. Agora processa a geracao atual da fila
    // inteira (ver fluid_pop_front), entao uma frente de lava larga desce em toda a largura em vez
    // de um filete alternando de tile. O ritmo de 0.42s por camada (4.7x mais lento que a agua)
    // nao mudou - lava continua lendo como fluido espesso.
    //
    // Efeito colateral desejado no modo ACUMULAR: uma poca de N tiles sobe UMA cota por tick como
    // SUPERFICIE, em vez de tile a tile. Fisicamente e o certo (a superficie de um liquido sobe
    // inteira) e visualmente acaba com o "pilar de lava" alternando dentro do buraco.
    //
    // Isto e a PROPAGACAO da lava. O RESFRIAMENTO dela e outro processo, com fila propria, ritmo
    // proprio e geometria propria (bloco acima) - os dois nao se misturam.
    if (g_lava_flow.size() > g_lava_head) {
        g_lava_flow_timer += dt;
        if (g_lava_flow_timer >= kLavaFlowTick) {
            g_lava_flow_timer = 0.0f;
            size_t lava_front_end = g_lava_flow.size();
            int lava_acted = 0;
            LavaFlowCell c;
            while (lava_acted < kLavaFrontMax &&
                   fluid_pop_front(g_lava_flow, g_lava_head, lava_front_end, c)) {
                // ORCAMENTO TOTAL do vazamento, nao por profundidade. Com limite por celula a lava
                // enchia TUDO que estivesse a N tiles de distancia: medido, 200 tiles em 200 ticks
                // numa planicie rebaixada, sem parar. Um teto de ACOES TOTAIS por derramamento e' o
                // que realmente limita - e subir de nivel tambem conta como acao (e' volume).
                if (g_lava_spill_left <= 0) { g_lava_flow.clear(); g_lava_head = 0; break; }

                const int nx4[4] = {1, -1, 0, 0}, nz4[4] = {0, 0, 1, -1};

                // ================= MODO ACUMULAR (rise) =================
                // Um tile de lava sem NENHUMA saida (nenhum vizinho de cota igual ou menor onde ela
                // possa entrar) e' um fundo de poco. Fluido nessa situacao nao para: ele ACUMULA.
                // Aqui a lava sobe 1 unidade de cota e tenta de novo no tick seguinte.
                //
                // Isto era o que faltava: eu tinha tirado o set_height pra matar o "plato no ar",
                // e com isso a lava virou uma camada que NUNCA sobe - cobria o fundo do buraco e
                // parava, mesmo com lava caindo de cima (bug reportado). O plato no ar vinha de subir
                // ate a cota da FONTE; subir 1 unidade por vez, e so' quando nao ha escape, nao tem
                // esse problema: no instante em que a cota iguala a de um vizinho, aquele vizinho
                // passa a ser saida valida e o acumulo PARA. Ou seja, a lava nunca passa da borda
                // mais baixa que a contem - que e' exatamente o comportamento de um liquido.
                if (c.rise) {
                    if (world.get_ground(c.x, c.z) != Block::Lava) continue;   // revalidacao
                    int16_t h = world.height_at(c.x, c.z);
                    bool escape = false;
                    for (int k = 0; k < 4; ++k)
                        if (lava_can_enter(world, c.x + nx4[k], c.z + nz4[k], h)) { escape = true; break; }
                    if (escape) {
                        // Achou borda: transborda em vez de continuar subindo.
                        // Transborda pelo ponto MAIS BAIXO da borda, nao por toda a volta - mesma
                        // regra do passo de descida: um liquido verte onde a borda cede primeiro.
                        int16_t rim = 32767;
                        for (int k = 0; k < 4; ++k) {
                            int tx = c.x + nx4[k], tz = c.z + nz4[k];
                            if (!lava_can_enter(world, tx, tz, h)) continue;
                            int16_t nh = world.height_at(tx, tz);
                            if (nh < rim) rim = nh;
                        }
                        for (int k = 0; k < 4; ++k) {
                            int tx = c.x + nx4[k], tz = c.z + nz4[k];
                            if (!lava_can_enter(world, tx, tz, h)) continue;
                            if (world.height_at(tx, tz) != rim) continue;
                            lava_flow_enqueue(tx, tz, h, c.head, (int16_t)(c.budget - 1), false);
                        }
                        continue;   // sem custo: nao adicionou volume, so' redirecionou
                    }

                    // NIVELAMENTO: se algum vizinho de lava esta MAIS BAIXO, ele sobe primeiro. Sem
                    // isto o ultimo tile do poco a ficar sem saida subia sozinho e virava um PILAR de
                    // lava dentro do buraco (medido: 9 tiles acima da cota da borda, 1 unico tile do
                    // fundo cheio). O repasse sempre desce de cota, entao nao ha ciclo; com a fila
                    // FIFO os tiles do fundo se alternam e a superficie da poca sobe plana.
                    int low_k = -1; int16_t low_h = h;
                    for (int k = 0; k < 4; ++k) {
                        int tx = c.x + nx4[k], tz = c.z + nz4[k];
                        if (!world.in_bounds(tx, tz)) continue;
                        if (world.get_ground(tx, tz) != Block::Lava) continue;
                        int16_t nh = world.height_at(tx, tz);
                        if (nh < low_h) { low_h = nh; low_k = k; }
                    }
                    if (low_k >= 0) {
                        lava_flow_enqueue(c.x + nx4[low_k], c.z + nz4[low_k], low_h, c.head, c.budget, true);
                        continue;   // sem custo: passou a vez, nao adicionou volume
                    }

                    // TETO DE CARGA: nao existe bomba - liquido nao sobe acima da cota da propria
                    // fonte. Sem este teto, um tile cercado de lava (que lava_can_enter recusa como
                    // saida, por ja ser lava) se considerava "sem saida" e subia sem limite.
                    // Vem DEPOIS do nivelamento de proposito: antes dele, o token que chegava ao teto
                    // morria neste `continue` e os outros tiles do fundo ficavam sem entrada na fila -
                    // medido, a poca parava 1 unidade abaixo da borda (1 de 9 tiles nivelados).
                    if (h + 1 > c.head) continue;
                    g_lava_spill_left--;
                    world.set_height(c.x, c.z, (int16_t)(h + 1));
                    g_surface_dirty = true;
                    spawn_lava_fx((float)c.x, (float)(h + 1) * kHeightScale, (float)c.z);
                    lava_flow_enqueue(c.x, c.z, (int16_t)(h + 1), c.head, (int16_t)(c.budget - 1), true);
                    lava_acted++;
                    continue;
                }

                // ================= MODO ESPALHAR =================
                if (!lava_can_enter(world, c.x, c.z, c.level)) continue;   // revalidacao
                g_lava_spill_left--;

                // Mantem a altura do PROPRIO tile (nao sobe pra cota da fonte): e' o que faz a lava
                // escorrer por cima do relevo em vez de construir plato. Desenhada em base_y+kTopEps,
                // sobre o terreno, entao camada fina renderiza certo. As LATERAIS do tile sao
                // desenhadas como rocha (main.cpp/terrain_mesh.cpp) - lava e' camada, nao bloco.
                int16_t here = world.height_at(c.x, c.z);
                world.set_ground(c.x, c.z, Block::Lava);
                world.set(c.x, c.z, Block::Lava);
                g_surface_dirty = true;
                spawn_lava_fx((float)c.x, (float)here * kHeightScale, (float)c.z);

                // Encostou em agua? Endurece na hora - a interacao vale nos dois sentidos.
                bool near_water = false;
                for (int k = 0; k < 4 && !near_water; ++k)
                    if (world.in_bounds(c.x + nx4[k], c.z + nz4[k]) &&
                        world.get_ground(c.x + nx4[k], c.z + nz4[k]) == Block::Water) near_water = true;
                if (near_water) {
                    if (g_lava_quench.size() < kWaterFlowMaxQueue) g_lava_quench.push_back({c.x, c.z});
                } else {
                    // ESPALHA PARA TODOS OS VIZINHOS ELEGIVEIS, como um liquido.
                    //
                    // Isto REVERTE uma decisao anterior sua, e vale deixar registrado para nao
                    // virar um vaivem: antes havia aqui um filtro de MAIOR DECLIVE - primeiro achava
                    // a menor cota entre os vizinhos que aceitam lava, depois enfileirava somente os
                    // que estavam nessa cota, para a lava descer como um filete em vez de se abrir
                    // em poca. O pedido agora e' o oposto: "a fisica da lava deveria ser parecida com
                    // a da agua e se espalhar da mesma forma".
                    //
                    // Medido antes da mudanca, numa encosta com fonte no topo: 110 tiles formando um
                    // LEQUE TRIANGULAR de 19 tiles de largura que descia apenas 10 - o filtro de
                    // declive nao produzia um filete, produzia um triangulo que consumia o orcamento
                    // de lado e travava. Sem o filtro, a frente avanca em todas as direcoes que
                    // aceitam lava, que e' o comportamento de liquido.
                    int spread = 0;
                    for (int k = 0; k < 4; ++k) {
                        int tx = c.x + nx4[k], tz = c.z + nz4[k];
                        if (!lava_can_enter(world, tx, tz, here)) continue;
                        // Propaga a altura DESTE tile, nao a da fonte: desce degrau por degrau
                        // seguindo o relevo. E' o que mantem a lava como CAMADA sobre o terreno em
                        // vez de plato - ver a nota do modo ESPALHAR acima.
                        lava_flow_enqueue(tx, tz, here, c.head, (int16_t)(c.budget - 1), false);
                        spread++;
                    }
                    // Beco sem saida => vira poco: entra em modo ACUMULAR.
                    if (spread == 0)
                        lava_flow_enqueue(c.x, c.z, here, c.head, (int16_t)(c.budget - 1), true);
                }
                lava_acted++;
            }
            fluid_compact(g_lava_flow, g_lava_head);
            // UMA vez por tick, nao por tile: rebuild_surface_cache e O(w*h) = 1.18M iteracoes.
            if (lava_acted > 0) world.rebuild_surface_cache();
        }
    }

    // ---- AGUA ENCHENDO: A FRENTE INTEIRA POR TICK ----
    // Antes: kWaterFlowPerTick = 1, ou seja `while (processed < 1)` - um tile por 0.09s, em fileira.
    // Agora processa toda a GERACAO atual da fila (ver fluid_pop_front): os 5 tiles expostos de uma
    // abertura de 5 enchem no MESMO passo, e o que eles enfileirarem forma a proxima camada. O ritmo
    // (0.09s por camada) nao mudou - o que mudou e' que a camada nao e' mais de um tile so'.
    if (g_water_flow.size() <= g_water_head) return;
    g_water_flow_timer += dt;
    if (g_water_flow_timer < kWaterFlowTick) return;
    g_water_flow_timer = 0.0f;

    const int nx4[4] = {1, -1, 0, 0}, nz4[4] = {0, 0, 1, -1};
    size_t front_end = g_water_flow.size();
    int processed = 0;
    WaterFlowCell c;
    while (processed < kWaterFrontMax && fluid_pop_front(g_water_flow, g_water_head, front_end, c)) {
        // ORCAMENTO DO EVENTO (ver kWaterSpillBudget): esgotado, descarta a fila e para. Sem isto um
        // unico evento podia inundar o mapa - medido, bacia media de 177.310 tiles a partir de gelo
        // de geleira. Descartar a fila (nao so' parar de encher) e' o que encerra o evento de vez.
        if (g_water_spill_left <= 0) { g_water_flow.clear(); g_water_head = 0; break; }
        if (!world.in_bounds(c.x, c.z)) continue;

        // REVALIDACAO (e' o que torna duplicatas na fila inofensivas - e o que faz duas frentes
        // chegando no mesmo tile nao processarem em dobro).
        if (water_flow_is_liquid(world.get_ground(c.x, c.z))) continue;   // ja encheu
        if (water_flow_blocked(world, c.x, c.z)) continue;
        if (world.height_at(c.x, c.z) >= c.level) continue;               // acima da linha d'agua

        // Enche: sobe a coluna ate a cota da agua e marca como agua.
        world.set_height(c.x, c.z, c.level);
        world.set_ground(c.x, c.z, Block::Water);
        world.set(c.x, c.z, Block::Water);
        g_surface_dirty = true;
        processed++;
        g_water_spill_left--;

        spawn_water_fx((float)c.x, (float)c.level * kHeightScale, (float)c.z, false);
        // Encheu encostando em lava? Entao a lava vai apagar.
        lava_quench_enqueue_around(world, c.x, c.z, 0);   // lava recem-escorrida: contato novo

        // Continua pelos vizinhos que ainda estao abaixo da linha d'agua. Como World::gen nivela cada
        // bacia, o terreno em volta de um lago ja esta na cota dele ou acima - entao na pratica isto
        // enche APENAS o que o jogador cavou, e para sozinho. O teto da fila e' so' rede de seguranca.
        for (int k = 0; k < 4; ++k) {
            int tx = c.x + nx4[k], tz = c.z + nz4[k];
            if (!world.in_bounds(tx, tz)) continue;
            if (water_flow_is_liquid(world.get_ground(tx, tz))) continue;
            if (water_flow_blocked(world, tx, tz)) continue;
            if (world.height_at(tx, tz) >= c.level) continue;
            water_flow_enqueue(tx, tz, c.level);
        }
    }
    fluid_compact(g_water_flow, g_water_head);
    // UMA vez por tick, nao por tile: rebuild_surface_cache e O(w*h) = 1.18M iteracoes no mapa
    // 1536x768. Com o processamento em frente sao dezenas de tiles por tick, e chamar por tile
    // custaria dezenas de milhoes de iteracoes num unico frame.
    if (processed > 0) world.rebuild_surface_cache();
}

void render_water_fx() {
    if (g_water_fx.empty()) return;
    rlSetTexture(rlGetTextureIdDefault());   // NAO rlSetTexture(0): pra id 0 o rlgl nao troca nada

    for (size_t i = 0; i < g_water_fx.size(); ++i) {
        const WaterFx& fx = g_water_fx[i];
        float t = 1.0f - clamp01(fx.timer / fx.dur);   // 0 no nascimento, 1 no fim
        int seed = (int)i * 17 + (int)(fx.x * 7.0f) + (int)(fx.z * 13.0f);

        if (fx.kind == 0) {
            // RESPINGO: anel de gotas achatadas se abrindo rente a superficie + um flash claro no
            // centro. render_plane_3d (nao cubos) porque e' efeito de chao - cubo leria como bloco
            // flutuando, licao ja aprendida na onda de choque do pouso.
            const int kDrops = 7;
            for (int d = 0; d < kDrops; ++d) {
                float ang = fx_hash01(seed + d, 3.0f) * 6.2831853f;
                float rr = (0.15f + t * 0.55f) * (0.7f + fx_hash01(seed + d, 4.0f) * 0.6f);
                float size = (0.20f - t * 0.10f) * (0.8f + fx_hash01(seed + d, 5.0f) * 0.5f);
                if (size <= 0.01f) continue;
                render_plane_3d(fx.x + std::cos(ang) * rr, fx.y + 0.06f, fx.z + std::sin(ang) * rr,
                                size, 0.70f, 0.88f, 1.0f, (1.0f - t) * 0.75f);
            }
            render_plane_3d(fx.x, fx.y + 0.05f, fx.z, 0.55f * (1.0f - t * 0.5f),
                            0.85f, 0.95f, 1.0f, (1.0f - t) * 0.45f);
        } else if (fx.kind == 1) {
            // VAPOR: baforadas brancas subindo e abrindo, mais um brilho aditivo na base (a lava
            // ainda quente por baixo). E' o efeito que o jogador pediu ao apagar a lava.
            const int kPuffs = 6;
            for (int pi = 0; pi < kPuffs; ++pi) {
                float phase = fx_hash01(seed + pi, 9.0f) * 0.35f;
                float lt = clamp01((t - phase) / std::max(0.05f, 1.0f - phase));
                if (lt <= 0.0f) continue;
                float ang = fx_hash01(seed + pi, 11.0f) * 6.2831853f;
                float rr = 0.10f + lt * 0.55f;
                float yy = fx.y + 0.15f + lt * 2.4f;
                float size = (0.28f + lt * 0.42f);
                float a = (1.0f - lt) * (1.0f - lt) * 0.60f;
                render_plane_3d(fx.x + std::cos(ang) * rr, yy, fx.z + std::sin(ang) * rr,
                                size, 0.94f, 0.96f, 0.98f, a);
            }
            rlSetBlendMode(RL_BLEND_ADDITIVE);
            rlDisableDepthMask();
            render_glow_disc_3d({fx.x, fx.y + 0.10f, fx.z}, 0.45f * (1.0f - t),
                                1.0f, 0.55f, 0.20f, (1.0f - t) * 0.50f, 10);
            rlEnableDepthMask();
            rlSetBlendMode(RL_BLEND_ALPHA);
        } else {
            // LAVA ESCORRENDO: brasas subindo pouco + brilho laranja forte na base. Diferente do
            // vapor de proposito - vapor sobe alto e clareia, lava fica rente ao chao e queima.
            rlSetBlendMode(RL_BLEND_ADDITIVE);
            rlDisableDepthMask();
            render_glow_disc_3d({fx.x, fx.y + 0.08f, fx.z}, 0.70f * (1.0f - t * 0.4f),
                                1.0f, 0.42f, 0.10f, (1.0f - t) * 0.65f, 10);
            const int kEmbers = 5;
            for (int e = 0; e < kEmbers; ++e) {
                float phase = fx_hash01(seed + e, 21.0f) * 0.4f;
                float lt = clamp01((t - phase) / std::max(0.05f, 1.0f - phase));
                if (lt <= 0.0f) continue;
                float ang = fx_hash01(seed + e, 23.0f) * 6.2831853f;
                float rr = 0.10f + lt * 0.35f;
                render_plane_3d(fx.x + std::cos(ang) * rr, fx.y + 0.12f + lt * 0.75f,
                                fx.z + std::sin(ang) * rr, 0.13f * (1.0f - lt),
                                1.0f, 0.62f, 0.18f, (1.0f - lt) * 0.85f);
            }
            rlEnableDepthMask();
            rlSetBlendMode(RL_BLEND_ALPHA);
        }
    }
    rlSetTexture(rlGetTextureIdDefault());
}

// Ver comentario da declaracao em world.h.
void lava_cool_enqueue(World& world, int x, int z) {
    if (!world.in_bounds(x, z)) return;
    if (world.get_ground(x, z) != Block::Lava) return;
    if (g_lava_cooling.size() - g_lava_cool_head >= kWaterFlowMaxQueue) return;
    g_lava_cooling.push_back({x, z});
}

// ============================================================================
// RESET DE ESTADO DE FLUIDO AO TROCAR DE MUNDO
// ============================================================================
// Estas filas guardam COORDENADAS DE TILE (x, z, level) do mundo em que foram semeadas, e
// update_water_flow()/update_lava_flow() as consomem incondicionalmente todo frame - inclusive
// enquanto o menu principal esta aberto (main.cpp chama update_water_flow antes do early-return
// do menu). Nenhum caminho de troca de mundo as limpava: nem Novo Jogo, nem carregar um save.
//
// Consequencia real: deixar agua escorrendo, voltar ao menu e entrar em OUTRO mundo fazia as
// entradas pendentes serem aplicadas ao heightmap/ground do mundo NOVO, em coordenadas
// arbitrarias - corrupcao silenciosa de terreno, sem nenhum sintoma que aponte pra causa.
//
// Vive aqui, e nao no chamador, porque estes globais nao sao declarados em world.h: expor nove
// simbolos pra fora so' pra poder limpa-los seria trocar um footgun por outro.
void reset_fluid_state() {
    g_water_flow.clear();
    g_water_head = 0;
    g_water_flow_timer = 0.0f;

    g_lava_flow.clear();
    g_lava_head = 0;
    g_lava_flow_timer = 0.0f;
    g_lava_spill_left = 0;

    g_lava_quench.clear();
    g_lava_quench_timer = 0.0f;

    // Efeitos visuais de agua/vapor tambem carregam posicao de mundo; expiram sozinhos por timer,
    // mas apareceriam por alguns segundos flutuando sobre o mundo novo.
    g_water_fx.clear();
}

