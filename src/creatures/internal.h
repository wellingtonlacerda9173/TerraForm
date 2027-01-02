#pragma once

#include "creatures.h"
#include "raylib_platform.h"

#include <algorithm>
#include <cmath>

struct World;

// O que os arquivos de src/creatures/ dividem entre si. O resto do jogo usa so' creatures.h.
namespace creatures {

constexpr int kMaxCreatures = 7;            // fauna solta (pedido do jogador: "quero mais inimigos")
constexpr float kDespawnDist = 150.0f;

// ---- data.cpp ----
// Como cada tipo se mexe e sente, alem do que ja' esta' em EnemyArchetype.
struct Habits {
    float radius;           // do corpo, para parede e vizinhos
    float climb, fall;      // maior degrau de uma coluna para a outra, em metros
    float step;             // objeto mais alto que isto e' parede
    float wade;             // agua mais funda que isto afoga
    float eye;              // altura dos olhos
    float reach;            // alcance do golpe de perto, a partir do centro
    float cone;             // cosseno do arco do golpe: 1 = so' em frente, -1 = em volta
    float side_step;        // 0 = so' anda para onde olha, 1 = anda igual para qualquer lado
    float memory;           // segundos cacando sem perceber o jogador
    float head_bonus;       // multiplicador do tiro na cabeca
    float weak_bonus;       // multiplicador do ponto fraco, que tambem ignora a defesa
};
const Habits& habits_of(EnemyType type);

// ---- geometria comum ----
inline Vector3 v3(const Vec3& v) { return {v.x, v.y, v.z}; }
inline Vec3 v3(const Vector3& v) { return {v.x, v.y, v.z}; }
inline float smooth01(float edge0, float edge1, float x) {
    const float t = std::clamp((x - edge0)/(edge1 - edge0), 0.0f, 1.0f);
    return t*t*(3.0f - 2.0f*t);
}
inline float wrap_angle(float a) {
    while (a > PI) a -= 2.0f*PI;
    while (a < -PI) a += 2.0f*PI;
    return a;
}
inline float distance_to(const Creature& c, float x, float z) { return std::hypot(x - c.x, z - c.z); }
// Cosseno entre a frente da criatura e a direcao ate' (x, z).
float facing(const Creature& c, float x, float z);
float random_between(float low, float high);
float ground_height(float x, float z);      // onde a pata pousa
float foothold_height(float x, float z);    // o mesmo, lembrado por alguns quadros: para o corpo animado

// ---- nav.cpp ----
bool in_base_zone(float x, float z);        // base, anexos e interiores: nenhuma criatura entra
bool tile_open(EnemyType type, int tx, int tz);
bool can_step(EnemyType type, int from_x, int from_z, int to_x, int to_z);
bool place_free(EnemyType type, float x, float z);              // o corpo inteiro cabe
int crowding(EnemyType type, float x, float z);                 // pontos do corpo que nao cabem; -1 = nem se pisa
bool path_clear(EnemyType type, float x0, float z0, float x1, float z1);    // da' para ir reto
bool sight_clear(Vector3 from, Vector3 to);                     // nada entre os dois pontos
// Leva a criatura na direcao de (x, z) a `speed` m/s, contornando o que houver. Falso = chegou.
bool steer_to(Creature& c, float x, float z, float speed, float dt);
// Anda na direcao dada, com inercia e parede. Devolve falso se bateu.
bool advance(Creature& c, float want_x, float want_z, float dt, bool own_inertia = true);
void turn_to(Creature& c, float yaw, float rate, float dt);
void settle_height(Creature& c, float dt);
void nav_begin_frame();                     // renova o orcamento de rotas do quadro
void nav_reset();

// ---- brain.cpp ----
void make_noise(float x, float z, float radius);
void alert_creature(Creature& c);           // descobre o jogador ja'
void think(Creature& c, float dt);
void send_away(Creature& c);                // para de lutar e vai embora de vez
bool watch_trapped(Creature& c, float dt);  // verdadeiro = sem passagem ate' o jogador ha' tempo demais
void feed_body(Creature& c, float dt);
void brain_begin_frame(float dt);           // o que o jogador esta' fazendo de barulho
void brain_end_frame();
const CreatureTarget& mission_target();
bool after_object(const Creature& c);       // o alvo dela agora e' o objeto da missao
bool player_hidden();                       // respiro depois de renascer
void brain_reset();

// ---- combat.cpp ----
void start_attack(Creature& c, Act act, float wind, float hit, float rest);
void cancel_attack(Creature& c);
bool advance_attack(Creature& c, float dt);         // verdadeiro enquanto ha' golpe em curso
bool player_in_reach(const Creature& c, float reach, float cone);
void hurt_player(int damage, float from_x, float from_z, const char* who, float push);
struct RayHit { float distance; Part part; int bone; };
bool ray_hits(const Creature& c, Vector3 origin, Vector3 way, float reach, float margin, RayHit& out);
// Aplica um dano ja' calculado. Devolve verdadeiro se ela morreu (e saiu de g_creatures).
bool wound(size_t index, int damage, Vector3 at, Vector3 way, float push, Part part, int bone);
void sound_at(void (*play)(float, float), float pitch, float x, float z);
void combat_update(float dt);
void combat_reset();
void combat_collect_lights(std::vector<Light2D>& lights);
void draw_shots(bool glow);

struct Corpse {
    Creature creature;
    float time = 0.0f;
    float sink = 0.0f;                      // quanto ja' afundou na areia
};
extern std::vector<Corpse> g_corpses;
void corpses_update(float dt);

// ---- draw.cpp ----
extern std::vector<Creature> g_statues;     // desenhadas como estao: as folhas de quadros da verificacao

// ---- projectiles.cpp ----
void launch(const Creature& c, Vector3 from, Vector3 target);
void projectiles_update(float dt);
void draw_projectiles(bool glow);

// ---- groups.cpp ----
void wild_spawns_update(float dt);
bool find_spawn_place(EnemyType type, float x, float z, float near_radius, float far_radius, bool hidden, float& out_x, float& out_z);
bool player_could_see(float x, float z, float height);
bool player_sees(const Creature& c);
void report_kill(const Creature& c);
void nests_update(float dt);
bool nest_ray(Vector3 origin, Vector3 way, float reach, float& distance, size_t& index);
void wound_nest(size_t index, int damage, Vector3 at);
void draw_nests(gfx::Pass pass);
void groups_reset();

// ---- boss.cpp ----
void boss_think(Creature& c, float dt);     // no lugar de think() para o Guardiao
void boss_feed_body(Creature& c, BodyInput& input);
float boss_damage(Creature& c, Part part, int bone, float raw, bool& weak);    // dano que passa pelas placas
void boss_died(const Creature& c);
void boss_update(float dt);
void boss_draw(gfx::Pass pass);
void boss_collect_lights(std::vector<Light2D>& lights);
void boss_clear();

// ---- fx.cpp ----
void fx_sparks(Vector3 at, Vector3 way, int count, float speed, Vector3 color);
void fx_chips(Vector3 at, Vector3 way, int count, float size, Vector3 color);
void fx_smoke(Vector3 at, Vector3 way, float size, float life, float alpha);
void fx_dust(Vector3 at, float size, int count, float speed);
void fx_flash(Vector3 at, float radius, Vector3 color, float life);
void fx_ring(Vector3 at, float radius, int chunks);
void fx_scorch(Vector3 at, float size);
void fx_shake(float amount, Vector3 at);    // tremor de camera, some com a distancia
void fx_update(float dt);
void fx_draw(bool glow);
void fx_reset();
void soft_disc(Vector3 center, float radius, Vector3 color, float alpha);           // de frente para a camera
void ground_disc(Vector3 center, float radius, Vector3 color, float alpha);         // deitado
void ground_ring(float x, float z, float radius, float width, Vector3 color, float alpha, float lift);

}  // namespace creatures
