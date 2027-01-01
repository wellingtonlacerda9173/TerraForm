// Regras sobre o proprio codigo-fonte: o que quebraria a verificacao automatica sem dar erro nenhum
// de compilacao.

#include "test_framework.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <regex>
#include <sstream>
#include <vector>

namespace fs = std::filesystem;

static std::string read_text(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

// Troca comentarios e literais por espacos, mantendo as quebras de linha: os comentarios do projeto
// citam GetTime() e afins o tempo todo, e isso nao e' chamada.
static std::string strip_comments_and_strings(const std::string& source) {
    enum class State { Code, LineComment, BlockComment, String, Char, Raw } state = State::Code;
    std::string out = source;
    std::string raw_end;
    for (size_t i = 0; i < source.size(); ++i) {
        const char c = source[i];
        const char next = i + 1 < source.size() ? source[i + 1] : '\0';
        bool keep = c == '\n';
        switch (state) {
            case State::Code:
                if (c == '/' && next == '/') state = State::LineComment;
                else if (c == '/' && next == '*') state = State::BlockComment;
                else if (c == 'R' && next == '"') {
                    const size_t open = source.find('(', i);
                    raw_end = ")" + source.substr(i + 2, open - i - 2) + "\"";
                    state = State::Raw;
                }
                else if (c == '"') state = State::String;
                else if (c == '\'' && (i == 0 || !std::isalnum((unsigned char)source[i - 1]))) state = State::Char;
                else keep = true;
                break;
            case State::LineComment:
                if (c == '\n') state = State::Code;
                break;
            case State::BlockComment:
                if (c == '*' && next == '/') { out[i] = ' '; ++i; state = State::Code; }
                break;
            case State::String:
            case State::Char:
                if (c == '\\') { out[i] = ' '; ++i; }
                else if (c == (state == State::String ? '"' : '\'')) state = State::Code;
                break;
            case State::Raw:
                if (source.compare(i, raw_end.size(), raw_end) == 0) {
                    for (size_t k = 0; k < raw_end.size(); ++k) out[i + k] = ' ';
                    i += raw_end.size() - 1;
                    state = State::Code;
                }
                break;
        }
        if (!keep && i < out.size() && source[i] != '\n') out[i] = ' ';
    }
    return out;
}

// "arquivo(linha): trecho" de cada ocorrencia, fora dos arquivos permitidos.
static std::vector<std::string> find_in_sources(const std::regex& pattern, const std::vector<std::string>& allowed) {
    std::vector<std::string> found;
    for (const auto& entry : fs::recursive_directory_iterator(fs::path(TERRAFORMA_SOURCE_DIR) / "src")) {
        const std::string extension = entry.path().extension().string();
        if (extension != ".cpp" && extension != ".h") continue;
        const std::string name = entry.path().filename().string();
        if (std::find(allowed.begin(), allowed.end(), name) != allowed.end()) continue;

        const std::string code = strip_comments_and_strings(read_text(entry.path()));
        for (std::sregex_iterator it(code.begin(), code.end(), pattern), end; it != end; ++it) {
            const auto line = 1 + std::count(code.begin(), code.begin() + it->position(), '\n');
            found.push_back(name + "(" + std::to_string(line) + "): " + it->str());
        }
    }
    return found;
}

static std::string join(const std::vector<std::string>& lines) {
    std::string text;
    for (const std::string& line : lines) text += line + "; ";
    return text;
}

TEST(fontes, limpeza_de_comentarios) {
    CHECK_EQ(strip_comments_and_strings("a(); // GetTime()\nb();"), std::string("a();             \nb();"));
    CHECK_EQ(strip_comments_and_strings("/* GetTime() */x"), std::string("               x"));
    CHECK_EQ(strip_comments_and_strings("f(\"GetTime()\")"), std::string("f(           )"));
    CHECK_EQ(strip_comments_and_strings("f('\"', 1);"), std::string("f(   , 1);"));
    CHECK_EQ(strip_comments_and_strings("R\"G(GetTime())G\";"), std::string(16, ' ') + ";");
}

// O modo de verificacao compara capturas byte a byte: um unico relogio de parede escondido num efeito
// muda a imagem a cada execucao. O mesmo vale para sorteio com semente tirada do relogio
// (GetRandomValue: a raylib semeia com a hora). Ver src/game_clock.h.
TEST(fontes, relogio_so_pelo_game_clock) {
    const auto found = find_in_sources(
        std::regex(R"(\b(GetTime|GetFrameTime|GetFPS|GetRandomValue|time|clock|srand|random_device|system_clock)\s*\()"),
        {"game_clock.cpp",        // o dono do relogio
         "session_state.cpp",     // srand() com semente fixa
         "user_paths.cpp"});      // carimbo de hora do log
    CHECK_EQ(join(found), std::string());
}

// O dia para, freia e acelera na campanha: serve ao sol, 'as luas e 'a hora, nunca a uma animacao.
TEST(fontes, animacao_nao_usa_o_relogio_do_dia) {
    const auto found = find_in_sources(std::regex(R"(\b(sin|cos|floor)\s*\([^;]*\bg_day_time\b)"), {});
    CHECK_EQ(join(found), std::string());
}

// Global de src/creatures que atravessa partidas mudaria a cena conforme a ordem em que ela roda. Ficam de
// fora os que nao dependem da partida: modelos na placa e a forma da base.
TEST(fontes, estado_das_criaturas_registrado) {
    const std::vector<std::string> allowed = {"s_models", "s_base"};
    const std::regex name(R"(\b([sg]_\w+)\s*(?=[={,;\[]))"), registered(R"(SESSION_STATE\((\w+)\))");
    int declared = 0;
    std::vector<std::string> missing;
    for (const auto& entry : fs::directory_iterator(fs::path(TERRAFORMA_SOURCE_DIR) / "src" / "creatures")) {
        if (entry.path().extension() != ".cpp") continue;
        const std::string code = strip_comments_and_strings(read_text(entry.path()));
        std::vector<std::string> known = allowed;
        for (std::sregex_iterator it(code.begin(), code.end(), registered), end; it != end; ++it) known.push_back((*it)[1]);
        std::istringstream lines(code);
        for (std::string line; std::getline(lines, line);) {
            // Sem recuo, com tipo antes do nome: declaracao de global.
            if (!std::regex_search(line, std::regex(R"(^[A-Za-z][\w:<>, *]*\s[sg]_\w+\s*[={,;\[])"))) continue;
            if (line.rfind("extern", 0) == 0 || line.rfind("const", 0) == 0) continue;
            for (std::sregex_iterator it(line.begin(), line.end(), name), end; it != end; ++it) {
                ++declared;
                if (std::find(known.begin(), known.end(), (*it)[1].str()) == known.end()) missing.push_back(entry.path().filename().string() + ": " + (*it)[1].str());
            }
        }
    }
    CHECK_GE(declared, 25);
    CHECK_EQ(join(missing), std::string());
}

// Leitura direta do teclado ou do mouse escapa da entrada simulada e traz o mouse do dono da maquina
// para dentro das capturas. Ver src/input.h. win32_platform.cpp e' o laco do jogo, que os dois modos
// automaticos nao executam.
TEST(fontes, entrada_so_pelo_input) {
    const auto found = find_in_sources(
        std::regex(R"(\b(IsKey(Down|Up|Pressed|Released)|GetKeyPressed|GetCharPressed|IsMouseButton\w+|GetMouse\w+)\s*\()"),
        {"input.cpp", "win32_platform.cpp"});
    CHECK_EQ(join(found), std::string());
}

// A Jolt fica atras da fachada de src/physics/: trocar de biblioteca, ou de versao dela, mexe so' ali.
TEST(fontes, jolt_so_dentro_de_physics) {
    std::vector<std::string> found;
    for (const auto& entry : fs::recursive_directory_iterator(fs::path(TERRAFORMA_SOURCE_DIR) / "src")) {
        if (!entry.is_regular_file() || entry.path().parent_path().filename() == "physics") continue;
        const std::string text = read_text(entry.path());
        if (text.find("#include <Jolt") != std::string::npos || text.find("physics/jolt.h") != std::string::npos)
            found.push_back(entry.path().filename().string());
    }
    CHECK_EQ(join(found), std::string());
}

// A textura da fumaca e' de quem a pede: quem chama make_puff() tambem a devolve a' placa.
TEST(fontes, quem_pede_a_textura_da_fumaca_a_descarrega) {
    std::vector<std::string> leaking;
    int owners = 0;
    for (const auto& entry : fs::recursive_directory_iterator(fs::path(TERRAFORMA_SOURCE_DIR) / "src")) {
        if (entry.path().extension() != ".cpp") continue;
        const std::string code = strip_comments_and_strings(read_text(entry.path()));
        if (!std::regex_search(code, std::regex(R"(=\s*(terrain::)?make_puff\(\))"))) continue;
        ++owners;
        if (code.find("UnloadTexture(") == std::string::npos) leaking.push_back(entry.path().filename().string());
    }
    CHECK_GE(owners, 2);
    CHECK_EQ(join(leaking), std::string());
}
