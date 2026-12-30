// Gravar, escolher entre arquivo e copia, e trocar o estado da partida pelo que foi lido.
// Formato: save_format.h. Blocos: save_blocks.cpp. Versoes antigas: save_legacy.cpp.

#include "save_load.h"
#include "save_data.h"
#include "user_paths.h"
#include "session_state.h"

#include "camera.h"
#include "creatures.h"
#include "inventory_crafting.h"
#include "minimap.h"
#include "modules_building.h"
#include "noise.h"
#include "campaign/campaign.h"
#include "campaign/colony.h"
#include "player_physics.h"
#include "world_slots.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <future>

extern bool g_victory;
extern bool g_show_build_menu;
extern bool g_surface_dirty;
extern Vec2 g_cam_pos;
extern TerrainConfig g_terrain_cfg;

// Mesmos tetos de modules_building.cpp.
static constexpr float kEnergyMax = 500.0f;
static constexpr float kStoreMax = 200.0f;

static bool g_saving_blocked = false;

void block_saving() { g_saving_blocked = true; }

static SaveStep g_interrupt = SaveStep::None;
SESSION_STATE(g_interrupt);

void save_interrupt_at(SaveStep step) { g_interrupt = step; }

// ============================================================================
// ARQUIVO
// ============================================================================
enum class SaveRead { Ok, Corrupt, Newer };

static SaveRead decode_save(const std::string& bytes, SaveData& data) {
    SaveReader in(bytes.data(), bytes.size());
    SaveHeader header;
    if (!read_save_header(in, header)) return SaveRead::Corrupt;
    if (header.version < kSaveVersion) return read_legacy(in, header, data) ? SaveRead::Ok : SaveRead::Corrupt;

    if (!save_checksum_matches(bytes)) return SaveRead::Corrupt;
    // Integro, mas de um jogo mais novo: nao cai na copia, senao o proximo salvar passaria por cima.
    if (header.version > kSaveVersion) return SaveRead::Newer;
    // Antes de alocar o mundo: as tres camadas do terreno ocupam 4 bytes por tile.
    if (in.left() < (size_t)header.w * header.h * 4) return SaveRead::Corrupt;
    data.world = std::make_unique<World>((int)header.w, (int)header.h, header.seed, false);
    SaveReader blocks = in.slice(in.left() - kSaveTrailerSize);
    const bool ok = read_blocks(blocks, data) && std::isfinite(data.pos.x) && std::isfinite(data.pos.y);
    return ok ? SaveRead::Ok : SaveRead::Corrupt;
}

static std::string sibling(const std::string& path, const char* extension) {
    return std::filesystem::path(path).replace_extension(extension).string();
}

// Ultimo arquivo gravado ou lido inteiro nesta execucao: nao precisa ser relido (23 MB) antes de virar .bak.
struct FileStamp {
    std::string path;
    uintmax_t size = 0;
    std::filesystem::file_time_type time{};
    bool operator==(const FileStamp& o) const { return path == o.path && size == o.size && time == o.time; }
};
static FileStamp g_verified;
SESSION_STATE(g_verified);

static FileStamp stamp_of(const std::string& path) {
    std::error_code ignored;
    return {path, std::filesystem::file_size(path, ignored), std::filesystem::last_write_time(path, ignored)};
}

// So' um principal integro vira .bak: um estragado por cima apagaria a copia boa.
static bool worth_keeping(const std::string& path) {
    if (stamp_of(path) == g_verified) return true;
    const std::string bytes = read_save_bytes(path);
    SaveReader in(bytes.data(), bytes.size());
    SaveHeader header;
    if (!read_save_header(in, header)) return false;
    if (header.version >= kSaveVersion) return save_checksum_matches(bytes);
    SaveData data;
    return read_legacy(in, header, data);
}

static bool write_atomically(const std::string& path, const std::string& bytes) {
    const std::string temp = sibling(path, ".tmp"), backup = sibling(path, ".bak");
    auto fail = [&](const char* step) {
        log_line("FALHA ao gravar '%s' (%s, erro %lu)", path.c_str(), step, last_os_error());
        std::error_code ignored;
        std::filesystem::remove(temp, ignored);
        return false;
    };

    if (g_interrupt == SaveStep::Writing) {
        write_file_durable(temp, bytes.substr(0, bytes.size() / 2));
        return false;
    }
    if (!write_file_durable(temp, bytes)) return fail("escrita");
    if (g_interrupt == SaveStep::Backup) return false;
    const bool keep = worth_keeping(path);
    if (keep && !move_file_replace(path, backup, true)) return fail("copia de seguranca");
    if (g_interrupt == SaveStep::Rename) return false;
    if (!move_file_replace(temp, path, true)) {
        if (keep) move_file_replace(backup, path, false);
        return fail("troca");
    }
    g_verified = stamp_of(path);
    return true;
}

static std::future<void> g_background_save;   // o destrutor espera: fechar o jogo nao corta a gravacao

void wait_for_background_save() {
    if (g_background_save.valid()) g_background_save.get();
}

// A partida inteira em memoria, ainda sem a soma.
static bool capture_game(SaveWriter& out) {
    if (g_saving_blocked) { log_line("save recusado: mundo aberto com --load, so' leitura"); return false; }
    if (!g_world) { log_line("save cancelado: nenhum mundo carregado"); return false; }

    out.bytes.reserve(g_world->tiles.size() * 5 + (1u << 16));
    out.put_bytes("TF3D", 4);
    out.put(kSaveVersion);
    out.put((uint32_t)g_world->w);
    out.put((uint32_t)g_world->h);
    out.put((uint32_t)g_world->seed);
    write_blocks(out);
    return true;
}

bool save_game(const char* path) {
    wait_for_background_save();
    SaveWriter out;
    if (!capture_game(out)) return false;
    out.finish();
    return write_atomically(path, out.bytes);
}

bool save_game_in_background(const char* path) {
    wait_for_background_save();
    SaveWriter out;
    if (!capture_game(out)) return false;
    g_background_save = std::async(std::launch::async, [target = std::string(path), out = std::move(out)]() mutable {
        out.finish();
        write_atomically(target, out.bytes);
    });
    return true;
}

// ============================================================================
// TROCAR A PARTIDA PELO QUE FOI LIDO
// ============================================================================
static void apply_world(SaveData& data) {
    World* loaded = data.world.release();
    loaded->rebuild_surface_cache();
    // Save antigo nao tem o nivel do mar; 0 desligaria as fontes de gelo (water_is_source, world.cpp).
    loaded->sea_level = data.has_sea_level ? data.sea_level : (int)g_terrain_cfg.sea_height;
    init_permutation(loaded->seed);
    delete g_world;
    g_world = loaded;
    g_base_x = data.base_x;
    g_base_y = data.base_y;
}

static void apply_resources(const SaveData& data) {
    g_energy = std::clamp(data.old_energy, 0.0f, kEnergyMax);
    g_water_res = std::clamp(data.old_water, 0.0f, 100.0f);
    g_oxygen = std::clamp(data.old_oxygen, 0.0f, 100.0f);
    g_food = std::clamp(data.old_food, 0.0f, 100.0f);
    g_inventory = data.inventory;
    g_selected = data.selected >= 0 && data.selected < kBlockTypeCount ? (Block)data.selected : Block::Dirt;
    g_unlocks = data.unlocks;
    g_base_energy = std::clamp(data.base_energy, 0.0f, kEnergyMax);
    g_base_water = std::clamp(data.base_water, 0.0f, kStoreMax);
    g_base_oxygen = std::clamp(data.base_oxygen, 0.0f, kStoreMax);
    g_base_food = std::clamp(data.base_food, 0.0f, kStoreMax);
    g_base_integrity = std::clamp(data.base_integrity, 0.0f, 100.0f);
    g_player_oxygen = std::clamp(data.tank_oxygen, 0.0f, 100.0f);
    g_player_water = std::clamp(data.tank_water, 0.0f, 100.0f);
    g_player_food = std::clamp(data.tank_food, 0.0f, 100.0f);
}

static void apply_environment(const SaveData& data) {
    g_day_time = std::fmax(0.0f, data.day_time);
    g_temperature = std::clamp(data.temperature, -100.0f, 100.0f);
    g_co2_level = std::clamp(data.co2_level, 0.0f, 100.0f);
    g_atmosphere = std::clamp(data.atmosphere, 0.0f, 100.0f);
    g_terraform = std::clamp(data.terraform, 0.0f, 100.0f);
    g_phase = data.phase >= 0 && data.phase < 5 ? (TerraPhase)data.phase : TerraPhase::Frozen;
}

// Depois de apply_world(): a altura sai do terreno e das pilhas.
static void apply_player(const SaveData& data) {
    stand_player_at(*g_world, data.pos.x, data.pos.y);
    g_player.vel = data.vel;
    g_player.hp = std::clamp(data.hp, 0, 100);
    g_player.rotation = data.rotation;
    g_player.target_rotation = data.rotation;
    g_suit_integrity = std::clamp(data.suit_integrity, 0.0f, 100.0f);
    g_player.jetpack_fuel = std::clamp(data.jetpack_fuel, 0.0f, 100.0f);
}

static void apply_camera(const SaveData& data) {
    reset_camera_near_player(false);   // antes: ele repoe a distancia inicial
    g_camera.distance = std::clamp(data.cam_distance, g_camera.min_distance, g_camera.max_distance);
    g_camera.effective_distance = g_camera.distance;
    g_camera.yaw = data.cam_yaw;
    g_camera.pitch = std::clamp(data.cam_pitch, g_camera.min_pitch, g_camera.max_pitch);
    g_camera.sensitivity = std::clamp(data.cam_sensitivity, 0.05f, 1.0f);
    g_cam_pos = g_player.pos;
}

static void apply_modules(const SaveData& data) {
    rebuild_modules_from_world();
    // g_build_slots nao e' salvo: sem reconstruir, o menu de construcao usaria os da partida anterior.
    rebuild_build_slots_from_world();
    for (const auto& [x, y] : data.upgraded) {
        for (Module& module : g_modules) {
            if (module.x == x && module.y == y) module.upgraded = true;
        }
    }
    for (const SavedHealth& saved : data.damaged) {
        for (Module& module : g_modules) {
            if (module.x == saved.x && module.y == saved.y) module.health = std::clamp(saved.health, 0.0f, 100.0f);
        }
    }
}

static void apply_jobs(const SaveData& data) {
    for (SavedJob saved : data.jobs) {
        for (int i = 0; i < (int)g_build_slots.size(); ++i) {
            if (g_build_slots[i].x != saved.x || g_build_slots[i].y != saved.y) continue;
            saved.job.slot_index = i;
            g_build_slots[i].assigned_module = saved.job.module_type;
            g_construction_queue.push_back(saved.job);
            break;
        }
    }
}

static void reveal_around_base() {
    constexpr int kRadius = 20;
    for (int dy = -kRadius; dy <= kRadius; ++dy) {
        for (int dx = -kRadius; dx <= kRadius; ++dx) {
            const int x = g_base_x + dx, y = g_base_y + dy;
            if (g_world->in_bounds(x, y) && dx * dx + dy * dy <= kRadius * kRadius) {
                g_minimap.explored[(size_t)y * (size_t)g_world->w + (size_t)x] = 255;
            }
        }
    }
}

static void apply_map(SaveData& data) {
    g_minimap.waypoints = std::move(data.waypoints);
    g_minimap.explored = std::move(data.explored);
    if (g_minimap.explored.empty()) {
        g_minimap.explored.assign(g_world->tiles.size(), 0);
        reveal_around_base();
    }
    g_minimap.dirty_full = true;
    g_minimap.world_map_open = false;
}

static void apply_progress(const SaveData& data) {
    colony::restore(data.objective, data.ever_built.data(), kBlockTypeCount);
    creature_stats_load(data.creature_kills);
    poi_discovery_load(data.poi_found);
    g_victory = colony::won();
    if (data.campaign) campaign::restore(*data.campaign);
    else campaign::adopt_old_world();
}

static void apply_save(SaveData& data) {
    // Nada da partida anterior passa: agua escorrendo, obra, meteoro, criaturas.
    reset_transient_session_state();
    apply_world(data);
    apply_resources(data);
    apply_environment(data);
    apply_player(data);
    apply_camera(data);
    apply_modules(data);
    apply_jobs(data);
    apply_map(data);
    apply_progress(data);
    // A campanha pode ter aplainado o chao de um save antigo: a altura sai de novo.
    stand_player_at(*g_world, data.pos.x, data.pos.y);
    g_player.vel = data.vel;
    reset_player_physics_runtime(true);
    rover::restore(data.rover);
    g_surface_dirty = true;
    g_show_build_menu = false;
}

bool load_game(const char* path, bool* from_backup) {
    wait_for_background_save();
    if (from_backup) *from_backup = false;
    draw_loading_screen(0.20f);
    SaveData data;
    const SaveRead primary = decode_save(read_save_bytes(path), data);
    if (primary == SaveRead::Ok) {
        apply_save(data);
        g_verified = stamp_of(path);
        return true;
    }
    if (primary == SaveRead::Newer) {
        log_line("save '%s' rejeitado: gravado por uma versao mais nova do jogo", path);
        return false;
    }

    const std::string backup = sibling(path, ".bak");
    SaveData copy;
    if (backup == path || decode_save(read_save_bytes(backup), copy) != SaveRead::Ok) return false;
    log_line("save '%s' ausente ou estragado: carregada a copia anterior", path);
    apply_save(copy);
    if (from_backup) *from_backup = true;
    return true;
}
