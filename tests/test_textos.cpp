// O que o jogador lê: português com acento, sem sobra de inglês, e nenhuma tecla citada para quem está com o controle.

#include "test_framework.h"

#include "actions.h"
#include "blocks.h"
#include "campaign/campaign_data.h"
#include "campaign/colony.h"
#include "campaign/death.h"
#include "creatures.h"
#include "input.h"
#include "raylib_platform.h"
#include "ui/action_text.h"
#include "ui/hud.h"
#include "ui/menu_state.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <regex>
#include <set>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

// Sem acento estas palavras não existem em português, ou não cabem na tela deste jogo.
const std::set<std::string> kWithoutAccent = {
    "acao", "acoes", "agua", "ai", "alem", "alguem", "analogico", "area", "areas", "atmosferica", "atmosferico", "atraves", "atras",
    "audio", "automatica", "automatico", "botao", "botoes", "bussola", "camera", "carvao", "chao", "codigo", "configuracao",
    "configuracoes", "construcao", "construcoes", "criacao", "cupula", "dificil", "direcao", "disponivel", "distancia", "eletrica",
    "eletrico", "emergencia", "entao", "erupcao", "estacao", "explosao", "facil", "grafica", "grafico", "ha", "habitavel", "historia",
    "indisponivel", "inicio", "invalido", "ja", "mao", "maos", "maquina", "maximo", "memoria", "minerio", "minerios", "minimo", "missao",
    "missoes", "mobilia", "modulo", "modulos", "musica", "nao", "necessario", "ninguem", "niveis", "nivel", "opcao", "opcoes", "organico",
    "oxigenio", "padrao", "pe", "porem", "posicao", "pressao", "protecao", "proxima", "proximo", "rapida", "rapido", "regiao", "saida",
    "sao", "saude", "sequencia", "so", "solido", "tambem", "termica", "termico", "tres", "ultima", "ultimo", "veiculo", "versao", "video",
    "visao", "voce", "voces", "vulcao"};

const std::set<std::string> kEnglish = {
    "and", "beacon", "build", "building", "coal", "continue", "copper", "crystal", "dirt", "empty", "enemy", "energy", "factory", "game",
    "generator", "greenhouse", "ice", "iron", "level", "load", "loading", "missing", "open", "oxygen", "panel", "power", "press", "quit",
    "ready", "repair", "sand", "save", "settings", "slot", "stone", "suit", "the", "unknown", "upgrade", "water", "wood", "workshop",
    "world", "you", "your"};

// As palavras, em minúsculas; letra acentuada, número e sublinhado fazem parte da palavra.
std::vector<std::string> words_of(const std::string& text) {
    std::vector<std::string> words(1);
    for (const char c : text) {
        const unsigned char u = (unsigned char)c;
        if (std::isalnum(u) || u >= 0x80 || c == '_') words.back() += (char)(u < 0x80 ? std::tolower(u) : u);
        else if (!words.back().empty()) words.emplace_back();
    }
    return words;
}

// A primeira palavra que não devia estar ali; vazio = o texto passa. Marcador entre chaves não é texto, e nome de autor não
// se traduz.
std::string wrong_word(const std::string& text) {
    static const std::regex marker(R"(\{\w+\}|Kresiek The Furry)");
    for (const std::string& word : words_of(std::regex_replace(text, marker, " ")))
        if (kWithoutAccent.count(word) || kEnglish.count(word)) return word;
    return {};
}

// O que sobra da frase para quem está com o controle, e a tecla que ela ainda cita.
std::string key_named(const std::string& text) {
    static const std::regex for_keyboard(R"(<[^|<>]*\|)");
    static const std::regex key("([Aa]perte|[Ss]egure|[Pp]ressione|[Tt]ecla) [A-Z]([^A-Za-z]|$)|\\b(Enter|Esc|Shift|Ctrl|LMB|RMB|mouse|teclado)\\b|Espaço |botão (direito|esquerdo|do meio)");
    const std::string left = std::regex_replace(text, for_keyboard, "");
    std::smatch found;
    return std::regex_search(left, found, key) ? found.str() : std::string();
}

struct Literal { std::string where, text; };

std::string read_text(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

// As frases entre aspas do código, fora de comentário, #include e mensagem de log. Nome de arquivo, de ícone e de chave fica
// de fora por ser uma palavra só, em minúsculas.
std::vector<Literal> phrases_in(const fs::path& path) {
    static const std::regex literal("\"((?:[^\"\\\\]|\\\\.)*)\""), log(R"(\b(log_line|f?printf|TraceLog|static_assert|TextFormat)\s*\()");
    std::vector<Literal> found;
    std::ifstream file(path);
    std::string line;
    bool log_goes_on = false;
    for (int number = 1; std::getline(file, line); ++number) {
        const size_t start = line.find_first_not_of(" \t");
        if (start == std::string::npos || line[start] == '#' || line.compare(start, 2, "//") == 0) continue;
        const bool is_log = log_goes_on || std::regex_search(line, log);
        log_goes_on = is_log && line.find(';') == std::string::npos;
        if (is_log) continue;
        for (std::sregex_iterator it(line.begin(), line.end(), literal), end; it != end; ++it) {
            if (line.rfind("//", (size_t)it->position()) != std::string::npos) break;       // comentário no fim da linha
            const std::string text = (*it)[1];
            const bool phrase = text.find(' ') != std::string::npos || (!text.empty() && std::isupper((unsigned char)text[0]));
            if (phrase) found.push_back({path.filename().string() + "(" + std::to_string(number) + ")", text});
        }
    }
    return found;
}

// Tudo o que pode aparecer na tela. Ferramenta de quem desenvolve (linha de comando, verificação, modelos, arquivos) não entra.
std::vector<Literal> phrases_on_screen() {
    const std::set<std::string> skip_folders = {"gfx", "terrain", "physics", "anim"};
    const std::set<std::string> skip_files = {"app_options.cpp", "app_main.cpp", "config_io.cpp", "user_paths.cpp", "win32_platform.cpp",
                                              "ui_hud.cpp", "font.cpp", "camera.cpp", "textures.cpp", "rumble.cpp"};
    std::vector<Literal> all;
    for (const auto& entry : fs::recursive_directory_iterator(fs::path(TERRAFORMA_SOURCE_DIR) / "src")) {
        const std::string name = entry.path().filename().string();
        if (entry.path().extension() != ".cpp" || skip_folders.count(entry.path().parent_path().filename().string())) continue;
        if (skip_files.count(name) || name.rfind("verify_", 0) == 0 || name.rfind("save_", 0) == 0) continue;
        const std::vector<Literal> here = phrases_in(entry.path());
        all.insert(all.end(), here.begin(), here.end());
    }
    return all;
}

// As tabelas de nomes, lidas pelas funções que a tela usa.
std::vector<Literal> names() {
    std::vector<Literal> all;
    const auto add = [&](const std::string& where, const std::string& text) { all.push_back({where, text}); };
    for (int i = 0; i < kBlockTypeCount; ++i) {
        add("block_name", block_name((Block)i));
        add("nome_do_modulo", ui::nome_do_modulo((Block)i));
        add("nome_do_elemento", ui::nome_do_elemento((Block)i));
    }
    for (int phase = 0; phase <= (int)TerraPhase::Terraformed; ++phase) {
        add("phase_name", phase_name((TerraPhase)phase));
        add("dado_fase", ui::dado_fase(phase));
    }
    for (int i = 0; i < (int)Act::Count; ++i) add("act_key", act_key((Act)i));
    for (const EnemyType type : {EnemyType::Crawler, EnemyType::Alpha, EnemyType::Guardian}) add("criatura", enemy_archetype(type).name);
    for (int i = 0; i < campaign::kSiteCount; ++i) add("site_name", campaign::site_name((campaign::Site)i));
    for (int i = 0; i < colony::kGoals; ++i) {
        add("meta", colony::text(i).title);
        add("meta", colony::text(i).hint);
    }
    for (const campaign::Mission& mission : campaign::missions()) {
        for (const char* text : {mission.title, mission.goal}) add(mission.title, text);
        for (const campaign::Reward& reward : mission.rewards) add(mission.title, reward.text);
        for (const campaign::Step& step : mission.steps) {
            add(mission.title, step.text);
            add(mission.title, step.action);
            for (const campaign::Line& line : step.lines) add(mission.title, line.text);
            for (const campaign::Line& line : step.after) add(mission.title, line.text);
            for (const campaign::Option& option : step.options)
                for (const char* text : {option.label, option.detail}) add(mission.title, text ? text : "");
        }
    }
    for (const ui::Tela screen : {ui::Tela::Titulo, ui::Tela::Pausa, ui::Tela::Morte, ui::Tela::SemControle})
        for (const ui::ItemMenu& item : ui::itens_da_tela(screen)) add("menu", item.texto);
    for (int tab = 0; tab < ui::kAbas; ++tab)
        for (const ui::Ajuste& setting : ui::ajustes(tab)) {
            add("ajuste", setting.rotulo);
            add("ajuste", setting.ajuda);
            for (const char* option : setting.opcoes) add("ajuste", option);
        }
    return all;
}

}  // namespace

TEST(textos, o_detector_acha_o_que_devia) {
    CHECK_EQ(wrong_word("Extrator de Agua"), std::string("agua"));
    CHECK_EQ(wrong_word("Extrator de água"), std::string());
    CHECK_EQ(wrong_word("Water Extractor"), std::string("water"));
    CHECK_EQ(wrong_word("Aperte {agua}."), std::string());
    CHECK_EQ(key_named("Aperte B."), std::string("Aperte B."));
    CHECK_EQ(key_named("Aperte {construir}."), std::string());
    CHECK_EQ(key_named("<Aperte F para reparar.|Segure {roda} e escolha Reparar o traje.>"), std::string());
}

TEST(textos, tabelas_de_nomes_em_portugues) {
    const std::vector<Literal> all = names();
    CHECK_GE(all.size(), (size_t)300);
    for (const Literal& name : all) {
        CASE(name.where << ": " << name.text);
        CHECK_EQ(wrong_word(name.text), std::string());
    }
}

TEST(textos, frases_do_codigo_em_portugues) {
    const std::vector<Literal> all = phrases_on_screen();
    CHECK_GE(all.size(), (size_t)400);
    for (const Literal& phrase : all) {
        CASE(phrase.where << ": " << phrase.text);
        CHECK_EQ(wrong_word(phrase.text), std::string());
    }
}

// Quem cita uma tecla escreve um marcador ou as duas frases (ui/action_text.h). Ficam de fora a tabela das teclas e a aba
// Teclado, que são delas, e os ajustes do mouse.
TEST(textos, nenhuma_frase_cita_tecla_no_controle) {
    const std::set<std::string> about_keys = {"actions.cpp", "action_text.cpp"};
    const std::regex allowed("Continuar com teclado e mouse|Sensibilidade do mouse|eixo vertical do mouse|sempre com o mouse|o mouse |^Espaço$|^Shift$|^Ctrl$");
    for (const Literal& phrase : phrases_on_screen()) {
        if (about_keys.count(phrase.where.substr(0, phrase.where.find('('))) || std::regex_search(phrase.text, allowed)) continue;
        CASE(phrase.where << ": " << phrase.text);
        CHECK_EQ(key_named(phrase.text), std::string());
    }
    // Tecla solta, no lugar do desenho: dica("E", ...), show_tip("B", ...).
    const std::regex bare("\\b(dica|tecla|show_tip)\\s*\\([^;\"]*\"([A-Z]|Enter|Esc|Espaço|Shift)\"");
    for (const auto& entry : fs::recursive_directory_iterator(fs::path(TERRAFORMA_SOURCE_DIR) / "src")) {
        if (entry.path().extension() != ".cpp") continue;
        const std::string code = read_text(entry.path());
        std::smatch found;
        CASE(entry.path().filename().string());
        CHECK_EQ(std::regex_search(code, found, bare) ? found.str() : std::string(), std::string());
    }
}

TEST(textos, todo_marcador_existe) {
    simulate_pad(0, true);
    simulate_pad_axis(0, GAMEPAD_AXIS_LEFT_X, 1.0f);
    actions_update(0, 0.02f);
    REQUIRE(ui::dicas_de_controle());
    for (const Literal& name : names()) {
        CASE(name.where << ": " << name.text);
        CHECK(ui::traduzir(name.text).find('{') == std::string::npos);
    }
    for (const Literal& phrase : phrases_on_screen()) {
        static const std::regex marker(R"(\{[a-z]\w*\})");
        for (std::sregex_iterator it(phrase.text.begin(), phrase.text.end(), marker), end; it != end; ++it) {
            CASE(phrase.where << ": " << it->str());
            CHECK(ui::traduzir(it->str()).find('{') == std::string::npos);
        }
    }
}

// Quem fez uma gravação, uma textura ou um modelo está na tela final.
TEST(textos, creditos_citam_todo_autor) {
    const std::string screen = read_text(fs::path(TERRAFORMA_SOURCE_DIR) / "src/ui/final_screen.cpp");
    std::ifstream table(fs::path(TERRAFORMA_SOURCE_DIR) / "assets/CREDITS.md");
    std::set<std::string> authors;
    for (std::string line; std::getline(table, line);) {
        static const std::regex row(R"(\| ([^|]+) \| https?://[^|]+ \| CC0 1\.0 \|\s*$)");
        std::smatch found;
        if (!std::regex_search(line, found, row)) continue;
        std::stringstream names(found[1].str());
        for (std::string name; std::getline(names, name, ',');) authors.insert(name.substr(name.find_first_not_of(' '), name.find(" (") - name.find_first_not_of(' ')));
    }
    CHECK_GE(authors.size(), (size_t)30);
    for (const std::string& author : authors) {
        CASE(author);
        CHECK(screen.find(author) != std::string::npos);
    }
}

TEST(textos, numero_com_virgula) {
    CHECK_EQ(ui::milhar(12.5f, 1), std::string("12,5"));
    CHECK_EQ(ui::milhar(3.25f, 2), std::string("3,25"));
}
