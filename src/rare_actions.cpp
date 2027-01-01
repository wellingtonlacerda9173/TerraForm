#include "rare_actions.h"

#include "campaign/campaign.h"
#include "creatures.h"
#include "game_state.h"
#include "inventory_crafting.h"
#include "items_particles.h"
#include "modules_building.h"
#include "player_physics.h"
#include "rumble.h"
#include "session_state.h"
#include "ui/hud.h"
#include "vehicle/rover.h"
#include "world.h"

#include <algorithm>

extern bool g_has_target, g_target_in_range;
extern int g_target_x, g_target_y;
extern float g_suit_integrity;
extern UnlockProgress g_unlocks;

namespace {

// Segundos que a Oficina leva em cada produção. Contam em separado: fabricar componentes não segura o refino.
constexpr float kBatchSeconds = 4.0f;
float s_refining = 0.0f, s_making_parts = 0.0f;
SESSION_STATE(s_refining);
SESSION_STATE(s_making_parts);

Refusal missing(const CraftCost& cost) {
    if (can_afford(cost)) return {};
    return {"Faltam: " + ui::texto_falta(cost)};
}

// O módulo na mira e ao alcance: o mesmo alvo da mineração.
Module* aimed_module() {
    if (!g_has_target || !g_target_in_range) return nullptr;
    for (Module& m : g_modules)
        if (m.x == g_target_x && m.y == g_target_y) return &m;
    return nullptr;
}

Module* aimed_shop() {
    Module* m = aimed_module();
    return m && m->type == Block::Workshop ? m : nullptr;
}

// Com a pistola na mão não há alvo mirado, e é com ela na mão que se quer melhorá-la: vale a Oficina mais perto.
Module* nearest_shop() {
    if (Module* aimed = aimed_shop()) return aimed;
    constexpr float kNear = 6.0f;
    Module* best = nullptr;
    float closest = kNear;
    for (Module& m : g_modules) {
        const float away = std::hypot(tile_center(m.x) - g_player.pos.x, tile_center(m.y) - g_player.pos.y);
        if (m.type != Block::Workshop || away > closest) continue;
        closest = away;
        best = &m;
    }
    return best;
}

Refusal shop_refusal(const Module* shop, const char* no_shop, float busy, const CraftCost& cost) {
    if (!shop) return {no_shop};
    if (busy > 0.0f) return {"Oficina ocupada."};
    if (shop->status == ModuleStatus::Damaged) return {"Oficina danificada. Repare antes."};
    return missing(cost);
}

Refusal upgrade_refusal() {
    const Module* m = aimed_module();
    if (!m) return {"Mire num módulo da base."};
    if (m->upgraded) return {"Este módulo já foi aprimorado.", true};
    return missing(get_module_upgrade_cost(m->type));
}

Refusal weapon_refusal() {
    if (g_inventory[(int)Block::LaserPistol] <= 0) return {"Você não tem a pistola."};
    if (weapon_level() >= kWeaponMaxLevel) return {"A pistola já está no Mk III.", true};
    return shop_refusal(nearest_shop(), "Chegue perto de uma Oficina.", 0.0f, get_weapon_upgrade_cost(weapon_level() + 1));
}

Refusal recall_refusal() {
    if (const char* why = campaign::recall_refusal()) return {why};
    constexpr float kHunted = 40.0f;        // m
    if (creatures_hunting_player(kHunted)) return {"Uma criatura está caçando você. Afaste-se para voltar à base."};
    return {};
}

void burst(Block block, const Module& at) { spawn_block_particles(block, tile_center(at.x), tile_center(at.y), g_world->h); }

void repair_suit() {
    spend_cost(get_suit_repair_cost());
    g_suit_integrity = std::min(100.0f, g_suit_integrity + 25.0f);
    ui::avisar("Traje reparado (+25%).");
}

void refine() {
    constexpr int kBatch = 5;
    spend_cost(get_refine_cost());
    g_inventory[(int)Block::RefinedAlloy] += kBatch;
    s_refining = kBatchSeconds;
    add_collect_popup(Block::RefinedAlloy, kBatch);
    burst(Block::Metal, *aimed_shop());
}

// A fonte de componentes: peça manufaturada não é minério, então o mundo não os gera.
void make_parts() {
    constexpr int kBatch = 8;
    spend_cost(get_components_cost());
    g_inventory[(int)Block::Components] += kBatch;
    g_unlocks.total_components += kBatch;
    check_unlocks();
    s_making_parts = kBatchSeconds;
    add_collect_popup(Block::Components, kBatch);
    burst(Block::Components, *aimed_shop());
}

void upgrade_module() {
    Module& m = *aimed_module();
    spend_cost(get_module_upgrade_cost(m.type));
    m.upgraded = true;
    ui::avisar(std::string(ui::nome_do_modulo(m.type)) + " aprimorado.");
    burst(Block::Crystal, m);
}

void upgrade_weapon() {
    const Module& shop = *nearest_shop();
    spend_cost(get_weapon_upgrade_cost(weapon_level() + 1));
    weapon_level_up();
    ui::avisar(std::string("Pistola aprimorada: ") + weapon_level_name() + ".");
    burst(Block::Crystal, shop);
}

void recall() {
    const bool with_rover = rover::driving();
    spawn_player_at_base();
    if (with_rover) rover::bring_home();
    ui::avisar("Você voltou à base.");
}

}  // namespace

Refusal rare_refusal(Act act) {
    switch (act) {
        case Act::RepairSuit: return g_suit_integrity >= 100.0f ? Refusal{"O traje já está inteiro.", true} : missing(get_suit_repair_cost());
        case Act::Refine: return shop_refusal(aimed_shop(), "Mire numa Oficina para refinar.", s_refining, get_refine_cost());
        case Act::MakeParts: return shop_refusal(aimed_shop(), "Mire numa Oficina para fabricar.", s_making_parts, get_components_cost());
        case Act::UpgradeModule: return upgrade_refusal();
        case Act::UpgradeWeapon: return weapon_refusal();
        case Act::Recall: return recall_refusal();
        case Act::RightRover: return rover::rolling() ? Refusal{"Pare o rover antes."} : Refusal{};
        case Act::RepairRover: return rover::state().hull >= 100.0f ? Refusal{"O casco já está inteiro.", true} : missing(get_suit_repair_cost());
        default: return {};
    }
}

CraftCost rare_cost(Act act) {
    switch (act) {
        case Act::RepairSuit:
        case Act::RepairRover: return get_suit_repair_cost();
        case Act::Refine: return get_refine_cost();
        case Act::MakeParts: return get_components_cost();
        case Act::UpgradeModule: return aimed_module() ? get_module_upgrade_cost(aimed_module()->type) : CraftCost{};
        case Act::UpgradeWeapon: return g_inventory[(int)Block::LaserPistol] > 0 ? get_weapon_upgrade_cost(weapon_level() + 1) : get_weapon_cost();
        default: return {};
    }
}

void do_rare(Act act) {
    if (const Refusal no = rare_refusal(act); !no.why.empty()) {
        ui::avisar(no.why, no.settled ? ui::TipoAviso::Info : ui::TipoAviso::Aviso);
        rumble(Rumble::Denied);
        return;
    }
    switch (act) {
        case Act::RepairSuit: repair_suit(); break;
        case Act::Refine: refine(); break;
        case Act::MakeParts: make_parts(); break;
        case Act::UpgradeModule: upgrade_module(); break;
        case Act::UpgradeWeapon: upgrade_weapon(); break;
        case Act::Recall: recall(); break;
        case Act::RightRover: rover::unstick(); break;
        case Act::RepairRover: rover::repair(); break;
        default: break;
    }
    rumble(Rumble::Done);
}

void rare_actions_update(float dt) {
    s_refining = std::max(0.0f, s_refining - dt);
    s_making_parts = std::max(0.0f, s_making_parts - dt);
}

void craft_laser_pistol() {
    const CraftCost cost = get_weapon_cost();
    if (const Refusal no = missing(cost); !no.why.empty()) {
        ui::avisar(no.why, ui::TipoAviso::Aviso);
        rumble(Rumble::Denied);
        return;
    }
    spend_cost(cost);
    rumble(Rumble::Done);
    g_inventory[(int)Block::LaserPistol] = 1;
    ui::avisar("Pistola de laser pronta.");
    spawn_block_particles(Block::Metal, g_player.pos.x, g_player.pos.y, g_world->h);
}
