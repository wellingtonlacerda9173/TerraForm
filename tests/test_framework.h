#pragma once

// ============================================================================
// MICROESTRUTURA DE TESTES (sem dependencia externa)
// ============================================================================
//
//     // tests/test_fisica.cpp
//     TEST(fisica, parado_nao_afunda) {
//         ...
//         CHECK(g_player.on_ground);
//         CHECK_NEAR(g_player.pos_y, 4.0f, 0.01f);
//     }
//
// O primeiro argumento e' o GRUPO e tem que ser o nome do arquivo sem "test_": o ctest roda um grupo
// por arquivo, filtrando por "<grupo>/".
//
// Antes de cada teste o executor devolve o estado de sessao do jogo ao inicial (session_state.h),
// solta a entrada simulada, zera o relogio e descarta o mundo. Um teste nunca depende de outro.
//
// Defeito conhecido do jogo que ainda nao foi corrigido: KNOWN_FAILURE(grupo, nome, "explicacao").
// O corpo descreve o comportamento CERTO; enquanto ele falhar a bateria passa. No dia em que passar,
// o executor reprova e pede para trocar por TEST - e' assim que o conserto vira regressao coberta.

#include <sstream>
#include <string>
#include <type_traits>

struct TestCase {
    const char* group;
    const char* name;
    void (*body)();
    const char* known_failure;   // nullptr = teste comum
};

struct TestRegistration {
    explicit TestRegistration(const TestCase& test);
};

struct TestAborted {};            // REQUIRE falhou: nao ha como continuar este teste
struct TestSkipped {
    std::string reason;
};

void report_check_failure(const char* file, int line, const std::string& message);

template <class T>
std::string describe(const T& value) {
    std::ostringstream text;
    if constexpr (std::is_enum_v<T>) text << (long long)value;
    else if constexpr (std::is_same_v<T, bool>) text << (value ? "true" : "false");
    else text << value;
    return text.str();
}

#define TEST_REGISTER(group, name, known_failure)                                            \
    static void test_##group##_##name();                                                     \
    static const TestRegistration registration_##group##_##name(                             \
        TestCase{#group, #name, test_##group##_##name, known_failure});                      \
    static void test_##group##_##name()

#define TEST(group, name) TEST_REGISTER(group, name, nullptr)
#define KNOWN_FAILURE(group, name, explanation) TEST_REGISTER(group, name, explanation)

// Diz qual volta do laco falhou:
//     for (int bank : {0, 4, 8}) { CASE("margem " << bank); CHECK(...); }
class CaseContext {
public:
    explicit CaseContext(const std::string& text);
    ~CaseContext();
    CaseContext(const CaseContext&) = delete;
    CaseContext& operator=(const CaseContext&) = delete;
};

#define CASE(text)                                                                           \
    std::ostringstream case_text;                                                            \
    case_text << text;                                                                       \
    const CaseContext case_context(case_text.str())

#define CHECK(condition)                                                                     \
    do {                                                                                     \
        if (!(condition)) report_check_failure(__FILE__, __LINE__, #condition);              \
    } while (0)

#define REQUIRE(condition)                                                                   \
    do {                                                                                     \
        if (!(condition)) {                                                                  \
            report_check_failure(__FILE__, __LINE__, #condition);                            \
            throw TestAborted{};                                                             \
        }                                                                                    \
    } while (0)

#define CHECK_COMPARE(actual, op, expected)                                                  \
    do {                                                                                     \
        const auto actual_value = (actual);                                                  \
        const auto expected_value = (expected);                                              \
        if (!(actual_value op expected_value)) {                                             \
            report_check_failure(__FILE__, __LINE__,                                         \
                std::string(#actual " " #op " " #expected " (veio ") +                       \
                describe(actual_value) + ", limite " + describe(expected_value) + ")");      \
        }                                                                                    \
    } while (0)

#define CHECK_EQ(actual, expected) CHECK_COMPARE(actual, ==, expected)
#define CHECK_GE(actual, minimum) CHECK_COMPARE(actual, >=, minimum)
#define CHECK_LE(actual, maximum) CHECK_COMPARE(actual, <=, maximum)

#define CHECK_NEAR(actual, expected, tolerance)                                              \
    do {                                                                                     \
        const double actual_value = (double)(actual);                                        \
        const double expected_value = (double)(expected);                                    \
        const double difference = actual_value - expected_value;                             \
        /* negado de proposito: com NaN toda comparacao e' falsa, e NaN tem que reprovar */  \
        if (!(difference <= (double)(tolerance) && difference >= -(double)(tolerance))) {    \
            report_check_failure(__FILE__, __LINE__,                                         \
                std::string(#actual " perto de " #expected " (veio ") +                      \
                describe(actual_value) + ", esperado " + describe(expected_value) +          \
                " +/- " + describe((double)(tolerance)) + ")");                              \
        }                                                                                    \
    } while (0)

#define SKIP(reason) throw TestSkipped{reason}

// Pasta de dados deste processo de teste (gravavel e descartavel), com barra final.
const std::string& test_data_dir();
