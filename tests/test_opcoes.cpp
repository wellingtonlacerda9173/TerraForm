// Linha de comando (app_options.h). O que mais importa aqui e' o que NAO pode passar em silencio:
// uma opcao digitada errado abriria o jogo de verdade, com os dados reais do jogador.

#include "test_framework.h"

#include "app_options.h"

#include <vector>

static bool parse(std::vector<const char*> args, AppOptions& options) {
    args.insert(args.begin(), "TerraForma.exe");
    std::string error;
    const bool ok = parse_app_options((int)args.size(), args.data(), options, error);
    CHECK_EQ(ok, error.empty());   // todo erro tem explicacao, e so' erro tem
    return ok;
}

TEST(opcoes, sem_nada_e_o_jogo_de_sempre) {
    AppOptions options;
    CHECK(parse({}, options));
    CHECK(!options.verify);
    CHECK(!options.has_seed);
    CHECK(options.data_dir.empty());
    CHECK(options.load_path.empty());
    CHECK_EQ(options.width, 1280);
    CHECK_EQ(options.height, 720);
}

TEST(opcoes, verificacao_completa) {
    AppOptions options;
    CHECK(parse({"--verify", "all", "--out", "saida", "--seed", "42", "--size", "1920x1080", "--no-hud"}, options));
    CHECK(options.verify);
    CHECK(options.scenes.empty());
    CHECK_EQ(options.out_dir, std::string("saida"));
    CHECK_EQ(options.seed, 42u);
    CHECK_EQ(options.width, 1920);
    CHECK_EQ(options.height, 1080);
    CHECK(options.no_hud);
}

TEST(opcoes, lista_de_cenas) {
    AppOptions options;
    CHECK(parse({"--verify", "base_dia,lago", "--out", "saida"}, options));
    REQUIRE(options.scenes.size() == 2);
    CHECK_EQ(options.scenes[0], std::string("base_dia"));
    CHECK_EQ(options.scenes[1], std::string("lago"));
}

TEST(opcoes, erros_sao_recusados) {
    AppOptions options;
    CHECK(!parse({"--verifi", "all"}, options));
    CHECK(!parse({"all"}, options));
    CHECK(!parse({"--data-dir"}, options));
    CHECK(!parse({"--data-dir", "--verify"}, options));
    CHECK(!parse({"--data-dir", ""}, options));
    CHECK(!parse({"--seed", "12x"}, options));
    CHECK(!parse({"--seed", "-1"}, options));
    CHECK(!parse({"--size", "1280"}, options));
    CHECK(!parse({"--size", "10x10"}, options));
    CHECK(!parse({"--scale", "40"}, options));
    CHECK(!parse({"--verify", "all"}, options));                      // falta --out
    CHECK(!parse({"--seed", "1", "--load", "world1.tf3d"}, options));  // o save ja traz o mundo
}
