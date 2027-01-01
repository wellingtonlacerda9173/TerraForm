// Executor dos testes. Ver test_framework.h para escrever um.
//
//   terraforma_tests                roda tudo
//   terraforma_tests fisica/ save   so' os testes cujo nome contem algum destes trechos
//   terraforma_tests --list         lista os nomes
//
// Codigo de saida: 0 = tudo certo, 1 = algum teste reprovou, 2 = uso errado.

#include "test_framework.h"

#include "game_clock.h"
#include "input.h"
#include "physics/simulation.h"
#include "save_load.h"
#include "session_state.h"
#include "user_paths.h"
#include "win32_platform.h"
#include "world.h"
#include "world_slots.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <vector>

static std::vector<TestCase>& test_cases() {
    static std::vector<TestCase> cases;
    return cases;
}

static int g_check_failures = 0;
static bool g_quiet_failures = false;
static std::vector<std::string> g_case_contexts;

CaseContext::CaseContext(const std::string& text) { g_case_contexts.push_back(text); }
CaseContext::~CaseContext() { g_case_contexts.pop_back(); }

TestRegistration::TestRegistration(const TestCase& test) { test_cases().push_back(test); }

void report_check_failure(const char* file, int line, const std::string& message) {
    ++g_check_failures;
    if (g_quiet_failures) return;
    std::string context;
    for (const std::string& text : g_case_contexts) context += "[" + text + "] ";
    std::printf("    %s(%d): %s%s\n", file, line, context.c_str(), message.c_str());
}

const std::string& test_data_dir() { return user_data_dir(); }

static std::string full_name(const TestCase& test) {
    return std::string(test.group) + "/" + test.name;
}

static bool matches(const TestCase& test, const std::vector<std::string>& filters) {
    if (filters.empty()) return true;
    const std::string name = full_name(test);
    return std::any_of(filters.begin(), filters.end(),
                       [&](const std::string& filter) { return name.find(filter) != std::string::npos; });
}

// Pasta por filtro: com "ctest -j" os grupos rodam ao mesmo tempo, e dois processos gravando o mesmo
// save se atrapalhariam.
static std::string data_dir_for(const std::vector<std::string>& filters) {
    std::string label = filters.empty() ? "todos" : filters.front();
    for (char& c : label) {
        if (!std::isalnum((unsigned char)c)) c = '_';
    }
    return exe_dir() + "dados_teste\\" + label;
}

// Mundo gravado por um teste (e a copia .bak dele) nao pode aparecer no seguinte. So' roda depois de
// set_user_data_dir: os caminhos sao os da pasta de dados do teste.
static void remove_saved_worlds() {
    std::error_code ignored;
    for (int slot = 1; slot <= kMaxWorldSlots; ++slot)
        for (const char* extension : {".tf3d", ".bak", ".tmp"})
            std::filesystem::remove(std::filesystem::path(world_slot_path(slot)).replace_extension(extension), ignored);
}

static void reset_game() {
    wait_for_background_save();
    remove_saved_worlds();
    delete g_world;
    g_world = nullptr;
    // A fisica guarda donos de recurso e fica fora do SESSION_STATE: sem isto o jogador continua fora
    // dos corpos depois de um teste que entra no rover.
    physics::forget_world();
    session_state_restore();
    input_simulation_start();
    game_clock_use_fixed_step(1.0f / 60.0f);
}

int main(int argc, char** argv) {
    std::vector<std::string> filters(argv + 1, argv + argc);

    std::vector<TestCase> selected;
    for (const TestCase& test : test_cases()) {
        if (filters == std::vector<std::string>{"--list"} || matches(test, filters)) selected.push_back(test);
    }
    std::stable_sort(selected.begin(), selected.end(), [](const TestCase& a, const TestCase& b) {
        return std::string(a.group) < b.group;
    });
    if (filters == std::vector<std::string>{"--list"}) {
        for (const TestCase& test : selected) std::printf("%s\n", full_name(test).c_str());
        return 0;
    }
    if (selected.empty()) {
        std::fprintf(stderr, "nenhum teste corresponde ao filtro\n");
        return 2;
    }

    silence_crash_dialogs();

    // Antes de tudo: nenhum teste pode chegar perto dos dados reais do jogador.
    const std::string data_dir = data_dir_for(filters);
    // A pasta comeca vazia: um config semeado por uma versao anterior vence o padrao compilado, e a
    // mesma bateria passaria numa pasta de build e falharia na outra.
    std::error_code ignored;
    std::filesystem::remove_all(data_dir, ignored);
    if (!set_user_data_dir(data_dir)) {
        std::fprintf(stderr, "nao foi possivel criar a pasta de dados dos testes\n");
        return 2;
    }
    load_game_configs();
    session_state_capture();

    int passed = 0, skipped = 0, known = 0;
    std::vector<std::string> failed;
    for (const TestCase& test : selected) {
        const std::string name = full_name(test);
        std::printf("[ RODA ] %s\n", name.c_str());
        std::fflush(stdout);   // se o processo cair no meio, o ultimo nome impresso e' o culpado

        reset_game();
        g_check_failures = 0;
        g_quiet_failures = test.known_failure != nullptr;
        std::string skip_reason;
        const auto start = std::chrono::steady_clock::now();
        try {
            test.body();
        } catch (const TestAborted&) {
        } catch (const TestSkipped& skip) {
            skip_reason = skip.reason;
        } catch (const std::exception& error) {
            report_check_failure(name.c_str(), 0, std::string("excecao: ") + error.what());
        }
        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();

        if (!skip_reason.empty()) {
            ++skipped;
            std::printf("[ PULOU ] %s - %s\n", name.c_str(), skip_reason.c_str());
        } else if (test.known_failure && g_check_failures > 0) {
            ++known;
            std::printf("[ DEFEITO CONHECIDO ] %s - %s\n", name.c_str(), test.known_failure);
        } else if (test.known_failure) {
            failed.push_back(name);
            std::printf("[ FALHA ] %s - o defeito descrito aqui foi corrigido: troque KNOWN_FAILURE por TEST\n",
                        name.c_str());
        } else if (g_check_failures > 0) {
            failed.push_back(name);
            std::printf("[ FALHA ] %s\n", name.c_str());
        } else {
            ++passed;
            std::printf("[ OK ] %s (%.2f s)\n", name.c_str(), seconds);
        }
    }
    reset_game();

    std::printf("\n%d ok, %d com defeito conhecido, %d pulado(s), %d com falha\n",
                passed, known, skipped, (int)failed.size());
    for (const std::string& name : failed) std::printf("  FALHA %s\n", name.c_str());
    return failed.empty() ? 0 : 1;
}
