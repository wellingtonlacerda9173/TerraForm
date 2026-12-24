// Onde o jogo procura os .json quando roda de dentro da arvore do projeto.

#include "test_framework.h"

#include "config_io.h"

#include <filesystem>
#include <fstream>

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
