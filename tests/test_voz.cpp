// A narracao: as gravacoes de assets/sounds/voz contra as falas do codigo, e a voz junto da legenda, da pausa, da escolha e
// das cenas. Como em test_som.cpp, o sinal sai de render() e nada abre o alto-falante.

#include "robo_campanha.h"

#include "audio.h"
#include "audio/bank.h"
#include "audio/system.h"
#include "terrain/cpu_clock.h"
#include "ui/hud_interno.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
using audio::Bus;
using audio::Narrator;
using audio::Sfx;

namespace {

constexpr int kFrame = audio::kRate/60;

std::string text_of(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
}

const fs::path& folder() {
    static const fs::path path = fs::path(TERRAFORMA_SOURCE_DIR) / "assets/sounds/voz";
    return path;
}

// O texto entre aspas que comeca em `at`, com os pedacos seguidos emendados, como o compilador faz.
std::string literal(const std::string& code, size_t at) {
    std::string out;
    while (at < code.size() && code[at] == '"') {
        for (++at; at < code.size() && code[at] != '"'; ++at) {
            if (code[at] == '\\') ++at;
            out += code[at];
        }
        at = code.find_first_not_of(" \t\r\n", at + 1);
    }
    return out;
}

// {voz, texto} de toda fala da campanha: a tabela das missoes e as ditas pelo codigo, {Voice::Lia, "..."}. As cenas de
// verificacao (verify_*) repetem falas e ficam de fora, como em tools/audio/voz.py.
using Spoken = std::set<std::pair<std::string, std::string>>;
const Spoken& spoken_lines() {
    static const Spoken all = [] {
        Spoken found;
        for (const Mission& mission : missions())
            for (const Step& step : mission.steps)
                for (const std::vector<Line>* lines : {&step.lines, &step.after})
                    for (const Line& line : *lines) found.insert({recorded_as(line.voice), line.text});
        for (const auto& entry : fs::recursive_directory_iterator(fs::path(TERRAFORMA_SOURCE_DIR) / "src")) {
            const std::string name = entry.path().filename().string();
            if (entry.path().extension() != ".cpp" || name.rfind("verify_", 0) == 0) continue;
            const std::string code = text_of(entry.path());
            for (const Voice voice : {Voice::Lia, Voice::Helena, Voice::Aurora}) {
                const std::string mark = std::string("Voice::") + (voice == Voice::Lia ? "Lia" : voice == Voice::Helena ? "Helena" : "Aurora") + ", \"";
                for (size_t at = code.find(mark); at != std::string::npos; at = code.find(mark, at + 1))
                    found.insert({recorded_as(voice), literal(code, at + mark.size() - 1)});
            }
        }
        return found;
    }();
    return all;
}

bool recorded(const std::string& voice, const std::string& text) { return fs::exists(audio::sound_path(audio::line_file(voice, text))); }

// Uma fala qualquer com gravacao, a mais longa ou a mais curta.
struct Sample { std::string voice, text, file; float seconds = 0.0f; };
Sample sample(bool longest) {
    static const std::vector<Sample> all = [] {
        std::vector<Sample> out;
        for (const auto& [voice, text] : spoken_lines()) {
            audio::Clip clip;
            const std::string file = audio::line_file(voice, text);
            if (audio::decode(audio::read_file(audio::sound_path(file)), clip, audio::kLineRate)) out.push_back({voice, text, file, clip.seconds()});
        }
        std::sort(out.begin(), out.end(), [](const Sample& a, const Sample& b) { return a.seconds < b.seconds; });
        return out;
    }();
    REQUIRE(!all.empty());
    return longest ? all.back() : all.front();
}

// O sistema de som sem placa, so' com os volumes pedidos.
struct Speaker {
    audio::System system;
    audio::Scene scene;
    std::vector<float> buffer = std::vector<float>((size_t)kFrame*2);
    float jump = 0.0f, last = 0.0f;             // o maior degrau entre duas amostras seguidas, que e' o estalo

    explicit Speaker(float music = 0.0f, float sfx = 0.0f, float narration = 1.0f) {
        scene.atmosphere = scene.ear.air = 0.5f;
        system.start(true);
        system.volumes(music, sfx, narration);
        play(1.0f);                             // os canais descem do volume de fabrica ate' o pedido
        jump = 0.0f;
    }
    double frame() {
        system.update(kDt, scene);
        system.render(buffer.data(), kFrame);
        double sum = 0.0;
        for (size_t i = 0; i < buffer.size(); ++i) {
            sum += (double)buffer[i]*buffer[i];
            if (i % 2) continue;
            jump = std::max(jump, std::fabs(buffer[i] - last));
            last = buffer[i];
        }
        return sum;
    }
    double play(float seconds) {
        double sum = 0.0;
        for (int i = 0; i < (int)std::lround(seconds/kDt); ++i) sum += frame();
        return sum;
    }
    // Segundos ate' a voz se calar, com o respiro do fim.
    float finish(float limit = 20.0f) {
        float seconds = 0.0f;
        for (; system.narrator().busy() && seconds < limit; seconds += kDt) frame();
        return seconds;
    }
};

// O som do jogo inteiro, pedido por audio.h como a campanha e a HUD pedem.
struct Game {
    audio::System& system = audio::start_without_card();
    std::vector<float> buffer = std::vector<float>((size_t)kFrame*2);

    Game() { apply_audio_settings(1.0f, true, 1.0f, true, 1.0f, true); }
    ~Game() {
        shutdown_game_audio();
        apply_audio_settings(0.6f, true, 0.8f, true, 0.8f, true);
    }
    Game(const Game&) = delete;
    Game& operator=(const Game&) = delete;

    void frame() {
        update_game_audio(kDt);
        system.render(buffer.data(), kFrame);
    }
};

}  // namespace

// ============================================================================ as gravacoes

TEST(voz, cada_fala_tem_gravacao_e_nenhuma_sobra) {
    std::set<std::string> wanted;
    for (const auto& [voice, text] : spoken_lines()) {
        CASE(voice << ": " << text);
        const std::string file = audio::line_file(voice, text);
        wanted.insert(file.substr(4) + ".ogg");
        audio::Clip clip;
        CHECK(audio::decode(audio::read_file(audio::sound_path(file)), clip, audio::kLineRate));
        CHECK_EQ(clip.channels, 1);
    }
    CHECK_GE((int)wanted.size(), 100);
    for (const auto& entry : fs::directory_iterator(folder())) {
        if (entry.path().extension() != ".ogg") continue;
        CASE(entry.path().filename().string());
        CHECK(wanted.count(entry.path().filename().string()) == 1);
    }
}

TEST(voz, a_lista_diz_a_duracao_de_cada_gravacao) {
    const std::string list = text_of(folder() / "falas.json");
    const auto field = [&](const char* name, size_t from) {
        const std::string key = std::string("\"") + name + "\": ";
        const size_t at = list.find(key, from);
        return at == std::string::npos ? at : at + key.size();
    };
    Spoken listed;
    for (size_t at = field("voz", 0); at != std::string::npos; at = field("voz", at)) {
        const std::string voice = literal(list, at), text = literal(list, field("texto", at)), file = literal(list, field("arquivo", at));
        CASE(voice << ": " << text);
        CHECK_EQ("voz/" + file, audio::line_file(voice, text) + ".ogg");
        audio::Clip clip;
        REQUIRE(audio::decode(audio::read_file((folder() / file).string()), clip, audio::kLineRate));
        CHECK_NEAR(clip.seconds(), std::strtof(list.c_str() + field("segundos", at), nullptr), 0.02f);
        CHECK(clip.seconds() > 1.0f && clip.seconds() < 10.0f);
        listed.insert({voice, text});
    }
    CHECK(listed == spoken_lines());
}

TEST(voz, texto_mudado_pede_outra_gravacao) {
    CHECK_EQ(audio::line_file("lia", ""), "voz/lia_cbf29ce484222325");          // valores publicados do FNV-1a de 64 bits
    CHECK_EQ(audio::line_file("lia", "a"), "voz/lia_af63dc4c8601ec8c");
    CHECK_EQ(audio::line_file("lia", "foobar"), "voz/lia_85944171f73967e8");
    for (const auto& [voice, text] : spoken_lines()) {
        CASE(voice << ": " << text);
        CHECK(recorded(voice, text));
        CHECK(!recorded(voice, text + " "));
        CHECK(!recorded(voice, text.substr(0, text.size() - 1)));
    }
}

// ============================================================================ a voz

TEST(voz, toca_inteira_no_tom_certo_e_se_cala) {
    const Sample line = sample(true);
    Speaker sound(0.0f, 0.0f, 0.5f);            // baixo: longe do limitador, a energia da saida e' a da gravacao
    sound.system.narrator().say(line.file);
    CHECK(sound.system.narrator().busy());
    CHECK_LE(sound.play(Narrator::kLead - 2.0f*kDt), 1e-9);                     // o toque do comunicador vem antes
    const double spoken = sound.play(line.seconds + 0.1f);
    CHECK(spoken > 0.1);
    CHECK(sound.system.narrator().busy());                                      // o respiro
    CHECK_NEAR(sound.finish(), Narrator::kBreath - 0.1f + 2.0f*kDt, 0.05f);
    CHECK_LE(sound.play(0.5f), 1e-9);

    // 24 kHz na saida de 44,1: a energia por segundo e' a do arquivo, e a duracao tambem.
    audio::Clip clip;
    REQUIRE(audio::decode(audio::read_file(audio::sound_path(line.file)), clip, audio::kLineRate));
    double file = 0.0;
    for (const int16_t v : clip.samples) file += (double)v*v/(32768.0*32768.0);
    const double gain = sound.system.bus_gain(Bus::Narration);
    CHECK_NEAR(spoken/(2.0*gain*gain*file*audio::kRate/audio::kLineRate), 1.0, 0.1);
}

TEST(voz, a_seguinte_corta_a_anterior_sem_estalo) {
    const Sample first = sample(true), second = sample(false);
    float steepest = 0.0f;                      // o que ja' ha' nas proprias gravacoes, tocadas inteiras
    for (const Sample& line : {first, second}) {
        Speaker whole;
        whole.system.narrator().say(line.file);
        whole.finish();
        steepest = std::max(steepest, whole.jump);
    }
    Speaker sound;
    sound.system.narrator().say(first.file);
    sound.system.narrator().prepare(second.file);
    CHECK(sound.play(1.5f) > 0.1);
    sound.system.narrator().say(second.file);
    sound.play(0.1f);
    CHECK_LE(sound.play(Narrator::kLead - 0.1f - 2.0f*kDt), 1e-9);              // a primeira ja' sumiu, a segunda ainda nao entrou
    CHECK(sound.play(1.0f) > 0.1);
    CHECK_NEAR(1.0f + sound.finish(), second.seconds + Narrator::kBreath, 0.1f);
    CHECK_LE(sound.jump, 1.05f*steepest);
}

TEST(voz, pausa_mapa_escolha_e_morte_seguram_a_voz) {
    const Sample line = sample(true);
    Speaker whole;
    whole.system.narrator().say(line.file);
    const double all = whole.play(line.seconds + 1.0f);
    for (bool audio::Scene::* stop : {&audio::Scene::paused, &audio::Scene::panel, &audio::Scene::choosing, &audio::Scene::dead}) {
        CASE((stop == &audio::Scene::paused ? "pausa" : stop == &audio::Scene::panel ? "mapa" : stop == &audio::Scene::choosing ? "escolha" : "morte"));
        Speaker sound;
        sound.system.narrator().say(line.file);
        double heard = sound.play(1.5f);
        const float left = sound.system.narrator().left();
        sound.scene.*stop = true;
        heard += sound.play(0.1f);
        CHECK_LE(sound.play(10.0f), 1e-9);
        CHECK(sound.system.narrator().busy());
        CHECK_EQ(sound.system.narrator().left(), left);
        sound.scene.*stop = false;
        const double rest = sound.play(left + 2.0f*kDt);
        CHECK(rest > 0.1);
        CHECK_NEAR((heard + rest)/all, 1.0, 0.05);                              // continuou de onde parou: nada a mais, nada a menos
        CHECK(!sound.system.narrator().busy());
    }
    // Pedida com o jogo ja' parado, so' comeca quando ele volta; cortada na espera, nao volta.
    Speaker sound;
    sound.scene.choosing = true;
    sound.system.narrator().say(line.file);
    CHECK_LE(sound.play(2.0f), 1e-9);
    sound.scene.choosing = false;
    CHECK(sound.play(1.0f) > 0.1);
    sound.scene.choosing = true;
    sound.play(0.2f);
    sound.system.stop_speech();
    sound.scene.choosing = false;
    CHECK_LE(sound.play(2.0f), 1e-6);
    CHECK(!sound.system.narrator().busy());
}

TEST(voz, a_musica_abaixa_pelo_tempo_da_gravacao) {
    const Sample line = sample(false);
    Speaker sound(1.0f, 1.0f, 1.0f);
    sound.play(1.0f);
    const float full = sound.system.bus_gain(Bus::Music);
    sound.system.speech(15.0f, true);           // o tempo de ler, bem maior
    sound.system.narrator().say(line.file);
    sound.play(1.5f);
    CHECK_LE(sound.system.bus_gain(Bus::Music), 0.5f*full);
    sound.finish();
    sound.play(3.0f);
    CHECK_NEAR(sound.system.bus_gain(Bus::Music), full, 0.01f);
}

TEST(voz, sem_gravacao_ou_desligada_fica_so_a_legenda) {
    const Sample line = sample(true);
    Speaker sound;
    sound.system.narrator().say(audio::line_file("lia", "Uma fala que ninguém gravou."));
    CHECK_LE(sound.play(1.0f), 1e-9);
    CHECK(!sound.system.narrator().busy());

    sound.system.narrator().say(line.file);
    CHECK(sound.play(1.0f) > 0.1);
    sound.system.volumes(0.0f, 0.0f, 0.0f);     // desligada no meio da fala
    CHECK(!sound.system.narrator().busy());
    sound.play(0.2f);
    sound.system.narrator().say(line.file);
    sound.system.narrator().prepare(line.file);
    CHECK(!sound.system.narrator().busy());
    sound.system.volumes(0.0f, 0.0f, 1.0f);
    CHECK_LE(sound.play(1.0f), 1e-9);           // religar nao traz de volta a que passou
    sound.system.narrator().say(line.file);
    CHECK(sound.play(1.0f) > 0.1);

    // Sem placa (--verify, testes) a campanha pede do mesmo jeito.
    play_voice_line(line.voice, line.text);
    prepare_voice_line(line.voice, line.text);
    CHECK(!voice_line_playing());
    stop_voice_line();
}

TEST(voz, voltar_ao_titulo_cala) {
    Speaker sound;
    sound.system.narrator().say(sample(true).file);
    CHECK(sound.play(1.0f) > 0.1);
    sound.scene.title = true;
    sound.play(0.2f);
    CHECK(!sound.system.narrator().busy());
    sound.scene.title = false;
    CHECK_LE(sound.play(1.0f), 1e-9);
}

// Como no jogo, que nao espera a carga: abrir o arquivo fica fora da thread do quadro, mesmo trocando de fala no meio.
TEST(voz, carrega_fora_do_quadro) {
    Speaker sound;
    sound.system.narrator().start(false);
    const std::string files[] = {sample(true).file, sample(false).file};
    double worst = 0.0;
    int started = 0;
    for (int i = 0; i < 400; ++i) {
        const double from = terrain::thread_cpu_ms();
        if (i % 40 < 3) sound.system.narrator().say(files[i % 2]);              // corta a que mal comecou a carregar
        if (i % 40 == 3) sound.system.narrator().prepare(files[1]);
        const bool was = sound.system.narrator().left() > 0.0f;
        sound.system.update(kDt, sound.scene);
        worst = std::max(worst, terrain::thread_cpu_ms() - from);
        started += !was && sound.system.narrator().left() > 0.0f;
        sound.system.render(sound.buffer.data(), kFrame);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    std::printf("      %d falas; o pior quadro gastou %.2f ms\n", started, worst);
    CHECK_GE(started, 5);
    CHECK_LE(worst, 4.0);
}

// Com os volumes de fabrica, no meio da luta: na faixa da fala, a voz fica acima de tudo o que soa junto, com o jogador
// clicando ou com a pistola sempre de carga cheia.
TEST(voz, clara_por_cima_da_luta) {
    const Sample line = sample(true);
    const auto speech_band = [&](float music, float sfx, float narration, bool charging) {
        Speaker sound(music, sfx, narration);
        sound.scene.threat = 1.6f;
        sound.scene.run = 1.0f;
        double sum = 0.0;
        float low = 0.0f, high = 0.0f;          // passa-faixa simples, 300 a 4000 Hz
        constexpr float kLow = 6.2831853f*300.0f/(float)audio::kRate, kHigh = 6.2831853f*4000.0f/(float)audio::kRate;
        const int from = 6*60, to = from + (int)(60.0f*(Narrator::kLead + line.seconds));
        for (int i = 0; i < to; ++i) {
            const audio::Source beast{7.0f, 0.0f, 4.0f, true};
            sound.scene.planted = {i/15 % 2 == 0, i/15 % 2 != 0};
            if (i % 100 == 0) sound.system.play(Sfx::CreatureAlert, 1.0f, 0.9f, &beast);
            if (i % 100 == 45) sound.system.play(Sfx::CreatureAttack, 1.0f, 0.9f, &beast);
            if (charging) sound.system.charge(1.0f);
            if (charging ? i % 80 == 0 : i % 50 < 30 && i % 10 == 0) {
                sound.system.play(charging ? Sfx::LaserCharged : Sfx::Laser1);
                sound.system.play(i % 20 ? Sfx::CreatureHitSoft : Sfx::CreatureHitHard, 1.0f, 0.9f, &beast);
            }
            if (i == from) {
                sound.system.speech(line.seconds, true);
                sound.system.narrator().say(line.file);
            }
            sound.frame();
            if (i < from + 15) continue;
            for (size_t s = 0; s < sound.buffer.size(); s += 2) {
                const float in = 0.5f*(sound.buffer[s] + sound.buffer[s + 1]);
                high += kHigh/(1.0f + kHigh)*(in - high);
                low += kLow/(1.0f + kLow)*(high - low);
                sum += (double)(high - low)*(high - low);
            }
        }
        return 10.0*std::log10(sum/((double)(to - from - 15)*kFrame));
    };
    const GameSettings factory{};
    const double voice = speech_band(0.0f, 0.0f, factory.narration_volume, false);
    for (const bool charging : {false, true}) {
        CASE((charging ? "carregando" : "clicando"));
        const double rest = speech_band(factory.music_volume, factory.sfx_volume, 0.001f, charging);    // a voz toca sem se ouvir: o resto abaixa por ela
        std::printf("      na faixa da fala, %s: voz %.1f dB, musica e luta %.1f dB\n", charging ? "carregando" : "clicando", voice, rest);
        CHECK_GE(voice, rest + 5.0);
    }
}

// ============================================================================ a legenda

TEST(voz, a_legenda_fica_o_maior_entre_ler_e_ouvir) {
    ui::FilaRadio radio;
    const ui::Radio first{"LIA", WHITE, "Primeira.", "lia"}, second{"LIA", WHITE, "Segunda.", "lia"};
    radio.espera = {first, second};
    const float reading = ui::tempo_de_leitura(first.fala);
    CHECK_NEAR(reading, 1.5f + 0.06f*9.0f, 0.001f);
    CHECK_NEAR(ui::tempo_de_leitura("Ação"), 1.5f + 0.06f*4.0f, 0.001f);        // letras, e nao bytes

    const auto seconds_on_air = [&](const auto& voice_at) {
        float t = 0.0f;
        for (bool next = false; !next && t < 30.0f; t += kDt) next = radio.passo(kDt, false, voice_at(t));
        return t - kDt;
    };
    CHECK(radio.passo(kDt, false, false));
    CHECK_EQ(radio.atual.fala, first.fala);
    CHECK_NEAR(seconds_on_air([](float) { return false; }), reading, 0.05f);    // sem gravacao, o tempo de ler
    CHECK_EQ(radio.atual.fala, second.fala);
    radio.espera.push_back(first);
    CHECK_NEAR(seconds_on_air([](float t) { return t < 5.0f; }), 5.0f, 0.05f);  // gravacao mais longa: espera por ela
    radio.espera.push_back(second);
    CHECK_NEAR(seconds_on_air([](float t) { return t < 1.0f; }), reading, 0.05f);

    // A escolha e o jogo parado congelam a fala onde ela esta'.
    for (int i = 0; i < 30; ++i) radio.passo(kDt, false, true);
    const float at = radio.tempo;
    for (int i = 0; i < 600; ++i) {
        CHECK(!radio.passo(kDt, true, true));
        CHECK(!radio.passo(0.0f, false, true));
    }
    CHECK_EQ(radio.tempo, at);
    CHECK(radio.no_ar);
    while (radio.no_ar) radio.passo(kDt, false, false);
    CHECK_EQ(radio.atual.fala, second.fala);                                    // ainda aqui, para sumir com o texto

    radio.espera.push_back(first);
    for (int i = 0; i < 60; ++i) CHECK(!radio.passo(kDt, false, true));         // uma cena falando: espera a vez
    CHECK(radio.passo(kDt, false, false));
}

// ============================================================================ as cenas

TEST(voz, a_cena_espera_a_gravacao_e_pular_corta) {
    Game game;
    begin(42);
    REQUIRE(in_scene());
    REQUIRE(current_step()->lines.size() > 1);
    Robot robot;
    const auto frame = [&](float seconds) {
        for (int i = 0; i < (int)std::lround(seconds/kDt); ++i) {
            robot.frame();
            game.frame();
        }
    };
    frame(1.0f);
    CHECK(voice_line_playing());
    CHECK(game.system.narrator().left() > 0.5f);

    // Uma escolha na tela segura a voz; a cena fica na mesma fala por mais que passe o tempo de ler.
    const float left = game.system.narrator().left();
    const ui::Escolha choice{};
    for (int i = 0; i < 20*60; ++i) {
        robot.frame();
        ui::campanha_escolha(&choice);
        game.frame();
    }
    ui::campanha_escolha(nullptr);
    CHECK(voice_line_playing());
    CHECK_NEAR(game.system.narrator().left(), left, 0.05f);
    CHECK_EQ(g_run.line, 0);
    frame(left + 0.1f);
    CHECK_EQ(g_run.line, 1);
    CHECK(voice_line_playing());

    // Ate' o fim, sem uma fala por cima da outra: a cena so' termina com a voz calada.
    while (in_scene() && robot.played < 90.0f) frame(kDt);
    CHECK(!in_scene());
    CHECK(!voice_line_playing());

    begin(42);
    REQUIRE(in_scene());
    frame(1.0f);
    CHECK(voice_line_playing());
    simulate_key(KEY_SPACE, true);
    for (int i = 0; i < 5*60 && in_scene(); ++i) frame(kDt);
    simulate_key(KEY_SPACE, false);
    CHECK(!in_scene());
    CHECK(!voice_line_playing());
}

// Chamar as capsulas e correr para fora deixa o radio falando quando a cena comeca. Sem janela a HUD nao anda: o teste faz a
// parte dela.
TEST(voz, o_radio_termina_antes_de_a_cena_falar) {
    begin(42);
    REQUIRE(in_scene());
    Robot robot;
    ui::FilaRadio& radio = ui::g_hud.radio;
    radio.espera = {{"LIA", WHITE, "No ar.", "lia"}, {"LIA", WHITE, "Na fila.", "lia"}};
    CHECK(radio.passo(kDt, false, false));
    for (int i = 0; i < 10*60; ++i) robot.frame();
    CHECK_EQ(g_run.line, 0);
    CHECK_EQ(g_run.line_time, 0.0f);
    REQUIRE(ui::g_hud.cinema.has_value());
    CHECK_EQ(ui::g_hud.cinema->fala, "No ar.");
    while (radio.no_ar) radio.passo(kDt, false, false);
    robot.frame();
    CHECK_EQ(ui::g_hud.cinema->fala, std::string(current_step()->lines.front().text));
    CHECK(g_run.line_time > 0.0f);

    // Pular vale para tudo o que ainda ia ser dito.
    radio.espera = {{"LIA", WHITE, "Na fila.", "lia"}};
    simulate_key(KEY_SPACE, true);
    for (int i = 0; i < 5*60 && in_scene(); ++i) robot.frame();
    simulate_key(KEY_SPACE, false);
    CHECK(!in_scene());
    CHECK(!radio.no_ar);
    for (const ui::Radio& line : radio.espera) CHECK(line.fala != "Na fila.");
}

TEST(voz, entrar_noutro_mundo_cala) {
    Game game;
    begin(42);
    Robot robot;
    for (int i = 0; i < 60; ++i) {
        robot.frame();
        game.frame();
    }
    CHECK(voice_line_playing());
    ui::hud_reiniciar();
    CHECK(!voice_line_playing());
}
