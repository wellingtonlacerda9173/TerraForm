// Salvar e carregar.
//
// "Reabrir o jogo" aqui e' descartar o mundo e devolver todo o estado de sessao ao inicial antes de
// carregar: sem isso, um campo esquecido pelo save passaria despercebido por ainda estar na memoria.

#include "test_framework.h"

#include "camera.h"
#include "config_types.h"
#include "creatures.h"
#include "game_state.h"
#include "inventory_crafting.h"
#include "minimap.h"
#include "modules_building.h"
#include "objectives.h"
#include "player_physics.h"
#include "save_format.h"
#include "save_load.h"
#include "session_state.h"
#include "ui/menu_data.h"
#include "world.h"
#include "world_slots.h"

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>

extern float g_energy, g_water_res, g_oxygen, g_food, g_day_time;
extern float g_temperature, g_co2_level, g_atmosphere, g_terraform, g_suit_integrity;
extern float g_base_energy, g_base_water, g_base_oxygen, g_base_food, g_base_integrity;
extern float g_player_oxygen, g_player_water, g_player_food;
extern int g_base_x, g_base_y;
extern TerraPhase g_phase;
extern UnlockProgress g_unlocks;
extern MiniMapRuntime g_minimap;
extern CameraConfig g_camera_cfg;

namespace {

constexpr int kPlainUnits = 40;   // altura do planeta plano, em unidades de heightmap

// Partida nova num planeta pequeno e plano. O formato grava as dimensoes, entao nao e' preciso esperar
// o gerador para exercitar o save.
void start_small_game() {
    World plain(1024, 768, 7, false);
    std::fill(plain.heightmap.begin(), plain.heightmap.end(), (int16_t)kPlainUnits);
    plain.sea_level = 23;
    start_world_from_copy(plain);
}

std::string save_path(const char* name) { return test_data_dir() + name + ".tf3d"; }

void reopen_game() {
    delete g_world;
    g_world = nullptr;
    session_state_restore();
}

void save_and_reopen(const char* name) {
    const std::string path = save_path(name);
    REQUIRE(save_game(path.c_str()));
    reopen_game();
    REQUIRE(load_game(path.c_str()));
}

std::string read_file(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(file), {});
}

template <class T>
std::string digest(const std::vector<T>& values) {
    uint64_t hash = 1469598103934665603ull;   // FNV-1a
    for (const T& value : values) hash = (hash ^ (uint64_t)value) * 1099511628211ull;
    return std::to_string(values.size()) + ":" + std::to_string(hash);
}

// Tudo o que o save promete guardar, por nome.
std::map<std::string, std::string> saved_state() {
    std::map<std::string, std::string> state;
    auto add = [&](const std::string& name, const auto& value) { state[name] = describe(value); };

    add("jogador x", g_player.pos.x);
    add("jogador z", g_player.pos.y);
    add("jogador altitude", g_player.pos_y);
    add("jogador velocidade x", g_player.vel.x);
    add("jogador velocidade z", g_player.vel.y);
    add("jogador vida", g_player.hp);
    add("jogador rotacao", g_player.rotation);
    add("traje integridade", g_suit_integrity);
    add("mochila", g_player.jetpack_fuel);
    add("tanque oxigenio", g_player_oxygen);
    add("tanque agua", g_player_water);
    add("tanque comida", g_player_food);
    add("base energia", g_base_energy);
    add("base agua", g_base_water);
    add("base oxigenio", g_base_oxygen);
    add("base comida", g_base_food);
    add("base integridade", g_base_integrity);
    add("obras", g_construction_queue.size());
    for (const ConstructionJob& job : g_construction_queue) {
        const BuildSlotInfo& slot = g_build_slots[job.slot_index];
        add("obra em " + std::to_string(slot.x) + "," + std::to_string(slot.y),
            describe(job.module_type) + " " + describe(job.time_remaining) + "/" + describe(job.total_time) + " vaga " +
                describe(slot.assigned_module));
    }
    add("item selecionado", g_selected);
    for (int i = 0; i < kBlockTypeCount; ++i) add("inventario " + std::to_string(i), g_inventory[(size_t)i]);

    add("energia", g_energy);
    add("agua", g_water_res);
    add("oxigenio", g_oxygen);
    add("comida", g_food);
    add("hora", g_day_time);
    add("base x", g_base_x);
    add("base z", g_base_y);
    add("temperatura", g_temperature);
    add("co2", g_co2_level);
    add("atmosfera", g_atmosphere);
    add("terraformacao", g_terraform);
    add("fase", g_phase);

    add("total pedra", g_unlocks.total_stone);
    add("total ferro", g_unlocks.total_iron);
    add("total carvao", g_unlocks.total_coal);
    add("total cobre", g_unlocks.total_copper);
    add("total madeira", g_unlocks.total_wood);
    add("total gelo", g_unlocks.total_ice);
    add("total cristal", g_unlocks.total_crystal);
    add("total metal", g_unlocks.total_metal);
    add("total organico", g_unlocks.total_organic);
    add("total componentes", g_unlocks.total_components);
    add("libera solar", g_unlocks.solar_unlocked);
    add("libera extrator", g_unlocks.water_extractor_unlocked);
    add("libera oxigenio", g_unlocks.o2_generator_unlocked);
    add("libera estufa", g_unlocks.greenhouse_unlocked);
    add("libera co2", g_unlocks.co2_factory_unlocked);
    add("libera habitat", g_unlocks.habitat_unlocked);
    add("libera terraformador", g_unlocks.terraformer_unlocked);

    add("camera distancia", g_camera.distance);
    add("camera giro", g_camera.yaw);
    add("camera inclinacao", g_camera.pitch);
    add("camera sensibilidade", g_camera.sensitivity);

    add("semente", g_world->seed);
    add("nivel do mar", g_world->sea_level);
    add("solo", digest(g_world->ground));
    add("relevo", digest(g_world->heightmap));
    add("objetos", digest(g_world->tiles));
    add("pilhas altura", digest(g_world->stack_height));
    add("pilhas blocos", digest(g_world->stack_blocks));

    add("mapa explorado", digest(g_minimap.explored));
    add("marcadores", g_minimap.waypoints.size());
    for (size_t i = 0; i < g_minimap.waypoints.size(); ++i) {
        const MapWaypoint& mark = g_minimap.waypoints[i];
        const std::string name = "marcador " + std::to_string(i);
        add(name + " x", mark.x);
        add(name + " z", mark.y);
        add(name + " cor", describe(mark.r) + "/" + describe(mark.g) + "/" + describe(mark.b));
        add(name + " visivel", mark.visible);
        add(name + " nome", mark.label);
    }

    add("objetivo atual", objectives_current_index());
    for (int i = 0; i < kBlockTypeCount; ++i) {
        add("ja construiu " + std::to_string(i), objectives_ever_built_snapshot()[i]);
    }
    add("abates", creature_kills());
    add("destroco encontrado", poi_ever_found());

    add("modulos", g_modules.size());
    for (const Module& module : g_modules) {
        add("modulo em " + std::to_string(module.x) + "," + std::to_string(module.y),
            describe(module.type) + (module.upgraded ? " aprimorado" : "") + " vida " + describe(module.health));
    }
    return state;
}

// Deixa cada coisa que o save guarda num valor proprio e fora do padrao.
void play_a_little_of_everything() {
    g_player.vel = {1.5f, -0.75f};
    g_player.hp = 63;
    g_player.rotation = 77.0f;
    g_suit_integrity = 41.0f;
    g_player.jetpack_fuel = 12.0f;
    g_player_oxygen = 31.0f;
    g_player_water = 42.0f;
    g_player_food = 53.0f;
    g_base_energy = 321.0f;
    g_base_water = 111.0f;
    g_base_oxygen = 122.0f;
    g_base_food = 133.0f;
    g_base_integrity = 74.0f;
    g_selected = Block::Crystal;
    for (int i = 0; i < kBlockTypeCount; ++i) g_inventory[(size_t)i] = 3 * i + 1;

    g_energy = 123.0f;
    g_water_res = 34.0f;
    g_oxygen = 56.0f;
    g_food = 78.0f;
    g_day_time = 171.5f;
    g_temperature = -12.5f;
    g_co2_level = 44.0f;
    g_atmosphere = 61.0f;
    g_terraform = 37.0f;
    g_phase = TerraPhase::Thawing;

    int total = 100;
    for (int* counter : {&g_unlocks.total_stone, &g_unlocks.total_iron, &g_unlocks.total_coal,
                         &g_unlocks.total_copper, &g_unlocks.total_wood, &g_unlocks.total_ice,
                         &g_unlocks.total_crystal, &g_unlocks.total_metal, &g_unlocks.total_organic,
                         &g_unlocks.total_components}) {
        *counter = total++;
    }
    g_unlocks.solar_unlocked = g_unlocks.o2_generator_unlocked = g_unlocks.habitat_unlocked = true;

    g_camera.distance = 17.0f;
    g_camera.yaw = 131.0f;
    g_camera.pitch = 28.0f;
    g_camera.sensitivity = 0.4f;

    const int x = g_base_x + 60, z = g_base_y + 60;
    g_world->set_height(x, z, kPlainUnits + 9);
    g_world->set_ground(x, z, Block::Lava);
    g_world->set(x + 1, z, Block::Copper);
    g_world->stack_push(x + 2, z, Block::Stone);
    g_world->stack_push(x + 2, z, Block::Iron);

    g_minimap.explored.assign(g_world->tiles.size(), 0);
    g_minimap.explored[12345] = 255;
    add_waypoint(x, z, "Cratera");
    add_waypoint(x + 30, z);

    bool ever_built[kBlockTypeCount] = {};
    ever_built[(int)Block::SolarPanel] = ever_built[(int)Block::Greenhouse] = true;
    objectives_load_state(3, ever_built, kBlockTypeCount);
    creature_stats_load(9);
    poi_discovery_load(true);

    g_world->set(x + 10, z, Block::SolarPanel);
    g_world->set(x + 12, z, Block::Greenhouse);
    rebuild_modules_from_world();
    REQUIRE(g_modules.size() == 2);
    g_modules[1].upgraded = true;
    g_modules[0].health = 64.0f;

    // Obra em andamento numa vaga da base.
    g_world->set(x + 14, z, Block::BuildSlot);
    rebuild_build_slots_from_world();
    REQUIRE(!g_build_slots.empty());
    const int slot = (int)g_build_slots.size() - 1;
    REQUIRE(g_build_slots[slot].assigned_module == Block::Air);
    g_build_slots[slot].assigned_module = Block::Habitat;
    g_construction_queue.push_back({Block::Habitat, slot, 11.0f, 30.0f, true});
}

void check_same_state(const std::map<std::string, std::string>& before,
                      const std::map<std::string, std::string>& after) {
    CHECK_EQ(after.size(), before.size());
    for (const auto& [name, value] : before) {
        CASE(name);
        const auto found = after.find(name);
        CHECK_EQ(found == after.end() ? std::string("ausente") : found->second, value);
    }
}

}  // namespace

TEST(save, reabrir_o_jogo_preserva_tudo_o_que_o_save_guarda) {
    start_small_game();
    play_a_little_of_everything();
    const auto before = saved_state();
    save_and_reopen("tudo");
    check_same_state(before, saved_state());
}

// Cobre inclusive o campo que alguem acrescentar ao formato e esquecer de ler direito.
TEST(save, salvar_o_que_foi_carregado_gera_o_mesmo_arquivo) {
    start_small_game();
    play_a_little_of_everything();
    save_and_reopen("original");
    REQUIRE(save_game(save_path("regravado").c_str()));
    CHECK(read_file(save_path("original")) == read_file(save_path("regravado")));
}

TEST(save, arquivo_estragado_e_recusado_sem_mexer_na_partida) {
    start_small_game();
    const std::string path = save_path("bom");
    REQUIRE(save_game(path.c_str()));
    const std::string good = read_file(path);

    const struct { const char* name; std::string content; } bad_files[] = {
        {"vazio", ""},
        {"assinatura", "XXXX" + good.substr(4)},
        {"cabecalho pela metade", good.substr(0, 10)},
        {"mundo pela metade", good.substr(0, good.size() / 3)},
        {"versao mais nova", good.substr(0, 4) + std::string("\xFF\0\0\0", 4) + good.substr(8)},
    };
    const World* world = g_world;
    const auto before = saved_state();
    for (const auto& bad : bad_files) {
        CASE(bad.name);
        const std::string bad_path = save_path("estragado");
        std::ofstream(bad_path, std::ios::binary) << bad.content;
        CHECK(!load_game(bad_path.c_str()));
        REQUIRE(g_world == world);
        check_same_state(before, saved_state());
    }
    CHECK(!load_game(save_path("inexistente").c_str()));
}

// Marca a partida pela vida do jogador, para saber qual gravacao voltou.
void save_with_hp(const std::string& path, int hp) {
    g_player.hp = hp;
    REQUIRE(save_game(path.c_str()));
}

TEST(save, queda_em_qualquer_etapa_da_gravacao_preserva_o_anterior) {
    start_small_game();
    const std::string path = save_path("atomico");
    for (SaveStep step : {SaveStep::Writing, SaveStep::Backup, SaveStep::Rename}) {
        CASE("etapa " << (int)step);
        save_with_hp(path, 40);
        save_interrupt_at(step);
        g_player.hp = 90;
        CHECK(!save_game(path.c_str()));
        save_interrupt_at(SaveStep::None);
        bool from_backup = false;
        REQUIRE(load_game(path.c_str(), &from_backup));
        CHECK_EQ(g_player.hp, 40);
        CHECK_EQ(from_backup, step == SaveStep::Rename);
    }
}

TEST(save, gravacao_que_falha_de_verdade_mantem_o_arquivo) {
    start_small_game();
    for (const char* blocked : {".tmp", ".bak"}) {
        CASE(blocked);
        const std::string path = save_path("sem_espaco");
        save_with_hp(path, 40);
        const std::string before = read_file(path);
        const auto obstacle = std::filesystem::path(path).replace_extension(blocked);
        std::filesystem::remove_all(obstacle);
        std::filesystem::create_directories(obstacle / "ocupado");
        g_player.hp = 90;
        CHECK(!save_game(path.c_str()));
        CHECK(read_file(path) == before);
        std::filesystem::remove_all(obstacle);
    }
}

TEST(save, sem_arquivo_principal_ou_com_ele_estragado_carrega_a_copia) {
    start_small_game();
    const std::string path = save_path("com_copia");
    save_with_hp(path, 40);
    save_with_hp(path, 90);
    const std::string good = read_file(path);
    const struct { const char* name; std::string content; } bad_files[] = {
        {"vazio", ""},
        {"so a assinatura", good.substr(0, 4)},
        {"cabecalho sem os blocos", good.substr(0, 20)},
        {"no meio do primeiro bloco", good.substr(0, 30)},
        {"um terco", good.substr(0, good.size() / 3)},
        {"pela metade", good.substr(0, good.size() / 2)},
        {"sem a soma", good.substr(0, good.size() - kSaveTrailerSize)},
        {"sem o fim", good.substr(0, good.size() - 1)},
    };
    for (const auto& bad : bad_files) {
        CASE(bad.name);
        std::ofstream(path, std::ios::binary) << bad.content;
        bool from_backup = false;
        REQUIRE(load_game(path.c_str(), &from_backup));
        CHECK(from_backup);
        CHECK_EQ(g_player.hp, 40);
    }
    std::filesystem::remove(path);
    REQUIRE(load_game(path.c_str()));
    CHECK_EQ(g_player.hp, 40);
}

TEST(save, lista_de_mundos_limpa_o_temporario_orfao_e_mostra_o_mundo_so_com_copia) {
    std::ofstream(world_slot_temp_path(2), std::ios::binary) << "lixo";
    start_small_game();
    save_with_hp(world_slot_path(3), 40);
    save_with_hp(world_slot_path(3), 40);
    std::filesystem::remove(world_slot_path(3));
    const auto worlds = ui::ler_mundos();
    CHECK(!worlds[1].existe);
    CHECK(worlds[2].existe);
    CHECK(!std::filesystem::exists(world_slot_temp_path(2)));
    std::filesystem::remove(world_slot_backup_path(3));
}

TEST(save, principal_estragado_depois_de_gravado_nao_vira_copia) {
    start_small_game();
    const std::string path = save_path("estragou_depois");
    save_with_hp(path, 40);
    save_with_hp(path, 90);
    std::ofstream(path, std::ios::binary) << "lixo";
    save_with_hp(path, 70);
    std::ofstream(path, std::ios::binary) << "lixo";
    bool from_backup = false;
    REQUIRE(load_game(path.c_str(), &from_backup));
    CHECK(from_backup);
    CHECK_EQ(g_player.hp, 40);
}

// Salva num arquivo novo, estraga e confere que a copia volta.
TEST(save, byte_trocado_ou_tamanho_gigante_caem_na_copia) {
    start_small_game();
    const std::string path = save_path("trocado");
    save_with_hp(path, 40);
    save_with_hp(path, 90);
    const std::string good = read_file(path);
    std::vector<std::pair<std::string, std::string>> bad_files;
    for (size_t at : {size_t{0}, size_t{4}, size_t{8}, size_t{16}, size_t{23}, size_t{24}, good.size() / 2,
                      good.size() - 9, good.size() - 1}) {
        bad_files.push_back({"byte " + std::to_string(at), good});
        bad_files.back().second[at] ^= 0x5A;
    }
    // Largura, altura e tamanho do primeiro bloco absurdos.
    for (size_t at : {size_t{8}, size_t{12}, size_t{24}}) {
        bad_files.push_back({"gigante em " + std::to_string(at), good});
        bad_files.back().second.replace(at, 4, 4, '\xFF');
    }
    for (const auto& [name, content] : bad_files) {
        CASE(name);
        std::ofstream(path, std::ios::binary) << content;
        bool from_backup = false;
        REQUIRE(load_game(path.c_str(), &from_backup));
        CHECK(from_backup);
        CHECK_EQ(g_player.hp, 40);
    }
}

std::string sealed(std::string bytes) {
    SaveWriter out;
    out.bytes = std::move(bytes);
    out.finish();
    return out.bytes;
}

// Soma correta e dimensoes absurdas: recusa antes de alocar o mundo.
TEST(save, mundo_maior_que_o_arquivo_e_recusado) {
    start_small_game();
    const std::string path = save_path("enorme");
    save_with_hp(path, 40);
    std::string body = read_file(path).substr(0, 20);
    for (uint32_t side : {kMaxSaveSide, 0xFFFFFFFFu}) {
        CASE("lado " << side);
        std::memcpy(body.data() + 8, &side, 4);
        std::memcpy(body.data() + 12, &side, 4);
        std::ofstream(path, std::ios::binary) << sealed(body);
        CHECK(!load_game(path.c_str()));
    }
}

TEST(save, bloco_desconhecido_e_pulado_e_bloco_ausente_usa_o_padrao) {
    start_small_game();
    play_a_little_of_everything();
    const auto before = saved_state();
    const std::string path = save_path("blocos");
    REQUIRE(save_game(path.c_str()));
    std::string body = read_file(path);
    body.resize(body.size() - kSaveTrailerSize);

    SaveWriter extra;
    extra.begin_block("XPTO");
    extra.put(12345);
    extra.end_block();
    std::ofstream(path, std::ios::binary) << sealed(body.substr(0, 20) + extra.bytes + body.substr(20) + extra.bytes);
    reopen_game();
    REQUIRE(load_game(path.c_str()));
    check_same_state(before, saved_state());

    const size_t at = body.find("MISS");
    REQUIRE(at != std::string::npos);
    uint32_t size = 0;
    std::memcpy(&size, body.data() + at + 4, 4);
    body.erase(at, 8 + size);
    std::ofstream(path, std::ios::binary) << sealed(body);
    REQUIRE(load_game(path.c_str()));
    CHECK_EQ(creature_kills(), 0);
    CHECK_EQ(g_player.hp, 63);
}

TEST(save, save_de_versao_mais_nova_nao_cai_na_copia) {
    start_small_game();
    const std::string path = save_path("futuro");
    save_with_hp(path, 40);
    save_with_hp(path, 90);
    std::string body = read_file(path);
    body.resize(body.size() - kSaveTrailerSize);
    body[4] = (char)(kSaveVersion + 1);
    std::ofstream(path, std::ios::binary) << sealed(body);
    CHECK(!load_game(path.c_str()));
}

TEST(save, ida_e_volta_com_o_terreno_acima_de_256_unidades) {
    start_small_game();
    std::fill(g_world->heightmap.begin(), g_world->heightmap.end(), (int16_t)900);
    play_a_little_of_everything();
    g_world->set_height(g_base_x + 90, g_base_y, (int16_t)kMaxTerrainUnits);
    teleport_player_to(g_base_x + 90, g_base_y);
    const auto before = saved_state();
    save_and_reopen("alto");
    check_same_state(before, saved_state());
}

// Defina TERRAFORMA_TEST_SAVE com um save de verdade. O arquivo so' e' lido.
TEST(save, carrega_save_real) {
    const char* path = std::getenv("TERRAFORMA_TEST_SAVE");
    if (!path || !*path) SKIP("defina TERRAFORMA_TEST_SAVE com o caminho de um save");

    REQUIRE(load_game(path));
    CHECK_EQ(g_world->w, kWorldWidth);
    CHECK_EQ(g_world->h, kWorldHeight);
    CHECK(g_world->in_bounds(world_to_tile(g_player.pos.x), world_to_tile(g_player.pos.y)));
    CHECK(g_world->in_bounds(g_base_x, g_base_y));
    CHECK_GE(g_player.hp, 1);
    CHECK_GE(g_world->sea_level, 1);

    const auto before = saved_state();
    save_and_reopen("copia_do_real");
    check_same_state(before, saved_state());

    const std::string real = read_file(path), cut = save_path("real_cortado");
    for (size_t size : {size_t{0}, size_t{20}, real.size() / 2, real.size() - 1}) {
        CASE("cortado em " << size);
        std::ofstream(cut, std::ios::binary) << real.substr(0, size);
        CHECK(!load_game(cut.c_str()));
        check_same_state(before, saved_state());
    }
}

// ==================================================================== o que o save ja perdeu

TEST(save, reservas_do_traje_sobrevivem) {
    start_small_game();
    g_player_oxygen = 31.0f;
    g_player_water = 42.0f;
    g_player_food = 53.0f;
    save_and_reopen("traje");
    CHECK_NEAR(g_player_oxygen, 31.0f, 0.01f);
    CHECK_NEAR(g_player_water, 42.0f, 0.01f);
    CHECK_NEAR(g_player_food, 53.0f, 0.01f);
}

TEST(save, reservas_da_base_sobrevivem) {
    start_small_game();
    g_base_energy = 321.0f;
    g_base_water = 111.0f;
    g_base_oxygen = 122.0f;
    g_base_food = 133.0f;
    g_base_integrity = 74.0f;
    save_and_reopen("base");
    CHECK_NEAR(g_base_energy, 321.0f, 0.01f);
    CHECK_NEAR(g_base_water, 111.0f, 0.01f);
    CHECK_NEAR(g_base_oxygen, 122.0f, 0.01f);
    CHECK_NEAR(g_base_food, 133.0f, 0.01f);
    CHECK_NEAR(g_base_integrity, 74.0f, 0.01f);
}

TEST(save, combustivel_da_mochila_sobrevive) {
    start_small_game();
    g_player.jetpack_fuel = 12.0f;
    save_and_reopen("mochila");
    CHECK_NEAR(g_player.jetpack_fuel, 12.0f, 0.01f);
}

TEST(save, zoom_da_camera_sobrevive) {
    start_small_game();
    g_camera.distance = 17.0f;
    save_and_reopen("zoom");
    CHECK_NEAR(g_camera.distance, 17.0f, 0.01f);
}

TEST(save, carregar_esquece_a_agua_que_escorria) {
    start_small_game();
    // O mundo salvo tem um buraco seco; o lago ao lado dele so' existe na partida abandonada.
    const int x = g_base_x + 80, z = g_base_y + 80;
    for (int dx = 4; dx <= 8; ++dx) g_world->set_height(x + dx, z, kPlainUnits - 8);
    const std::string path = save_path("seco");
    REQUIRE(save_game(path.c_str()));

    for (int dz = -3; dz <= 3; ++dz) {
        for (int dx = -3; dx <= 3; ++dx) g_world->set_ground(x + dx, z + dz, Block::Water);
    }
    water_flood_from(*g_world, x + 4, z);

    REQUIRE(load_game(path.c_str()));
    const std::string ground = digest(g_world->ground);
    for (int frame = 0; frame < 10 * 60; ++frame) update_water_flow(*g_world, 1.0f / 60.0f);
    CHECK(digest(g_world->ground) == ground);
}

TEST(save, carregar_descarta_a_obra_da_partida_anterior) {
    start_small_game();
    const std::string path = save_path("sem_obra");
    REQUIRE(save_game(path.c_str()));
    ConstructionJob job;
    job.module_type = Block::SolarPanel;
    job.slot_index = 0;
    job.time_remaining = job.total_time = 30.0f;
    job.active = true;
    g_construction_queue.push_back(job);

    REQUIRE(load_game(path.c_str()));
    CHECK(g_construction_queue.empty());
}

TEST(save, quem_salvou_em_cima_de_uma_construcao_volta_em_cima_dela) {
    start_small_game();
    const int x = g_base_x + 60, z = g_base_y + 60;
    for (int layer = 0; layer < 3; ++layer) g_world->stack_push(x, z, Block::Stone);
    teleport_player_to(x, z);
    const float on_top = g_player.pos_y;
    save_and_reopen("em_cima");
    for (int frame = 0; frame < 60; ++frame) step_player_physics({}, 1.0f / 60.0f);
    CHECK_NEAR(g_player.pos_y, on_top, 0.05f);
}
