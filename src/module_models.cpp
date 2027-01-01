#include "module_models.h"
#include "game_clock.h"

#include "prop_models.h"
#include "raylib_platform.h"
#include "blocks.h"
#include "world.h"
#include "camera.h"
#include "render_primitives.h"
#include "modules_building.h"
#include "game_state.h"
#include "terrain_surface.h"

#include <algorithm>
#include <cmath>

extern World* g_world;
extern int g_base_x, g_base_y;

namespace {

// Um modulo ou uma obra a desenhar neste quadro.
struct Site {
    Block type;
    int tx, tz;
    bool upgraded = false, active = true, damaged = false;
    float progress = 1.0f;
    bool building = false;
};
std::vector<Site> s_sites;

const char* model_of(Block type) {
    switch (type) {
        case Block::SolarPanel:        return "mod_solar";
        case Block::EnergyGenerator:   return "mod_generator";
        case Block::WaterExtractor:    return "mod_water";
        case Block::OxygenGenerator:   return "mod_oxygen";
        case Block::Greenhouse:        return "mod_greenhouse";
        case Block::Workshop:          return "mod_workshop";
        case Block::CO2Factory:        return "mod_co2";
        case Block::Habitat:           return "mod_habitat";
        case Block::TerraformerBeacon: return "mod_terraformer";
        default:                       return nullptr;
    }
}

float arc_pulse() { return 0.55f + 0.45f * std::sin(animation_cycle(7.0)); }
float core_pulse() { return 0.65f + 0.35f * std::sin(animation_cycle(2.4)); }
bool welding() { return std::sin(animation_cycle(11.0)) > 0.55f; }

// Quanto as luzes proprias do modulo brilham. Apagar tudo quando ele para e' o que da' a leitura de
// "ligado/desligado" sem HUD.
float glow_of(const Site& s) {
    if (!s.active) return 0.0f;
    switch (s.type) {
        case Block::EnergyGenerator:   return 0.7f + 0.8f * arc_pulse();
        case Block::TerraformerBeacon: return 3.0f * core_pulse();
        default:                       return 1.5f;
    }
}

struct Placed {
    float x, y, z, yaw, scale;
    // Frente = (sen, cos) do giro, direita = (cos, -sen).
    Vec3 at(float front, float up, float right) const {
        const float s = std::sin(yaw), c = std::cos(yaw);
        front *= scale; right *= scale;
        return {x + s * front + c * right, y + up * scale, z + c * front - s * right};
    }
    void halo(float front, float up, float right, float radius, float r, float g, float b, float alpha) const {
        render_glow_disc_3d(at(front, up, right), radius * scale, r, g, b, alpha, 14);
    }
};

Placed placed(const Site& s) {
    const float x = tile_center(s.tx), z = tile_center(s.tz);
    // Aponta pro centro da base: a fileira de modulos no anel fica "olhando pra dentro", o que le
    // como instalacao organizada em vez de pecas jogadas em angulos aleatorios.
    // Aprimorado e' visivelmente maior.
    return {x, terrain_grid_y(*g_world, 2 * s.tx, 2 * s.tz), z, std::atan2((float)g_base_x - x, (float)g_base_y - z),
            s.upgraded ? 1.16f : 1.0f};
}

// Andaime com o convite subindo e, dentro dele, o modulo ja' montado ate' a altura da obra: quem olha
// sabe o que esta' sendo feito e quanto falta.
constexpr float kDeckLow = 0.30f, kDeckRise = 1.05f;

void draw_model(gfx::Pass pass, const Site& s) {
    const char* model = model_of(s.type);
    if (!model) return;
    const Placed p = placed(s);
    PropPlace place = prop_place({p.x, p.y, p.z}, p.yaw);
    place.scale = p.scale;
    place.look.dust = 0.25f;
    if (s.building) {
        PropPlace scaffold = place;
        scaffold.look.glow = std::sin(animation_cycle(4.0)) > 0.0f ? 2.0f : 0.15f;
        prop_draw(pass, "mod_scaffold", scaffold, {{"deck", {}, {0.0f, kDeckRise * s.progress, 0.0f}}});
        place.built = 0.12f + 0.88f * s.progress;
        place.look.glow = 0.0f;
        if (pass != gfx::Pass::Transparent) prop_draw(pass, model, place);
        return;
    }
    place.look.glow = glow_of(s);
    if (s.damaged) {
        place.look.scorch = 0.85f;
        place.look.dust = 0.6f;
    }
    // Graus girados a `speed` radianos por segundo; parado, fica na posicao de repouso.
    const auto turn = [&](double speed) { return s.active ? animation_cycle(speed * 57.29578, 360.0) : 0.0f; };
    switch (s.type) {
        case Block::EnergyGenerator:
            prop_draw(pass, model, place, {{"fan", {0.0f, turn(9.0), 0.0f}}});
            break;
        case Block::WaterExtractor:        // bomba trabalhando: a haste sobe e desce devagar
            prop_draw(pass, model, place, {{"pump", {}, {0.0f, (s.active ? std::sin(animation_cycle(2.2)) : 0.0f) * 0.09f, 0.0f}}});
            break;
        case Block::OxygenGenerator:
            prop_draw(pass, model, place, {{"fan", {0.0f, 0.0f, turn(6.0)}}});
            break;
        case Block::TerraformerBeacon:     // o unico com partes que orbitam: "aparelho que muda o planeta"
            prop_draw(pass, model, place, {{"ring0", {8.0f, turn(0.60), 0.0f}},
                                           {"ring1", {-10.0f, -turn(0.85), 0.0f}},
                                           {"ring2", {12.0f, turn(1.10), 0.0f}}});
            break;
        default:
            prop_draw(pass, model, place);
            break;
    }
}

void draw_glow(const Site& s) {
    const Placed p = placed(s);
    if (!gfx::visible({p.x, p.y + 1.2f, p.z}, 4.0f)) return;
    if (s.building) {
        if (std::sin(animation_cycle(4.0)) > 0.0f)
            p.halo(0.60f, kDeckLow + kDeckRise * s.progress + 0.12f, 0.60f, 0.20f, 1.0f, 0.6f, 0.15f, 0.35f);
        return;
    }
    // Marca de aprimorado: anel dourado na base. Antes o upgrade (tecla R) nao tinha NENHUMA
    // representacao no mundo - o jogador pagava e nada mudava na tela.
    if (s.upgraded) render_glow_disc_3d({p.x, p.y + 0.03f, p.z}, 0.75f, 1.0f, 0.82f, 0.30f, 0.22f, 16);
    if (!s.active) return;
    switch (s.type) {
        case Block::EnergyGenerator: p.halo(0.60f, 0.52f, 0.0f, 0.24f, 0.5f, 0.85f, 1.0f, 0.30f * arc_pulse()); break;
        case Block::WaterExtractor:  p.halo(0.0f, 0.62f, -0.62f, 0.20f, 0.25f, 0.6f, 1.0f, 0.18f); break;
        case Block::OxygenGenerator: p.halo(0.60f, 1.02f, -0.30f, 0.14f, 0.3f, 1.0f, 0.6f, 0.25f); break;
        case Block::Greenhouse:      p.halo(0.0f, 0.95f, 0.0f, 0.55f, 1.0f, 0.35f, 0.8f, 0.16f); break;
        case Block::Workshop:              // faisca de solda intermitente: "oficina trabalhando"
            if (welding()) {
                p.halo(0.48f, 0.60f, 0.42f, 0.22f, 1.0f, 0.9f, 0.7f, 0.45f);
                p.halo(0.48f, 0.60f, 0.42f, 0.05f, 1.0f, 1.0f, 0.95f, 1.0f);
            }
            break;
        case Block::CO2Factory:            // pluma: baforadas subindo em ciclo e sumindo
            for (float side : {-1.0f, 1.0f})
                for (int k = 0; k < 3; ++k) {
                    const float ph = std::fmod(animation_cycle(0.35, 1.0) + (float)k * 0.333f, 1.0f);
                    p.halo(-0.30f, 1.78f + ph * 0.80f, 0.28f * side, 0.12f + ph * 0.20f, 0.75f, 0.72f, 0.66f, (1.0f - ph) * 0.16f);
                }
            break;
        case Block::Habitat: p.halo(0.62f, 0.62f, 0.0f, 0.24f, 1.0f, 0.82f, 0.55f, 0.16f); break;
        case Block::TerraformerBeacon: {
            const float pulse = core_pulse();
            p.halo(0.0f, 1.92f, 0.0f, 0.55f, 0.8f, 0.45f, 1.0f, 0.30f * pulse);
            render_beam_3d(p.at(0.0f, 2.02f, 0.0f), p.at(0.0f, 4.20f, 0.0f), 0.10f * p.scale, 0.75f, 0.50f, 1.0f, 0.22f * pulse);
            break;
        }
        default: break;
    }
}

} // namespace

void modules_collect() {
    s_sites.clear();
    if (!g_world) return;
    // Corte por distancia: mesmo raciocinio de base_exterior_draw - alem do horizonte de terreno
    // nao ha mundo pra esconder o modelo, e ele apareceria flutuando na neblina.
    const float cull = std::min(190.0f, g_frame_terrain_horizon);
    const Vec2 rp = get_player_render_pos();
    auto near_enough = [&](int tx, int tz) {
        const float dx = (float)tx - rp.x, dz = (float)tz - rp.y;
        return dx * dx + dz * dz <= cull * cull;
    };

    // ITERA OS TILES DO MUNDO, nao g_modules. Isso importa: g_modules e' um cache reconstruivel
    // (rebuild_modules_from_world no load) e ui_menu.cpp o LIMPA depois de spawn_player_new_game.
    // Desenhando a partir dele, qualquer tile de modulo sem entrada correspondente ficaria
    // INVISIVEL. O tile e' a fonte da verdade de "existe um modulo aqui"; g_modules serve so' pros
    // extras (aprimorado, status).
    const int px = world_to_tile(rp.x), pz = world_to_tile(rp.y);
    const int rad = (int)std::min(cull, 72.0f);   // modulos ficam perto da base ou onde o jogador colocou
    for (int tz = pz - rad; tz <= pz + rad; ++tz) {
        for (int tx = px - rad; tx <= px + rad; ++tx) {
            if (!g_world->in_bounds(tx, tz)) continue;
            const Block type = g_world->get(tx, tz);
            if (!is_module(type) || !near_enough(tx, tz)) continue;
            Site site{type, tx, tz};
            for (const Module& m : g_modules) {
                if (m.x != tx || m.y != tz) continue;
                site.upgraded = m.upgraded;
                site.damaged = m.status == ModuleStatus::Damaged;
                site.active = m.status != ModuleStatus::NoPower && !site.damaged;
                break;
            }
            s_sites.push_back(site);
        }
    }

    // Obras em andamento: andaime no slot, com a barra de progresso real. Estas SO' existem em
    // g_construction_queue (o tile do modulo ainda nao foi escrito no mundo).
    for (const ConstructionJob& job : g_construction_queue) {
        if (!job.active || job.slot_index < 0 || job.slot_index >= (int)g_build_slots.size()) continue;
        const BuildSlotInfo& slot = g_build_slots[job.slot_index];
        if (!near_enough(slot.x, slot.y)) continue;
        const float done = 1.0f - job.time_remaining / std::max(0.01f, job.total_time);
        s_sites.push_back({job.module_type, slot.x, slot.y, false, true, false, std::clamp(done, 0.0f, 1.0f), true});
    }
}

void modules_draw(gfx::Pass pass) {
    for (const Site& s : s_sites) draw_model(pass, s);
    if (pass != gfx::Pass::Transparent || s_sites.empty()) return;
    rlSetTexture(rlGetTextureIdDefault());   // NAO rlSetTexture(0): pra id 0 o rlgl nao troca nada
    gfx::begin_glow();
    for (const Site& s : s_sites) draw_glow(s);
    gfx::end_glow();
}
