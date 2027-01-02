#pragma once

#include "gfx/gfx.h"

#include "blocks.h"
#include "creatures/body.h"
#include "math_core.h"

#include <cstdint>
#include <vector>

struct Light2D;

// ============= Criaturas alienigenas =============
// Bichos que vivem em territorios pelo mapa, percebem o jogador por visao e som e lutam cada um do seu
// jeito, mais a Pistola de Laser e o Guardiao, o chefe final. Nada daqui vai para o save, fora o total de
// abates: comportamento "ambiente", nao progresso (pedido do jogador).
//
// Este arquivo e' a porta de entrada do resto do jogo. Por dentro, src/creatures/:
//   data.cpp         tabelas (atributos, golpes, sentidos)      brain.cpp        o que cada tipo decide
//   rig.*, body.*    esqueleto, marcha, poses e tombo           combat.cpp       golpes, tiro da pistola, dano
//   nav.cpp          por onde se passa e como se chega          projectiles.cpp  dardo e carga em arco
//   groups.cpp       surgimento, grupos da campanha e ninhos    boss.cpp         o Guardiao
//   fx.cpp           faisca, poeira, fumaca, queimado           draw.cpp         desenho

// ============= ARQUETIPOS DE INIMIGO =============
enum class EnemyType : uint8_t {
    Crawler = 0,   // pequeno, rapido, fraco - ameaca de enxame
    Stalker,       // esguio, atira de longe e foge do corpo a corpo
    Brute,         // pesado, blindado na frente, vulneravel pelas costas
    Alpha,         // elite raro: caca em circulos e chama reforco
    Guardian,      // chefe final: so' existe por boss_spawn()
};
// A fauna comum. Listas, sorteios e contagens por tipo param aqui; o Guardiao fica de fora.
constexpr int kEnemyTypeCount = 4;
constexpr int kAllEnemyTypes = 5;

enum class HitSoundClass : uint8_t { Light = 0, Heavy, Armored };

// ============= TABELA UNICA DE ATRIBUTOS =============
struct EnemyArchetype {
    const char* name;          // mostrado no HUD ao mirar

    // ---- combate ----
    int   max_hp;
    int   defense;             // subtraido do dano por tiro (min 1) - resistencia != vida
    int   contact_damage;      // dano por golpe no jogador
    float attack_range;        // distancia de golpe
    float attack_cooldown;     // segundos entre golpes
    float attack_windup;       // aviso: som e pose ANTES do golpe, para o jogador reagir
    float flinch_scale;        // 0 = imovel ao ser atingido, 1 = recuo cheio (massa)

    // ---- ataque a distancia (ranged_damage = 0 significa "nao tem") ----
    int   ranged_damage;
    float ranged_range;        // alcance maximo do tiro
    float ranged_min_range;    // nao atira mais perto que isto (de perto, usa o golpe)
    float ranged_cooldown;
    float ranged_windup;
    float projectile_speed;    // velocidade HORIZONTAL do projetil
    float projectile_gravity;  // 0 = tiro reto; > 0 = arco balistico (a carga do Bruto)
    float projectile_radius;   // tamanho visual e raio de acerto

    // ---- movimento / percepcao ----
    float wander_speed;
    float chase_speed;         // referencia: max_speed do jogador = 4.8
    float detect_range;
    float keep_distance;       // > 0: recua se ficar mais perto que isto (o Espreitador)
    float accel;               // quanto mais baixo, mais peso (o Bruto custa pra engrenar)
    float turn_rate;           // rad/s - quanto mais baixo, mais lento pra virar

    // ---- aparencia ----
    float scale;               // porte: a HUD pousa a barra de vida em 1,15 * scale acima do chao
    float eye_r, eye_g, eye_b; // cor das partes que brilham e do que ele dispara
    bool  elite;               // marca discreta de raridade no HUD

    // ---- audio ----
    HitSoundClass hit_sound;
    float sound_pitch;         // grave nos pesados, agudo nos leves
};
const EnemyArchetype& enemy_archetype(EnemyType t);

// ============= PROJETIL DE CRIATURA =============
// O dardo reto do Espreitador e a carga em arco do Bruto sao a MESMA rotina com gravidade 0 e 9.
struct CreatureProjectile {
    float x, y, z;
    float vx, vy, vz;
    float gravity;
    float radius;
    int   damage;
    float life;          // segundos restantes antes de expirar sozinho
    float r, g, b;       // cor (vem de quem atirou)
    float spin;          // fase visual
    const char* shooter; // nome de quem atirou
    float blast;         // raio do estouro onde cai; 0 = so' acerta em cheio
    float mark_x, mark_y, mark_z;   // onde a carga em arco vai cair
};
extern std::vector<CreatureProjectile> g_creature_projectiles;

// ============= CRIATURA =============
namespace creatures {

// O que ela sabe e o que quer.
struct Mind {
    enum class Mood : uint8_t { Roam, Investigate, Hunt, Search, Flee };
    Mood mood = Mood::Roam;
    float mood_time = 0.0f;                 // ha' quanto tempo esta' nisto
    float home_x = 0.0f, home_z = 0.0f, home_radius = 14.0f;    // territorio
    bool settled = false;                   // ja' tem territorio
    float known_x = 0.0f, known_z = 0.0f;   // onde percebeu o jogador pela ultima vez
    float lost = 99.0f;                     // segundos sem perceber
    float notice = 0.0f;                    // 0..1: vai enchendo enquanto ve; cheio, ataca
    float look_wait = 0.0f;                 // ate' o proximo teste de visao
    bool sees = false, spooked = false;
    float goal_x = 0.0f, goal_z = 0.0f;
    bool has_goal = false, in_cover = false;
    float plan_time = 0.0f;                 // ate' escolher outro lugar
    float way = 0.0f;                       // para onde esta' indo, ja' desviado
    float side = 1.0f;                      // para que lado circula e contorna
    float howl_wait = 0.0f;
    // Rota, quando o caminho reto esta' fechado.
    static constexpr int kSteps = 20;
    int16_t route_x[kSteps] = {}, route_z[kSteps] = {};
    int route_count = 0, route_at = 0;
    float route_wait = 0.0f, stuck = 0.0f, line_wait = 0.0f, line_x = 0.0f, line_z = 0.0f;
    float tried = 0.0f, tried_time = 0.0f, from_x = 0.0f, from_z = 0.0f;    // quanto quis andar, e de onde
    float pause = 0.0f;                     // sem passagem: espera um pouco antes de tentar de novo
    bool line_open = true;
    float hazard = 0.0f;                    // segundos em lava ou agua funda
    float angry = 0.0f;                     // segundos em que o jogador vale mais que o objeto da missao
    bool leaving = false;                   // vai embora de vez: nao luta mais e some longe da vista
    float trapped = 0.0f, trap_x = 0.0f, trap_z = 0.0f;     // segundos cacando sem ver o jogador, e desde onde
};

// Golpe em curso: preparar (o aviso), bater e recompor.
struct Attack {
    enum class Stage : uint8_t { Wind, Hit, Rest };
    Act act = Act::None;
    Stage stage = Stage::Wind;
    float time = 0.0f;                      // dentro do tempo atual
    float wind = 0.0f, hit = 0.0f, rest = 0.0f;     // duracao de cada tempo
    float dir_x = 1.0f, dir_z = 0.0f;
    float aim_x = 0.0f, aim_y = 0.0f, aim_z = 0.0f;
    float from_x = 0.0f, from_z = 0.0f;
    bool landed = false;                    // ja' acertou nesta vez
    int side = 0;
    bool at_object = false;                 // no objeto da missao, nao no jogador
};

}  // namespace creatures

struct Creature {
    float x = 0.0f, z = 0.0f, y = 0.0f;     // y: o chao sob ela
    EnemyType type = EnemyType::Crawler;
    int hp = 1;
    int max_hp = 1;
    enum class State { Wandering, Chasing } state = State::Wandering;   // Chasing = em combate
    float yaw = 0.0f;                       // olha para (cos yaw, sin yaw)
    float wander_timer = 0.0f;              // pausa antes de sair andando
    float hp_bar_timer = 0.0f;              // a barra aparece com dano e some depois (pedido do jogador)
    int perda = 0;                          // ultimo dano, para o trecho branco da barra
    bool mission = false;                   // posta pela campanha: conta para a etapa
    bool hunting = false;                   // sabe onde o jogador esta', de qualquer distancia
    int group = 0;                          // grupo de creatures_spawn_group(); 0 = fauna solta
    uint32_t id = 0;
    bool gone = false;                      // sai da lista no proximo quadro, sem contar como abate
    float body_time = 0.0f;                 // quadros que o corpo de quem esta' longe deixou acumular

    float vel_x = 0.0f, vel_z = 0.0f;
    float lift = 0.0f;                      // acima do solo por pisar em pedra ou bloco (suavizado)
    float hop = 0.0f;                       // altura do salto
    float flinch = 0.0f;                    // clarao de quem acabou de ser atingido
    bool flinch_weak = false;               // ...no ponto fraco
    float stun = 0.0f;                      // atordoada: nao anda nem ataca
    float melee_wait = 0.0f, ranged_wait = 0.0f, rush_wait = 0.0f;
    creatures::Mind mind;
    creatures::Attack attack;
    creatures::Body body;
};
extern std::vector<Creature> g_creatures;

// Criatura pronta para entrar em g_creatures, pousada no terreno de (x, z), com a vida do arquetipo.
Creature make_creature(EnemyType type, float x, float z);

// O rover em movimento: fere quem estiver sob a lataria (retangulo girado `heading` graus, na convencao de
// Player::rotation) e joga para longe. Devolve o peso somado dos atingidos, em quilos; 0 = ninguem.
float creatures_struck(float x, float z, float heading, float half_width, float half_length, float vel_x, float vel_z, int damage);

// Uma vez na abertura e no fim do programa: modelos na placa de video.
void creatures_load();
void creatures_unload();

// Surgimento, decisao, movimento, golpes, projeteis e efeitos - 1x por frame, incondicional.
void update_creatures(float dt);
// Criaturas, corpos caidos, projeteis e o tiro do jogador (feixe, clarao e impacto).
void creatures_draw(gfx::Pass pass);
void creatures_collect_lights(std::vector<Light2D>& lights);

// Chamar logo apos o jogador voltar da morte: alguns segundos em que as criaturas ignoram o jogador.
void notify_player_respawned();

// Novo jogo: zera abates E tudo que esta' vivo. Chamar ANTES de generate_base().
void reset_creature_state();

// Alguma criatura em combate com o jogador a menos de `radius` metros dele.
bool creatures_hunting_player(float radius);

// ============= PISTOLA DE LASER =============
// O gatilho, lido uma vez por quadro com a pistola na mao e o raio da mira. Apertar dispara na hora; continuar
// apertando junta carga, e soltar com kLeastLaserCharge ou mais dispara com ela.
void try_fire_laser_pistol(const Vec3& ray_o, const Vec3& ray_d, float dt);
// No comeco do quadro. Se no anterior ninguem leu o gatilho (outra ferramenta, rover, menu, mapa, cena ou morte), a
// carga se perde e o botao tem de ser solto antes de valer de novo.
void laser_trigger_frame();
constexpr float kLeastLaserCharge = 0.35f;
float laser_charge();               // 0..1 enquanto carrega
float laser_shot_charge();          // a carga do ultimo tiro; 0 = clique
// Fracao 0..1 do cooldown que ainda falta. Usada pela celula de energia desenhada na arma.
float laser_cooldown_fraction();
// Calor do cano, 0..1: sobe com tiros seguidos e esfria sozinho.
float laser_heat();
// Distancia ate' a primeira criatura (ou ninho) no caminho do raio, ou `reach` se nao houver.
float creatures_ray_distance(const Vec3& ray_o, const Vec3& ray_d, float reach);
// Um tiro nesta linha pegaria o ponto fraco desta criatura? O nucleo fechado do Guardiao nao conta.
bool creature_weak_ahead(const Creature& c, const Vec3& ray_o, const Vec3& ray_d);

// O NIVEL MORA EM g_inventory[LaserPistol] (1..3): persiste sem mudar o formato do save.
constexpr int kWeaponMaxLevel = 3;
int weapon_level();
bool weapon_level_up();             // false se ja esta no maximo
const char* weapon_level_name();    // "Mk I"/"Mk II"/"Mk III"

// ============= ESTATISTICA DE COMBATE PERSISTENTE =============
// Abates pelo jogador. Sumir por distancia nao e' abate.
int creature_kills();
int creature_kills_of(EnemyType t);
void creature_stats_load(int kills);

// ============= PARA A CAMPANHA =============
// Poe `count` criaturas em volta de (x, z), fora da vista do jogador sempre que der, nunca na base, na
// agua funda, na lava ou dentro de parede. `alert`: ja' chegam sabendo onde ele esta'. Devolve o grupo.
int creatures_spawn_group(EnemyType type, int count, float x, float z, float radius, bool alert);
int creatures_new_group();                                      // para juntar varios tipos num grupo so'
int creatures_add_to_group(int group, EnemyType type, int count, float x, float z, float radius, bool alert);
// Serve para uma criatura aparecer aqui? `unseen`: e o jogador nao a veria surgir.
bool creatures_can_appear(EnemyType type, float x, float z, bool unseen);
int creatures_alive(int group);                                 // criaturas e ninhos do grupo
void creatures_remove_group(int group);                         // some sem contar como abate
void creatures_scatter(float x, float z, float radius);         // assustadas: largam a luta e fogem de vez
void creatures_dismiss_mission();                               // as da missao fogem e somem, sem contar como abate
void creatures_set_wild_spawns(bool enabled);                   // a fauna nasce sozinha? (ligado por padrao)

// De onde este tipo chega andando a (x, z). Custa alguns milissegundos: montar uma vez e perguntar muitas.
class CreatureReach {
public:
    CreatureReach(EnemyType type, float x, float z);
    bool from(float x, float z) const;      // longe demais para saber conta como sim

private:
    static constexpr int kHalf = 48, kSize = 2*kHalf + 1;
    int m_left, m_top, m_count = 0;
    std::vector<uint8_t> m_reached;
};

// Objeto que a campanha manda atacar: Rastejadores e Brutos da missao vao nele em vez do jogador, a menos que
// ele chegue perto ou atire neles. `hit` recebe o dano de cada golpe.
struct CreatureTarget { float x = 0.0f, z = 0.0f, radius = 0.0f; void (*hit)(int damage) = nullptr; };
void creatures_set_target(const CreatureTarget& target);
void creatures_clear_target();

struct CreatureKilled { EnemyType type; int group; bool mission; bool nest; float x, y, z; };
using CreatureKilledListener = void (*)(const CreatureKilled&);
void creatures_on_killed(CreatureKilledListener listener);      // nullptr desliga; vale entre partidas

// Ninho: alvo parado que se destroi a tiro ou com explosao. Conta no grupo ate' cair.
struct CreatureNest { float x, y, z; int hp, max_hp; int group; float hurt; float fallen; };
extern std::vector<CreatureNest> g_creature_nests;
void creatures_spawn_nest(int group, float x, float z, int hp);

// Dano em area a criaturas e ninhos (explosivo da campanha). Abate conta como do jogador.
void creatures_explosion(float x, float y, float z, float radius, int damage);

// ============= O GUARDIAO =============
enum class BossStage : uint8_t { None, Entering, Fighting, Changing, Dying, Dead };
struct BossStatus {
    BossStage stage = BossStage::None;
    int phase = 0;              // 1 a 3
    float life = 0.0f;          // 0..1
    bool core_open = false;     // o nucleo esta' exposto: hora de atirar
    int plates = 0;             // placas que ainda protegem o corpo
    float x = 0.0f, z = 0.0f;   // centro da arena
    float arena_radius = 0.0f;
};
// Falso se ja' houver um ou o lugar nao servir. `squeeze`: aceita lugar apertado, desde que se pise nele.
bool boss_spawn(float x, float z, bool squeeze = false);
int boss_crowding(float x, float z);        // pontos do corpo dele que nao caberiam aqui; -1 = nem se pisa
BossStatus boss_state();
void boss_reset();                  // tira o Guardiao e o que ele chamou (morte do jogador, fim da missao)

// ============= Para a HUD =============
struct DamageNumber {
    float x, y, z;
    int amount;
    float timer;
};
extern std::vector<DamageNumber> g_damage_numbers;
constexpr float kDamageNumberLife = 0.7f;
extern float g_laser_hit_timer;     // > 0 = o tiro acabou de acertar

// Alimentam a cunha da HUD. A direcao aponta para quem bateu.
extern float g_player_hit_timer;    // > 0 = golpe recente
extern int   g_player_hit_amount;   // dano do ultimo golpe: a animacao reage na mesma medida
extern float g_player_hit_dir_x, g_player_hit_dir_z;
