#include "config_io.h"
#include <vector>
#include "user_paths.h"
#include "game_state.h" // GameSettings, g_settings (reload_game_settings/save_game_settings)

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>

// Globais de estado ainda definidas em main.cpp (extracao completa para game_state e/ou
// camera e' uma fase posterior do plano de refatoracao). Removido o "static" delas em
// main.cpp para dar linkage externo, ja que os reload_*_config abaixo precisam le-las/
// escreve-las de outra unidade de traducao. (g_camera_cfg/g_camera_config_path NAO estao
// aqui: reload_camera_config continua definido em main.cpp, entao eles continuam static.)
extern PhysicsConfig g_physics_cfg;
extern std::string g_physics_config_path;
extern TerrainConfig g_terrain_cfg;
extern std::string g_terrain_config_path;
extern SkyConfig g_sky_cfg;
extern std::string g_sky_config_path;
extern MiningConfig g_mining_cfg;
extern std::string g_mining_config_path;
extern PlayerVisualConfig g_player_visual_cfg;
extern std::string g_player_visual_config_path;
extern GameSettings g_settings;
static std::string g_game_settings_path;

// ============= Shared helpers =============
// Extracted verbatim from main.cpp (original lines ~3063-3084).

bool file_exists(const std::string& path) {
    std::error_code ec;
    return std::filesystem::is_regular_file(path, ec) && !ec;
}

bool parse_json_number(const std::string& text, const char* key, float& out_value) {
    std::string needle = "\"";
    needle += key;
    needle += "\"";
    size_t key_pos = text.find(needle);
    if (key_pos == std::string::npos) return false;
    size_t colon = text.find(':', key_pos + needle.size());
    if (colon == std::string::npos) return false;
    const char* begin = text.c_str() + colon + 1;
    while (*begin == ' ' || *begin == '\t' || *begin == '\r' || *begin == '\n') begin++;
    char* end = nullptr;
    float parsed = std::strtof(begin, &end);
    if (end == begin) return false;
    out_value = parsed;
    return true;
}

bool parse_json_bool(const std::string& text, const char* key, bool& out_value) {
    std::string needle = "\"";
    needle += key;
    needle += "\"";
    size_t key_pos = text.find(needle);
    if (key_pos == std::string::npos) return false;
    size_t colon = text.find(':', key_pos + needle.size());
    if (colon == std::string::npos) return false;
    size_t p = colon + 1;
    while (p < text.size() && (text[p] == ' ' || text[p] == '\t' || text[p] == '\r' || text[p] == '\n')) p++;
    if (text.compare(p, 4, "true") == 0) { out_value = true; return true; }
    if (text.compare(p, 5, "false") == 0) { out_value = false; return true; }
    return false;
}

// Onde procurar um config a partir do diretorio de trabalho (conveniencia de desenvolvimento).
std::vector<std::string> config_dev_candidates(const char* filename) {
    std::vector<std::string> out;
    for (const char* pasta : {"", "..\\", "..\\..\\", "..\\..\\..\\"}) out.push_back(std::string(pasta) + filename);
    return out;
}

// Ordem da busca:
//   1. exe_dir()       - os configs que acompanham o jogo; funciona com qualquer diretorio de trabalho.
//   2. user_data_dir() - override do jogador, que so' vale com "config_version" igual a kConfigVersion.
//   3. CWD e ate tres niveis acima - conveniencia de desenvolvimento (exe em BuildAgent\, JSONs na raiz).
//      Com --data-dir este degrau nao existe: um terrain_config.json solto geraria outro mundo.
// Sem nenhum, valem os padroes compilados. O jogo nunca grava copia deles: a copia venceria para sempre
// os padroes das versoes seguintes.

// Versoes antigas semeavam o padrao da epoca na pasta de dados. Arquivo sem a versao atual fica como
// esta', so' nao e' lido.
static bool outdated_player_config(const std::string& path, const char* filename) {
    std::error_code ec;
    if (!std::filesystem::equivalent(path, user_data_dir() + filename, ec)) return false;
    // Sem APPDATA a pasta de dados e' a do exe, e ali estao os configs do proprio jogo.
    if (std::filesystem::equivalent(user_data_dir(), exe_dir(), ec)) return false;
    std::ifstream f(path);
    const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    float version = 0.0f;
    return !parse_json_number(text, "config_version", version) || version != (float)kConfigVersion;
}

std::string find_config_path(const char* filename) {
    std::vector<std::string> candidates;
    if (!exe_dir().empty())       candidates.push_back(exe_dir() + filename);
    if (!user_data_dir().empty()) candidates.push_back(user_data_dir() + filename);
    if (!user_data_dir_is_custom()) {
        for (const std::string& c : config_dev_candidates(filename)) candidates.push_back(c);
    }

    for (const std::string& c : candidates) {
        if (!file_exists(c)) continue;
        if (!outdated_player_config(c, filename)) return c;
        log_line("config '%s' ignorado: sem \"config_version\": %d (arquivo mantido)", c.c_str(), kConfigVersion);
    }
    log_line("config '%s' sem arquivo valido; usando os padroes do jogo", filename);
    return {};
}

// ============= Physics config =============

static void apply_physics_config_overrides(const std::string& text, PhysicsConfig& cfg) {
    auto setf = [&](const char* key, float& value) {
        float parsed = 0.0f;
        if (parse_json_number(text, key, parsed)) value = parsed;
    };

    setf("fixed_timestep", cfg.fixed_timestep);
    setf("max_speed", cfg.max_speed);
    setf("run_multiplier", cfg.run_multiplier);
    setf("ground_acceleration", cfg.ground_acceleration);
    setf("ground_deceleration", cfg.ground_deceleration);
    setf("air_acceleration", cfg.air_acceleration);
    setf("air_deceleration", cfg.air_deceleration);
    setf("ground_friction", cfg.ground_friction);
    setf("air_friction", cfg.air_friction);
    setf("gravity", cfg.gravity);
    setf("rise_multiplier", cfg.rise_multiplier);
    setf("fall_multiplier", cfg.fall_multiplier);
    setf("jump_velocity", cfg.jump_velocity);
    setf("jump_buffer", cfg.jump_buffer);
    setf("coyote_time", cfg.coyote_time);
    setf("jump_cancel_multiplier", cfg.jump_cancel_multiplier);
    setf("terminal_velocity", cfg.terminal_velocity);
    setf("fall_damage_min_speed", cfg.fall_damage_min_speed);
    setf("fall_damage_per_unit", cfg.fall_damage_per_unit);
    setf("fall_damage_max", cfg.fall_damage_max);
    setf("landing_assist_trigger_height", cfg.landing_assist_trigger_height);
    setf("landing_assist_safe_margin", cfg.landing_assist_safe_margin);
    setf("ground_tolerance", cfg.ground_tolerance);
    setf("step_height", cfg.step_height);
    setf("step_down_snap", cfg.step_down_snap);
    setf("slope_limit_normal_y", cfg.slope_limit_normal_y);
    setf("slope_slide_accel", cfg.slope_slide_accel);
    setf("slope_uphill_speed_mult", cfg.slope_uphill_speed_mult);
    setf("slope_downhill_speed_mult", cfg.slope_downhill_speed_mult);
    setf("max_move_per_substep", cfg.max_move_per_substep);
    setf("collision_skin", cfg.collision_skin);
    setf("collider_width", cfg.collider_width);
    setf("collider_depth", cfg.collider_depth);
    setf("collider_height", cfg.collider_height);
    setf("rotation_smoothing", cfg.rotation_smoothing);

    setf("terrain_ice_speed", cfg.terrain_ice_speed);
    setf("terrain_ice_accel", cfg.terrain_ice_accel);
    setf("terrain_ice_decel", cfg.terrain_ice_decel);
    setf("terrain_ice_friction", cfg.terrain_ice_friction);
    setf("terrain_sand_speed", cfg.terrain_sand_speed);
    setf("terrain_sand_accel", cfg.terrain_sand_accel);
    setf("terrain_sand_friction", cfg.terrain_sand_friction);
    setf("terrain_stone_speed", cfg.terrain_stone_speed);
    setf("terrain_stone_accel", cfg.terrain_stone_accel);
    setf("terrain_stone_friction", cfg.terrain_stone_friction);
    setf("terrain_mud_speed", cfg.terrain_mud_speed);
    setf("terrain_mud_accel", cfg.terrain_mud_accel);
    setf("terrain_mud_friction", cfg.terrain_mud_friction);
    setf("terrain_water_speed", cfg.terrain_water_speed);
    setf("terrain_water_accel", cfg.terrain_water_accel);
    setf("terrain_water_friction", cfg.terrain_water_friction);

    setf("jetpack_thrust", cfg.jetpack_thrust);
    setf("jetpack_fuel_consume", cfg.jetpack_fuel_consume);
    setf("jetpack_fuel_regen", cfg.jetpack_fuel_regen);
    setf("jetpack_gravity_mult", cfg.jetpack_gravity_mult);
    setf("jetpack_max_up_speed", cfg.jetpack_max_up_speed);
    setf("jetpack_speed_mult", cfg.jetpack_speed_mult);
    setf("jetpack_air_accel", cfg.jetpack_air_accel);

    float substeps = (float)cfg.max_substeps;
    setf("max_substeps", substeps);
    cfg.max_substeps = std::max(1, (int)std::lround(substeps));

    cfg.fixed_timestep = std::clamp(cfg.fixed_timestep, 1.0f / 360.0f, 1.0f / 20.0f);
    cfg.max_speed = std::max(0.1f, cfg.max_speed);
    cfg.run_multiplier = std::max(1.0f, cfg.run_multiplier);
    cfg.ground_acceleration = std::max(0.0f, cfg.ground_acceleration);
    cfg.ground_deceleration = std::max(0.0f, cfg.ground_deceleration);
    cfg.air_acceleration = std::max(0.0f, cfg.air_acceleration);
    cfg.air_deceleration = std::max(0.0f, cfg.air_deceleration);
    cfg.gravity = std::max(0.0f, cfg.gravity);
    cfg.fall_multiplier = std::max(cfg.rise_multiplier + 0.01f, cfg.fall_multiplier);
    cfg.jump_velocity = std::max(0.0f, cfg.jump_velocity);
    cfg.jump_buffer = std::clamp(cfg.jump_buffer, 0.0f, 0.35f);
    cfg.coyote_time = std::clamp(cfg.coyote_time, 0.0f, 0.35f);
    cfg.jump_cancel_multiplier = std::max(1.0f, cfg.jump_cancel_multiplier);
    cfg.terminal_velocity = std::max(1.0f, cfg.terminal_velocity);
    cfg.step_height = std::clamp(cfg.step_height, 0.0f, 3.0f);
    cfg.step_down_snap = std::clamp(cfg.step_down_snap, 0.0f, 1.5f);
    cfg.collider_height = std::clamp(cfg.collider_height, 1.0f, 2.5f);
    cfg.collider_width = std::clamp(cfg.collider_width, 0.3f, 1.2f);
    cfg.collider_depth = std::clamp(cfg.collider_depth, 0.3f, 1.2f);
    cfg.max_move_per_substep = std::clamp(cfg.max_move_per_substep, 0.05f, 0.95f);
    cfg.collision_skin = std::clamp(cfg.collision_skin, 0.0002f, 0.02f);
    cfg.slope_limit_normal_y = std::clamp(cfg.slope_limit_normal_y, 0.10f, 0.98f);
}

bool reload_physics_config(bool) {
    return reload_config<PhysicsConfig>("physics_config.json", g_physics_cfg, apply_physics_config_overrides, &g_physics_config_path);
}

// ============= Terrain config =============
// Extracted verbatim from main.cpp (original lines ~3264-3403).

// O arquivo de uma versao antiga traz dezenas de chaves do gerador anterior: sao ignoradas, porque
// nenhuma das de hoje reaproveita um nome com outro sentido.
static void apply_terrain_config_overrides(const std::string& text, TerrainConfig& cfg) {
    auto setf = [&](const char* key, float& value) {
        float parsed = 0.0f;
        if (parse_json_number(text, key, parsed)) value = parsed;
    };

    setf("sea_height", cfg.sea_height);
    setf("mountain_height", cfg.mountain_height);
    setf("volcano_height", cfg.volcano_height);
    setf("canyon_depth", cfg.canyon_depth);
    setf("ore_coverage", cfg.ore_coverage);

    cfg.sea_height = std::clamp(cfg.sea_height, 1.0f, 40.0f);
    cfg.mountain_height = std::clamp(cfg.mountain_height, 60.0f, 260.0f);
    cfg.volcano_height = std::clamp(cfg.volcano_height, 40.0f, 200.0f);
    cfg.canyon_depth = std::clamp(cfg.canyon_depth, 20.0f, 80.0f);
    cfg.ore_coverage = std::clamp(cfg.ore_coverage, 0.0f, 0.02f);
}

bool reload_terrain_config(bool) {
    return reload_config<TerrainConfig>("terrain_config.json", g_terrain_cfg, apply_terrain_config_overrides, &g_terrain_config_path);
}

// ============= Sky config =============
// Extracted verbatim from main.cpp (original lines ~3405-3547).

static void apply_sky_config_overrides(const std::string& text, SkyConfig& cfg) {
    auto setf = [&](const char* key, float& value) {
        float parsed = 0.0f;
        if (parse_json_number(text, key, parsed)) value = parsed;
    };

    setf("stars_density", cfg.stars_density);
    setf("stars_parallax", cfg.stars_parallax);
    setf("nebula_alpha", cfg.nebula_alpha);
    setf("nebula_parallax", cfg.nebula_parallax);
    setf("cloud_alpha", cfg.cloud_alpha);
    setf("cloud_parallax", cfg.cloud_parallax);
    setf("planet_radius", cfg.planet_radius);
    setf("planet_distance", cfg.planet_distance);
    setf("planet_orbit_speed", cfg.planet_orbit_speed);
    setf("planet_parallax", cfg.planet_parallax);
    setf("sun_radius", cfg.sun_radius);
    setf("sun_distance", cfg.sun_distance);
    setf("sun_halo_size", cfg.sun_halo_size);
    setf("bloom_intensity", cfg.bloom_intensity);
    setf("moon_radius", cfg.moon_radius);
    setf("moon_distance", cfg.moon_distance);
    setf("moon_orbit_speed", cfg.moon_orbit_speed);
    setf("moon_parallax", cfg.moon_parallax);
    setf("moon2_radius", cfg.moon2_radius);
    setf("moon2_distance", cfg.moon2_distance);
    setf("moon2_orbit_speed", cfg.moon2_orbit_speed);
    setf("moon2_parallax", cfg.moon2_parallax);
    setf("atmosphere_horizon_boost", cfg.atmosphere_horizon_boost);
    setf("atmosphere_zenith_boost", cfg.atmosphere_zenith_boost);
    setf("horizon_fade", cfg.horizon_fade);
    setf("fog_start_factor", cfg.fog_start_factor);
    setf("fog_end_factor", cfg.fog_end_factor);
    setf("fog_distance_bonus", cfg.fog_distance_bonus);
    setf("eclipse_frequency_days", cfg.eclipse_frequency_days);
    setf("eclipse_strength", cfg.eclipse_strength);

    cfg.stars_density = std::clamp(cfg.stars_density, 100.0f, 4000.0f);
    cfg.stars_parallax = std::clamp(cfg.stars_parallax, 0.0f, 0.15f);
    cfg.nebula_alpha = std::clamp(cfg.nebula_alpha, 0.0f, 1.0f);
    cfg.nebula_parallax = std::clamp(cfg.nebula_parallax, 0.0f, 0.2f);
    cfg.cloud_alpha = std::clamp(cfg.cloud_alpha, 0.0f, 1.0f);
    cfg.cloud_parallax = std::clamp(cfg.cloud_parallax, 0.0f, 0.2f);
    cfg.planet_radius = std::clamp(cfg.planet_radius, 20.0f, 500.0f);
    cfg.planet_distance = std::clamp(cfg.planet_distance, 300.0f, 3000.0f);
    cfg.planet_orbit_speed = std::clamp(cfg.planet_orbit_speed, 0.0f, 5.0f);
    cfg.planet_parallax = std::clamp(cfg.planet_parallax, 0.0f, 0.3f);
    cfg.sun_radius = std::clamp(cfg.sun_radius, 8.0f, 180.0f);
    cfg.sun_distance = std::clamp(cfg.sun_distance, 200.0f, 2500.0f);
    cfg.sun_halo_size = std::clamp(cfg.sun_halo_size, 1.0f, 4.0f);
    cfg.bloom_intensity = std::clamp(cfg.bloom_intensity, 0.0f, 1.5f);
    cfg.moon_radius = std::clamp(cfg.moon_radius, 5.0f, 150.0f);
    cfg.moon_distance = std::clamp(cfg.moon_distance, 200.0f, 3000.0f);
    cfg.moon_orbit_speed = std::clamp(cfg.moon_orbit_speed, 0.0f, 8.0f);
    cfg.moon_parallax = std::clamp(cfg.moon_parallax, 0.0f, 0.3f);
    cfg.moon2_radius = std::clamp(cfg.moon2_radius, 4.0f, 140.0f);
    cfg.moon2_distance = std::clamp(cfg.moon2_distance, 200.0f, 3000.0f);
    cfg.moon2_orbit_speed = std::clamp(cfg.moon2_orbit_speed, 0.0f, 8.0f);
    cfg.moon2_parallax = std::clamp(cfg.moon2_parallax, 0.0f, 0.3f);
    cfg.atmosphere_horizon_boost = std::clamp(cfg.atmosphere_horizon_boost, 0.0f, 1.0f);
    cfg.atmosphere_zenith_boost = std::clamp(cfg.atmosphere_zenith_boost, 0.0f, 1.0f);
    cfg.horizon_fade = std::clamp(cfg.horizon_fade, 0.0f, 1.0f);
    cfg.fog_start_factor = std::clamp(cfg.fog_start_factor, 0.1f, 0.9f);
    cfg.fog_end_factor = std::clamp(cfg.fog_end_factor, cfg.fog_start_factor + 0.05f, 1.3f);
    cfg.fog_distance_bonus = std::clamp(cfg.fog_distance_bonus, 0.0f, 160.0f);
    cfg.eclipse_frequency_days = std::clamp(cfg.eclipse_frequency_days, 0.5f, 40.0f);
    cfg.eclipse_strength = std::clamp(cfg.eclipse_strength, 0.0f, 1.0f);
}

bool reload_sky_config(bool) {
    return reload_config<SkyConfig>("sky_config.json", g_sky_cfg, apply_sky_config_overrides, &g_sky_config_path);
}

// ============= Camera config (apply only — see config_io.h for why
// reload_camera_config itself is defined in main.cpp instead) =============
// Extracted verbatim from main.cpp. NOT static: main.cpp's
// reload_camera_config needs to call these by name.

void apply_camera_config_overrides(const std::string& text, CameraConfig& cfg) {
    auto setf = [&](const char* key, float& value) {
        float parsed = 0.0f;
        if (parse_json_number(text, key, parsed)) value = parsed;
    };

    setf("spawn_distance", cfg.spawn_distance);
    setf("spawn_pitch", cfg.spawn_pitch);
    setf("spawn_yaw", cfg.spawn_yaw);

    setf("open_pitch", cfg.open_pitch);
    setf("semi_pitch", cfg.semi_pitch);
    setf("cave_pitch", cfg.cave_pitch);
    setf("emergency_pitch", cfg.emergency_pitch);

    setf("open_distance_scale", cfg.open_distance_scale);
    setf("semi_distance_scale", cfg.semi_distance_scale);
    setf("cave_distance_scale", cfg.cave_distance_scale);
    setf("emergency_distance_scale", cfg.emergency_distance_scale);

    setf("open_target_lift", cfg.open_target_lift);
    setf("semi_target_lift", cfg.semi_target_lift);
    setf("cave_target_lift", cfg.cave_target_lift);
    setf("emergency_target_lift", cfg.emergency_target_lift);

    setf("pitch_lerp", cfg.pitch_lerp);
    setf("distance_lerp", cfg.distance_lerp);
    setf("lift_lerp", cfg.lift_lerp);
    setf("step_height_lerp", cfg.step_height_lerp);
    setf("pitch_sensitivity", cfg.pitch_sensitivity);
    setf("min_pitch", cfg.min_pitch);
    setf("max_pitch", cfg.max_pitch);

    setf("cave_depth_start", cfg.cave_depth_start);
    setf("cave_depth_end", cfg.cave_depth_end);
    setf("enclosed_start", cfg.enclosed_start);
    setf("enclosed_end", cfg.enclosed_end);
    setf("occlusion_full", cfg.occlusion_full);
    setf("emergency_hidden_time", cfg.emergency_hidden_time);

    setf("transparency_alpha", cfg.transparency_alpha);
    setf("transparency_fade_in", cfg.transparency_fade_in);
    setf("transparency_fade_out", cfg.transparency_fade_out);

    setf("collision_probe_step", cfg.collision_probe_step);
    setf("collision_padding", cfg.collision_padding);
    setf("min_collision_distance", cfg.min_collision_distance);
    setf("debug_ray_length", cfg.debug_ray_length);

    cfg.spawn_distance = std::clamp(cfg.spawn_distance, 1.6f, 25.0f);
    cfg.spawn_pitch = std::clamp(cfg.spawn_pitch, 8.0f, 88.0f);
    while (cfg.spawn_yaw < 0.0f) cfg.spawn_yaw += 360.0f;
    while (cfg.spawn_yaw >= 360.0f) cfg.spawn_yaw -= 360.0f;

    cfg.open_pitch = std::clamp(cfg.open_pitch, 8.0f, 88.0f);
    cfg.semi_pitch = std::clamp(cfg.semi_pitch, cfg.open_pitch, 88.0f);
    cfg.cave_pitch = std::clamp(cfg.cave_pitch, cfg.semi_pitch, 88.0f);
    cfg.emergency_pitch = std::clamp(cfg.emergency_pitch, cfg.cave_pitch, 89.0f);

    cfg.open_distance_scale = std::clamp(cfg.open_distance_scale, 0.35f, 1.40f);
    cfg.semi_distance_scale = std::clamp(cfg.semi_distance_scale, 0.35f, 1.40f);
    cfg.cave_distance_scale = std::clamp(cfg.cave_distance_scale, 0.35f, 1.40f);
    cfg.emergency_distance_scale = std::clamp(cfg.emergency_distance_scale, 0.35f, 1.40f);

    cfg.open_target_lift = std::clamp(cfg.open_target_lift, 0.0f, 3.0f);
    cfg.semi_target_lift = std::clamp(cfg.semi_target_lift, 0.0f, 3.0f);
    cfg.cave_target_lift = std::clamp(cfg.cave_target_lift, 0.0f, 4.0f);
    cfg.emergency_target_lift = std::clamp(cfg.emergency_target_lift, 0.0f, 4.0f);

    cfg.pitch_lerp = std::clamp(cfg.pitch_lerp, 0.02f, 1.0f);
    cfg.distance_lerp = std::clamp(cfg.distance_lerp, 0.02f, 1.0f);
    cfg.lift_lerp = std::clamp(cfg.lift_lerp, 0.02f, 1.0f);
    cfg.step_height_lerp = std::clamp(cfg.step_height_lerp, 0.02f, 1.0f);
    cfg.pitch_sensitivity = std::clamp(cfg.pitch_sensitivity, 0.10f, 2.0f);
    // -80 e o piso pratico: abaixo disso a camera fica quase sob os pes e o corpo do jogador tapa
    // a tela inteira. 89 no teto porque em 90 exato o vetor de view fica paralelo ao up e a
    // matriz de camera degenera.
    cfg.min_pitch = std::clamp(cfg.min_pitch, -80.0f, 0.0f);
    cfg.max_pitch = std::clamp(cfg.max_pitch, 10.0f, 89.0f);

    cfg.cave_depth_start = std::clamp(cfg.cave_depth_start, 0.0f, 10.0f);
    cfg.cave_depth_end = std::clamp(cfg.cave_depth_end, cfg.cave_depth_start + 0.05f, 20.0f);
    cfg.enclosed_start = std::clamp(cfg.enclosed_start, 0.0f, 1.0f);
    cfg.enclosed_end = std::clamp(cfg.enclosed_end, cfg.enclosed_start + 0.01f, 1.0f);
    cfg.occlusion_full = std::clamp(cfg.occlusion_full, 0.05f, 1.0f);
    cfg.emergency_hidden_time = std::clamp(cfg.emergency_hidden_time, 0.05f, 3.0f);

    cfg.transparency_alpha = std::clamp(cfg.transparency_alpha, 0.05f, 0.95f);
    cfg.transparency_fade_in = std::clamp(cfg.transparency_fade_in, 0.1f, 40.0f);
    cfg.transparency_fade_out = std::clamp(cfg.transparency_fade_out, 0.1f, 40.0f);
    cfg.collision_probe_step = std::clamp(cfg.collision_probe_step, 0.04f, 0.60f);
    cfg.collision_padding = std::clamp(cfg.collision_padding, 0.05f, 1.50f);
    cfg.min_collision_distance = std::clamp(cfg.min_collision_distance, 0.20f, 4.0f);
    cfg.debug_ray_length = std::clamp(cfg.debug_ray_length, 1.0f, 20.0f);
}

// NOTE: reload_camera_config is intentionally NOT defined here — see the comment on its
// declaration in config_io.h. It lives in main.cpp instead.

// ============= Mining config =============
// Extracted verbatim from main.cpp (original lines ~3712-3811).

static void apply_mining_config_overrides(const std::string& text, MiningConfig& cfg) {
    auto setf = [&](const char* key, float& value) {
        float parsed = 0.0f;
        if (parse_json_number(text, key, parsed)) value = parsed;
    };
    auto seti = [&](const char* key, int& value) {
        float parsed = 0.0f;
        if (parse_json_number(text, key, parsed)) value = (int)std::lround(parsed);
    };

    setf("hit_interval", cfg.hit_interval);
    setf("hit_interval_min", cfg.hit_interval_min);
    setf("early_game_speed_mult", cfg.early_game_speed_mult);
    setf("late_game_speed_mult", cfg.late_game_speed_mult);
    seti("hits_sand", cfg.hits_sand);
    seti("hits_dirt", cfg.hits_dirt);
    seti("hits_ice", cfg.hits_ice);
    seti("hits_snow", cfg.hits_snow);
    seti("hits_stone", cfg.hits_stone);
    seti("hits_metal", cfg.hits_metal);
    seti("hits_crystal", cfg.hits_crystal);
    seti("hits_ore", cfg.hits_ore);
    seti("hits_wood", cfg.hits_wood);
    seti("hits_modules", cfg.hits_modules);

    cfg.hit_interval = std::clamp(cfg.hit_interval, 0.06f, 0.80f);
    cfg.hit_interval_min = std::clamp(cfg.hit_interval_min, 0.04f, cfg.hit_interval);
    cfg.early_game_speed_mult = std::clamp(cfg.early_game_speed_mult, 0.50f, 3.00f);
    cfg.late_game_speed_mult = std::clamp(cfg.late_game_speed_mult, 0.35f, 2.50f);

    cfg.hits_sand = std::clamp(cfg.hits_sand, 1, 8);
    cfg.hits_dirt = std::clamp(cfg.hits_dirt, 1, 8);
    cfg.hits_ice = std::clamp(cfg.hits_ice, 1, 8);
    cfg.hits_snow = std::clamp(cfg.hits_snow, 1, 8);
    cfg.hits_stone = std::clamp(cfg.hits_stone, 1, 12);
    cfg.hits_metal = std::clamp(cfg.hits_metal, 1, 12);
    cfg.hits_crystal = std::clamp(cfg.hits_crystal, 1, 14);
    cfg.hits_ore = std::clamp(cfg.hits_ore, 1, 12);
    cfg.hits_wood = std::clamp(cfg.hits_wood, 1, 10);
    cfg.hits_modules = std::clamp(cfg.hits_modules, 1, 14);
}

bool reload_mining_config(bool) {
    return reload_config<MiningConfig>("mining_config.json", g_mining_cfg, apply_mining_config_overrides, &g_mining_config_path);
}

// ============= Player visual config =============
// Extracted verbatim from main.cpp (original lines ~3813-3907).

static void apply_player_visual_config_overrides(const std::string& text, PlayerVisualConfig& cfg) {
    auto setf = [&](const char* key, float& value) {
        float parsed = 0.0f;
        if (parse_json_number(text, key, parsed)) value = parsed;
    };

    setf("breathing_amp", cfg.breathing_amp);
    setf("breathing_speed", cfg.breathing_speed);
    setf("walk_bob_amp", cfg.walk_bob_amp);
    setf("walk_bob_speed", cfg.walk_bob_speed);
    setf("walk_weight_amp", cfg.walk_weight_amp);
    setf("mine_impact_amp", cfg.mine_impact_amp);
    setf("idle_sway_amp", cfg.idle_sway_amp);
    setf("idle_sway_speed", cfg.idle_sway_speed);
    setf("visor_reflect_alpha", cfg.visor_reflect_alpha);
    setf("headlamp_intensity", cfg.headlamp_intensity);
    setf("suit_wear_strength", cfg.suit_wear_strength);
    setf("suit_dirt_strength", cfg.suit_dirt_strength);
    setf("suit_frost_strength", cfg.suit_frost_strength);
    setf("suit_damage_strength", cfg.suit_damage_strength);

    cfg.breathing_amp = std::clamp(cfg.breathing_amp, 0.0f, 0.08f);
    cfg.breathing_speed = std::clamp(cfg.breathing_speed, 0.2f, 8.0f);
    cfg.walk_bob_amp = std::clamp(cfg.walk_bob_amp, 0.0f, 0.20f);
    cfg.walk_bob_speed = std::clamp(cfg.walk_bob_speed, 2.0f, 24.0f);
    cfg.walk_weight_amp = std::clamp(cfg.walk_weight_amp, 0.0f, 0.30f);
    cfg.mine_impact_amp = std::clamp(cfg.mine_impact_amp, 0.0f, 0.50f);
    cfg.idle_sway_amp = std::clamp(cfg.idle_sway_amp, 0.0f, 0.06f);
    cfg.idle_sway_speed = std::clamp(cfg.idle_sway_speed, 0.2f, 6.0f);
    cfg.visor_reflect_alpha = std::clamp(cfg.visor_reflect_alpha, 0.0f, 1.0f);
    cfg.headlamp_intensity = std::clamp(cfg.headlamp_intensity, 0.0f, 2.0f);
    cfg.suit_wear_strength = std::clamp(cfg.suit_wear_strength, 0.0f, 1.0f);
    cfg.suit_dirt_strength = std::clamp(cfg.suit_dirt_strength, 0.0f, 1.0f);
    cfg.suit_frost_strength = std::clamp(cfg.suit_frost_strength, 0.0f, 1.0f);
    cfg.suit_damage_strength = std::clamp(cfg.suit_damage_strength, 0.0f, 1.0f);
}

bool reload_player_visual_config(bool) {
    return reload_config<PlayerVisualConfig>("player_visual.json", g_player_visual_cfg, apply_player_visual_config_overrides, &g_player_visual_config_path);
}

// ============= Game Settings (unico config que o jogador altera e precisa SALVAR) =========
// Os 5 configs acima sao arquivos de ajuste do desenvolvedor (carregados 1x, editados a mao)
// - GameSettings e' diferente: o jogador muda esses valores pelo menu de Configuracoes
// (ui_menu.cpp) e espera que persistam entre sessoes (antes desta mudanca, nada disso era
// salvo - resetava tudo pro padrao a cada vez que o jogo abria).
static void apply_game_settings_overrides(const std::string& text, GameSettings& cfg) {
    auto setf = [&](const char* key, float& value) {
        float parsed = 0.0f;
        if (parse_json_number(text, key, parsed)) value = parsed;
    };
    auto setb = [&](const char* key, bool& value) {
        bool parsed = false;
        if (parse_json_bool(text, key, parsed)) value = parsed;
    };

    setf("ui_scale", cfg.ui_scale);
    setf("camera_sensitivity", cfg.camera_sensitivity);
    setb("invert_y", cfg.invert_y);
    setf("brightness", cfg.brightness);
    setf("contrast", cfg.contrast);
    setf("music_volume", cfg.music_volume);
    setf("sfx_volume", cfg.sfx_volume);
    setb("music_enabled", cfg.music_enabled);
    setb("sfx_enabled", cfg.sfx_enabled);
    setb("lighting_enabled", cfg.lighting_enabled);
    setb("lighting_shadows_enabled", cfg.lighting_shadows_enabled);
    setf("lighting_bloom_intensity", cfg.lighting_bloom_intensity);
    setf("lighting_vignette_intensity", cfg.lighting_vignette_intensity);

    auto seti = [&](const char* key, int& value) {
        float parsed = 0.0f;
        if (parse_json_number(text, key, parsed)) value = std::clamp((int)parsed, 0, 2);
    };
    seti("difficulty", cfg.difficulty);
    seti("subtitles", cfg.subtitles);
    seti("graphics_quality", cfg.graphics_quality);
    setb("mouse_look_always", cfg.mouse_look_always);
    setb("camera_shake", cfg.camera_shake);
    setb("hud_always_visible", cfg.hud_always_visible);
    setb("fullscreen", cfg.fullscreen);
    setb("vsync", cfg.vsync);

    cfg.ui_scale = std::clamp(cfg.ui_scale, 0.75f, 1.5f);
    cfg.camera_sensitivity = std::clamp(cfg.camera_sensitivity, 0.06f, 0.5f);
    cfg.brightness = std::clamp(cfg.brightness, 0.5f, 1.5f);
    cfg.music_volume = std::clamp(cfg.music_volume, 0.0f, 1.0f);
    cfg.sfx_volume = std::clamp(cfg.sfx_volume, 0.0f, 1.0f);
    cfg.lighting_bloom_intensity = std::clamp(cfg.lighting_bloom_intensity, 0.0f, 1.0f);
    cfg.lighting_vignette_intensity = std::clamp(cfg.lighting_vignette_intensity, 0.0f, 0.6f);
}

// game_settings.json NAO passa por find_config_path, ao contrario dos outros seis. A razao
// e' que ele e' o unico config que o JOGADOR escreve: e' regravado a cada ajuste no menu de
// Configuracoes. Se fosse resolvido pela cadeia generica, uma copia ao lado do exe ganharia do
// diretorio do usuario e o jogo tentaria regravar dentro da pasta de instalacao - que em
// Program Files nao e' gravavel, e a falha era engolida (`if (!f) return;`). Foi exatamente o bug
// que o jogador reportou uma vez como "o jogo nao guarda minhas configuracoes".
//
// Entao o caminho canonico e' sempre user_data_dir(), com UMA migracao: se ainda nao existe la mas
// existe numa das posicoes antigas (CWD ou ao lado do exe), o conteudo e' copiado para o novo lugar
// - as preferencias de quem ja jogava nao se perdem.
static std::string resolve_game_settings_path() {
    std::string canonical = user_data_path("game_settings.json");
    if (file_exists(canonical) || user_data_dir_is_custom()) return canonical;

    const std::string legacy[] = {std::string("game_settings.json"),
                                  exe_dir().empty() ? std::string() : (exe_dir() + "game_settings.json")};
    for (const std::string& old : legacy) {
        if (old.empty() || !file_exists(old)) continue;
        std::ifstream in(old);
        if (!in) continue;
        std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        std::ofstream out(canonical, std::ios::trunc);
        if (!out) break;
        out << text;
        log_line("game_settings.json migrado de '%s' para '%s'", old.c_str(), canonical.c_str());
        break;
    }
    return canonical;
}

bool reload_game_settings(bool create_if_missing) {
    g_game_settings_path = resolve_game_settings_path();

    GameSettings cfg = GameSettings{};
    bool loaded = false;
    std::ifstream f(g_game_settings_path);
    if (f) {
        std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        apply_game_settings_overrides(text, cfg);
        loaded = true;
    }
    g_settings = cfg;
    if (!loaded && create_if_missing) save_game_settings();
    return loaded;
}

// Escreve o g_settings ATUAL (nao os padroes) - chamado sempre que o jogador muda algo no
// menu de Configuracoes (ui_menu.cpp), pra persistir na hora sem precisar de um botao
// "Salvar" separado (mesmo espirito de aplicar audio/camera na hora ja usado ali).
void save_game_settings() {
    std::string path = g_game_settings_path.empty() ? "game_settings.json" : g_game_settings_path;
    std::ofstream f(path, std::ios::trunc);
    if (!f) { log_line("FALHA ao gravar configuracoes em '%s'", path.c_str()); return; }
    f <<
"{\n"
"  \"ui_scale\": " << g_settings.ui_scale << ",\n"
"  \"camera_sensitivity\": " << g_settings.camera_sensitivity << ",\n"
"  \"invert_y\": " << (g_settings.invert_y ? "true" : "false") << ",\n"
"  \"brightness\": " << g_settings.brightness << ",\n"
"  \"contrast\": " << g_settings.contrast << ",\n"
"  \"music_volume\": " << g_settings.music_volume << ",\n"
"  \"sfx_volume\": " << g_settings.sfx_volume << ",\n"
"  \"music_enabled\": " << (g_settings.music_enabled ? "true" : "false") << ",\n"
"  \"sfx_enabled\": " << (g_settings.sfx_enabled ? "true" : "false") << ",\n"
"  \"lighting_enabled\": " << (g_settings.lighting_enabled ? "true" : "false") << ",\n"
"  \"lighting_shadows_enabled\": " << (g_settings.lighting_shadows_enabled ? "true" : "false") << ",\n"
"  \"lighting_bloom_intensity\": " << g_settings.lighting_bloom_intensity << ",\n"
"  \"lighting_vignette_intensity\": " << g_settings.lighting_vignette_intensity << ",\n"
"  \"difficulty\": " << g_settings.difficulty << ",\n"
"  \"subtitles\": " << g_settings.subtitles << ",\n"
"  \"graphics_quality\": " << g_settings.graphics_quality << ",\n"
"  \"mouse_look_always\": " << (g_settings.mouse_look_always ? "true" : "false") << ",\n"
"  \"camera_shake\": " << (g_settings.camera_shake ? "true" : "false") << ",\n"
"  \"hud_always_visible\": " << (g_settings.hud_always_visible ? "true" : "false") << ",\n"
"  \"fullscreen\": " << (g_settings.fullscreen ? "true" : "false") << ",\n"
"  \"vsync\": " << (g_settings.vsync ? "true" : "false") << "\n"
"}\n";
}
