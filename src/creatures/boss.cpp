#include "creatures/internal.h"

#include "audio.h"
#include "campaign/campaign.h"
#include "game_state.h"
#include "gfx/model.h"
#include "lighting.h"
#include "player_physics.h"
#include "raymath.h"
#include "render_primitives.h"
#include "session_state.h"
#include "ui/hud.h"
#include "world.h"

#include <array>
#include <string>

extern GameSettings g_settings;

// O Guardiao. Uma arena em volta de um ponto e tres fases:
//   1  pisa e varre com a cauda; as placas caem com o dano
//   2  carrega o nucleo de petalas abertas: ou o jogador o interrompe a tiro, ou vem o feixe
//   3  sem placas e com o nucleo sempre exposto, investe
namespace creatures {

const gfx::Model& model_of(EnemyType type);     // draw.cpp

namespace {

constexpr float kArena = 28.0f;
constexpr float kFightReach = kArena + 14.0f;             // do centro da arena; alem disso ele nao ataca
constexpr float kEnterSeconds = 4.6f, kRiseSeconds = 2.8f, kChangeSeconds = 3.0f;
constexpr float kPhase2 = 0.68f, kPhase3 = 0.36f;       // vida em que cada fase comeca
constexpr int kPlateHp = 150;
constexpr float kWaveSpeed = 9.0f, kWaveReach = 17.0f, kWaveWidth = 1.1f;
constexpr float kBeamSpeed = 4.3f;                       // menos que os 4,8 do jogador: da' para correr dele
constexpr int kInterrupt = 420;                          // dano no nucleo que corta a carga

// Tempos (preparar, bater, recompor) e dano de cada golpe, por fase.
struct Move { Act act; float wind[3], hit[3], rest[3]; int damage; };
const Move kStomp{Act::Stomp, {1.10f, 1.00f, 0.85f}, {0.55f, 0.55f, 0.50f}, {1.10f, 1.00f, 0.75f}, 24};
const Move kSweep{Act::Sweep, {0.90f, 0.85f, 0.75f}, {0.55f, 0.55f, 0.50f}, {0.90f, 0.85f, 0.65f}, 18};
const Move kBeam{Act::Beam, {3.60f, 3.60f, 3.00f}, {2.80f, 2.80f, 2.40f}, {1.80f, 1.80f, 1.40f}, 9};
const Move kLunge{Act::Rush, {0.95f, 0.95f, 0.95f}, {1.30f, 1.30f, 1.30f}, {1.25f, 1.25f, 1.25f}, 26};
constexpr int kWaveDamage = 12;

struct Wave { float x, z, radius; bool spent; float dust = 0.0f; };
struct Plate {
    int index;
    anim::Joint joint;
    Vector3 velocity, spin;
    float time;
};
struct Boss {
    BossStage stage = BossStage::None;
    int phase = 0;
    float time = 0.0f;
    float x = 0.0f, z = 0.0f;
    int group = 0;
    unsigned lost = 0;                      // bit por placa solta
    std::array<int, 6> plate_hp{};
    float attack_wait = 0.0f, beam_wait = 0.0f, call_wait = 0.0f, beam_tick = 0.0f, stagger = 0.0f;
    int charge_damage = 0;
    float beam_x = 0.0f, beam_z = 0.0f;
    bool beaming = false, roared = false, calling = false;
    float open = 0.0f;
    std::vector<Wave> waves;
    std::vector<Plate> plates;
};
Boss s_boss;
SESSION_STATE(s_boss);

bool player_outside() { return std::hypot(g_player.pos.x - s_boss.x, g_player.pos.y - s_boss.z) > kFightReach; }
bool fighting_stage() { return s_boss.stage == BossStage::Fighting; }
int phase_index() { return std::clamp(s_boss.phase, 1, 3) - 1; }
Creature* guardian() {
    for (Creature& c : g_creatures)
        if (c.type == EnemyType::Guardian && !c.gone) return &c;
    return nullptr;
}

void enter(BossStage stage) {
    s_boss.stage = stage;
    s_boss.time = 0.0f;
    s_boss.roared = false;
    s_boss.beaming = false;
}

void begin(Creature& c, const Move& move) {
    const int i = phase_index();
    start_attack(c, move.act, move.wind[i], move.hit[i], move.rest[i]);
}

// A placa se solta inteira e cai com peso.
void drop_plate(const Creature& c, int index) {
    if (s_boss.lost >> index & 1u) return;
    s_boss.lost |= 1u << index;
    const Rig* rig = c.body.rig();
    if (!c.body.ready()) return;
    const int bone = rig->bone(("plate" + std::to_string(index)).c_str());
    if (bone < 0) return;
    Plate plate{};
    plate.index = index;
    plate.joint = c.body.bones()[bone];
    plate.joint.position = Vector3Add(plate.joint.position, c.body.origin());
    const float side = index%2 == 0 ? 1.0f : -1.0f;
    const Vector3 out{side*std::sin(c.yaw), 0.0f, -side*std::cos(c.yaw)};
    plate.velocity = {2.4f*out.x + random_between(-0.6f, 0.6f), 2.6f, 2.4f*out.z + random_between(-0.6f, 0.6f)};
    plate.spin = {random_between(-90.0f, 90.0f), random_between(-60.0f, 60.0f), random_between(-90.0f, 90.0f)};
    s_boss.plates.push_back(plate);
    fx_sparks(plate.joint.position, out, 18, 6.0f, {1.0f, 0.65f, 0.28f});
    fx_smoke(plate.joint.position, out, 0.5f, 1.6f, 0.25f);
    fx_shake(0.3f, plate.joint.position);
    sound_at(play_creature_hit_armored_sound, 0.5f, c.x, c.z);
}

// O chefe chama Rastejadores, mas nunca junta mais de quatro.
void call_crawlers() {
    const int wanted = std::min(g_settings.difficulty >= 2 ? 3 : 2, 4 - creatures_alive(s_boss.group));
    for (int i = 0; i < wanted; ++i) {
        float x = 0.0f, z = 0.0f;
        if (!find_spawn_place(EnemyType::Crawler, s_boss.x, s_boss.z, 0.6f*kArena, 1.3f*kArena, true, x, z) &&
            !find_spawn_place(EnemyType::Crawler, s_boss.x, s_boss.z, kArena, 1.6f*kArena, false, x, z)) return;
        Creature ally = make_creature(EnemyType::Crawler, x, z);
        ally.group = s_boss.group;
        ally.hunting = true;
        g_creatures.push_back(ally);
    }
}

void roar(const Creature& c) {
    sound_at(play_creature_howl_sound, 0.45f, c.x, c.z);
    fx_shake(0.6f, {c.x, c.y, c.z});
}

// ---- Golpes. Chamados a cada quadro do golpe em curso. ----

void run_stomp(Creature& c, float dt) {
    Attack& attack = c.attack;
    if (attack.stage == Attack::Stage::Wind) {
        if (attack.time < 0.6f*attack.wind) {
            // A pata desce onde o jogador esta', dentro do que a perna alcanca.
            const float dx = g_player.pos.x - c.x, dz = g_player.pos.y - c.z, cy = std::cos(c.yaw), sy = std::sin(c.yaw);
            const float ahead = std::clamp(dx*cy + dz*sy, 2.8f, 5.8f), left = dx*sy - dz*cy;
            if (attack.time < 0.15f) attack.side = left >= 0.0f ? 0 : 1;
            const float out = std::clamp(attack.side == 0 ? left : -left, 1.2f, 4.2f)*(attack.side == 0 ? 1.0f : -1.0f);
            attack.aim_x = c.x + ahead*cy + out*sy;
            attack.aim_z = c.z + ahead*sy - out*cy;
            turn_to(c, std::atan2(dz, dx), 0.5f*enemy_archetype(c.type).turn_rate, dt);
        }
        return;
    }
    if (attack.stage != Attack::Stage::Hit || attack.landed || attack.time < 0.45f*attack.hit) return;
    attack.landed = true;
    const Vector3 at{attack.aim_x, ground_height(attack.aim_x, attack.aim_z), attack.aim_z};
    s_boss.waves.push_back({at.x, at.z, 1.2f, false});
    fx_dust(at, 1.3f, 18, 5.0f);
    fx_ring(at, 2.4f, 22);
    fx_shake(1.0f, at);
    sound_at(play_creature_stomp_sound, 0.7f, at.x, at.z);
    if (std::hypot(g_player.pos.x - at.x, g_player.pos.y - at.z) < 2.4f && g_player.pos_y - at.y < 2.5f) {
        s_boss.waves.back().spent = true;           // quem levou o pisao nao leva tambem a onda
        hurt_player(kStomp.damage, at.x, at.z, enemy_archetype(c.type).name, 9.0f);
    }
}

void run_sweep(Creature& c) {
    Attack& attack = c.attack;
    if (attack.stage != Attack::Stage::Hit || attack.landed || attack.time < 0.35f*attack.hit) return;
    attack.landed = true;
    const float back_x = c.x - 5.0f*std::cos(c.yaw), back_z = c.z - 5.0f*std::sin(c.yaw);
    fx_dust({back_x, ground_height(back_x, back_z), back_z}, 1.0f, 14, 4.5f);
    sound_at(play_creature_stomp_sound, 1.1f, back_x, back_z);
    if (distance_to(c, g_player.pos.x, g_player.pos.y) < 9.0f && facing(c, g_player.pos.x, g_player.pos.y) < 0.25f && g_player.pos_y - c.y < 2.2f)
        hurt_player(kSweep.damage, c.x, c.z, enemy_archetype(c.type).name, 11.0f);
}

// Onde o feixe para: no chao ou, com uma petala da arena no caminho, na pedra.
struct BeamEnd { Vector3 at; bool covered; };
BeamEnd beam_end(const Creature& c) {
    const Vec3 floor{s_boss.beam_x, ground_height(s_boss.beam_x, s_boss.beam_z), s_boss.beam_z};
    const Vec3 core = c.body.ready() ? v3(c.body.at(c.body.rig()->core).position) : Vec3{c.x, c.y + 5.0f, c.z};
    Vec3 end = floor;
    const bool covered = campaign::petal_stops(core, floor, end);
    return {v3(end), covered};
}

// Ele nao desvia das petalas: a que encosta nele vem abaixo.
void knock_petals(const Creature& c) {
    Vec3 at{};
    if (!campaign::petal_falls(c.x, c.z, 3.4f, at)) return;
    fx_dust({at.x, at.y + 0.5f, at.z}, 1.8f, 26, 5.5f);
    fx_shake(0.8f, v3(at));
    const SoundFrom here(at.x, at.z);
    play_world_sound(WorldSound::RockBreak);
}

void run_beam(Creature& c, float dt) {
    Attack& attack = c.attack;
    const float turn = enemy_archetype(c.type).turn_rate;
    if (attack.stage == Attack::Stage::Wind) {
        turn_to(c, std::atan2(g_player.pos.y - c.z, g_player.pos.x - c.x), 0.6f*turn, dt);
        if (s_boss.charge_damage < kInterrupt) {
            // Comeca ao lado do jogador e varre na direcao dele.
            const float side = attack.side == 0 ? 1.0f : -1.0f, d = std::max(distance_to(c, g_player.pos.x, g_player.pos.y), 1.0f);
            const float ux = (g_player.pos.x - c.x)/d, uz = (g_player.pos.y - c.z)/d, reach = std::max(d, 7.0f);
            s_boss.beam_x = c.x + reach*ux - 8.0f*side*uz;
            s_boss.beam_z = c.z + reach*uz + 8.0f*side*ux;
            return;
        }
        // Nucleo ferido na hora da carga: ela se perde e ele cambaleia de peito aberto.
        cancel_attack(c);
        s_boss.stagger = 2.8f;
        c.body.hurt({std::cos(c.yaw), 0.0f, std::sin(c.yaw)}, 1.2f, c.body.rig()->head);
        const Vector3 core = c.body.ready() ? c.body.at(c.body.rig()->core).position : Vector3{c.x, c.y + 5.0f, c.z};
        fx_flash(core, 2.2f, {1.0f, 0.6f, 0.25f}, 0.30f);
        fx_sparks(core, {std::cos(c.yaw), 0.4f, std::sin(c.yaw)}, 40, 9.0f, {1.0f, 0.62f, 0.25f});
        fx_smoke(core, {std::cos(c.yaw), 0.4f, std::sin(c.yaw)}, 0.8f, 2.4f, 0.3f);
        fx_shake(0.5f, core);
        sound_at(play_creature_hit_weak_sound, 0.45f, c.x, c.z);
        return;
    }
    s_boss.beaming = attack.stage == Attack::Stage::Hit;
    if (!s_boss.beaming) return;
    const float dx = g_player.pos.x - s_boss.beam_x, dz = g_player.pos.y - s_boss.beam_z, d = std::hypot(dx, dz);
    const float pace = kBeamSpeed*(0.9f + 0.1f*campaign::difficulty().damage)*dt;
    if (d > 0.05f) {
        s_boss.beam_x += dx/d*std::min(pace, d);
        s_boss.beam_z += dz/d*std::min(pace, d);
    }
    turn_to(c, std::atan2(s_boss.beam_z - c.z, s_boss.beam_x - c.x), turn, dt);
    s_boss.beam_tick -= dt;
    if (s_boss.beam_tick > 0.0f) return;
    s_boss.beam_tick = 0.30f;
    const auto [at, covered] = beam_end(c);
    fx_sparks(at, {0.0f, 1.0f, 0.0f}, 7, 5.0f, {1.0f, 0.62f, 0.25f});
    fx_smoke(at, {0.0f, 1.0f, 0.0f}, 0.4f, 1.4f, 0.28f);
    if (!covered) fx_scorch(at, 0.8f);
    fx_shake(0.15f, at);
    if (covered) {
        const SoundFrom here(at.x, at.z);
        play_world_sound(WorldSound::Spark);
    } else if (d < 1.3f && g_player.pos_y - at.y < 2.0f) {
        hurt_player(kBeam.damage, at.x, at.z, enemy_archetype(c.type).name, 2.0f);
    }
}

void run_lunge(Creature& c, float dt) {
    Attack& attack = c.attack;
    const float want = std::atan2(g_player.pos.y - c.z, g_player.pos.x - c.x);
    if (attack.stage == Attack::Stage::Wind) {
        if (attack.time < 0.7f*attack.wind) turn_to(c, want, 1.6f*enemy_archetype(c.type).turn_rate, dt);
        return;
    }
    if (attack.stage != Attack::Stage::Hit) return;
    const float ramp = std::min(1.0f, attack.time/0.30f)*(1.0f - 0.6f*smooth01(0.75f, 1.0f, attack.time/attack.hit));
    const bool free = advance(c, 9.0f*ramp*std::cos(c.yaw), 9.0f*ramp*std::sin(c.yaw), dt, false);
    // Nao sai da arena.
    if (!free || std::hypot(c.x - s_boss.x, c.z - s_boss.z) > kArena) attack.time = std::max(attack.time, attack.hit - 0.05f);
    if (attack.landed || distance_to(c, g_player.pos.x, g_player.pos.y) > 4.4f || facing(c, g_player.pos.x, g_player.pos.y) < 0.2f || g_player.pos_y - c.y > 4.0f) return;
    attack.landed = true;
    hurt_player(kLunge.damage, c.x, c.z, enemy_archetype(c.type).name, 12.0f);
}

void choose_attack(Creature& c) {
    const float d = distance_to(c, g_player.pos.x, g_player.pos.y), front = facing(c, g_player.pos.x, g_player.pos.y);
    const float pause = s_boss.phase == 1 ? 1.5f : (s_boss.phase == 2 ? 1.1f : 0.7f);
    s_boss.attack_wait = pause + random_between(0.0f, 0.8f);
    if (s_boss.phase >= 2 && s_boss.beam_wait <= 0.0f && front > 0.3f) {
        s_boss.beam_wait = s_boss.phase == 2 ? 9.0f : 17.0f;
        s_boss.charge_damage = 0;
        begin(c, kBeam);
    } else if (front < 0.0f && d < 9.5f) {
        begin(c, kSweep);
    } else if (s_boss.phase == 3 && d > 6.0f && d < 20.0f && front > 0.75f && rng_next_f01() < 0.65f) {
        begin(c, kLunge);
    } else if (d < 15.0f && front > 0.25f) {
        begin(c, kStomp);
    } else {
        s_boss.attack_wait = 0.3f;
    }
}

void fight(Creature& c, float dt) {
    const EnemyArchetype& a = enemy_archetype(c.type);
    s_boss.attack_wait -= dt;
    s_boss.beam_wait -= dt;
    s_boss.call_wait -= dt;
    s_boss.stagger = std::max(0.0f, s_boss.stagger - dt);
    s_boss.beaming = false;
    const float life = (float)c.hp/(float)c.max_hp;
    const int phase = life > kPhase2 ? 1 : (life > kPhase3 ? 2 : 3);
    if (phase > s_boss.phase) {
        cancel_attack(c);
        s_boss.phase = phase;
        s_boss.stagger = 0.0f;
        enter(BossStage::Changing);
        start_attack(c, Act::Howl, 0.9f, 1.5f, 0.6f);
        return;
    }
    if (s_boss.stagger > 0.0f) {
        advance(c, 0.0f, 0.0f, dt);
        return;
    }
    if (advance_attack(c, dt)) {
        switch (c.attack.act) {
            case Act::Stomp: run_stomp(c, dt); break;
            case Act::Sweep: run_sweep(c); break;
            case Act::Beam:  run_beam(c, dt); break;
            case Act::Rush:  run_lunge(c, dt); break;
            default: break;
        }
        if (c.attack.act != Act::Rush || c.attack.stage != Attack::Stage::Hit) advance(c, 0.0f, 0.0f, dt);
        return;
    }
    if (s_boss.phase >= 2 && s_boss.call_wait <= 0.0f) {
        s_boss.call_wait = 24.0f;
        s_boss.calling = true;              // nascem em boss_update(): aqui a lista cresceria debaixo de `c`
    }
    const bool outside = player_outside();
    if (s_boss.attack_wait <= 0.0f && !player_hidden() && !outside) {
        choose_attack(c);
        if (c.attack.act != Act::None) return;
    }
    // Persegue, sem passar da borda da arena.
    float x = outside ? s_boss.x : g_player.pos.x, z = outside ? s_boss.z : g_player.pos.y;
    const float from_center = std::hypot(x - s_boss.x, z - s_boss.z), edge = kArena - 5.0f;
    if (from_center > edge) {
        x = s_boss.x + (x - s_boss.x)*edge/from_center;
        z = s_boss.z + (z - s_boss.z)*edge/from_center;
    }
    const float d = distance_to(c, g_player.pos.x, g_player.pos.y), pace = a.chase_speed*(s_boss.phase == 3 ? 1.7f : 1.0f);
    if (d > 6.5f || outside) steer_to(c, x, z, pace, dt);
    else advance(c, 0.0f, 0.0f, dt);
    turn_to(c, std::atan2(g_player.pos.y - c.z, g_player.pos.x - c.x), a.turn_rate*(s_boss.phase == 3 ? 1.4f : 1.0f), dt);
}

void show_bar(const Creature* c) {
    if (!c || s_boss.stage == BossStage::None) {
        ui::campanha_chefe(nullptr);
        return;
    }
    ui::Chefe bar;
    bar.nome = enemy_archetype(EnemyType::Guardian).name;
    bar.vida = std::clamp((float)c->hp/(float)c->max_hp, 0.0f, 1.0f);
    bar.fase = std::max(s_boss.phase, 1);
    ui::campanha_chefe(&bar);
}

}  // namespace

void boss_think(Creature& c, float dt) {
    s_boss.time += dt;
    c.state = Creature::State::Chasing;
    if (s_boss.stage == BossStage::Entering) {
        // Sobe da areia, tremendo o chao, e ruge.
        if (s_boss.time < kRiseSeconds) {
            if (std::fmod(s_boss.time, 0.18f) < dt) {
                const float a = random_between(0.0f, 2.0f*PI), x = c.x + 3.4f*std::cos(a), z = c.z + 3.4f*std::sin(a);
                fx_dust({x, ground_height(x, z), z}, 1.1f, 6, 2.2f);
                fx_shake(0.4f, {c.x, c.y, c.z});
            }
            if (!s_boss.roared) sound_at(play_creature_stomp_sound, 0.5f, c.x, c.z);
            s_boss.roared = true;
        } else if (c.attack.act == Act::None) {
            start_attack(c, Act::Howl, 0.25f, 1.1f, 0.4f);
            roar(c);
        }
        advance_attack(c, dt);
        if (s_boss.time >= kEnterSeconds) {
            cancel_attack(c);
            s_boss.phase = 1;
            s_boss.attack_wait = 1.2f;
            enter(BossStage::Fighting);
        }
    } else if (s_boss.stage == BossStage::Changing) {
        advance_attack(c, dt);
        advance(c, 0.0f, 0.0f, dt);
        if (!s_boss.roared && s_boss.time > 0.9f) {
            s_boss.roared = true;
            roar(c);
            if (s_boss.phase == 3)
                for (int i = 0; i < 6; ++i) drop_plate(c, i);
            const float d = std::max(distance_to(c, g_player.pos.x, g_player.pos.y), 0.5f);
            if (d < 12.0f) {                    // o rugido empurra, sem ferir
                g_player.vel.x += 9.0f*(g_player.pos.x - c.x)/d;
                g_player.vel.y += 9.0f*(g_player.pos.y - c.z)/d;
            }
        }
        if (s_boss.time >= kChangeSeconds) {
            s_boss.attack_wait = 0.8f;
            s_boss.beam_wait = s_boss.phase == 2 ? 1.0f : 9.0f;
            s_boss.call_wait = 2.0f;
            enter(BossStage::Fighting);
        }
    } else if (fighting_stage()) {
        fight(c, dt);
        knock_petals(c);
    }
    // As petalas: abertas na carga, enquanto cambaleia e na fase final.
    const bool charging = c.attack.act == Act::Beam && (c.attack.stage != Attack::Stage::Rest || c.attack.time < 0.55f*c.attack.rest);
    const bool wide = s_boss.phase >= 3 || charging || s_boss.stagger > 0.0f;
    s_boss.open = std::clamp(s_boss.open + (wide ? dt/0.7f : -dt/0.6f), 0.0f, 1.0f);
}

void boss_feed_body(Creature& c, BodyInput& input) {
    input.lost_plates = s_boss.lost;
    input.open = s_boss.open;
    input.alert = 1.0f;
    input.looking = s_boss.stage != BossStage::Entering;
    if (s_boss.stage == BossStage::Entering) {
        const float t = std::clamp(s_boss.time/kRiseSeconds, 0.0f, 1.0f);
        input.buried = 1.0f - t*t*(3.0f - 2.0f*t);
    }
    if (c.attack.act == Act::Stomp) input.target = {c.attack.aim_x, ground_height(c.attack.aim_x, c.attack.aim_z), c.attack.aim_z};
}

float boss_damage(Creature& c, Part part, int bone, float raw, bool& weak) {
    weak = weak && s_boss.open > 0.45f;
    if (!fighting_stage()) {
        weak = false;
        return 1.0f;
    }
    // De onde ele nao alcanca, tambem nao se fere: senao dava para mata-lo sem risco nenhum.
    if (player_outside()) {
        weak = false;
        ui::avisar("Longe demais para ferir o Guardião. Chegue mais perto.", ui::TipoAviso::Aviso);
        return 1.0f;
    }
    if (weak) {
        const float dealt = 1.75f*raw;
        if (c.attack.act == Act::Beam && c.attack.stage == Attack::Stage::Wind) s_boss.charge_damage += (int)dealt;
        return dealt;
    }
    const float body = std::max(1.0f, raw - (float)enemy_archetype(c.type).defense);
    if (part == Part::Shield && c.body.ready()) {
        const std::string& name = c.body.rig()->skeleton.names[(size_t)bone];
        if (name.rfind("plate", 0) == 0) {
            const int index = std::clamp(name.back() - '0', 0, 5);
            s_boss.plate_hp[(size_t)index] -= (int)raw;
            if (s_boss.plate_hp[(size_t)index] <= 0) drop_plate(c, index);
            return 0.8f*body;
        }
        return 0.6f*body;                       // petala fechada
    }
    return body;
}

void boss_died(const Creature& c) {
    enter(BossStage::Dying);
    s_boss.waves.clear();
    s_boss.open = 1.0f;
    for (Creature& other : g_creatures)
        if (other.group == s_boss.group) send_away(other);      // sem o chefe, os que ele chamou fogem de vez
    fx_shake(0.8f, {c.x, c.y, c.z});
    ui::avisar(std::string(enemy_archetype(c.type).name) + " caiu.");
}

void boss_update(float dt) {
    if (s_boss.calling && fighting_stage()) call_crawlers();
    s_boss.calling = false;
    for (size_t i = 0; i < s_boss.waves.size();) {
        Wave& wave = s_boss.waves[i];
        const float before = wave.radius;
        wave.radius += kWaveSpeed*dt;
        const float d = std::hypot(g_player.pos.x - wave.x, g_player.pos.y - wave.z);
        // Quem esta' no ar deixa a onda passar por baixo.
        const bool low = g_player.pos_y - ground_height(g_player.pos.x, g_player.pos.y) < 0.45f;
        if (!wave.spent && low && d > before - 0.5f*kWaveWidth && d < wave.radius + 0.5f*kWaveWidth) {
            wave.spent = true;
            hurt_player(kWaveDamage, wave.x, wave.z, enemy_archetype(EnemyType::Guardian).name, 6.0f);
            if (s_boss.waves.size() <= i) return;       // a morte do jogador pode ter encerrado a luta
        }
        for (wave.dust += 240.0f*dt; wave.dust >= 1.0f; wave.dust -= 1.0f) {
            const float a = random_between(0.0f, 2.0f*PI), x = wave.x + wave.radius*std::cos(a), z = wave.z + wave.radius*std::sin(a);
            fx_dust({x, ground_height(x, z), z}, 0.45f, 1, 0.8f);
        }
        if (wave.radius > kWaveReach) s_boss.waves.erase(s_boss.waves.begin() + (long)i);
        else ++i;
    }
    for (size_t i = 0; i < s_boss.plates.size();) {
        Plate& plate = s_boss.plates[i];
        plate.time += dt;
        const float floor = ground_height(plate.joint.position.x, plate.joint.position.z) + 0.25f;
        if (plate.joint.position.y > floor || plate.velocity.y > 0.0f) {
            plate.velocity.y -= 9.8f*dt;
            plate.joint.position = Vector3Add(plate.joint.position, Vector3Scale(plate.velocity, dt));
            plate.joint.rotation = QuaternionNormalize(QuaternionMultiply(anim::from_degrees(Vector3Scale(plate.spin, dt)), plate.joint.rotation));
            if (plate.joint.position.y <= floor) {
                plate.joint.position.y = floor;
                fx_dust(plate.joint.position, 0.6f, 7, 1.8f);
                sound_at(play_creature_stomp_sound, 1.3f, plate.joint.position.x, plate.joint.position.z);
                plate.velocity = plate.velocity.y < -4.0f ? Vector3{0.3f*plate.velocity.x, -0.18f*plate.velocity.y, 0.3f*plate.velocity.z} : Vector3{};
                plate.spin = Vector3Scale(plate.spin, 0.25f);
            }
        }
        if (plate.time > 45.0f) s_boss.plates.erase(s_boss.plates.begin() + (long)i);
        else ++i;
    }
    if (s_boss.stage == BossStage::None || s_boss.stage == BossStage::Dead) return;
    const Creature* c = guardian();
    if (s_boss.stage == BossStage::Dying) {
        s_boss.time += dt;
        if (s_boss.time > 5.0f) {
            enter(BossStage::Dead);
            show_bar(nullptr);
        }
        return;
    }
    if (!c) {
        boss_clear();
        return;
    }
    show_bar(c);
    // Cada pata que pousa se sente.
    const int landed = c->body.landed();
    for (int i = 0; i < 4; ++i) {
        if (!(landed >> i & 1)) continue;
        const Vector3 at = c->body.gait().foot(i).plant;
        fx_dust(at, 0.7f, 7, 1.8f);
        fx_shake(0.28f, at);
        sound_at(play_creature_stomp_sound, 0.95f, at.x, at.z);
    }
}

void boss_draw(gfx::Pass pass) {
    if (pass != gfx::Pass::Transparent) {
        // Placa caida: o mesmo modelo, com todos os outros ossos fora do mundo.
        const gfx::Model& model = model_of(EnemyType::Guardian);
        const Rig& rig = rig_of(EnemyType::Guardian);
        if (!model.ready() || !rig.ready) return;
        for (const Plate& plate : s_boss.plates) {
            if (!gfx::visible(plate.joint.position, 3.0f)) continue;
            anim::Joint bones[anim::kMaxBones];
            for (int i = 0; i < rig.skeleton.count(); ++i) bones[i].position = {0.0f, -4000.0f, 0.0f};
            const int bone = rig.bone(("plate" + std::to_string(plate.index)).c_str());
            if (bone < 0) continue;
            bones[bone].rotation = plate.joint.rotation;
            bones[bone].position = {0.0f, -1.6f*smooth01(38.0f, 45.0f, plate.time), 0.0f};
            gfx::ModelLook look;
            look.dust = 0.35f;
            look.scorch = 0.3f;
            look.glow = 0.0f;
            model.draw(pass, plate.joint.position, bones, look, std::min(1, model.levels() - 1));
        }
        return;
    }
    const Creature* c = guardian();
    for (const Wave& wave : s_boss.waves) {
        const float fade = 1.0f - smooth01(0.7f*kWaveReach, kWaveReach, wave.radius);
        ground_ring(wave.x, wave.z, wave.radius, 2.2f, {0.66f, 0.47f, 0.35f}, 0.50f*fade, 0.45f*fade);
    }
    if (!c) return;
    // Onde a pata vai cair: a sombra dela escurece e aperta.
    if (c->attack.act == Act::Stomp && c->attack.stage == Attack::Stage::Wind) {
        const float t = c->attack.time/c->attack.wind;
        const Vector3 at{c->attack.aim_x, ground_height(c->attack.aim_x, c->attack.aim_z) + 0.06f, c->attack.aim_z};
        ground_disc(at, 3.6f - 1.2f*t, {0.03f, 0.02f, 0.02f}, 0.75f*t);
    }
    gfx::begin_glow();
    if (c->body.ready()) {
        const Vector3 core = c->body.at(c->body.rig()->core).position;
        const bool winding = c->attack.act == Act::Beam && c->attack.stage == Attack::Stage::Wind;
        const float charge = winding ? c->attack.time/c->attack.wind : 0.0f;
        if (s_boss.open > 0.05f) soft_disc(core, 1.0f + 1.5f*charge, {1.0f, 0.55f, 0.20f}, 0.30f*s_boss.open + 0.40f*charge);
        if (winding) ground_ring(s_boss.beam_x, s_boss.beam_z, 1.3f, 0.5f, {1.0f, 0.45f, 0.15f}, 0.45f*charge, 0.06f);
        if (s_boss.beaming) {
            const BeamEnd end = beam_end(*c);
            const Vec3 to{end.at.x, end.at.y + 0.05f, end.at.z};
            const float flutter = 1.0f + 0.12f*std::sin(47.0f*c->attack.time);
            // Varias fitas, da larga e fraca a' fina e forte: a borda se dissolve.
            for (int i = 0; i < 6; ++i) {
                const float t = (float)i/5.0f;
                render_beam_3d(v3(core), to, (2.0f - 1.75f*t)*flutter, 1.0f, 0.42f + 0.40f*t, 0.12f + 0.42f*t, 0.10f + 0.45f*t*t);
            }
            soft_disc(core, 1.5f, {1.0f, 0.75f, 0.40f}, 0.8f);
            // Onde bate, o chao arde: o clarao cobre a ponta do feixe.
            if (!end.covered) ground_disc({to.x, to.y + 0.03f, to.z}, 2.6f*flutter, {1.0f, 0.50f, 0.18f}, 0.85f);
            soft_disc({to.x, to.y + 0.45f, to.z}, 1.9f*flutter, {1.0f, 0.62f, 0.28f}, 0.95f);
        }
    }
    gfx::end_glow();
}

void boss_collect_lights(std::vector<Light2D>& lights) {
    const Creature* c = guardian();
    if (!c || !c->body.ready()) return;
    const Vector3 core = c->body.at(c->body.rig()->core).position;
    if (s_boss.open > 0.1f) lights.push_back({core.x + 1.4f*std::cos(c->yaw), core.z + 1.4f*std::sin(c->yaw), core.y, 15.0f, 0.9f*s_boss.open, 1.0f, 0.55f, 0.20f, true, 7.0f});
    if (!s_boss.beaming) return;
    const Vector3 end = beam_end(*c).at;
    lights.push_back({end.x, end.z, end.y + 1.0f, 11.0f, 1.5f, 1.0f, 0.55f, 0.20f, true, 24.0f});
}

void boss_clear() {
    if (s_boss.stage != BossStage::None) ui::campanha_chefe(nullptr);
    s_boss = Boss{};
}

}  // namespace creatures

using namespace creatures;

int boss_crowding(float x, float z) { return g_world ? crowding(EnemyType::Guardian, x, z) : -1; }

bool boss_spawn(float x, float z, bool squeeze) {
    const int crowded = boss_crowding(x, z);
    if (guardian() || crowded < 0 || (crowded > 0 && !squeeze)) return false;
    boss_clear();
    s_boss.group = creatures_new_group();
    s_boss.x = x;
    s_boss.z = z;
    s_boss.plate_hp.fill(kPlateHp);
    enter(BossStage::Entering);
    Creature c = make_creature(EnemyType::Guardian, x, z);
    c.yaw = std::atan2(g_player.pos.y - z, g_player.pos.x - x);
    c.mission = true;
    g_creatures.push_back(c);
    return true;
}

BossStatus boss_state() {
    BossStatus status;
    status.stage = s_boss.stage;
    status.phase = s_boss.phase;
    status.x = s_boss.x;
    status.z = s_boss.z;
    status.arena_radius = kArena;
    status.core_open = s_boss.open > 0.45f && s_boss.stage == BossStage::Fighting;
    for (int i = 0; i < 6; ++i) status.plates += s_boss.stage != BossStage::None && !(s_boss.lost >> i & 1u) ? 1 : 0;
    if (const Creature* c = guardian()) status.life = (float)std::max(c->hp, 0)/(float)c->max_hp;
    return status;
}

void boss_reset() {
    const int group = s_boss.group;
    for (Creature& c : g_creatures) c.gone = c.gone || c.type == EnemyType::Guardian || (group != 0 && c.group == group);
    g_corpses.erase(std::remove_if(g_corpses.begin(), g_corpses.end(), [](const Corpse& corpse) { return corpse.creature.type == EnemyType::Guardian; }),
                    g_corpses.end());
    boss_clear();
}
