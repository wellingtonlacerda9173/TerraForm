// Onde o jogo procura os .json e quais deles valem.

#include "test_framework.h"

#include "config_io.h"
#include "user_paths.h"

#include <filesystem>
#include <fstream>
#include <iterator>

extern SkyConfig g_sky_cfg;

namespace fs = std::filesystem;

TEST(config, acha_o_json_ate_tres_pastas_acima) {
    const fs::path antes = fs::current_path();
    const fs::path raiz = fs::temp_directory_path() / "terraforma_teste_config";
    fs::remove_all(raiz);
    const fs::path niveis[4] = {raiz / "a" / "b" / "c", raiz / "a" / "b", raiz / "a", raiz};
    fs::create_directories(niveis[0]);
    for (int i = 0; i < 4; ++i) std::ofstream(niveis[i] / ("nivel" + std::to_string(i) + ".json")) << "{}";

    fs::current_path(niveis[0]);
    for (int i = 0; i < 4; ++i) {
        const std::string nome = "nivel" + std::to_string(i) + ".json";
        CHECK(fs::exists(config_dev_candidates(nome.c_str())[i]));
    }
    fs::current_path(antes);
    fs::remove_all(raiz);
}

TEST(config, json_antigo_do_jogador_e_ignorado_e_fica_intacto) {
    const std::string path = user_data_path("sky_config.json");
    const std::string antigo = "{\r\n  \"stars_density\": 1234.0\r\n}\r\n";
    std::ofstream(path, std::ios::binary) << antigo;
    const SkyConfig antes = g_sky_cfg;

    reload_sky_config();
    CHECK_NEAR(g_sky_cfg.stars_density, SkyConfig{}.stars_density, 1e-3f);
    std::ifstream in(path, std::ios::binary);
    const std::string depois((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    CHECK(depois == antigo);
    in.close();

    fs::remove(path);
    g_sky_cfg = antes;
}

TEST(config, json_do_jogador_com_a_versao_atual_vale) {
    const std::string path = user_data_path("sky_config.json");
    std::ofstream(path) << "{ \"config_version\": " << kConfigVersion << ", \"stars_density\": 1234.0 }";
    const SkyConfig antes = g_sky_cfg;

    CHECK(reload_sky_config());
    CHECK_NEAR(g_sky_cfg.stars_density, 1234.0f, 1e-3f);

    fs::remove(path);
    g_sky_cfg = antes;
}

TEST(config, carregar_nao_grava_copia_na_pasta_de_dados) {
    const SkyConfig antes = g_sky_cfg;
    reload_sky_config();
    CHECK(!fs::exists(user_data_path("sky_config.json")));
    g_sky_cfg = antes;
}
