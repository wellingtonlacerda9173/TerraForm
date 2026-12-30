#include "lighting.h"

#include "math_core.h"          // Vec2, kPi, kHeightScale, compute_daylight, smoothstep01
#include "noise.h"              // lerp
#include "blocks.h"
#include "creatures.h"          // creatures_collect_lights
#include "terrain_surface.h"
#include "world.h"
#include "player_physics.h"
#include "player_visual.h"
#include "modules_building.h"   // g_modules
#include "game_state.h"         // kDayLength
#include "base_interior.h"      // kBaseLamps, base_interior_ambient
#include "base_exterior.h"      // kBaseFloods
#include "campaign/campaign.h"
#include "interiors.h"
#include "session_state.h"
#include "vehicle/rover.h"
#include "raymath.h"

#include <algorithm>
#include <cmath>

extern float g_day_time;
extern int g_base_x;
extern int g_base_y;

std::vector<Light2D> g_lights;
LightingSettings g_lighting;
bool g_debug_lights = false;
SESSION_STATE(g_lights);
SESSION_STATE(g_lighting);
SESSION_STATE(g_debug_lights);

namespace {

// Alcance da procura por cristal e lava em volta do jogador, em tiles. Nos ultimos kScanFade a luz
// some aos poucos, para nao acender de repente enquanto ele anda.
constexpr int kScanRadius = 44;
constexpr float kScanFade = 10.0f;

// Um lago de lava e' centenas de tiles: vira uma luz por quadrado deste lado, preso ao mundo.
constexpr int kLavaCell = 8;

Light2D module_light(const Module& mod) {
    Light2D light = {};
    light.x = (float)mod.x;
    light.y = (float)mod.y;
    auto set = [&](float r, float g, float b, float radius, float intensity, float flicker_speed) {
        light.r = r; light.g = g; light.b = b;
        light.radius = radius;
        light.intensity = intensity;
        light.flicker = flicker_speed > 0.0f;
        light.flicker_speed = flicker_speed;
    };
    switch (mod.type) {
        case Block::EnergyGenerator:   set(1.00f, 0.75f, 0.15f, 12.0f, 0.95f, 6.0f); break;
        case Block::SolarPanel:        set(0.30f, 0.50f, 0.90f,  5.0f, 0.35f, 0.0f); break;
        case Block::OxygenGenerator:   set(0.20f, 0.95f, 0.40f,  7.0f, 0.55f, 3.0f); break;
        case Block::TerraformerBeacon: set(0.85f, 0.25f, 0.95f, 15.0f, 0.90f, 2.0f); break;
        case Block::Greenhouse:        set(0.45f, 0.95f, 0.35f,  6.0f, 0.45f, 0.0f); break;
        case Block::CO2Factory:        set(0.90f, 0.50f, 0.20f,  8.0f, 0.60f, 4.0f); break;
        case Block::Habitat:           set(1.00f, 0.92f, 0.70f, 10.0f, 0.75f, 0.0f); break;
        case Block::Workshop:          set(0.90f, 0.85f, 0.60f,  8.0f, 0.65f, 8.0f); break;
        case Block::WaterExtractor:    set(0.30f, 0.70f, 1.00f,  5.0f, 0.40f, 0.0f); break;
        default: break;
    }
    return light;
}

// Luminaria da tabela da base: o raio dela e' o da poca no chao, a luz esta la' em cima.
Light2D lamp_light(float x, float z, float floor_y, float height, float r, float g, float b,
                   float radius, float intensity) {
    return {x, z, floor_y + height, std::hypot(radius, height), intensity, r, g, b, false, 0.0f};
}

void collect_interior_lights() {
    int cx, cz;
    interior_district_center(cx, cz);
    const float floor_y = interior_floor_y();
    for (int i = 0; i < kBaseLampCount; ++i) {
        const BaseLamp& l = kBaseLamps[i];
        g_lights.push_back(lamp_light((float)cx + l.dx, (float)cz + l.dz, floor_y, l.y, l.r, l.g, l.b,
                                      l.radius, l.intensity * campaign::base_light(l.dx, l.dz)));
    }
}

void collect_ground_lights(Vec2 around) {
    const int px = (int)around.x, pz = (int)around.y;
    // Comeca numa esquina de quadrado, para o mesmo lago cair sempre nas mesmas luzes.
    const int x0 = ((px - kScanRadius) / kLavaCell)*kLavaCell, z0 = ((pz - kScanRadius) / kLavaCell)*kLavaCell;
    for (int cz = z0; cz <= pz + kScanRadius; cz += kLavaCell) {
        for (int cx = x0; cx <= px + kScanRadius; cx += kLavaCell) {
            int count = 0, sum_x = 0, sum_z = 0, lava_x = 0, lava_z = 0;
            for (int tz = cz; tz < cz + kLavaCell; ++tz) {
                for (int tx = cx; tx < cx + kLavaCell; ++tx) {
                    if (!g_world->in_bounds(tx, tz)) continue;
                    if (g_world->get(tx, tz) == Block::Crystal) {
                        Light2D crystal_light = {};
                        crystal_light.x = (float)tx;
                        crystal_light.y = (float)tz;
                        crystal_light.height = terrain_support_y(*g_world, (float)tx, (float)tz) + 0.5f;
                        crystal_light.radius = 4.0f;
                        crystal_light.intensity = 0.5f;
                        crystal_light.r = 0.7f;
                        crystal_light.g = 0.9f;
                        crystal_light.b = 1.0f;
                        crystal_light.flicker = true;
                        crystal_light.flicker_speed = 5.0f;
                        g_lights.push_back(crystal_light);
                    } else if (g_world->get_ground(tx, tz) == Block::Lava) {
                        ++count;
                        sum_x += tx; sum_z += tz;
                        lava_x = tx; lava_z = tz;
                    }
                }
            }
            if (count == 0) continue;
            // A lava tem que ILUMINAR o terreno em volta (pedido do jogador: "no escuro ela deveria
            // ser luminosa, pois e' lava"), nao so' se desenhar brilhante.
            const int tx = lava_x, tz = lava_z;
            Light2D lava_light = {};
            lava_light.x = (float)sum_x / (float)count;
            lava_light.y = (float)sum_z / (float)count;
            lava_light.height = terrain_support_y(*g_world, (float)tx, (float)tz) + 0.35f;
            lava_light.height += 2.0f;      // o quadrado inteiro emite: de perto do chao so' o meio acenderia
            const float cover = std::sqrt((float)count / (float)(kLavaCell*kLavaCell));
            lava_light.radius = 8.0f + 9.0f*cover;
            lava_light.intensity = 0.45f + 0.75f*cover;
            lava_light.r = 1.0f;
            lava_light.g = 0.45f;
            lava_light.b = 0.12f;
            lava_light.flicker = true;       // luz de fogo nunca e' estavel
            lava_light.flicker_speed = 2.4f; // mais lento que cristal - massa pesada
            g_lights.push_back(lava_light);
        }
    }
}

void collect_lights(Vec2 pos, float pos_y, bool indoors) {
    g_lights.clear();

    const PlayerLights body = player_visual_lights();
    g_lights.push_back({body.headlamp.x, body.headlamp.z, body.headlamp.y, 11.0f, 0.55f, 1.0f, 0.95f, 0.85f, false, 0.0f});
    if (body.jet_on)
        g_lights.push_back({body.jet.x, body.jet.z, body.jet.y, 6.0f, 0.85f, 1.0f, 0.6f, 0.15f, true, 20.0f});

    if (indoors) {
        collect_interior_lights();
        return;
    }
    creatures_collect_lights(g_lights);
    rover::collect_lights(g_lights);
    for (const Module& mod : g_modules) {
        if (mod.status != ModuleStatus::Active) continue;
        Light2D light = module_light(mod);
        if (light.intensity <= 0.0f) continue;
        light.height = terrain_support_y(*g_world, (float)mod.x, (float)mod.y) + 1.5f;
        g_lights.push_back(light);
    }
    const float base_y = terrain_surface_y(*g_world, (float)g_base_x, (float)g_base_y);
    for (int i = 0; i < kBaseFloodCount; ++i) {
        const BaseFlood& f = kBaseFloods[i];
        const float on = campaign::base_light(f.dx, f.dz);
        if (on <= 0.0f) continue;
        g_lights.push_back(lamp_light((float)g_base_x + f.dx, (float)g_base_y + f.dz, base_y, f.y, f.r, f.g, f.b,
                                      f.radius, f.intensity * on));
    }
    campaign::collect_lights(g_lights);
    collect_ground_lights(pos);
}

// Quanto falta para a luz alcancar o jogador, em metros; negativo = ele esta dentro dela.
float light_reach(const Light2D& light, Vec2 pos, float pos_y) {
    const float dx = light.x - pos.x, dy = light.height - pos_y, dz = light.y - pos.y;
    return std::sqrt(dx*dx + dy*dy + dz*dz) - light.radius;
}

// As que cabem no shader. A que esta' para sair do grupo ja' chegou apagada na troca: sem isso as
// pocas de luz piscariam enquanto o jogador anda.
std::vector<gfx::PointLight> pick_lights(Vec2 pos, float pos_y, float strength) {
    std::sort(g_lights.begin(), g_lights.end(), [&](const Light2D& a, const Light2D& b) {
        return light_reach(a, pos, pos_y) < light_reach(b, pos, pos_y);
    });
    const size_t count = std::min(g_lights.size(), (size_t)gfx::kMaxLights);
    const float cut = g_lights.size() > count ? light_reach(g_lights[count], pos, pos_y) : 1e6f;

    std::vector<gfx::PointLight> out;
    for (size_t i = 0; i < count; ++i) {
        const Light2D& l = g_lights[i];
        const float distance = std::hypot(l.x - pos.x, l.y - pos.y);
        float level = l.intensity*strength*clamp01((cut - light_reach(l, pos, pos_y))/3.0f);
        level *= clamp01(((float)kScanRadius - distance)/kScanFade);
        if (l.flicker) level *= 0.925f + 0.075f*std::sin(g_day_time*l.flicker_speed);
        if (level <= 0.0f) continue;
        out.push_back({{l.x, l.height, l.y}, l.radius, Vector3Scale(gfx::to_linear({l.r, l.g, l.b}), level)});
    }
    return out;
}

Vector3 mix(Vector3 a, Vector3 b, float t) { return Vector3Lerp(a, b, t); }

// So' o matiz de uma cor de tela, com luminancia 1 e puxado para o branco.
Vector3 hue(Vector3 display, float whiten) {
    const Vector3 c = gfx::to_linear(display);
    const float luminance = 0.2126f*c.x + 0.7152f*c.y + 0.0722f*c.z;
    return mix(Vector3Scale(c, 1.0f/std::max(luminance, 1e-4f)), {1.0f, 1.0f, 1.0f}, whiten);
}

// Neblina com a cor do horizonte, ajustada ao bioma em que o jogador esta.
Vector3 fog_color(const SkyPalette& sky, Vec2 pos) {
    Vector3 tint{1.0f, 1.0f, 1.0f};
    const int tx = world_to_tile(pos.x), tz = world_to_tile(pos.y);
    switch (g_world->in_bounds(tx, tz) ? surface_block_at(*g_world, tx, tz) : Block::Dirt) {
        case Block::Ice:
        case Block::Snow:  tint = {0.95f, 1.02f, 1.12f}; break;
        case Block::Sand:  tint = {1.08f, 1.00f, 0.86f}; break;
        case Block::Stone:
        case Block::Coal:
        case Block::Iron:  tint = {0.94f, 0.96f, 1.00f}; break;
        case Block::Water: tint = {0.82f, 0.95f, 1.08f}; break;
        default: break;
    }
    const Vector3 horizon{sky.hz_r, sky.hz_g, sky.hz_b}, zenith{sky.zn_r, sky.zn_g, sky.zn_b};
    return gfx::from_display(Vector3Multiply(mix(horizon, zenith, 0.12f), tint));
}

}  // namespace

gfx::Environment lighting_environment(const SkyPalette& sky, float horizon) {
    const Vec2 pos = get_player_render_pos();
    const float pos_y = get_player_render_y();
    const int room = interior_at(pos.x, pos.y);
    collect_lights(pos, pos_y, room >= 0);

    gfx::Environment env;
    env.time = g_day_time;

    if (room >= 0) {
        // Ambiente fechado: nem sol nem neblina. O ambiente fraco e' a luz das luminarias devolvida
        // pelas paredes; as pocas de luz vem delas mesmas.
        float r, g, b;
        base_interior_ambient(pos.x, pos.y, r, g, b);
        env.sky_ambient = Vector3Scale({r, g, b}, 1.1f);
        env.ground_ambient = Vector3Scale({r, g, b}, 0.7f);
        env.horizon = 1e6f;
        env.lights = pick_lights(pos, pos_y, 5.0f);
        return env;
    }

    const float phase = std::fmod(g_day_time, kDayLength)/kDayLength;
    const float height = std::sin(phase*2.0f*kPi - kPi*0.5f);      // -1 meia-noite, 1 meio-dia
    // Sol e lua se revezam na mesma sombra: os dois chegam a zero no instante da troca.
    const float sun = smoothstep01(-0.04f, 0.30f, height), moon = smoothstep01(0.04f, 0.25f, -height);
    const float day = smoothstep01(-0.10f, 0.45f, height);
    if (height > -0.04f) {
        const Vector3 low{1.0f, 0.40f, 0.15f}, high{1.0f, 0.87f, 0.70f};
        const Vec3 dir = sky_sun_direction(phase);
        env.sun_dir = {dir.x, dir.y, dir.z};
        env.sun_color = Vector3Scale(mix(low, high, smoothstep01(0.05f, 0.70f, height)), 2.8f*sun);
    } else {
        const Vec3 dir = sky_moonlight_direction();
        env.sun_dir = {dir.x, dir.y, dir.z};
        env.sun_color = Vector3Scale({0.50f, 0.66f, 1.0f}, 1.4f*sky_moonlight()*moon);
    }

    const Vector3 horizon_color{sky.hz_r, sky.hz_g, sky.hz_b}, zenith{sky.zn_r, sky.zn_g, sky.zn_b};
    env.sky_ambient = Vector3Scale(hue(mix(horizon_color, zenith, 0.5f), 0.45f), lerp(0.20f, 0.70f, day));
    // O chao de poeira devolve a luz que recebe, ja' avermelhada.
    const float down = std::max(env.sun_dir.y, 0.0f);
    const Vector3 received = Vector3Add(Vector3Scale(env.sun_color, down), env.sky_ambient);
    env.ground_ambient = Vector3Multiply(received, {0.30f, 0.17f, 0.11f});

    env.fog_color = fog_color(sky, pos);
    env.fog_density = 0.0014f;      // a serra aparece na bruma a mais de um quilometro
    env.fog_height = terrain_surface_y(*g_world, (float)g_base_x, (float)g_base_y);
    env.fog_falloff = 0.012f;       // voando alto se ve' muito longe (pedido do jogador)
    env.horizon = horizon;

    // De dia a pupila esta' fechada: luminaria acesa mal aparece perto do sol.
    env.lights = pick_lights(pos, pos_y, lerp(2.6f, 0.5f, sun));
    return env;
}
