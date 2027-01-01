#include "creatures/internal.h"

#include "audio.h"
#include "player_physics.h"
#include "raymath.h"
#include "render_primitives.h"
#include "session_state.h"
#include "terrain_surface.h"
#include "world.h"

std::vector<CreatureProjectile> g_creature_projectiles;
SESSION_STATE(g_creature_projectiles);

// Dardo do Espreitador e carga do Bruto: a mesma conta, com e sem gravidade.
namespace creatures {
namespace {

constexpr size_t kMaxProjectiles = 48;      // rede de seguranca, nao ritmo
constexpr float kPlayerRadius = 0.55f;      // folga do torso: nem passa de raspao, nem persegue
constexpr float kMortarBlast = 2.4f;

void burst(const CreatureProjectile& p) {
    const Vector3 at{p.x, p.y, p.z}, color{p.r, p.g, p.b};
    if (p.blast <= 0.0f) {
        fx_flash(at, 0.22f, color, 0.12f);
        fx_sparks(at, {0.0f, 0.6f, 0.0f}, 7, 3.0f, color);
        fx_smoke(at, {}, 0.12f, 0.7f, 0.22f);
        return;
    }
    const Vector3 floor{p.x, ground_height(p.x, p.z), p.z};
    fx_flash(at, 0.9f, color, 0.18f);
    fx_sparks(at, {0.0f, 1.0f, 0.0f}, 16, 6.0f, color);
    fx_ring(floor, 1.6f, 14);
    fx_dust(floor, 0.8f, 10, 2.6f);
    fx_scorch(floor, 1.1f);
    fx_shake(0.45f, floor);
    sound_at(play_creature_stomp_sound, 1.5f, p.x, p.z);
}

}  // namespace

// Mira onde o jogador ESTA', sem prever o movimento: e' o que torna o tiro desviavel.
void launch(const Creature& c, Vector3 from, Vector3 target) {
    if (g_creature_projectiles.size() >= kMaxProjectiles) return;
    const EnemyArchetype& a = enemy_archetype(c.type);
    const float dx = target.x - from.x, dz = target.z - from.z, flat = std::max(std::hypot(dx, dz), 0.05f);
    const float flight = flat/std::max(a.projectile_speed, 1.0f);
    CreatureProjectile p{};
    p.x = from.x;
    p.y = from.y;
    p.z = from.z;
    p.vx = dx/flight;
    p.vz = dz/flight;
    // Balistica exata para essa velocidade horizontal; com gravidade 0 da' o tiro reto.
    p.vy = ((target.y - from.y) + 0.5f*a.projectile_gravity*flight*flight)/flight;
    p.gravity = a.projectile_gravity;
    p.radius = a.projectile_radius;
    p.damage = a.ranged_damage;
    p.life = flight*2.4f + 1.0f;
    p.r = a.eye_r;
    p.g = a.eye_g;
    p.b = a.eye_b;
    p.spin = random_between(0.0f, 2.0f*PI);
    p.shooter = a.name;
    p.blast = a.projectile_gravity > 0.0f ? kMortarBlast : 0.0f;
    p.mark_x = target.x;
    p.mark_z = target.z;
    p.mark_y = ground_height(target.x, target.z);
    g_creature_projectiles.push_back(p);
}

void projectiles_update(float dt) {
    for (size_t i = 0; i < g_creature_projectiles.size();) {
        CreatureProjectile& p = g_creature_projectiles[i];
        p.vy -= p.gravity*dt;
        p.x += p.vx*dt;
        p.y += p.vy*dt;
        p.z += p.vz*dt;
        p.life -= dt;
        p.spin += 9.0f*dt;
        const float dx = p.x - g_player.pos.x, dz = p.z - g_player.pos.y, dy = p.y - (g_player.pos_y + 0.90f);
        const float touch = p.radius + kPlayerRadius;
        const bool struck = dx*dx + dz*dz <= touch*touch && std::fabs(dy) <= 1.05f;
        bool gone = p.life <= 0.0f || struck;
        if (!gone && g_world) {
            const int tx = world_to_tile(p.x), tz = world_to_tile(p.z);
            gone = !g_world->in_bounds(tx, tz) || p.y <= terrain_rest_y(*g_world, p.x, p.z);
        }
        if (!gone) {
            ++i;
            continue;
        }
        const CreatureProjectile hit = p;
        g_creature_projectiles[i] = g_creature_projectiles.back();
        g_creature_projectiles.pop_back();
        burst(hit);
        const float from_x = hit.x - hit.vx, from_z = hit.z - hit.vz;
        if (struck) {
            hurt_player(hit.damage, from_x, from_z, hit.shooter, hit.blast > 0.0f ? 4.0f : 1.0f);
        } else if (hit.blast > 0.0f) {
            // Quem ainda esta' perto de onde a carga caiu leva parte dela.
            const float d = std::hypot(dx, dz);
            if (d < hit.blast && std::fabs(g_player.pos_y - hit.y) < 1.6f)
                hurt_player(std::max(1, (int)std::lround((float)hit.damage*(1.0f - 0.6f*d/hit.blast))), hit.x, hit.z, hit.shooter, 3.0f);
        }
        if (g_creature_projectiles.empty()) return;     // o golpe pode ter matado e limpado tudo
    }
}

void draw_projectiles(bool glow) {
    if (!glow) {
        gfx::Emissive bright(2.4f);
        for (const CreatureProjectile& p : g_creature_projectiles) {
            const float yaw = std::atan2(p.vx, p.vz) + (p.blast > 0.0f ? p.spin*0.4f : 0.0f), r = p.radius;
            if (p.blast > 0.0f) render_sphere_3d(p.x, p.y, p.z, 0.75f*r, p.r, p.g*0.8f, p.b, 1.0f);
            else render_box_tilted_3d({p.x, p.y, p.z}, 0.35f*r, 0.35f*r, 4.2f*r, yaw, -std::atan2(p.vy, std::hypot(p.vx, p.vz)), p.r, p.g, p.b, 1.0f);
        }
        return;
    }
    for (const CreatureProjectile& p : g_creature_projectiles) {
        // Rastro: de onde vem e para onde vai.
        const float back = p.blast > 0.0f ? 0.16f : 0.09f;
        const Vec3 tail{p.x - p.vx*back, p.y - p.vy*back + 0.5f*p.gravity*back*back, p.z - p.vz*back};
        render_beam_3d(tail, {p.x, p.y, p.z}, 1.3f*p.radius, p.r, p.g, p.b, 0.22f);
        soft_disc({p.x, p.y, p.z}, 2.4f*p.radius, {p.r, p.g, p.b}, 0.42f);
        if (p.blast > 0.0f) {
            // Onde vai cair: o circulo aperta conforme ela desce.
            const float left = std::hypot(p.mark_x - p.x, p.mark_z - p.z)/std::max(std::hypot(p.vx, p.vz), 0.1f);
            ground_ring(p.mark_x, p.mark_z, p.blast*(0.55f + 0.45f*std::min(left, 1.0f)), 0.35f, {p.r, 0.6f*p.g, 0.4f*p.b}, 0.30f, 0.07f);
        }
    }
}

}  // namespace creatures
