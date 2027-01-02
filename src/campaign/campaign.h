#pragma once

// Motor da campanha: executa a tabela de campaign_data.h. O resto do jogo so' avisa o que aconteceu
// (eventos) e pergunta o que muda (consultas).

#include "blocks.h"
#include "campaign/campaign_data.h"
#include "campaign/campaign_sites.h"
#include "math_core.h"

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

struct Creature;
struct Light2D;
class SaveReader;
class SaveWriter;

namespace campaign {

// ============================================================================ estado gravado

enum class Mode : uint8_t { Free, Story };

enum Flag : uint32_t {
    kBaseLit = 1u << 0,
    kSuitLeak = 1u << 1,
    kHasPostParts = 1u << 2,
    kBlackBox = 1u << 3,
    kPostLit1 = 1u << 4,      // e os dois seguintes
    kCrashSite = 1u << 7,     // o modulo de pouso caiu neste mundo
    kAntennaAligned = 1u << 8,
    kRegionRevealed = 1u << 9,
    kHelenaMet = 1u << 10,    // saiu do posto e acompanha o jogador
    kHelenaHome = 1u << 11,   // vive na base
    kLabData = 1u << 12,
    kChargesBlown = 1u << 13,
    kRuinsFound = 1u << 14,
    kRuinsOpen = 1u << 15,    // os tres obeliscos acesos
    kHasSeed = 1u << 16,
    kGroundReady = 1u << 17,  // o chao do posto e das ruinas ja' foi aplainado
    kAct3Ready = 1u << 18,    // a sonda tem lugar no gelo; ninho e borda do vulcao aplainados
    kLakeThawed = 1u << 19,   // o gelo do lago comecou a ceder: dai' em diante nao volta
    kNestsBlown = 1u << 20,   // o explosivo do ninho estourou
    kHasCore = 1u << 21,
    kThermalSuit = 1u << 22,
    kAct4Ready = 1u << 23,    // a Sementeira e os farois tem lugar, com o chao aplainado
    kBeaconsTaken = 1u << 24, // os farois e o nucleo sairam da bancada
    kPlantOn = 1u << 25,      // a Semente esta' no coracao da usina
    kPodsCalled = 1u << 26,   // as capsulas da Aurora receberam o sinal: chove
};

// Um metro de rio: por onde passa e a altura da agua, em degraus de 0,25 m.
struct RiverNode { int16_t x = 0, z = 0, level = 0; };

// Vai para o bloco CAMP do save; o Ato IV, para o ATO4. Campo novo entra no fim de write()/read() do seu bloco.
struct Progress {
    Mode mode = Mode::Free;
    int32_t mission = 0, step = 0;
    int32_t count = 0;                        // quanto ja' se fez na etapa
    int32_t wave = 0;
    std::array<int32_t, kEnemyTypeCount> killed{};   // abatidos da onda atual, por tipo
    float timer = 0.0f;                       // segundos na etapa
    float intro = 0.0f;                       // respiro antes de a missao comecar
    uint32_t used = 0;                        // locais ja' usados nesta missao (bit = Site)
    uint32_t flags = 0;
    uint32_t choices = 0;                     // 2 bits por missao: 0 = nao escolheu
    uint32_t collectibles = 0;
    Sites sites{};
    float burst = 0.0f;                       // segundos desde a detonacao; para em kBurstSeconds
    float thaw = 0.0f;                        // segundos desde que o gelo cedeu
    float fuse = 0.0f;                        // segundos desde que o explosivo foi armado; 0 = nao armado
    float eruption = 0.0f;                    // segundos desde que o nucleo saiu; 0 = vulcao quieto
    uint32_t nests = 0;                       // um bit por ninho destruido
    std::vector<RiverNode> river;
    // Ato IV, no bloco ATO4.
    std::array<float, 3> beacon{};            // segundos desde que cada farol acendeu; 0 = apagado
    float plant = 0.0f;                       // segundos desde que a usina ligou; para em kPlantSeconds
    float landing = 0.0f;                     // segundos desde que as capsulas apontaram no ceu; para em kLandingSeconds
    uint32_t petals = 0;                      // um bit por petala da arena que o Guardiao derrubou
    float object_life = 1.0f;                 // vida do objeto protegido, como foi gravada (em jogo vale a de Run)
};

const Progress& progress();
void write(SaveWriter& out);
std::optional<Progress> read(SaveReader& in);
void write_act_four(SaveWriter& out);
void read_act_four(SaveReader& in, Progress& saved);
void restore(const Progress& saved);
void adopt_old_world();       // save sem campanha: entra na primeira missao ainda nao cumprida

// ============================================================================ ciclo

void start_new_game();        // mundo novo: ao lado do modulo caido
void start_free_game();       // mundo sem historia (testes e modo de verificacao)
void leave_story();           // segue em jogo livre
bool update(float dt);        // uma vez por quadro; true = uma cena tomou o quadro
void jump_to(int mission, int step);   // testes e modo de verificacao
void acts_done(int acts);              // idem: o mundo como os atos ate' o II ou o III o deixam, antes de jump_to()

// ============================================================================ eventos

void on_module_built(Block type);
void on_creature_killed(const Creature& dead);
void on_item_collected(Block item);
void on_vehicle(bool inside);
void on_player_died();
void after_return();          // voltou ao ultimo ponto: ninguem renasce condenado
void after_load();            // abriu um mundo pelo menu: idem, sem curar

// ============================================================================ consultas

const Mission* current_mission();             // nullptr em jogo livre ou no respiro entre missoes
const Step* current_step();
bool in_scene();                              // cena ou creditos: o jogador so' assiste
bool story();
bool has(Flag flag);
bool site_used(Site s);
int choice_of(int mission);                   // -1 = nao escolheu
bool post_lit(int index);                     // 0..2
SitePos site(Site s);

struct Prompt { float x, z; const char* action; float progress; const char* key = "{interagir}"; };   // ui/action_text.h
const Prompt* prompt();                       // lugar ao alcance da mao
bool interact_in_reach();                     // interagir e' com a missao

float day_speed();                            // o ceu anda no ritmo da etapa
float oxygen_use();
bool base_powered();
float base_light(float dx, float dz);         // 0..1; dx,dz a partir do centro da base
bool reserved_ground(int x, int z);           // lugar de missao por perto: meteoro nao cai aqui
bool wild_creatures();                        // a fauna nasce sozinha? na historia, so' a da missao
float wild_share();                           // 1 = a fauna de sempre; menos depois que os ninhos caem
bool nest_ground(float x, float z);           // cratera dos ninhos ja' destruidos: dali nao sai mais nada
float lava_shield();                          // quanto da queimadura de lava passa pelo traje
const char* recall_refusal();                 // por que a tecla H nao responde agora (nullptr = responde)
void collect_lights(std::vector<Light2D>& out);
void world_events_unload();

float countdown();                            // segundos ate' o fim do prazo da etapa; -1 = sem prazo
float alarm();                                // 1 = alarme do modulo tocando
bool crate_ready();                           // a caixa perto da eclusa tem o que pegar
bool scanner_answer();                        // tecla T: a etapa procura algo e o scanner respondeu

// Objetos da campanha que barram o corpo e o rover: discos em pe'.
struct Obstacle { float x, z, radius, height = 3.0f; };
std::vector<Obstacle> obstacles();            // monta a lista a cada chamada

// ---- A arena do Guardiao: petalas de pedra que param o feixe e caem quando ele encosta ----
bool petal_stops(const Vec3& from, const Vec3& to, Vec3& hit);
bool petal_falls(float x, float z, float radius, Vec3& at);
std::vector<Vec2> arena_stones();             // o pe' de cada uma; vazia antes de a arena existir

// ---- Dificuldade (configuracoes) ----
struct Difficulty { float damage, survival, time; int squad; };
const Difficulty& difficulty();
int scaled_damage(int damage);

}  // namespace campaign
