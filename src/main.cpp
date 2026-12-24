#include "raylib_platform.h"
#include "gfx/gfx.h"
#include "math_core.h"
#include "noise.h"
#include "blocks.h"
#include "textures.h"
#include "config_types.h"
#include "world.h"
#include "camera.h"
#include "config_io.h"
#include "game_state.h"
#include "player_physics.h"
#include "items_particles.h"
#include "inventory_crafting.h"
#include "modules_building.h"
#include "font.h"                // init_font/draw_text/estimate_text_w_px (font extraction stage)
#include "save_load.h"           // save_game/load_game (save_load extraction stage)
#include "minimap.h"             // fog of war, waypoints, minimap/world map render (minimap extraction stage)
#include "render_primitives.h"   // render_quad/render_cube_3d/render_wall_3d_tex/etc. (render_primitives extraction stage)
#include "aim_camera.h"
#include "player_visual.h"
#include "lighting.h"            // Light2D/g_lighting/compute_lightmap/sample_lightmap/etc. (lighting extraction stage)
#include "sky.h"                 // SkyPalette/compute_sky_palette/render_alien_sky/update_shooting_stars (sky extraction stage)
#include "ui_hud.h"              // render_hud (ui_hud extraction stage)
#include "ui_menu.h"             // render_menus/update_menu_input (ui_menu extraction stage)
#include "building_interaction.h" // update_mining_and_placement (building_interaction extraction stage)
#include "ui_build_menu.h"        // render_build_menu/update_build_menu_input (menu de construcao)
#include "input.h"                // key_down/key_pressed (input extraction stage)
#include "game_clock.h"           // game_frame_time/game_fps (relogio unico do jogo)
#include "objectives.h"           // objectives_victory_celebration_remaining (player objectives feature)
#include "creatures.h"            // update_creatures/creatures_draw/try_craft_laser_pistol
#include "audio.h"                // play_meteor_impact_sound
#include "terrain/terrain.h"
#include "prop_meshes.h"       // prop_meshes_draw - pedras decorativas de malha gerada
#include "base_interior.h"        // base_interior_draw (mobilia/plantas/teto das salas)
#include "interiors.h"             // interiors_update/interior_at (exterior selado + interiores)
#include "base_exterior.h"         // base_exterior_draw (o modelo proprio do exterior)
#include "module_models.h"         // modules_draw (geometria propria de cada modulo)
#include "meteor_crater.h"
#include "world_parts.h"           // objects_draw e as outras partes do mundo
#include "session_state.h"
#include "terrain_surface.h"

// ===========================
// TERRAFORMA - o nome e a versao vivem em src/version.h (gerado do project() do CMake).
// (Antes: raylib 5.5 sobre rlgl - a nota "Win32 + OpenGL immediate mode" aqui era de antes da migracao.)
// ===========================

// ============= SISTEMA DE CORES CENTRALIZADO (UX) =============
// Cores funcionais - cada cor tem significado consistente
static const float kColorHp[]       = {0.90f, 0.14f, 0.18f, 1.0f};   // Vermelho - vida/dano
static const float kColorOxygen[]   = {0.20f, 0.85f, 0.55f, 1.0f};   // Verde - oxigenio
static const float kColorWater[]    = {0.25f, 0.65f, 0.95f, 1.0f};   // Azul - agua
static const float kColorEnergy[]   = {0.95f, 0.84f, 0.25f, 1.0f};   // Amarelo - energia
static const float kColorFood[]     = {0.85f, 0.65f, 0.25f, 1.0f};   // Laranja - comida
static const float kColorDanger[]   = {0.95f, 0.35f, 0.20f, 1.0f};   // Vermelho-laranja - perigo
static const float kColorSuccess[]  = {0.30f, 0.95f, 0.45f, 1.0f};   // Verde brilhante - sucesso
static const float kColorLocked[]   = {0.50f, 0.50f, 0.55f, 1.0f};   // Cinza - bloqueado
static const float kColorWarning[]  = {0.95f, 0.75f, 0.20f, 1.0f};   // Amarelo-laranja - aviso

// Cores de UI - paineis e textos
static const float kColorPanelBg[]      = {0.08f, 0.08f, 0.10f, 0.85f};  // Fundo de painel
static const float kColorPanelBorder[]  = {0.30f, 0.55f, 0.85f, 0.90f};  // Borda azul
static const float kColorTextPrimary[]  = {0.95f, 0.95f, 0.95f, 1.0f};   // Texto principal
static const float kColorTextSecondary[]= {0.70f, 0.70f, 0.75f, 0.90f};  // Texto secundario
static const float kColorHighlight[]    = {0.95f, 0.95f, 0.35f, 0.90f};  // Destaque amarelo
static const float kColorSelection[]    = {0.35f, 0.65f, 0.95f, 0.80f};  // Selecao azul

// ============= Resources & Global State =============
// BASE resources (stored in the base, modules fill these). Lost "static": respawn_player_at_base()/
// spawn_player_new_game() (extracted to player_physics.cpp) need external linkage to read/write
// some of these - same pattern as g_oxygen/g_water_res/etc. in textures.cpp.
float g_base_energy = 50.0f;   // 0..500 (energy stored in base)
float g_base_water = 50.0f;    // 0..200 (water stored in base)
float g_base_oxygen = 50.0f;   // 0..200 (oxygen stored in base)
float g_base_food = 50.0f;     // 0..200 (food stored in base)
float g_base_integrity = 100.0f;  // 0..100 (base structural integrity)

static constexpr float kBaseEnergyMax = 500.0f;
static constexpr float kBaseWaterMax = 200.0f;
static constexpr float kBaseOxygenMax = 200.0f;
static constexpr float kBaseFoodMax = 200.0f;
static constexpr float kBaseIntegrityMax_Global = 100.0f;  // For reference before full declaration

// ConstructionJob struct + g_construction_queue moved to modules_building.h/.cpp
// (verbatim) - this is the items_particles/modules_building/inventory_crafting
// extraction stage. modules_building.h (included above) supplies the "extern
// std::vector<ConstructionJob> g_construction_queue;" declaration this file relies on
// (build-menu render/input, build_physics_test_map). The clear_construction_queue()
// wrapper that used to live here is gone: it existed only because player_physics.cpp had
// just a forward declaration of ConstructionJob (an incomplete type, for which
// std::vector<T>::clear() is not guaranteed to work per the standard); now that
// player_physics.cpp includes modules_building.h directly (see its own comment), it
// calls g_construction_queue.clear() itself.

// Alert struct moved to game_state.h (verbatim); g_alerts (the vector) stays here since
// it's used throughout this file's alert system, not just by the feedback subsystem
// extracted into game_state.cpp. Lost "static": spawn_player_new_game() (extracted to
// player_physics.cpp) also clears it.
std::vector<Alert> g_alerts;

// PLAYER resources (suit tanks, refilled at base). Lost "static": respawn_player_at_base()/
// spawn_player_new_game() (extracted to player_physics.cpp) read/write these.
float g_player_oxygen = 100.0f;  // 0..100 (suit O2 tank)
float g_player_water = 100.0f;   // 0..100 (suit water tank)
float g_player_food = 100.0f;    // 0..100 (carried food)

// Integridade do traje (0..100) - dreno CONTINUO (nao timer-depois-dano como os outros
// perigos) enquanto longe do abrigo da base. So sobe reparando na hora (tecla F, custo em
// Metal/Components/Crystal - a MESMA carteira do upgrade de modulo, tecla R) - de proposito
// NAO gatilhado so na base, senao viraria so mais um item da rotina de recarga que ja
// existe la (ver "PLAYER IS AT BASE" em modules_building.cpp) e perderia a tensao real de
// escolha (upgrade vs. reparo) minerando. Chegar a 0 nao mata na hora - so amplifica o
// dreno de O2/agua/comida (ver suit_use_mult em modules_building.cpp/update_modules()).
float g_suit_integrity = 100.0f;

// Legacy compatibility (these map to player resources now). g_energy/g_food lost
// "static": spawn_player_new_game() (extracted to player_physics.cpp) writes them too.
float g_energy = 0.0f;        // Deprecated, use g_base_energy
float g_water_res = 0.0f;     // Deprecated, maps to g_player_water
float g_oxygen = 0.0f;        // Deprecated, maps to g_player_oxygen
float g_food = 100.0f;        // Deprecated, maps to g_player_food

// g_terraform/g_victory/g_co2_level/g_phase lost "static" here: world.cpp's
// recompute_terraform_score/update_phase/terraform_step/melt_ice_around (extracted from
// this file) need external linkage to read/write them from another translation unit -
// same pattern as g_oxygen/g_water_res/etc. in textures.cpp.
float g_terraform = 0.0f;     // 0..100 (computed)
bool g_victory = false;

// Atmosphere & Temperature (Realistic Terraforming)
float g_temperature = -60.0f;  // Starting temp in Celsius (Mars-like)
float g_co2_level = 0.0f;      // 0..100 (atmospheric CO2)
float g_atmosphere = 0.0f;     // 0..100 (atmosphere density)
TerraPhase g_phase = TerraPhase::Frozen;

static constexpr float kEnergyMax = 500.0f;
static constexpr float kTempFrozen = -20.0f;    // Below this: frozen
static constexpr float kTempThawing = 0.0f;     // Water can be liquid
// kTempThawing used to be needed here too (update_modules()'s global ice-melt timer used
// to compare against it directly), but update_modules() has since moved to
// modules_building.cpp (this stage), which keeps its own file-local copy of this same
// literal value instead (see the comment there) - same pattern already used by
// world.cpp (update_phase()/melt_ice_around()) below. kTempThawing itself is left here
// unused rather than removed, to keep this stage's diff minimal and low-risk.
// kTempHabitable/kTempTarget moved to world.cpp only (defined there, static to that TU):
// they were exclusively used by update_phase(), which moved there too.

// Unlock System - tracks total resources ever collected
// UnlockProgress struct moved to game_state.h (verbatim); g_unlocks (the instance) stays
// here since it's used throughout this file's build/unlock logic, not just by the
// feedback subsystem extracted into game_state.cpp. Lost "static": spawn_player_new_game()
// (extracted to player_physics.cpp) resets it on new game.
UnlockProgress g_unlocks;

// ============= SISTEMA DE ONBOARDING =============
// OnboardingState struct + g_onboarding instance moved to game_state.h/game_state.cpp
// (this is the game state / feedback / onboarding extraction stage).

// ============= CONFIGURACOES DE ACESSIBILIDADE =============
// GameSettings struct moved to game_state.h (verbatim); g_settings (the instance) stays
// owned here (not moved with the feedback subsystem into game_state.cpp), but it lost
// "static": ui_menu.cpp's render_menus()/update_menu_input() (the ui_menu extraction
// stage - Settings screen render + A/D value adjustment) now read/write it from another
// translation unit - same pattern as g_terrain_cfg/g_base_cfg etc. above.
GameSettings g_settings;

// ============= FEEDBACK VISUAL =============
// g_screen_flash_red/green, g_hotbar_bounce(+_slot), the CollectPopup struct +
// g_collect_popups, and the unlock-popup globals all moved to
// game_state.h/game_state.cpp (this is the game state / feedback / onboarding
// extraction stage).

// Base location (landing site). g_base_x/g_base_y/g_show_build_menu/g_build_menu_selection
// lost "static": spawn_player_at_base()/spawn_player_new_game() (extracted to
// player_physics.cpp) read/write them - same pattern as g_oxygen/g_water_res/etc. in
// textures.cpp. Still owned by main.cpp: even though generate_base()/update_modules()
// (modules_building.cpp, this stage) and rebuild_modules_from_world() now read/write
// g_base_x/g_base_y too (via their own extern declarations), this file's build-menu
// render/input and HUD code remain their heaviest users, so they stay here for now.
int g_base_x = 0;
int g_base_y = 0;
bool g_show_build_menu = false;
int g_build_menu_selection = 0;
// Posicao do mouse na tela. g_mouse_x/g_mouse_y/g_mouse_left_clicked lost "static" here:
// ui_hud.cpp's render_hud() (extracted this stage - hotbar slot hit-testing, crosshair)
// needs external linkage to read them - same pattern as g_oxygen/g_water_res/etc. in
// textures.cpp.
int g_mouse_x = 0;
int g_mouse_y = 0;
bool g_mouse_left_clicked = false;  // Flag para clique esquerdo (single frame)
bool g_mouse_right_clicked = false; // Clique direito (single frame). Consumido pelo mapa-mundi
                                   // para remover marcador; a colocacao de bloco em jogo usa
                                   // IsMouseButtonDown direto, e o mapa retorna antes dela.

// BuildSlotInfo struct + g_build_slots moved to modules_building.h/.cpp (verbatim) - this
// is the items_particles/modules_building/inventory_crafting extraction stage.
// modules_building.h (included above) supplies the "extern std::vector<BuildSlotInfo>
// g_build_slots;" declaration this file relies on (build-menu render/input,
// generate_base(), build_physics_test_map).

// g_terrain_cfg/g_sky_cfg/g_mining_cfg/g_player_visual_cfg (and their *_config_path
// siblings below) lost "static" here: config_io.cpp's reload_terrain_config/
// reload_sky_config/reload_mining_config/reload_player_visual_config (extracted from
// this file) need external linkage to read/write them from another translation unit —
// same pattern as g_oxygen/g_water_res/etc. in textures.cpp. g_camera_cfg also lost
// "static" (it used to stay static here because only reload_camera_config, still defined
// in this file, touched it) now that camera.cpp reads it too (collision probing, mode
// tuning, etc.) via its own extern declaration. g_camera_config_path stays static: only
// reload_camera_config (still in this file) touches it.
TerrainConfig g_terrain_cfg = {};
SkyConfig g_sky_cfg = {};
CameraConfig g_camera_cfg = {};
MiningConfig g_mining_cfg = {};
PlayerVisualConfig g_player_visual_cfg = {};
// g_base_cfg also lost "static" here (same reasoning as g_terrain_cfg etc. above):
// modules_building.cpp's update_modules() (extracted from this file) now reads it
// (safe_radius, recharge_*_rate, repair_player_hp_per_sec, jetpack_refuel_per_sec) from
// another translation unit. Note this is only the instance losing "static" - the
// BaseConfig struct definition itself (config_types.h) is untouched by this stage.
BaseConfig g_base_cfg = {};
// g_map_cfg lost "static" here: minimap.cpp's render_minimap/render_world_map/add_waypoint/
// remove_nearest_waypoint (extracted from this file) need external linkage to read it from
// another translation unit - same pattern as g_terrain_cfg etc. above.
MapConfig g_map_cfg = {};
// g_minimap lost "static": spawn_player_new_game() (extracted to player_physics.cpp)
// resets its fog-of-war/waypoints on new game.
MiniMapRuntime g_minimap = {};
std::string g_terrain_config_path = "terrain_config.json";
std::string g_sky_config_path = "sky_config.json";
static std::string g_camera_config_path = "camera_config.json";
std::string g_mining_config_path = "mining_config.json";
std::string g_player_visual_config_path = "player_visual.json";

// struct World moved to world.h (see there for the type + its inline accessors); the
// out-of-line World::gen() terrain generator, and the terraforming free functions that
// used to sit near it in this file, moved to world.cpp.

// Forward declarations (gameplay/render below)
// save_game/load_game forward declarations removed: they moved to save_load.h (real,
// non-static declarations there now) as part of the save_load extraction stage.
// rebuild_modules_from_world/generate_base forward declarations removed: they moved to
// modules_building.h (real, non-static declarations there now) as part of the
// items_particles/modules_building/inventory_crafting extraction stage.
// surface_block_at/object_block_at/surface_height_at/get_block_height forward
// declarations removed: they moved to world.h (real, non-static declarations there now)
// as part of the world/terrain extraction.
// render_quad forward declaration removed: it now comes from render_primitives.h (included
// at the top of this file), whose real (non-forward) declaration supplies it - render_quad's
// definition moved out to render_primitives.cpp as part of the render_primitives/render_player
// extraction stage.
// draw_text forward declaration removed: it now comes from font.h (included at the top of
// this file), which is already visible here.
// set_toast forward declaration removed: it now comes from game_state.h (included at
// the top of this file), which is already visible here.
// reset_player_physics_runtime/step_player_physics forward declarations removed: they
// now come from player_physics.h (included at the top of this file), which also
// supplies the real (non-forward) PlayerPhysicsInput definition.
static void build_physics_test_map(World& world);

// ============= Gameplay State =============
// g_quit lost "static" here: ui_menu.cpp's update_menu_input() (Sair/ESC-from-main-menu
// handling, the ui_menu extraction stage) sets it from another translation unit now - the
// WinMain message loop and WindowProc below (still in this file) keep reading/writing it too.
bool g_quit = false;
static constexpr float TILE_PX = 16.0f;

// Sistema de zoom para melhor visibilidade
static float g_zoom = 2.0f;  // Zoom padrao 2x (tiles aparecem 32px)
static constexpr float kMinZoom = 1.5f;
static constexpr float kMaxZoom = 4.0f;

// g_world's definition moved to world.cpp (natural owner of the World type it points to);
// world.h supplies the "extern World* g_world;" declaration this file relies on.
// g_cam_pos lost "static" here: save_load.cpp's load_game() (extracted from this file)
// needs external linkage to write it on load - same pattern as g_shooting_stars below.
// This file keeps the definition (legacy 2D camera position, still used for smoothing
// elsewhere in this file).
Vec2 g_cam_pos = {0.0f, 0.0f};  // Mantido para compatibilidade temporaria

// Camera3D/CameraMode/CameraDebugRay and the camera update/collision/visibility functions
// (reset_camera_near_player, update_camera_position, apply_look_at, apply_perspective,
// get_mouse_ray_direction, check_camera_collision, update_camera_for_frame, etc.) moved to
// camera.h/camera.cpp. g_camera and its adaptive-mode state (g_camera_mode, ...) moved with
// them; camera.h supplies the "extern Camera3D g_camera;" (and friends) this file relies on.
bool g_debug = false;  // General debug toggle (not camera-specific); lost "static" here
                       // because camera.cpp's update_camera_for_frame() also reads it.

// struct Player + g_player, TerrainPhysicsType/PhysicsRayDebug/PhysicsRuntime/
// PlayerPhysicsInput + g_physics, and get_player_render_pos()/get_player_render_y()
// moved to player_physics.h/.cpp (this is the player/physics extraction stage).
// player_physics.h (included at the top of this file) supplies the "extern Player
// g_player;" / "extern PhysicsRuntime g_physics;" declarations this file relies on.

// g_physics_cfg/g_physics_config_path lost "static": config_io.cpp's
// reload_physics_config needs external linkage to read/write them (same pattern as
// g_terrain_cfg above / g_oxygen etc. in textures.cpp).
PhysicsConfig g_physics_cfg = {};
std::string g_physics_config_path = "physics_config.json";

// update_camera_for_frame() moved to camera.cpp (camera.h supplies its declaration).

// g_inventory/g_selected moved to inventory_crafting.h/.cpp (this stage) - their natural
// owner among the modules extracted so far. inventory_crafting.h (included at the top of
// this file) supplies the "extern std::array<int, kBlockTypeCount> g_inventory;"/"extern
// Block g_selected;" declarations this file relies on (mining, HUD, hotbar, save/load,
// build menu); player_physics.cpp's spawn_player_new_game() (which grants the starter kit
// and resets the selected block) now gets them from that header too, instead of its own
// local extern declarations.

// g_prev_lmb/g_prev_rmb/g_prev_e lost "static" here: building_interaction.cpp's
// update_mining_and_placement() (the building_interaction extraction stage) needs external
// linkage to read/write them from another translation unit - same pattern as
// g_oxygen/g_water_res/etc. in textures.cpp.
bool g_prev_lmb = false;
bool g_prev_rmb = false;
static bool g_prev_esc = false;
static bool g_prev_enter = false;
bool g_prev_e = false;  // Tecla de interacao (top-down)
static bool g_prev_f3 = false;
static bool g_prev_f6 = false;
static bool g_prev_f7 = false;
static bool g_prev_h = false;
static bool g_prev_tab = false;
static bool g_prev_b = false;
static bool g_prev_v = false;
static bool g_prev_m = false;
static bool g_prev_r = false;
static bool g_prev_c = false;
static bool g_prev_f = false; // Reparar traje (ver g_suit_integrity) - R ja e "remover waypoint" so com o mapa aberto
static bool g_prev_g = false; // Refinar na Oficina (ver try_refine_at_workshop())
static bool g_prev_n = false; // Fabricar Componentes na Oficina (ver try_fabricate_components())
static bool g_prev_t = false; // Scanner (ver scan_for_points_of_interest(), minimap.cpp)
static bool g_prev_f4 = false; // Debug de distribuicao geologica no mapa (ver g_geo_debug_mode)
static bool g_prev_p = false; // Fabricar Pistola de Laser (ver try_craft_laser_pistol())
static bool g_prev_u = false; // Aprimorar a Pistola de Laser (ver try_upgrade_weapon())

// g_place_cd lost "static" here: building_interaction.cpp's update_mining_and_placement()
// needs external linkage to read/write it from another translation unit - same pattern as
// g_prev_lmb above.
float g_place_cd = 0.0f;
static float g_drown_accum = 0.0f;

// Escala adaptativa do alcance dos objetos (0.40..1.0): se o FPS cai, o raio encolhe ate' sustentar de novo,
// e volta a crescer quando sobra.
static float g_render_quality = 1.0f;
static float g_render_quality_timer = 0.0f;

// Mining progress (estilo Minicraft/Minecraft: segurar para quebrar). All five lost
// "static" here: building_interaction.cpp's update_mining_and_placement() needs external
// linkage to read/write them from another translation unit - same pattern as g_prev_lmb
// above.
int g_mine_block_x = -1;
int g_mine_block_y = -1;
float g_mine_progress = 0.0f; // 0..1
int g_mine_hits = 0;
float g_mine_hit_timer = 0.0f;

// g_has_target/g_target_x/g_target_y/g_target_in_range lost "static" here: ui_hud.cpp's
// render_hud() (extracted this stage - target-info HUD line) needs external linkage to
// read them - same pattern as g_oxygen/g_water_res/etc. in textures.cpp.
bool g_has_target = false;
int g_target_x = 0;
int g_target_y = 0;
bool g_target_in_range = false;

// Target de colocacao (tile onde o RMB vai tentar colocar). All four lost "static" here:
// building_interaction.cpp's update_mining_and_placement() needs external linkage to
// read/write them from another translation unit - same pattern as g_prev_lmb above.
bool g_has_place_target = false;
int g_place_x = 0;
int g_place_y = 0;
bool g_place_in_range = false;

// Particle/ItemDrop structs + g_particles/g_drops/g_target_drop moved to
// items_particles.h/.cpp (verbatim) - this is the items_particles/modules_building/
// inventory_crafting extraction stage. items_particles.h (included above) supplies the
// extern declarations this file relies on (particle/drop rendering, raycast mining/
// placement, clear() on respawn/new-game/load_game).
//
// ShootingStar's struct definition moved to items_particles.h too (it was textually
// interleaved with Particle/ItemDrop here). update_shooting_stars() has since moved out too
// (the sky extraction stage, declared in sky.h now) but g_shooting_stars (the vector) stays
// right here in main.cpp: it is read/written directly by save_load.cpp's load_game() (clear
// on load) and by this file's own new-game/respawn reset code, not just by the sky system.
// g_shooting_stars lost "static" here: save_load.cpp's load_game() (extracted from this
// file) needs external linkage to clear it on load - same pattern as g_day_time/g_alerts/
// g_base_cfg losing "static" for modules_building.cpp's update_modules().
// Eventos do ceu: estrelas cadentes (camera-relative para parecer "longe" do mundo).
std::vector<ShootingStar> g_shooting_stars;

// Meteoro raro que cai de verdade no mundo (nao so um risco no ceu, como a estrela cadente
// acima) perto do jogador, deixando um Cristal (o recurso mais raro/valioso que ja existe
// no jogo - reaproveitado em vez de inventar um material novo) pra coletar. So 1 por vez,
// disparado raramente (ver update_meteors() abaixo).
std::vector<FallingMeteor> g_meteors;

// Chamado por save_load.cpp::load_game() - ver o comentario da declaracao la'. Um meteoro em
// voo foi mirado no mundo/base ANTIGOS; deixa-lo cair depois de carregar outro save escavaria
// a cratera (agora raio ~10) num ponto arbitrario do mundo novo.
void clear_falling_meteors() { g_meteors.clear(); }

// Chamado por world_slots.cpp ao entrar num mundo. g_alert_cooldowns (definido mais abaixo neste
// arquivo, junto de add_alert) suprime repeticao do MESMO texto de alerta por alguns segundos -
// util dentro de uma partida, errado entre partidas: um aviso disparado pouco antes de trocar de
// mundo continuava suprimido no mundo novo, e o jogador perdia a primeira ocorrencia dele.
void clear_alert_cooldowns();

// ModuleStatus enum + Module struct + g_modules moved to modules_building.h/.cpp
// (verbatim) - same stage as above. modules_building.h (included above) supplies the
// extern declarations this file relies on (world/minimap render, HUD, raycast placement/
// removal, build_physics_test_map).

// ============= Generate Base (Landing Site) =============
// generate_base() moved to modules_building.h/.cpp (verbatim) - this is the
// items_particles/modules_building/inventory_crafting extraction stage.
// modules_building.h (included at the top of this file) supplies its
// declaration; player_physics.cpp's spawn_player_new_game() (which calls it to
// set up the landing site on a new game) now gets it from that header too,
// instead of its own local forward declaration.

// GameState enum + g_state, the toast/screen-flash/collect-popup/unlock-popup globals,
// the feedback functions (set_toast/show_error/show_success/add_collect_popup/
// show_unlock_popup/bounce_hotbar_slot), the onboarding functions (show_tip/
// update_onboarding), and the small xorshift RNG (g_rng/rng_next_u32/rng_next_f01) all
// moved to game_state.h/game_state.cpp (game state / feedback / onboarding extraction
// stage).

// g_day_time lost "static" here: modules_building.cpp's update_modules() (extracted from
// this file) now reads/writes it from another translation unit - same pattern as
// g_oxygen/g_water_res/etc. in textures.cpp. kDayLength itself lives in game_state.h now
// (was 6 duplicated static constexpr copies across this file/sky.cpp/lighting.cpp/
// minimap.cpp/modules_building.cpp/ui_menu.cpp - consolidated into one shared definition).
float g_day_time = 0.0f;

static float g_stats_timer = 0.0f;
// g_surface_dirty lost "static" here: world.cpp's terraform_step/melt_ice_around
// (extracted from this file) need external linkage to write it from another translation
// unit - same pattern as g_oxygen/g_water_res/etc. in textures.cpp.
bool g_surface_dirty = true;

// Estado deste arquivo que muda durante a partida (ver session_state.h). Os configs ficam de fora: sao
// os mesmos do inicio ao fim.
SESSION_STATE(g_base_energy);
SESSION_STATE(g_base_water);
SESSION_STATE(g_base_oxygen);
SESSION_STATE(g_base_food);
SESSION_STATE(g_base_integrity);
SESSION_STATE(g_player_oxygen);
SESSION_STATE(g_player_water);
SESSION_STATE(g_player_food);
SESSION_STATE(g_suit_integrity);
SESSION_STATE(g_energy);
SESSION_STATE(g_water_res);
SESSION_STATE(g_oxygen);
SESSION_STATE(g_food);
SESSION_STATE(g_terraform);
SESSION_STATE(g_victory);
SESSION_STATE(g_temperature);
SESSION_STATE(g_co2_level);
SESSION_STATE(g_atmosphere);
SESSION_STATE(g_phase);
SESSION_STATE(g_unlocks);
SESSION_STATE(g_settings);
SESSION_STATE(g_base_x);
SESSION_STATE(g_base_y);
SESSION_STATE(g_show_build_menu);
SESSION_STATE(g_build_menu_selection);
SESSION_STATE(g_mouse_x);
SESSION_STATE(g_mouse_y);
SESSION_STATE(g_mouse_left_clicked);
SESSION_STATE(g_mouse_right_clicked);
SESSION_STATE(g_minimap);
SESSION_STATE(g_cam_pos);
SESSION_STATE(g_debug);
SESSION_STATE(g_place_cd);
SESSION_STATE(g_drown_accum);
SESSION_STATE(g_render_quality);
SESSION_STATE(g_render_quality_timer);
SESSION_STATE(g_mine_block_x);
SESSION_STATE(g_mine_block_y);
SESSION_STATE(g_mine_progress);
SESSION_STATE(g_mine_hits);
SESSION_STATE(g_mine_hit_timer);
SESSION_STATE(g_has_target);
SESSION_STATE(g_target_x);
SESSION_STATE(g_target_y);
SESSION_STATE(g_target_in_range);
SESSION_STATE(g_has_place_target);
SESSION_STATE(g_place_x);
SESSION_STATE(g_place_y);
SESSION_STATE(g_place_in_range);
SESSION_STATE(g_shooting_stars);
SESSION_STATE(g_meteors);
SESSION_STATE(g_alerts);
SESSION_STATE(g_day_time);
SESSION_STATE(g_stats_timer);
SESSION_STATE(g_surface_dirty);

// ============= Font =============
// init_font()/draw_text()/estimate_text_w_px() (and the file-local g_font_base) moved to
// font.h/font.cpp (verbatim) - the font extraction stage. font.h (included at the top of
// this file) supplies the declarations this file relies on.

// ============= Save/Load =============

// rebuild_modules_from_world() moved to modules_building.h/.cpp (verbatim) - same stage
// as generate_base() above. modules_building.h (included at the top of this file)
// supplies its declaration. save_game()/load_game() themselves moved to save_load.h/.cpp
// (verbatim) - the save_load extraction stage; save_load.h (included at the top of this
// file) supplies their declarations.

// approach()/place_player_near()/find_spawn_x()/spawn_player_at_base()/
// respawn_player_at_base()/spawn_player_new_game() moved to player_physics.h/.cpp (this
// is the player/physics extraction stage). player_physics.h supplies the declarations
// this file relies on (place_player_near/find_spawn_x are unused outside that module,
// so they are not declared here).

// update_map_tick()/add_waypoint()/remove_nearest_waypoint()/clear_all_waypoints()/
// render_minimap()/render_world_map() (and the file-local get_minimap_color() helper)
// moved to minimap.h/minimap.cpp (verbatim) - the minimap extraction stage. minimap.h
// (included at the top of this file) supplies the declarations this file relies on.

static void build_physics_test_map(World& world) {
    const int cz = world.h / 2;
    const int x0 = 24;
    const int x1 = std::min(world.w - 24, x0 + 380);
    const int z0 = std::max(4, cz - 40);
    const int z1 = std::min(world.h - 5, cz + 40);
    const int16_t base_h = 24;

    for (int z = z0; z <= z1; ++z) {
        for (int x = x0; x <= x1; ++x) {
            world.set(x, z, Block::Air);
            world.set_ground(x, z, Block::Stone);
            world.set_height(x, z, base_h);
        }
    }

    // Lanes de material: gelo, areia, pedra e lama.
    for (int x = x0; x <= x1; ++x) {
        for (int z = cz - 34; z <= cz - 26; ++z) world.set_ground(x, z, Block::Ice);
        for (int z = cz - 20; z <= cz - 12; ++z) world.set_ground(x, z, Block::Sand);
        for (int z = cz - 6; z <= cz + 2; ++z) world.set_ground(x, z, Block::Stone);
        for (int z = cz + 8; z <= cz + 16; ++z) world.set_ground(x, z, Block::Organic);
    }

    // Buracos e gaps.
    for (int x = 72; x <= 94; ++x) {
        for (int z = cz - 2; z <= cz + 2; ++z) world.set_height(x, z, 8);
    }
    for (int x = 146; x <= 157; ++x) {
        for (int z = cz + 10; z <= cz + 16; ++z) world.set_height(x, z, 4);
    }

    // Escadas.
    for (int i = 0; i < 10; ++i) {
        int sx = 110 + i * 2;
        int16_t h = (int16_t)(base_h + i * 2);
        for (int x = sx; x < sx + 2; ++x) {
            for (int z = cz + 20; z <= cz + 26; ++z) world.set_height(x, z, h);
        }
    }

    // Rampa longa.
    for (int x = 190; x <= 256; ++x) {
        int16_t h = (int16_t)(base_h + (x - 190) / 3);
        for (int z = cz + 22; z <= cz + 34; ++z) world.set_height(x, z, h);
    }

    // Plataformas altas.
    for (int x = 300; x <= 332; ++x) {
        for (int z = cz - 14; z <= cz - 2; ++z) world.set_height(x, z, base_h + 16);
    }
    for (int x = 334; x <= 366; ++x) {
        for (int z = cz - 14; z <= cz - 2; ++z) world.set_height(x, z, base_h + 24);
    }

    // Obstaculos para testar colisao/step.
    for (int x = 214; x <= 224; x += 2) world.set(x, cz - 1, Block::Stone);
    for (int x = 238; x <= 248; x += 2) world.set(x, cz - 1, Block::Iron);
    world.set(272, cz + 12, Block::Copper);
    world.set(274, cz + 12, Block::Coal);
    world.set(276, cz + 12, Block::Crystal);

    // Degraus baixos de 1 tile para step-climb.
    for (int i = 0; i < 8; ++i) {
        int x = 40 + i * 6;
        int16_t h = (int16_t)(base_h + ((i & 1) ? 2 : 1));
        for (int z = cz - 10; z <= cz - 6; ++z) world.set_height(x, z, h);
    }

    world.rebuild_surface_cache();
    g_surface_dirty = true;
    g_modules.clear();
    g_construction_queue.clear();
    g_alerts.clear();
    g_build_slots.clear();
    rebuild_modules_from_world();

    g_base_x = x0 + 8;
    g_base_y = cz - 1;
    spawn_player_at_base();
    g_cam_pos = g_player.pos;
    set_toast("Mapa de teste de fisica carregado (F6).", 4.0f);
}

// get_block_height/surface_block_at/object_block_at/surface_height_at/is_mineable/
// block_hits_required moved to world.cpp (declarations now in world.h); called from
// many places below unrelated to World generation itself (physics, mining, rendering).


// TerrainPhysicsProfile/GroundProbeResult structs and terrain_type_from_block()...
// step_player_physics() moved to player_physics.h/.cpp (this is the player/physics
// extraction stage). reload_camera_config() below is unrelated to this move (it stays
// here, see comment on its own declaration in config_io.h for why).
// reload_camera_config: special case, NOT moved into config_io.cpp with the other 5
// reload_*_config wrappers. See the comment on its declaration in config_io.h for the
// full reasoning — in short, after loading CameraConfig it also re-clamps the live
// g_camera object. Camera3D (g_camera's type) has since moved to camera.h/.cpp (this
// phase of the plan), so the original blocker (config_io.cpp having no complete Camera3D
// definition) is gone; reload_camera_config just hasn't been relocated too, since doing
// so isn't needed for the camera extraction itself. It still reuses the generic
// reload_config<Cfg> template from config_io.h for the path-search/read/apply-overrides
// plumbing, same as the other 5.
bool reload_camera_config(bool create_if_missing) {
    bool loaded = reload_config<CameraConfig>("camera_config.json", g_camera_cfg, create_if_missing,
                                               write_default_camera_config, apply_camera_config_overrides,
                                               &g_camera_config_path);
    // A faixa de pitch mora no config e e' copiada pra o objeto vivo da camera aqui - g_camera
    // guarda min_pitch/max_pitch porque o input de mouse (win32_platform.cpp) e a projecao os leem
    // toda hora, mas quem MANDA e' o camera_config.json.
    g_camera.min_pitch = g_camera_cfg.min_pitch;
    g_camera.max_pitch = g_camera_cfg.max_pitch;
    g_camera.distance = std::clamp(g_camera.distance, g_camera.min_distance, g_camera.max_distance);
    g_camera.pitch = std::clamp(g_camera.pitch, g_camera.min_pitch, g_camera.max_pitch);
    return loaded;
}


// ============= Crafting =============
// ============================================================================
// MODULE & RESOURCE SYSTEM - Complete Gameplay Loop
// ============================================================================

// CraftCost struct moved to inventory_crafting.h/.cpp (verbatim) - this is the
// items_particles/modules_building/inventory_crafting extraction stage.
// inventory_crafting.h (included at the top of this file) supplies it.

// ModuleStats struct moved to modules_building.h/.cpp (verbatim) - same stage.
// modules_building.h (included at the top of this file) supplies it.

// Construction in progress
// Note: ConstructionJob, Alert, g_construction_queue, g_alerts, g_base_integrity
// are declared earlier in the file with forward declarations

static constexpr float kBaseIntegrityMax = 100.0f;
static constexpr float kBaseIntegrityDecayRate = 0.5f;  // Per minute without workshop

// Cooldown para evitar spam de alertas. Lost "static": modules_building.cpp's
// update_modules() (extracted from this file) now iterates it (cooldown countdown) from
// another translation unit - same pattern as g_oxygen/g_water_res/etc. in textures.cpp.
std::unordered_map<std::string, float> g_alert_cooldowns;
void clear_alert_cooldowns() { g_alert_cooldowns.clear(); }


// Lost "static": modules_building.cpp's start_construction()/update_modules() (extracted
// from this file) now call it from another translation unit - same pattern as
// g_oxygen/g_water_res/etc. in textures.cpp.
void add_alert(const std::string& msg, float r, float g, float b, float duration = 3.0f, float cooldown = 5.0f) {
    // Check cooldown
    auto it = g_alert_cooldowns.find(msg);
    if (it != g_alert_cooldowns.end() && it->second > 0.0f) {
        return;  // Still on cooldown
    }
    
    // Don't duplicate alerts
    for (auto& a : g_alerts) {
        if (a.message == msg) {
            a.time_remaining = duration;
            return;
        }
    }
    g_alerts.push_back({msg, r, g, b, duration});
    g_alert_cooldowns[msg] = cooldown;
}

// get_module_stats() moved to modules_building.h/.cpp (verbatim) - this is the
// items_particles/modules_building/inventory_crafting extraction stage.
// modules_building.h (included at the top of this file) supplies its
// declaration.

// get_module_cost() moved to inventory_crafting.h/.cpp (verbatim) - same stage.
// inventory_crafting.h (included at the top of this file) supplies it.

// can_afford()/spend_cost() forward declarations removed: both moved to
// inventory_crafting.h/.cpp (verbatim, with can_afford/spend_cost/refund_cost
// deduplicated into a single pointer-to-member table - see the comment above
// can_afford() in inventory_crafting.cpp), so inventory_crafting.h (included at
// the top of this file) now supplies real declarations instead.

// module_cost_string() moved to inventory_crafting.h/.cpp (verbatim) - same stage.

// get_module_status()/status_string() moved to modules_building.cpp (verbatim,
// both stay static there - grep confirms neither is called anywhere outside this
// module, pre-existing dead code from before this refactor).

// start_construction() moved to modules_building.h/.cpp (verbatim) -
// modules_building.h supplies its declaration.

// UnlockRequirement struct + get_unlock_requirement() moved to
// modules_building.cpp (verbatim, both stay file-local/static there - only used
// internally by is_unlocked/check_unlocks/unlock_progress_string, all in the same
// file).

// is_unlocked()/check_unlocks()/unlock_progress_string() moved to
// modules_building.h/.cpp (verbatim) - modules_building.h supplies their
// declarations. check_unlocks() needs this external linkage for a new reason beyond
// main.cpp's own call site: items_particles.cpp's on_pickup_item() now also calls it,
// from another translation unit.

// cost_string() moved to inventory_crafting.h/.cpp (verbatim) - inventory_crafting.h
// supplies its declaration. module_cost() (the instant right-click placement path's own,
// much cheaper cost function) was removed this session - it was a real cost exploit, not an
// intentional second pricing tier. Both the right-click path and the build-menu/
// construction-queue path now call get_module_cost() exclusively.

// can_afford()/spend_cost()/refund_cost() moved to inventory_crafting.h/.cpp,
// WITH the one deliberate behavior-preserving change of this stage: the three
// near-identical 10-line bodies (each hand-listing the same 10 CraftCost fields
// against g_inventory[(int)Block::X]) are now a single pointer-to-member table
// iterated by all three - see inventory_crafting.cpp for the verification notes.

// spawn_block_particles()/drop_item_for_block()/drop_spawn_y_for_block()/
// spawn_item_drop()/on_pickup_item()/update_item_drops() moved to
// items_particles.h/.cpp (verbatim) - this is the items_particles/
// modules_building/inventory_crafting extraction stage. items_particles.h
// (included at the top of this file) supplies the declarations this file relies
// on (raycast mining/placement in update_game, further below). on_pickup_item()
// is not declared there - it is only called internally by update_item_drops()
// (which moved to the same file), so it stays static inside items_particles.cpp.

// ============= OpenGL Setup =============
// setup_opengl() moved to win32_platform.h/.cpp (verbatim, stays static there) - the
// win32_platform extraction stage. It is only ever called from WinMain (also moved there),
// so it needed no declaration anywhere else.

// Primitivas 2D: render_primitives.h. Corpo do jogador: player_visual.h.
// try_spawn_tree/terraform_step/recompute_terraform_score/update_phase/melt_ice_around
// moved to world.cpp (declarations now in world.h).

// update_shooting_stars() forward declaration removed from here: update_modules()
// (the only caller in this file, back when this comment was written) moved out of this
// file first, then update_shooting_stars() itself moved to sky.h/.cpp (verbatim) - the sky
// extraction stage. modules_building.cpp's update_modules() keeps calling it exactly as
// before, now via sky.h's declaration instead of its own forward declaration's original
// target in this file.

// update_modules() moved to modules_building.h/.cpp (verbatim) - this is the
// items_particles/modules_building/inventory_crafting extraction stage.
// modules_building.h (included at the top of this file) supplies its
// declaration; update_game() (further below) calls it exactly as before.

// ============= Renderizacao 3D (Estilo Minicraft) =============

// render_cube_outline_3d/render_cube_3d moved to render_primitives.h/.cpp (render_primitives
// extraction stage) - render_cube_3d_tex below stays here for now (not part of that stage's
// list) and keeps calling render_cube_outline_3d via render_primitives.h's declaration.

// SkyPalette struct, compute_sky_palette()/render_sky_gradient_dome()/render_billboard_disc()/
// render_lit_sphere()/render_star_layer()/render_nebula_layer()/render_cloud_layer()/
// update_shooting_stars()/render_shooting_stars()/render_alien_sky() (and the hash01()
// helper) moved to sky.h/.cpp (verbatim) - the sky extraction stage. sky.h (included at the
// top of this file) supplies the three declarations still needed from outside that file:
// SkyPalette/compute_sky_palette() (render_world() below builds its own SkyPalette for the
// GL clear color) and render_alien_sky() (render_world()'s single call site, right after).
// update_shooting_stars() is declared there too - modules_building.cpp's update_modules()
// keeps calling it exactly as before. Everything else stays static inside sky.cpp.
// render_plane_3d() moved to render_primitives.h/.cpp (lost "static" there) - creatures.cpp
// needs it now for the laser-scorch ground decal (mesma tecnica ja usada aqui pra
// chao/agua/poeira de pouso - render_cube_3d lia como "blocos flutuando", nao decal de chao,
// ver memoria da sessao "rendering_vfx_lessons").

static void render_physics_debug_3d() {
    if (!g_debug) return;

    Vec2 rp = get_player_render_pos();
    float ry = get_player_render_y();
    float hw = g_player.w * 0.5f;
    float hd = g_player.h * 0.5f;
    float foot = ry + g_physics_cfg.collision_skin;
    float head = foot + g_physics_cfg.collider_height;

    rlSetTexture(0);
    rlSetLineWidth(1.8f);

    // Collider AABB (GL_LINE_LOOP -> RL_LINES: cada par consecutivo + segmento de fechamento).
    rlBegin(RL_LINES);
    rlColor4f(0.10f, 0.95f, 1.0f, 0.95f);
    rlVertex3f(rp.x - hw, foot, rp.y - hd); rlVertex3f(rp.x + hw, foot, rp.y - hd);
    rlVertex3f(rp.x + hw, foot, rp.y - hd); rlVertex3f(rp.x + hw, foot, rp.y + hd);
    rlVertex3f(rp.x + hw, foot, rp.y + hd); rlVertex3f(rp.x - hw, foot, rp.y + hd);
    rlVertex3f(rp.x - hw, foot, rp.y + hd); rlVertex3f(rp.x - hw, foot, rp.y - hd);
    rlEnd();

    rlBegin(RL_LINES);
    rlColor4f(0.10f, 0.95f, 1.0f, 0.95f);
    rlVertex3f(rp.x - hw, head, rp.y - hd); rlVertex3f(rp.x + hw, head, rp.y - hd);
    rlVertex3f(rp.x + hw, head, rp.y - hd); rlVertex3f(rp.x + hw, head, rp.y + hd);
    rlVertex3f(rp.x + hw, head, rp.y + hd); rlVertex3f(rp.x - hw, head, rp.y + hd);
    rlVertex3f(rp.x - hw, head, rp.y + hd); rlVertex3f(rp.x - hw, head, rp.y - hd);
    rlEnd();

    rlBegin(RL_LINES);
    rlColor4f(0.10f, 0.95f, 1.0f, 0.95f);
    rlVertex3f(rp.x - hw, foot, rp.y - hd); rlVertex3f(rp.x - hw, head, rp.y - hd);
    rlVertex3f(rp.x + hw, foot, rp.y - hd); rlVertex3f(rp.x + hw, head, rp.y - hd);
    rlVertex3f(rp.x + hw, foot, rp.y + hd); rlVertex3f(rp.x + hw, head, rp.y + hd);
    rlVertex3f(rp.x - hw, foot, rp.y + hd); rlVertex3f(rp.x - hw, head, rp.y + hd);
    rlEnd();

    // Ground rays.
    for (int i = 0; i < g_physics.debug_ray_count; ++i) {
        const PhysicsRayDebug& ray = g_physics.debug_rays[(size_t)i];
        rlBegin(RL_LINES);
        if (ray.hit) rlColor4f(0.20f, 1.0f, 0.30f, 0.90f);
        else rlColor4f(1.0f, 0.20f, 0.20f, 0.90f);
        rlVertex3f(ray.from.x, ray.from.y, ray.from.z);
        rlVertex3f(ray.to.x, ray.to.y, ray.to.z);
        rlEnd();
    }

    // Camera rays (obstruction checks).
    for (int i = 0; i < g_camera_debug_ray_count; ++i) {
        const CameraDebugRay& ray = g_camera_debug_rays[(size_t)i];
        rlBegin(RL_LINES);
        if (ray.blocked) rlColor4f(1.0f, 0.35f, 0.20f, 0.92f);
        else rlColor4f(0.35f, 0.78f, 1.0f, 0.85f);
        rlVertex3f(ray.from.x, ray.from.y, ray.from.z);
        rlVertex3f(ray.to.x, ray.to.y, ray.to.z);
        rlEnd();
    }

    // Ground normal.
    Vec3 n0 = {rp.x, g_player.ground_height + 0.03f, rp.y};
    Vec3 n1 = {n0.x + g_physics.ground_normal.x * 1.1f,
               n0.y + g_physics.ground_normal.y * 1.1f,
               n0.z + g_physics.ground_normal.z * 1.1f};
    rlBegin(RL_LINES);
    rlColor4f(0.30f, 0.70f, 1.0f, 1.0f);
    rlVertex3f(n0.x, n0.y, n0.z);
    rlVertex3f(n1.x, n1.y, n1.z);
    rlEnd();

    // Velocity vector.
    Vec3 v0 = {rp.x, ry + 0.90f, rp.y};
    Vec3 v1 = {
        v0.x + g_player.vel.x * 0.20f,
        v0.y + g_player.vel_y * 0.10f,
        v0.z + g_player.vel.y * 0.20f
    };
    rlBegin(RL_LINES);
    rlColor4f(1.0f, 0.85f, 0.25f, 1.0f);
    rlVertex3f(v0.x, v0.y, v0.z);
    rlVertex3f(v1.x, v1.y, v1.z);
    rlEnd();

    // Collision normal.
    if (g_physics.hit_x || g_physics.hit_z) {
        Vec3 c0 = {rp.x, foot + 0.15f, rp.y};
        Vec3 c1 = {c0.x + g_physics.collision_normal.x * 0.7f, c0.y, c0.z + g_physics.collision_normal.y * 0.7f};
        rlBegin(RL_LINES);
        rlColor4f(1.0f, 0.2f, 1.0f, 1.0f);
        rlVertex3f(c0.x, c0.y, c0.z);
        rlVertex3f(c1.x, c1.y, c1.z);
        rlEnd();
    }

    rlSetLineWidth(1.0f);
}

// O mundo inteiro, menos o ceu. Serve para os tres passes: cada parte desenha so' o
// que pertence ao passe pedido.
static void draw_world(gfx::Pass pass) {
    terrain::draw(pass);
    prop_meshes_draw(pass);
    objects_draw(pass);
    base_exterior_draw(pass);
    modules_draw(pass);
    base_interior_draw(pass);
    creatures_draw(pass);
    player_visual_draw(pass);
    drops_draw(pass);
    meteors_draw(pass);
    water_fx_draw(pass);
    selection_draw(pass);
    base_beacon_draw(pass);
    waypoint_beam_draw(pass);
    if (pass == gfx::Pass::Transparent && g_debug && DEBUG_DRAW_COLLISIONS) render_physics_debug_3d();
}

// Resolucao interna por nivel de qualidade grafica (GameSettings::graphics_quality).
static gfx::Options render_options() {
    constexpr float kScale[] = {0.70f, 0.85f, 1.0f};
    gfx::Options options;
    options.enabled = g_lighting.enabled;
    options.shadows = g_lighting.shadows_enabled;
    options.scale = kScale[std::clamp(g_settings.graphics_quality, 0, 2)];
    options.bloom = g_lighting.bloom_intensity;
    options.vignette = g_lighting.vignette_intensity;
    return options;
}

// ============= Rendering =============
// render_world() loses "static" here for the same reason update_game() does just below in
// this file: win32_platform.cpp's WinMain() (the win32_platform extraction stage) calls it
// from another translation unit now, via its own forward declaration.
void render_world(int win_w, int win_h) {
    if (g_state == GameState::Menu) {
        ClearBackground(Color{8, 16, 29, 255});
        render_menus(win_w, win_h);
        return;
    }
    if (!g_world) return;
    // Projecao perspectiva
    rlMatrixMode(RL_PROJECTION);
    rlLoadIdentity();
    float aspect = (float)win_w / (float)win_h;
    constexpr float kNearPlane = 0.1f, kFarPlane = 2200.0f;
    apply_perspective(kCameraFovDegrees, aspect, kNearPlane, kFarPlane);

    // Atualizar camera (target + colisao) para o frame atual
    update_camera_for_frame();

    // Aplicar view matrix
    rlMatrixMode(RL_MODELVIEW);
    rlLoadIdentity();
    apply_look_at();

    Vec2 rpos = get_player_render_pos();
    float rpy = get_player_render_y();
    int player_tile_x = world_to_tile(rpos.x);
    int player_tile_z = world_to_tile(rpos.y);  // Y do 2D = Z no 3D

    // Alcance dos objetos (o solo vai ate' terrain::kHorizon). Cresce com a altitude: pedido do jogador,
    // "quero ver muito longe quando voo".
    float altitude_above_ground = std::max(0.0f, rpy - g_player.ground_height);
    float altitude_bonus = clamp01((altitude_above_ground - 8.0f) / 60.0f) * 260.0f;
    float view_radius = std::clamp(g_camera.distance * 3.8f + 55.0f + altitude_bonus, 110.0f, 380.0f);

    // Escala adaptativa (ver g_render_quality acima): checa o FPS real a cada 0.5s (nao todo
    // frame - GetFPS() ja e' uma media do raylib, checar com mais frequencia so reagiria a
    // ruido) e ajusta a escala com passos pequenos + zona morta entre os limiares de descida
    // e subida (24 vs 50) pra nao ficar oscilando o raio de visao pra frente e pra tras.
    // Com relogio de passo fixo (modo de verificacao) a escala fica parada: reagir a velocidade da
    // maquina faria a mesma cena sair com um alcance diferente em cada execucao.
    if (!game_clock_is_fixed()) g_render_quality_timer += game_frame_time();
    if (g_render_quality_timer >= 0.5f) {
        g_render_quality_timer = 0.0f;
        int fps_now = game_fps();
        if (fps_now > 0 && fps_now < 24) {
            g_render_quality = std::max(0.40f, g_render_quality - 0.10f);
        } else if (fps_now > 50) {
            g_render_quality = std::min(1.0f, g_render_quality + 0.05f);
        }
    }
    const int obj_radius = (int)(std::max(90.0f, view_radius * g_render_quality) * 0.80f);
    g_frame_terrain_horizon = terrain::kHorizon;

    float day_phase = std::fmod(g_day_time, kDayLength) / kDayLength;
    float atmos_factor = clamp01(g_atmosphere / 100.0f);
    SkyPalette sky_palette = compute_sky_palette(day_phase, atmos_factor);

    gfx::View view;
    view.width = win_w;
    view.height = win_h;
    view.eye = {g_camera.position.x, g_camera.position.y, g_camera.position.z};
    view.focus = {rpos.x, rpy, rpos.y};
    view.near_plane = kNearPlane;
    view.far_plane = kFarPlane;
    player_visual_update();
    gfx::begin_frame(view, lighting_environment(sky_palette, terrain::kHorizon), render_options());
    // Do planeta congelado ao terraformado: o solo muda aos poucos, e nao de uma vez quando o bloco troca.
    const float thaw = 0.5f * smoothstep01(-40.0f, 15.0f, g_temperature) + 0.5f * clamp01(g_atmosphere / 70.0f);
    terrain::update(*g_world, view.eye, {g_settings.graphics_quality, thaw});
    objects_collect(player_tile_x, player_tile_z, obj_radius);
    modules_collect();
    for (int cascade = 0; cascade < gfx::kCascades; ++cascade)
        if (gfx::begin_shadow(cascade)) draw_world(gfx::Pass::Shadow);
    gfx::begin_scene();

    // === RENDERIZAR ELEMENTOS DO CEU (sol, luas, estrelas, anel) ===
    render_alien_sky(g_camera.position.x, g_camera.position.y, g_camera.position.z, g_player.ground_height, day_phase, atmos_factor);

    gfx::begin_pass(gfx::Pass::Opaque);

    draw_world(gfx::Pass::Opaque);
    gfx::begin_pass(gfx::Pass::Transparent);
    draw_world(gfx::Pass::Transparent);

    gfx::end_frame();
    // Menu aberto nao tem HUD por baixo.
    if (!menu_covers_screen()) render_hud(win_w, win_h);

    // HUD de combate (painel de ameacas + numeros de dano). Tem que vir DEPOIS de render_hud: e'
    // render_hud que troca a projecao pra ortho 2D. Chamado antes, o painel era desenhado com a
    // projecao PERSPECTIVA ainda ativa - por isso a barra de vida "nao aparecia corretamente".
    if (!g_hide_hud && !menu_covers_screen()) render_creature_hud(win_w, win_h);

    // Linha de diagnostico de desempenho: FPS real, raio de visao/paredes, paredes desenhadas
    // neste frame e a escala adaptativa de qualidade. Foi o que identificou a causa raiz do
    // "voo infinito"/piscar do chao (custo do laco de terreno em relevo acidentado), entao vale
    // manter - mas atras do F3, nao sempre na tela. Antes ela era desenhada em TODO frame,
    // inclusive no menu principal, e o jogador reportou a tela de abertura como bug: um texto
    // amarelo de debug por cima de um plano de areia de instrumentacao esquecida.
    if (g_debug) {
        const terrain::Stats& ground = terrain::stats();
        DrawText(TextFormat("[DEBUG] FPS:%d  quality:%.2f  solo: %d blocos, %d mil triangulos, %d na fila",
                             game_fps(), g_render_quality, ground.drawn, ground.triangles / 1000, ground.waiting),
                 10, win_h - 26, 18, YELLOW);
    }

    // Overlays - Menus estilo Minecraft (Paused/Menu/Dead/Settings). Extracted verbatim to
    // ui_menu.cpp's render_menus() - see ui_menu.h for details; the build menu (g_show_build_menu)
    // and the victory/alerts/world-map overlays right after it stay inline here.
    render_menus(win_w, win_h);

    // One-time victory celebration (fires when objectives.cpp completes the final
    // milestone) instead of the old permanent "if (g_victory)" overlay that never went
    // away once triggered - the objectives HUD panel (ui_hud.cpp) now shows a permanent
    // "Marte Terraformado!" line once all milestones are done, so this overlay only needs
    // to cover the initial celebratory moment.
    float victory_celebration = g_hide_hud ? 0.0f : objectives_victory_celebration_remaining();
    if (victory_celebration > 0.0f) {
        float alpha = std::min(1.0f, victory_celebration / 2.0f);  // fade out over the last 2s
        render_quad(0.0f, 0.0f, (float)win_w, (float)win_h, 0.0f, 0.0f, 0.0f, 0.30f * alpha);
        std::string t1 = "Marte Terraformado!";
        std::string t2 = "Parabens, colono - voce completou todos os objetivos.";
        draw_text(win_w * 0.5f - estimate_text_w_px(t1) * 0.5f, win_h * 0.20f, t1, 0.85f, 0.95f, 0.85f, 0.98f * alpha);
        draw_text(win_w * 0.5f - estimate_text_w_px(t2) * 0.5f, win_h * 0.20f + 26.0f, t2, 0.80f, 0.90f, 0.80f, 0.90f * alpha);
    }

    // Overlay de "Legado Completo!" (mesmo padrao do overlay de vitoria acima, so pro
    // trilho de legado pos-vitoria - ver objectives.h/.cpp).
    float legacy_celebration = g_hide_hud ? 0.0f : objectives_legacy_celebration_remaining();
    if (legacy_celebration > 0.0f) {
        float alpha = std::min(1.0f, legacy_celebration / 2.0f);
        render_quad(0.0f, 0.0f, (float)win_w, (float)win_h, 0.0f, 0.0f, 0.0f, 0.30f * alpha);
        std::string t1 = "Legado Completo!";
        std::string t2 = "A colonia prospera muito alem da terraformacao.";
        draw_text(win_w * 0.5f - estimate_text_w_px(t1) * 0.5f, win_h * 0.20f, t1, 0.95f, 0.85f, 0.35f, 0.98f * alpha);
        draw_text(win_w * 0.5f - estimate_text_w_px(t2) * 0.5f, win_h * 0.20f + 26.0f, t2, 0.90f, 0.80f, 0.35f, 0.90f * alpha);
    }

    // ============= BUILD MENU =============
    // Extracted verbatim to building_interaction.cpp's render_build_menu() - see
    // building_interaction.h for details. The guard that used to wrap this block
    // ("if (g_show_build_menu && g_state == GameState::Playing)") now lives inside that
    // function instead (same pattern as render_menus() above checking g_state internally).
    render_build_menu(win_w, win_h);

    // ============= ALERTS DISPLAY =============
    if (!g_alerts.empty() && g_state == GameState::Playing && !g_show_build_menu && !g_hide_hud) {
        float alert_y = 150.0f;
        for (const auto& alert : g_alerts) {
            float alpha = std::min(1.0f, alert.time_remaining);
            float alert_w = estimate_text_w_px(alert.message) + 30.0f;
            float alert_x = win_w - alert_w - 20.0f;
            
            render_quad(alert_x, alert_y, alert_w, 28.0f, alert.r * 0.3f, alert.g * 0.3f, alert.b * 0.3f, 0.85f * alpha);
            render_quad(alert_x, alert_y, 4.0f, 28.0f, alert.r, alert.g, alert.b, alpha);
            draw_text(alert_x + 15.0f, alert_y + 19.0f, alert.message, alert.r, alert.g, alert.b, alpha);
            
            alert_y += 35.0f;
        }
    }

    // === MAPA GRANDE (sobreposicao) ===
    if (g_minimap.world_map_open) {
        render_world_map(win_w, win_h);
    }

    // Resetar clique do mouse no final do frame
    g_mouse_left_clicked = false;
    g_mouse_right_clicked = false;

    // SwapBuffers(hdc) removed: win32_platform.cpp's main loop wraps this call in
    // BeginDrawing()/EndDrawing(), which handles the buffer swap now.
}

// ============= Input State =============
// key_down()/key_pressed() moved to input.h/.cpp (verbatim) - the input extraction stage.
// input.h (included at the top of this file) supplies both declarations; update_game()
// below still calls key_pressed() exactly as before, for every g_prev_<key> debounce
// global, all of which stay right here (they are this function's own hotkey-polling state,
// not part of the input module - see input.h for the full reasoning).

// ============= Update =============
// update_game() loses "static" here: win32_platform.cpp's WinMain() (the win32_platform
// extraction stage, the last of this whole refactor) calls it from another translation
// unit now, via its own forward declaration (no header owns render_world()/update_game()
// themselves, since they are the two intentional final orchestrators left in this file,
// not a reusable module) - same pattern as every other "lost static" function in this
// codebase's extraction stages.
// Meteoro raro com recurso coletavel - ver struct FallingMeteor acima. So 1 ativo por vez;
// dispara num intervalo aleatorio bem longo (5-15 minutos), caindo perto (nao em cima) do
// jogador. Ao pousar, larga um Cristal coletavel (ver spawn_item_drop) e um estouro de
// particulas (spawn_block_particles, ja usado pra minerar) marcando o local.
static void update_meteors(float dt) {
    static float meteor_timer = 0.0f;
    static float meteor_next = 0.0f;   // 0 = ainda nao sorteado
    SESSION_STATE(meteor_timer);
    SESSION_STATE(meteor_next);
    if (meteor_next <= 0.0f) meteor_next = 60.0f + rng_next_f01() * 120.0f;

    if (g_meteors.empty() && g_world) {
        meteor_timer += dt;
        if (meteor_timer >= meteor_next) {
            meteor_timer = 0.0f;
            meteor_next = 60.0f + rng_next_f01() * 120.0f;

            // Cai dentro do campo de visao atual da camera (pedido do jogador: "deve cair
            // quando o jogador estiver olhando") em vez de um angulo 360 totalmente aleatorio
            // - sem isso, o meteoro caia e sumia com boa chance de estar fora da tela inteira.
            // rad_yaw segue a mesma convencao de update_camera_position() (camera.cpp):
            // forward = -sin(yaw), -cos(yaw) no plano XZ.
            float rad_yaw = g_camera.yaw * (kPi / 180.0f);
            float forward_ang = std::atan2(-std::cos(rad_yaw), -std::sin(rad_yaw));
            constexpr float kMeteorViewConeRad = 50.0f * (kPi / 180.0f); // bem dentro do FOV (74 graus)

            // ZONA PROIBIDA em volta da base (pedido do jogador: "nao quero o meteorito caindo na
            // base ou muito proximo dela"). 90 tiles cobre com folga a instalacao (casca ~r22), o
            // disco achatado (r46) e a rampa de transicao (r78) - a cratera nunca encosta em nada
            // construido. Tenta varios angulos dentro do cone de visao antes de desistir: assim o
            // meteoro continua caindo quando ha area livre em vista, e simplesmente NAO cai quando o
            // jogador esta na base (o intervalo apenas reinicia e ele tenta de novo depois).
            constexpr float kMeteorBaseKeepOut2 = 90.0f * 90.0f;
            int tx = -1, tz = -1;
            for (int attempt = 0; attempt < 10; ++attempt) {
                float ang = forward_ang + (rng_next_f01() - 0.5f) * kMeteorViewConeRad;
                float dist = 15.0f + rng_next_f01() * 15.0f;
                int cx2 = world_to_tile(g_player.pos.x + std::cos(ang) * dist);
                int cz2 = world_to_tile(g_player.pos.y + std::sin(ang) * dist);
                if (!g_world->in_bounds(cx2, cz2)) continue;
                float bdx = (float)(cx2 - g_base_x), bdz = (float)(cz2 - g_base_y);
                if (bdx * bdx + bdz * bdz < kMeteorBaseKeepOut2) continue;
                tx = cx2; tz = cz2;
                break;
            }
            if (tx >= 0) {
                FallingMeteor m;
                m.x = tile_center(tx);
                m.z = tile_center(tz);
                m.target_y = terrain_rest_y(*g_world, m.x, m.z);
                m.start_y = m.target_y + 90.0f;
                g_meteors.push_back(m);
            }
        }
    }

    for (auto it = g_meteors.begin(); it != g_meteors.end();) {
        it->t += dt;
        if (it->t >= it->duration) {
            carve_meteor_crater(*g_world, world_to_tile(it->x), world_to_tile(it->z));
            g_surface_dirty = true;

            // FERRO, nao cristal (pedido do jogador: "o meteorito deveria deixar ferro"). Faz sentido
            // tematico - meteorito metalico e' ferro-niquel, nao gema - e resolve o gargalo real:
            // ferro e' o recurso mais exigido da campanha e o mais raro do mapa.
            spawn_item_drop(Block::Iron, it->x, it->z, it->target_y + 0.3f);
            spawn_block_particles(Block::Iron, it->x, it->z, g_world->h);
            play_meteor_impact_sound();
            // Onda de choque na hora do impacto: reaproveita o efeito de poeira do pouso de
            // jetpack (ja aprovado pelo jogador), na intensidade maxima e ancorado no ponto
            // do impacto - de graca, sem sistema de particulas novo.
            g_physics.landing_dust_timer = 1.1f;
            g_physics.landing_dust_pos = {it->x, it->target_y, it->z};
            g_physics.landing_dust_intensity = 1.0f;
            set_toast("Um meteoro caiu por perto! Ferro meteorico exposto na cratera.", 3.5f);
            it = g_meteors.erase(it);
        } else {
            ++it;
        }
    }
}

void update_game(float dt) {
    if (g_state == GameState::Menu) {
        if (g_toast_time > 0.0f) g_toast_time -= dt;
        update_menu_input(dt);
        return;
    }
    if (!g_world) return;

    // Toast timer
    if (g_toast_time > 0.0f) g_toast_time -= dt;
    
    // ============= ATUALIZAR FEEDBACK VISUAL =============
    if (g_screen_flash_red > 0.0f) g_screen_flash_red -= dt * 2.5f;
    if (g_screen_flash_green > 0.0f) g_screen_flash_green -= dt * 2.5f;
    if (g_unlock_popup_timer > 0.0f) g_unlock_popup_timer -= dt;
    if (g_hotbar_bounce > 0.0f) g_hotbar_bounce -= dt * 4.0f;
    
    // Atualizar popups de coleta
    for (auto& popup : g_collect_popups) {
        popup.life -= dt;
        popup.y -= dt * 30.0f;  // Flutua para cima
    }
    g_collect_popups.erase(
        std::remove_if(g_collect_popups.begin(), g_collect_popups.end(),
            [](const CollectPopup& p) { return p.life <= 0.0f; }),
        g_collect_popups.end());
    
    // Atualizar onboarding
    update_onboarding(dt);
    
    // Atualizar fog of war do minimapa
    update_map_tick(dt);

    // Espalhamento de agua: consome a fila semeada por water_flood_from() (ao cavar). Progressivo de
    // proposito - alguns tiles por tick - pra a agua ENTRAR no buraco visivelmente. Ver world.h.
    if (g_world) update_water_flow(*g_world, dt);

    // Stats timer (periodically recompute terraform score)
    g_stats_timer += dt;
    if (g_stats_timer >= 2.0f || g_surface_dirty) {
        g_stats_timer = 0.0f;
        g_surface_dirty = false;
        recompute_terraform_score(*g_world);
    }

    // Hotkey states
    bool esc_pressed = key_pressed(KEY_ESCAPE, g_prev_esc);
    bool enter_pressed = key_pressed(KEY_ENTER, g_prev_enter);
    bool f3_pressed = key_pressed(KEY_F3, g_prev_f3);
    bool f6_pressed = key_pressed(KEY_F6, g_prev_f6);
    bool f7_pressed = key_pressed(KEY_F7, g_prev_f7);
    bool h_pressed = key_pressed(KEY_H, g_prev_h);
    bool tab_pressed = key_pressed(KEY_TAB, g_prev_tab);
    bool b_pressed = key_pressed(KEY_B, g_prev_b);
    bool m_pressed = key_pressed(KEY_M, g_prev_m);
    bool r_pressed = key_pressed(KEY_R, g_prev_r);
    bool c_key_pressed = key_pressed(KEY_C, g_prev_c);
    bool f_pressed = key_pressed(KEY_F, g_prev_f);
    bool g_pressed = key_pressed(KEY_G, g_prev_g);
    bool n_pressed = key_pressed(KEY_N, g_prev_n);
    bool t_pressed = key_pressed(KEY_T, g_prev_t);
    bool p_pressed = key_pressed(KEY_P, g_prev_p);
    bool u_pressed = key_pressed(KEY_U, g_prev_u);
    bool f4_pressed = key_pressed(KEY_F4, g_prev_f4);
    bool v_pressed = key_pressed(KEY_V, g_prev_v);   // transicao exterior<->interior (interiors.h)
    
    // === MAPA GRANDE (tecla M) ===
    if (m_pressed && g_state == GameState::Playing) {
        g_minimap.world_map_open = !g_minimap.world_map_open;
        if (g_minimap.world_map_open) {
            // Centralizar no jogador ao abrir
            g_minimap.world_pan_x = g_player.pos.x;
            g_minimap.world_pan_y = g_player.pos.y;
            g_minimap.world_zoom = g_map_cfg.world_map_zoom;
        }
    }
    
    // Controles do mapa grande
    if (g_minimap.world_map_open && g_state == GameState::Playing) {
        // ESC fecha o mapa
        if (esc_pressed) {
            g_minimap.world_map_open = false;
            g_prev_esc = true;  // Consumir o ESC para nao pausar
        }
        
        // WASD para mover o mapa
        float pan_speed = g_map_cfg.world_map_pan_speed * dt / g_minimap.world_zoom;
        if (key_down(KEY_W) || key_down(KEY_UP)) g_minimap.world_pan_y -= pan_speed;
        if (key_down(KEY_S) || key_down(KEY_DOWN)) g_minimap.world_pan_y += pan_speed;
        if (key_down(KEY_A) || key_down(KEY_LEFT)) g_minimap.world_pan_x -= pan_speed;
        if (key_down(KEY_D) || key_down(KEY_RIGHT)) g_minimap.world_pan_x += pan_speed;

        // Limitar pan aos limites do mundo
        g_minimap.world_pan_x = std::clamp(g_minimap.world_pan_x, 0.0f, (float)g_world->w);
        g_minimap.world_pan_y = std::clamp(g_minimap.world_pan_y, 0.0f, (float)g_world->h);

        // Clique para adicionar waypoint. A conversao tela->tile vive em minimap.cpp, junto do
        // desenho do mapa - ver world_map_screen_to_tile(). Antes toda a geometria era re-derivada
        // aqui, e as duas copias tinham divergido.
        if (g_mouse_left_clicked) {
            int world_x = 0, world_y = 0;
            if (world_map_screen_to_tile(g_mouse_x, g_mouse_y, world_x, world_y)) {
                add_waypoint(world_x, world_y);
            }
            g_mouse_left_clicked = false;
        }
        // Clique DIREITO remove o marcador sob o cursor. Pedido do jogador ("para limpar poderia
        // ser um clique com lado direito do mouse") - e e' de fato mais direto que a tecla R, que
        // exigia tirar a mao do mouse. O R continua funcionando, apontando pro mesmo lugar.
        //
        // Nao conflita com a colocacao de bloco em jogo: essa le IsMouseButtonDown direto, e o
        // bloco do mapa-mundi retorna antes dela (return no fim deste if).
        if (g_mouse_right_clicked) {
            int rmx = 0, rmy = 0;
            if (world_map_screen_to_tile(g_mouse_x, g_mouse_y, rmx, rmy)) {
                remove_nearest_waypoint(rmx, rmy);
            }
            g_mouse_right_clicked = false;
        }
        
        // R remove o marcador mais proximo do cursor
        if (r_pressed) {
            // Remove o marcador mais proximo do CURSOR, nao do centro da visao. A dica na tela diz
            // "R=Remover", e apontar para o que se quer remover e' o que qualquer um espera - usar o
            // centro do pan obrigava a arrastar o mapa ate centralizar no marcador antes de apagar.
            int rx_tile = 0, ry_tile = 0;
            if (world_map_screen_to_tile(g_mouse_x, g_mouse_y, rx_tile, ry_tile)) {
                remove_nearest_waypoint(rx_tile, ry_tile);
            } else {
                remove_nearest_waypoint((int)g_minimap.world_pan_x, (int)g_minimap.world_pan_y);
            }
        }
        
        // C para limpar todos os waypoints
        if (c_key_pressed) {
            clear_all_waypoints();
        }
        
        // Nao processar movimento do jogador enquanto mapa esta aberto
        return;
    }

    // F3 alterna entre modos de debug: normal -> basico -> luzes do quadro -> normal
    if (f3_pressed) {
        if (g_debug_lights) {
            g_debug_lights = false;
        } else {
            g_debug_lights = g_debug;
            g_debug = !g_debug;
        }
    }

    // State machine - Menu/Paused/Settings/Dead input handling. Extracted verbatim to
    // ui_menu.cpp's update_menu_input() - see ui_menu.h for details; each original
    // "return;" became "return true;" (this frame's input was fully consumed by a menu
    // screen), with a final "return false;" added for the Playing state (no menu state
    // matched - fall through to this file's own Playing-state input code below).
    if (update_menu_input(dt)) return;

    // Playing state
    
    // ESC fecha menu de construcao ou pausa o jogo
    if (esc_pressed) {
        if (g_show_build_menu) {
            g_show_build_menu = false;  // ESC fecha menu de construcao
            return;
        }
        g_state = GameState::Paused;
        return;
    }
    
    // Toggle build menu with Tab or B
    if (tab_pressed || b_pressed) {
        g_show_build_menu = !g_show_build_menu;
        if (g_show_build_menu) {
            g_build_menu_selection = 0;
            // Onboarding: dica ao abrir menu de construcao pela primeira vez
            if (!g_onboarding.shown_first_build_menu) {
                show_tip("W/S para navegar, Enter para construir, ESC para fechar", g_onboarding.shown_first_build_menu);
            }
        }
        return;
    }
    
    // Build menu navigation and actions. Extracted verbatim to building_interaction.cpp's
    // update_build_menu_input() - see building_interaction.h for details; the original
    // unconditional "return;" (when g_show_build_menu was open) became "return true;", with
    // "return false;" added for when the menu isn't open (fall through to the rest of this
    // function) - same "return true consumes the frame" convention as
    // update_menu_input() above.
    if (update_build_menu_input()) return;

    // Return to base with H
    if (h_pressed) {
        spawn_player_at_base();
        set_toast("Retornou a base!");
        return;
    }

    if (f7_pressed) {
        reload_physics_config(true);
        reload_terrain_config(true);
        reload_sky_config(true);
        reload_camera_config(true);
        reload_mining_config(true);
        reload_player_visual_config(true);
        reset_player_physics_runtime(false);
        set_toast(std::string("Configs recarregadas: ") + g_physics_config_path + " | " + g_terrain_config_path + " | " + g_sky_config_path + " | " + g_camera_config_path + " | " + g_mining_config_path + " | " + g_player_visual_config_path, 3.5f);
    }

    if (f6_pressed) {
        build_physics_test_map(*g_world);
        return;
    }

    // Update modules (energy/water/oxygen production, terraforming)
    update_modules(*g_world, dt);

    // Hotbar: teclas 1-6 selecionam os 6 slots VISIVEIS da barra de elementos. A lista de
    // elementos era duplicada aqui e em ui_hud.cpp; agora vem de kElementSlots (ui_hud.h), fonte
    // unica - com rolagem, duas copias divergiriam na hora. Rolar a barra muda o que 1-6 fazem,
    // que e' o comportamento esperado de barra rolavel.
    {
        int scroll = hud_elements_scroll();
        for (int i = 0; i < kElementVisibleSlots; ++i) {
            int idx = scroll + i;
            if (idx >= kElementSlotCount) break;
            if (key_down('1' + i)) g_selected = kElementSlots[idx];
        }
    }
    
    // Modules: 7-0 (dynamically based on unlocks)
    std::vector<Block> module_slots;
    if (g_unlocks.solar_unlocked) module_slots.push_back(Block::SolarPanel);
    if (g_unlocks.water_extractor_unlocked) module_slots.push_back(Block::WaterExtractor);
    if (g_unlocks.o2_generator_unlocked) module_slots.push_back(Block::OxygenGenerator);
    if (g_unlocks.greenhouse_unlocked) module_slots.push_back(Block::Greenhouse);
    if (g_unlocks.co2_factory_unlocked) module_slots.push_back(Block::CO2Factory);
    if (g_unlocks.habitat_unlocked) module_slots.push_back(Block::Habitat);
    if (g_unlocks.terraformer_unlocked) module_slots.push_back(Block::TerraformerBeacon);
    
    for (int i = 0; i < (int)module_slots.size() && i < 4; ++i) {
        int key = (i < 3) ? ('7' + i) : '0';
        if (key_down(key)) g_selected = module_slots[i];
    }

    aim_camera_update(dt);

    // ============= MOVIMENTO 3D (TIMESTEP FIXO) =============
    float cam_yaw_rad = g_camera.yaw * (kPi / 180.0f);
    float cam_forward_x = -std::sin(cam_yaw_rad);
    float cam_forward_z = -std::cos(cam_yaw_rad);
    float cam_right_x = std::cos(cam_yaw_rad);
    float cam_right_z = -std::sin(cam_yaw_rad);

    float input_forward = 0.0f;
    float input_right = 0.0f;
    if (key_down(KEY_W) || key_down(KEY_UP)) input_forward += 1.0f;
    if (key_down(KEY_S) || key_down(KEY_DOWN)) input_forward -= 1.0f;
    if (key_down(KEY_A) || key_down(KEY_LEFT)) input_right -= 1.0f;
    if (key_down(KEY_D) || key_down(KEY_RIGHT)) input_right += 1.0f;

    Vec2 move_world = {
        input_forward * cam_forward_x + input_right * cam_right_x,
        input_forward * cam_forward_z + input_right * cam_right_z
    };
    bool has_input = (move_world.x != 0.0f || move_world.y != 0.0f);
    if (has_input) move_world = vec2_normalize(move_world);

    // VK_SHIFT has no direct raylib equivalent (raylib splits left/right shift).
    bool run_key = key_down(KEY_LEFT_SHIFT) || key_down(KEY_RIGHT_SHIFT);
    bool jump_held = key_down(KEY_SPACE);
    bool jump_pressed = jump_held && !g_physics.jump_was_held;
    bool jump_released = !jump_held && g_physics.jump_was_held;
    g_physics.jump_was_held = jump_held;
    bool descend_held = key_down(KEY_LEFT_CONTROL) || key_down(KEY_RIGHT_CONTROL);

    PlayerPhysicsInput physics_input{};
    physics_input.move = move_world;
    physics_input.has_move = has_input;
    physics_input.run = run_key;
    physics_input.jump_pressed = jump_pressed;
    physics_input.jump_held = jump_held;
    physics_input.jump_released = jump_released;
    physics_input.descend_held = descend_held;
    step_player_physics(physics_input, dt);

    // Poeira da rajada de pouso (ver g_physics.landing_dust_timer, player_physics.h) -
    // contagem regressiva por frame; render_world() desenha enquanto > 0.
    g_physics.landing_dust_timer = std::max(0.0f, g_physics.landing_dust_timer - dt);

    if (key_down(KEY_KP_ADD) || key_down(KEY_EQUAL)) {
        g_camera.distance = std::max(g_camera.min_distance, g_camera.distance - 10.0f * dt);
    }
    if (key_down(KEY_KP_SUBTRACT) || key_down(KEY_MINUS)) {
        g_camera.distance = std::min(g_camera.max_distance, g_camera.distance + 10.0f * dt);
    }

    g_player.anim_frame += dt;
    g_player.is_moving = vec2_length(g_player.vel) > 0.15f;
    if (g_player.is_moving) g_player.walk_timer += dt * (run_key ? 1.5f : 1.0f);
    else g_player.walk_timer *= 0.9f;

    // walk_blend: 1 so' quando ha' input de movimento ativo, nao apenas velocidade residual -
    // deslizando no gelo (soltou o movimento, corpo ainda escorregando por inercia) precisa
    // parecer deslizar de pe' parado, nao continuar o ciclo de passada. Suavizado (nao um
    // corte seco) pra nao "travar" as pernas de repente ao soltar o movimento.
    // SO' anda quem esta NO CHAO. Antes bastava ter input + velocidade horizontal, entao voar com o
    // jetpack segurando WASD tocava o ciclo de passada e as pernas balancavam no ar (relato do
    // jogador: "meu personagem parece andar quando esta voando"). Nadar tambem nao e' caminhar.
    bool grounded_for_walk = g_player.on_ground && !g_player.jetpack_active && !g_physics.in_water;
    float walk_blend_target = (has_input && g_player.is_moving && grounded_for_walk) ? 1.0f : 0.0f;
    float walk_blend_rate = 9.0f * dt;
    if (g_player.walk_blend < walk_blend_target) g_player.walk_blend = std::min(walk_blend_target, g_player.walk_blend + walk_blend_rate);
    else g_player.walk_blend = std::max(walk_blend_target, g_player.walk_blend - walk_blend_rate);

    update_meteors(dt);
    update_creatures(dt);

    // === SURVIVAL MECHANICS ===
    // Astronaut dies from: no oxygen OR no water (after 30 seconds without)
    static float dehydration_timer = 0.0f;  // Time without water
    static float suffocation_timer = 0.0f;  // Time without oxygen
    static float damage_tick = 0.0f;
    SESSION_STATE(dehydration_timer);
    SESSION_STATE(suffocation_timer);
    SESSION_STATE(damage_tick);

    const float kDamageDelay = 15.0f;  // 15 seconds before damage starts (was 30s)
    // NOTA: frio extremo NAO mata mais o jogador (removido a pedido do usuario - "ele tem
    // roupa de astronauta, isso nao deveria ocorrer... deveria morrer de sede ou falta de
    // oxigenio, mas nao de frio"). O traje ja e um sistema termicamente selado por premissa
    // do jogo; g_temperature continua existindo (mostrado no HUD, usado pela Fabrica de CO2
    // e pela progressao de fases), so nao causa mais dano/morte por si so. A degradacao do
    // traje (g_suit_integrity, ver comentario completo no topo do arquivo) e o unico jeito
    // de ficar mais vulneravel longe da base hoje - isso sim amplifica sede/fome/oxigenio.
    // Mesmo predicado do reabastecimento (update_modules) e do HUD - ver player_in_base_complex()
    // em modules_building.h: disco da zona segura OU dentro do corredor/estufa.
    bool near_base_shelter = player_in_base_complex();

    // Integridade do traje: dreno CONTINUO (nao timer-depois-dano) enquanto fora do abrigo -
    // ~2.5/min, ~40min pra zerar ficando fora o tempo todo (decadencia lenta de proposito).
    // So sobe reparando na hora (tecla F, mais abaixo apos update_mining_and_placement) - ver
    // comentario completo em g_suit_integrity (topo do arquivo).
    const float kSuitDecayPerMin = 2.5f;
    if (!near_base_shelter) {
        g_suit_integrity = std::max(0.0f, g_suit_integrity - kSuitDecayPerMin / 60.0f * dt);
    }

    // === QUEIMADURA DE LAVA ===
    // Pedido do jogador: "quando passo por cima deveria comecar a queimar e a dar dano".
    // Antes a lava era 100% decorativa - nao existia NENHUM caminho de dano por lava no jogo
    // (o unico dano de terreno era queda), entao dava pra ficar parado dentro dela sem
    // consequencia nenhuma. Dano CONTINUO (nao timer-depois-dano como sede/oxigenio): pisar
    // em lava e' consequencia imediata, nao uma privacao que se acumula.
    {
        static float lava_burn_accum = 0.0f;   // fracao de HP acumulada (dano e' int)
        static float lava_warn_timer = 0.0f;
        SESSION_STATE(lava_burn_accum);
        SESSION_STATE(lava_warn_timer);
        lava_warn_timer = std::max(0.0f, lava_warn_timer - dt);

        int lava_tx = world_to_tile(g_player.pos.x);
        int lava_tz = world_to_tile(g_player.pos.y);
        bool standing_in_lava = false;
        if (g_world->in_bounds(lava_tx, lava_tz) && g_world->get_ground(lava_tx, lava_tz) == Block::Lava) {
            // Precisa estar NO chao/junto dele - voar por cima de lava nao queima (mesma
            // licao do bug de voar sobre agua: "o chao embaixo e' X" nao e' "estou em X").
            float lava_surface = terrain_surface_y(*g_world, g_player.pos.x, g_player.pos.y);
            standing_in_lava = (g_player.pos_y <= lava_surface + 1.2f);
        }

        if (standing_in_lava) {
            // ~12 HP/s: da pra atravessar um riacho estreito correndo e sobreviver, mas ficar
            // parado dentro de um lago de lava mata em ~8s. Tambem consome o traje rapido.
            lava_burn_accum += 12.0f * dt;
            g_suit_integrity = std::max(0.0f, g_suit_integrity - 6.0f * dt);
            int whole = (int)lava_burn_accum;
            if (whole > 0) {
                lava_burn_accum -= (float)whole;
                g_player.hp = std::max(0, g_player.hp - whole);
            }
            if (lava_warn_timer <= 0.0f) {
                set_toast("QUEIMANDO! Saia da lava!", 1.2f);
                lava_warn_timer = 1.0f;
            }
            if (g_player.hp <= 0) {
                respawn_player_at_base("Queimado pela lava");
                lava_burn_accum = 0.0f;
            }
        } else {
            lava_burn_accum = 0.0f;
        }
    }
    // A porta da cupula NAO tem mais teleporte. Ela existia porque a colisao da base era um
    // cilindro invisivel de 360 graus sem excecao de angulo, entao a unica forma de atravessar em
    // qualquer ponto era um pulinho por proximidade. Agora as paredes sao blocos de verdade com
    // VAOS reais nos corredores (ver generate_base) - o jogador simplesmente anda pela porta, que
    // e' desenhada como escotilha em volta do proprio vao. Nada de teleporte, nada de gatilho.


    // Track time without resources
    if (g_water_res <= 0.0f) {
        dehydration_timer += dt;
    } else {
        dehydration_timer = 0.0f; // Reset when water is available
    }

    if (g_oxygen <= 0.0f) {
        suffocation_timer += dt;
    } else {
        suffocation_timer = 0.0f; // Reset when oxygen is available
    }

    // Damage tick (every second)
    damage_tick += dt;
    if (damage_tick >= 1.0f) {
        damage_tick = 0.0f;

        // Suffocation damage - only after 30 seconds without oxygen
        if (suffocation_timer > kDamageDelay) {
            g_player.hp = std::max(0, g_player.hp - 10);
            if (g_player.hp <= 0) {
                respawn_player_at_base("Sufocamento");
                return;
            }
        }

        // Dehydration damage - only after 30 seconds without water
        if (dehydration_timer > kDamageDelay) {
            g_player.hp = std::max(0, g_player.hp - 8);
            if (g_player.hp <= 0) {
                respawn_player_at_base("Desidratacao");
                return;
            }
        }
    }

    // Warnings when resources are empty (before damage starts)
    // Increased interval from 3s to 5s to reduce spam
    static float warn_timer = 0.0f;
    SESSION_STATE(warn_timer);
    warn_timer += dt;
    if (warn_timer >= 5.0f) {
        warn_timer = 0.0f;

        if (g_suit_integrity <= 30.0f) {
            set_toast("Traje se degradando! [F] para reparar (Metal/Componentes)", 2.5f);
        }

        if (g_oxygen <= 0.0f && suffocation_timer < kDamageDelay) {
            int seconds_left = (int)(kDamageDelay - suffocation_timer);
            set_toast("SEM OXIGENIO! Dano em " + std::to_string(seconds_left) + "s!", 2.5f);
        } else if (g_water_res <= 0.0f && dehydration_timer < kDamageDelay) {
            int seconds_left = (int)(kDamageDelay - dehydration_timer);
            set_toast("SEM AGUA! Dano em " + std::to_string(seconds_left) + "s!", 2.5f);
        } else if (g_oxygen < 15.0f && g_oxygen > 0.0f) {
            set_toast("Aviso: Oxigenio baixo! Construa Gerador de O2.");
            // Onboarding: dica para voltar a base (uma vez), depois dica para se tornar
            // independente da base (shown_low_oxygen - antes uma flag morta, nunca
            // disparada; agora tem um gatilho proprio distinto do de shown_return_to_base).
            if (!g_onboarding.shown_return_to_base) {
                show_tip("H para voltar a base e recarregar oxigenio", g_onboarding.shown_return_to_base);
            } else if (!g_onboarding.shown_low_oxygen) {
                show_tip("Construa um Gerador de Oxigenio para nao depender so da base", g_onboarding.shown_low_oxygen);
            }
        } else if (g_water_res < 15.0f && g_water_res > 0.0f) {
            set_toast("Aviso: Agua baixa! Construa Extrator de Agua.");
            // Onboarding: dica para agua baixa
            if (!g_onboarding.shown_low_water) {
                show_tip("Quebre blocos de gelo para obter agua", g_onboarding.shown_low_water);
            }
        }
    }

    // Camera follow sincronizado com interpolacao da fisica
    float cam_speed = 6.0f;
    Vec2 render_pos = get_player_render_pos();
    g_cam_pos.x = approach(g_cam_pos.x, render_pos.x, cam_speed * dt * std::fabs(render_pos.x - g_cam_pos.x) + 0.5f * dt);
    g_cam_pos.y = approach(g_cam_pos.y, render_pos.y, cam_speed * dt * std::fabs(render_pos.y - g_cam_pos.y) + 0.5f * dt);

    // Mouse targeting + mining/placement raycast/actions + item pickup + particle
    // simulation. Extracted verbatim to building_interaction.cpp's
    // update_mining_and_placement() - see building_interaction.h for details. The five
    // local [&]-capturing lambdas that used to live in this block (placeable_tile/
    // blocks_raycast/ray_aabb_hit/ray_hits_tile/placeable_tile_for_place) are now named,
    // explicit-parameter functions there instead - the highest-value mechanical change of
    // this extraction stage, per the refactor plan.
    update_mining_and_placement(dt);

    // === TRANSICAO EXTERIOR <-> INTERIOR (tecla V) ===
    // Sistema generico: le a tabela kInteriors (interiors.h). Adicionar laboratorio/dormitorio/
    // deposito/centro de pesquisa novo e' UMA linha lá - nao existe codigo por porta aqui.
    // Depois de update_mining_and_placement de proposito: a alcova de porta e' feita de blocos
    // is_base_structure (nao mineraveis), entao mirar nela nunca disputa com a mineracao.
    interiors_update(v_pressed);

    // Upgrade de modulo (tecla R, ver try_upgrade_module()) - so quando mirando um modulo
    // ja construido em alcance, reaproveitando o mesmo raycast que update_mining_and_placement
    // acabou de atualizar (g_has_target/g_target_x/y/g_target_in_range).
    if (r_pressed && g_has_target && g_target_in_range) {
        Block target_block = g_world->get(g_target_x, g_target_y);
        if (is_module(target_block)) {
            try_upgrade_module(g_target_x, g_target_y);
        }
    }

    // Reparo do traje (tecla F, ver g_suit_integrity) - funciona em qualquer lugar, a
    // qualquer momento (nao gatilhado so na base) de proposito: a tensao "upgrade (R) vs.
    // reparo (F)" so existe se puder ser decidida na hora, minerando, sem um desvio ate a
    // base diluir a escolha.
    if (f_pressed) {
        if (g_suit_integrity >= 100.0f) {
            set_toast("Traje ja esta 100% intacto.", 1.5f);
        } else {
            CraftCost repair_cost = get_suit_repair_cost();
            if (can_afford(repair_cost)) {
                spend_cost(repair_cost);
                g_suit_integrity = std::min(100.0f, g_suit_integrity + 25.0f);
                set_toast("Traje reparado (+25%).", 1.5f);
            } else {
                set_toast("Recursos insuficientes pro reparo! (" + module_cost_string(repair_cost) + ")", 1.5f);
            }
        }
    }

    // Refino de Liga (tecla G, ver try_refine_at_workshop()) - so quando mirando uma
    // Oficina ja construida em alcance, mesmo raycast reaproveitado do R/F acima.
    if (g_pressed) {
        if (g_has_target && g_target_in_range && g_world->get(g_target_x, g_target_y) == Block::Workshop) {
            try_refine_at_workshop(g_target_x, g_target_y);
        } else {
            set_toast("Mire numa Oficina construida e no alcance para refinar.", 1.5f);
        }
    }

    // Fabricar Componentes (tecla N, ver try_fabricate_components()). Mesmo padrao do G acima e o
    // mesmo raycast: Components deixou de ser gerado como minerio no mundo, entao esta e' a fonte.
    if (n_pressed) {
        if (g_has_target && g_target_in_range && g_world->get(g_target_x, g_target_y) == Block::Workshop) {
            try_fabricate_components(g_target_x, g_target_y);
        } else {
            set_toast("Mire numa Oficina construida e no alcance para fabricar componentes.", 1.5f);
        }
    }

    // Scanner (tecla T, ver scan_for_points_of_interest() em minimap.cpp) - funciona em
    // qualquer lugar, a qualquer momento, mesmo espirito do F/G: informacao, nao custa
    // recurso, so cooldown.
    if (t_pressed) {
        scan_for_points_of_interest();
    }

    // Fabricar Pistola de Laser (tecla P, ver try_craft_laser_pistol()) - "de campo", funciona
    // em qualquer lugar (sem precisar de Oficina, ver comentario na declaracao).
    if (p_pressed) {
        try_craft_laser_pistol();
    }

    // Tecla U: aprimorar a Pistola de Laser (Mk I -> Mk II -> Mk III). Passa o alvo do raycast quando
    // ele existe, mas try_upgrade_weapon tambem funciona sem alvo - obrigatorio, porque com a pistola
    // equipada o raycast nem roda (ver o comentario da definicao em modules_building.cpp).
    if (u_pressed) {
        try_upgrade_weapon(g_target_x, g_target_y, g_has_target && g_target_in_range);
    }

    // F4: cicla o overlay de debug de distribuicao geologica no mapa completo (M). Ferramenta de
    // desenvolvimento - ver g_geo_debug_mode em minimap.h.
    if (f4_pressed) {
        g_geo_debug_mode = (g_geo_debug_mode + 1) % kGeoDebugModeCount;
        const char* names[kGeoDebugModeCount] = {"desligado", "RECURSOS", "ALTITUDE"};
        set_toast(std::string("[F4] Debug geologico: ") + names[g_geo_debug_mode], 2.0f);
    }
}

// ============= Window Procedure / WinMain =============
// g_last_mouse_x/g_last_mouse_y/g_mouse_captured, setup_opengl(), WindowProc(), and
// WinMain() all moved to win32_platform.h/.cpp (verbatim) - the win32_platform extraction
// stage, the LAST stage of this whole refactor. win32_platform.h declara render_world()/
// update_game() acima para quem roda o laco (o jogo, o modo de verificacao e os testes).
