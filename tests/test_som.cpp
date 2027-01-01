// O som decidido sem placa: o mesmo caminho do jogo (src/audio/system.h), com a cena montada 'a mao e o sinal lido de
// render(). Nada aqui abre o alto-falante.

#include "test_framework.h"

#include "audio.h"
#include "audio/system.h"
#include "game_state.h"
#include "rumble.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>

using namespace audio;

namespace {

constexpr float kDt = 1.0f/60.0f;
constexpr int kFrame = kRate/60;

Scene walking() {
    Scene s;
    s.atmosphere = 0.5f;
    s.ear.air = 0.5f;
    return s;
}

struct Sound {
    System system;
    std::vector<float> buffer = std::vector<float>((size_t)kFrame*2);

    explicit Sound(float music = 0.0f, float sfx = 1.0f) {
        system.start(true);
        system.volumes(music, sfx);
    }
    void step(const Scene& scene) {
        system.update(kDt, scene);
        system.render(buffer.data(), kFrame);
    }
    // Energia media do trecho, somando os dois lados.
    double listen(const Scene& scene, float seconds) {
        double sum = 0.0;
        const int frames = (int)std::lround(seconds/kDt);
        for (int i = 0; i < frames; ++i) {
            step(scene);
            for (const float v : buffer) sum += (double)v*v;
        }
        return std::sqrt(sum/(frames*(double)buffer.size()));
    }
};

void walk(Sound& sound, Scene scene, float seconds) {
    for (int i = 0; i < (int)(seconds/kDt); ++i) {
        const bool left = i/18 % 2 == 0;
        scene.planted = {left, !left};
        sound.step(scene);
    }
}

// O diretor sozinho, com toda faixa durando `length`.
struct Listener {
    MusicDirector director;
    float clock = 0.0f, length = 30.0f;
    int started = -1;               // a que comecou neste quadro
    MusicOrder order;

    void step(const Moment& now, float dt = 0.1f) {
        clock += dt;
        order = director.update(dt, now);
        started = order.change ? order.track : -1;
        if (started >= 0) director.length(length);
    }
    // Segundos ate' comecar alguma coisa; -1 = nada em `limit`.
    float wait_start(const Moment& now, float limit) {
        const float from = clock;
        while (clock - from < limit) {
            step(now);
            if (started >= 0) return clock - from;
        }
        return -1.0f;
    }
};

Mood mood_of(int track) { return tracks()[(size_t)track].mood; }

Moment fight() {
    Moment m;
    m.threat = 1.5f;
    return m;
}

}  // namespace

// ============= Arquivos =============
TEST(som, todo_arquivo_citado_existe_e_abre) {
    uintmax_t bytes = 0;
    std::set<std::string> cited;
    for (const std::string& file : all_files()) {
        CASE(file);
        std::error_code error;
        const uintmax_t size = std::filesystem::file_size(sound_path(file), error);
        CHECK(!error);
        if (!error) bytes += size;
        CHECK(cited.insert(file).second);
        if (file.rfind("music/", 0) == 0) CHECK(Stream::open(sound_path(file)) != nullptr);
    }
    Bank bank;
    bank.load();
    CHECK_EQ(bank.loaded(), (int)(cited.size() - tracks().size()));
    CHECK_LE(bytes, (uintmax_t)35*1000*1000);
    CHECK_LE(bank.bytes(), (size_t)64 << 20);
}

// ============= Passos e vozes =============
TEST(som, passo_troca_com_o_material) {
    Sound sound;
    std::set<Sfx> used;
    for (const Ground ground : {Ground::Sand, Ground::Rock, Ground::Ice, Ground::Metal, Ground::Water, Ground::Grass}) {
        CASE("chao " << (int)ground);
        Scene scene = walking();
        scene.ground = ground;
        const Sfx mine = step_sound(ground);
        CHECK(used.insert(mine).second);
        CHECK_EQ(sound.system.voices().last_variation(mine), 0);
        walk(sound, scene, 2.0f);
        CHECK(sound.system.voices().last_variation(mine) > 0);
    }
}

TEST(som, passo_nao_repete_a_gravacao) {
    Sound sound;
    int last = 0;
    for (int i = 0; i < 60; ++i) {
        for (int k = 0; k < 20; ++k) sound.step(walking());
        REQUIRE(sound.system.play(Sfx::StepSand));
        const int now = sound.system.voices().last_variation(Sfx::StepSand);
        CHECK(now != last);
        last = now;
    }
}

TEST(som, limite_de_vozes) {
    Sound sound;
    const Scene scene = walking();
    for (int burst = 0; burst < 40; ++burst) {
        for (int s = 0; s < (int)Sfx::Count; ++s) sound.system.play((Sfx)s, 0.5f);
        sound.step(scene);
        CHECK_LE(sound.system.voices().playing(), kOneShots);
        for (int s = 0; s < (int)Sfx::Count; ++s) CHECK_LE(sound.system.voices().playing((Sfx)s), info((Sfx)s).limit);
    }
    // Com tudo ocupado por coisa pequena, o que importa ainda entra.
    Sound crowd;
    for (int burst = 0; burst < 12; ++burst) {
        for (const Sfx small : {Sfx::StepSand, Sfx::StepRock, Sfx::StepIce, Sfx::StepMetal, Sfx::StepWater, Sfx::StepGrass, Sfx::CreatureStep, Sfx::Steam, Sfx::Spark})
            crowd.system.play(small);
        crowd.step(scene);
    }
    CHECK(crowd.system.play(Sfx::GuardianRoar));
    CHECK_EQ(crowd.system.voices().playing(Sfx::GuardianRoar), 1);
}

// ============= De onde vem =============
TEST(som, distancia_e_lado) {
    const Ear ear;
    const Reach reach = info(Sfx::CreatureHowl).reach;
    const auto level_at = [&](float d) {
        const Shape shape = hear(ear, 0.0f, 0.0f, d, reach, true, 1.0f, 1.0f);
        return std::max(shape.left, shape.right);
    };
    CHECK(level_at(5.0f) > 0.9f);
    float before = level_at(5.0f);
    for (const float d : {30.0f, 80.0f, 160.0f, 240.0f}) {
        CASE(d << " m");
        CHECK(level_at(d) < before);
        before = level_at(d);
    }
    CHECK_EQ(before, 0.0f);
    const Shape right = hear(ear, 30.0f, 0.0f, 0.0f, reach, true, 1.0f, 1.0f), left = hear(ear, -30.0f, 0.0f, 0.0f, reach, true, 1.0f, 1.0f);
    CHECK(right.right > 1.3f*right.left);
    CHECK(left.left > 1.3f*left.right);
    CHECK(left.right > 0.0f);                   // nenhum ouvido fica surdo

    Sound sound;
    const Source far_away{500.0f, 0.0f, 0.0f, true};
    sound.step(walking());
    CHECK(!sound.system.play(Sfx::CreatureAlert, 1.0f, 1.0f, &far_away));
}

TEST(som, abafado_atras_da_parede_e_na_agua) {
    const Reach reach = info(Sfx::Explosion).reach;
    Ear open, home, water, thin;
    home.indoors = water.underwater = true;
    thin.air = 0.0f;
    const auto at = [&](const Ear& ear) { return hear(ear, 20.0f, 0.0f, 0.0f, reach, true, 1.0f, 1.0f); };
    CHECK(at(home).cutoff <= kWallCutoff);
    CHECK(at(home).right < 0.5f*at(open).right);
    CHECK(at(water).cutoff <= kWaterCutoff);
    CHECK(at(thin).cutoff < 0.6f*at(open).cutoff);
    CHECK(hear_self(home, 1.0f, 1.0f).cutoff > 10000.0f);       // o passo dentro da base nao atravessa parede nenhuma

    // A tempestade ouvida de dentro: mais baixa do que la' fora, mas ainda la'. Forte so' ate' onde nao troveja, que o
    // trovao cai quando quer.
    Scene storm = walking();
    storm.storm = 0.5f;
    storm.wind = 1.0f;
    Sound sound;
    sound.listen(storm, 5.0f);
    const double outside = sound.listen(storm, 20.0f);
    storm.in_base = storm.ear.indoors = true;
    sound.listen(storm, 5.0f);
    const double inside = sound.listen(storm, 20.0f);
    CHECK_LE(inside/outside, 0.6);
    CHECK(sound.system.voices().playing(Loop::Storm));
}

TEST(som, ambiente_segue_o_lugar) {
    Scene scene = walking();
    const auto level = [&](Loop loop) { return ambience_levels(scene)[(size_t)loop]; };
    CHECK(level(Loop::WindLow) > 0.2f);
    CHECK_EQ(level(Loop::Alive) + level(Loop::Night) + level(Loop::RainHard) + level(Loop::BaseHum), 0.0f);
    scene.night = true;
    CHECK(level(Loop::Night) > 0.3f);
    scene.rain = 1.0f;
    CHECK(level(Loop::RainHard) > 0.9f);
    scene = walking();
    scene.water = {5.0f, 0.0f, 0.0f, true};
    CHECK(level(Loop::Water) > 0.9f);
    CHECK_EQ(level(Loop::River), 0.0f);
    scene.flow = 1.0f;
    CHECK(level(Loop::River) > 0.9f && level(Loop::Water) < 0.2f);
    scene.in_base = true;
    CHECK_EQ(level(Loop::BaseHum), 1.0f);
}

// ============= Musica =============
TEST(som, titulo_sem_musica) {
    Listener music;
    Moment title;
    title.title = true;
    CHECK_EQ(music.wait_start(title, 900.0f), -1.0f);

    Sound sound(1.0f, 1.0f);
    Scene scene;
    scene.title = true;
    const double heard = sound.listen(scene, 6.0f);
    CHECK_EQ(sound.system.music().playing(), -1);
    CHECK(heard > 0.0005);                      // o vento baixo
    for (int i = 0; i < (int)Loop::Count; ++i) CHECK_EQ(sound.system.voices().playing((Loop)i), (Loop)i == Loop::WindLow);
}

TEST(som, cada_momento_tem_a_sua_musica) {
    const auto hears = [](const Moment& now) {
        Listener music;
        return music.wait_start(now, 400.0f) < 0.0f ? Mood::Silent : mood_of(music.director.playing());
    };
    Moment now;
    CHECK_EQ(hears(now), Mood::Explore);
    now.night = true;
    CHECK_EQ(hears(now), Mood::Night);
    now.alive = true;
    CHECK_EQ(hears(now), Mood::Alive);
    now.in_base = true;
    CHECK_EQ(hears(now), Mood::Base);
    now.threat = 1.2f;
    CHECK_EQ(hears(now), Mood::Tension);
    now.boss = true;
    CHECK_EQ(hears(now), Mood::Boss);
    for (const Mood mood : {Mood::Explore, Mood::Night, Mood::Base, Mood::Alive, Mood::Tension, Mood::Boss}) {
        CASE("clima " << (int)mood);
        CHECK_GE(tracks_of(mood).size(), (size_t)2);
    }
}

TEST(som, luta_entra_em_um_segundo_e_sai_em_oito) {
    Listener music;
    music.length = 300.0f;
    REQUIRE(music.wait_start({}, 60.0f) >= 0.0f);
    const float waited_in = music.wait_start(fight(), 5.0f);
    REQUIRE(waited_in >= 0.0f);
    CHECK_LE(waited_in, 1.1f);
    CHECK_EQ(mood_of(music.director.playing()), Mood::Tension);
    CHECK_LE(music.order.fade_in, 1.0f);

    // Um bicho que some e volta nao troca a musica a cada vez.
    Moment little;
    little.threat = 0.4f;
    for (int i = 0; i < 20; ++i) {
        for (int k = 0; k < 40; ++k) { music.step({}); CHECK(!music.order.change); }
        for (int k = 0; k < 40; ++k) { music.step(little); CHECK(!music.order.change); }
    }
    const float from = music.clock;
    do music.step({}); while (!music.order.change && music.clock - from < 60.0f);
    CHECK_GE(music.clock - from, 5.0f);
    CHECK_LE(music.clock - from, 15.0f);
    CHECK_EQ(music.order.track, -1);
    CHECK_NEAR(music.order.fade_out, 8.0f, 0.01f);

    // So' perto, sem ser luta, a tensao nao comeca.
    for (int k = 0; k < 300; ++k) { music.step(little); CHECK(!music.director.fighting()); }
}

TEST(som, silencio_entre_faixas_e_sem_repetir) {
    Listener music;
    REQUIRE(music.wait_start({}, 120.0f) >= 0.0f);
    int last = music.director.playing();
    std::set<int> heard{last}, waits;
    for (int i = 0; i < 40; ++i) {
        const float wait = music.wait_start({}, 400.0f) - music.length;
        CHECK_GE(wait, 59.0f);
        CHECK_LE(wait, 182.0f);
        waits.insert((int)wait);
        CHECK(music.director.playing() != last);
        last = music.director.playing();
        heard.insert(last);
    }
    CHECK_EQ(heard.size(), tracks_of(Mood::Explore).size());
    CHECK_GE(waits.size(), (size_t)15);         // sorteado de verdade

    // Numa luta longa as faixas se emendam, tambem sem repetir.
    Listener battle;
    REQUIRE(battle.wait_start(fight(), 5.0f) >= 0.0f);
    last = battle.director.playing();
    for (int i = 0; i < 20; ++i) {
        const float wait = battle.wait_start(fight(), 60.0f);
        CHECK(wait > 0.0f && wait <= battle.length);
        CHECK(battle.director.playing() != last);
        last = battle.director.playing();
    }
}

TEST(som, base_troca_a_musica_na_porta) {
    Listener music;
    music.length = 200.0f;
    REQUIRE(music.wait_start({}, 60.0f) >= 0.0f);
    Moment home;
    home.in_base = true;
    for (int i = 0; i < 20; ++i) {              // entrou e saiu logo: a faixa nem percebe
        music.step(home);
        CHECK(!music.order.change);
    }
    for (int i = 0; i < 100; ++i) music.step({});
    REQUIRE(music.wait_start(home, 20.0f) >= 0.0f);
    CHECK_EQ(mood_of(music.director.playing()), Mood::Base);
    CHECK_GE(music.order.fade_in, 3.0f);
    CHECK_LE(music.order.fade_in, 6.0f);
}

TEST(som, marcos_da_historia) {
    for (const MusicCue cue : {MusicCue::MissionDone, MusicCue::Beacon, MusicCue::FirstRain, MusicCue::Credits}) {
        CASE("marco " << (int)cue);
        Listener music;
        music.director.cue(cue);
        music.step({});
        REQUIRE(music.started >= 0);
        CHECK_EQ((int)tracks()[(size_t)music.started].cue, (int)cue);
    }
    Listener music;                             // no meio do chefe, o marco espera a vez
    Moment boss;
    boss.boss = true;
    music.step(boss);
    music.director.cue(MusicCue::Beacon);
    for (int i = 0; i < 100; ++i) music.step(boss);
    CHECK_EQ(mood_of(music.director.playing()), Mood::Boss);
    REQUIRE(music.wait_start({}, 30.0f) >= 0.0f);
    CHECK_EQ(mood_of(music.director.playing()), Mood::Milestone);

    Sound sound(1.0f, 1.0f);                    // farol aceso na historia vira o tema, sem a campanha pedir
    Scene scene = walking();
    sound.step(scene);
    sound.step(scene);
    CHECK_EQ(sound.system.music().playing(), -1);
    scene.beacons = 1;
    sound.step(scene);
    REQUIRE(sound.system.music().playing() >= 0);
    CHECK_EQ((int)tracks()[(size_t)sound.system.music().playing()].cue, (int)MusicCue::Beacon);
}

TEST(som, baixa_na_fala_e_na_pausa) {
    Sound sound(1.0f, 1.0f);
    const Scene scene = walking();
    sound.listen(scene, 1.0f);
    const float full = sound.system.bus_gain(Bus::Music), world = sound.system.bus_gain(Bus::Ambience);
    sound.system.speech(4.0f, true);
    CHECK_EQ(sound.system.voices().playing(Sfx::Radio), 1);
    sound.listen(scene, 2.0f);
    CHECK_LE(sound.system.bus_gain(Bus::Music), 0.5f*full);
    CHECK(sound.system.bus_gain(Bus::Music) > 0.1f*full);
    CHECK(sound.system.bus_gain(Bus::Ambience) < world);
    sound.listen(scene, 6.0f);
    CHECK_NEAR(sound.system.bus_gain(Bus::Music), full, 0.01f);
    Scene paused = scene;
    paused.paused = true;
    sound.listen(paused, 2.0f);
    CHECK_LE(sound.system.bus_gain(Bus::Music), 0.6f*full);
    CHECK(!sound.system.play(Sfx::Explosion));
    CHECK(sound.system.play(Sfx::UiFocus));
}

// ============= Ajustes, limpeza e custo =============
TEST(som, configuracoes_respeitadas) {
    Scene busy = walking();
    busy.wind = 1.0f;
    busy.jet = true;
    const auto level = [&](float music, float sfx) {
        Sound sound(music, sfx);
        sound.system.cue(MusicCue::Beacon);
        sound.listen(busy, 1.0f);
        return sound.listen(busy, 2.0f);
    };
    CHECK_LE(level(0.0f, 0.0f), 1e-6);
    const double music = level(1.0f, 0.0f), effects = level(0.0f, 1.0f), half = level(0.0f, 0.5f);
    CHECK(music > 0.005);
    CHECK(effects > 0.005);
    CHECK_NEAR(half/effects, 0.25, 0.06);       // meio controle soa como metade, que sao 12 dB
}

TEST(som, sem_placa_toda_chamada_e_aceita) {
    play_ui_sound(UiSound::Confirm);
    play_music_cue(MusicCue::Credits);
    audio_speech(3.0f, true);
    {
        const SoundFrom outer(1.0f, 2.0f);
        const SoundFrom inner(3.0f, 4.0f);
        play_creature_howl_sound(1.0f);
        play_world_sound(WorldSound::Thunder);
    }
    play_laser_fire_sound();
    rumble(Rumble::Crash, 1.0f);
    rumble_stop();
    update_game_audio(kDt);
    apply_audio_settings(0.6f, true, 0.8f, true);
}

TEST(som, recursos_liberados) {
    REQUIRE(Stream::alive() == 0);
    for (int i = 0; i < 2; ++i) {
        Sound sound(1.0f, 1.0f);
        Scene scene = walking();
        for (const MusicCue cue : {MusicCue::Beacon, MusicCue::FirstRain, MusicCue::Credits}) {
            sound.system.cue(cue);
            sound.listen(scene, 0.5f);
        }
        scene.boss = true;
        sound.listen(scene, 4.0f);
        CHECK_GE(Stream::alive(), 1);
        CHECK_LE(Stream::alive(), kDecks);
    }
    CHECK_EQ(Stream::alive(), 0);
    System loading;                             // abrir nao espera os arquivos, e da' para fechar no meio deles
    const auto from = std::chrono::steady_clock::now();
    loading.start(false);
    const double opening = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
    CHECK_LE(opening, 50.0);
}

TEST(som, sorteio_do_jogo_intacto) {
    const uint32_t before = rng_next_u32();
    Sound sound(1.0f, 1.0f);
    Scene storm = walking();
    storm.storm = storm.wind = storm.rain = 1.0f;
    walk(sound, storm, 20.0f);
    uint32_t next = before;                     // o passo do gerador de game_state.cpp
    next ^= next << 13;
    next ^= next >> 17;
    next ^= next << 5;
    CHECK_EQ(rng_next_u32(), next);
}

TEST(som, nenhum_estalo_ao_trocar_de_cena) {
    Sound sound(1.0f, 1.0f);
    Scene scene = walking();
    scene.wind = 0.6f;
    scene.driving = true;
    scene.on_foot = false;
    scene.rover_speed = 9.0f;
    sound.listen(scene, 3.0f);
    float last[2] = {}, jump = 0.0f, peak = 0.0f;
    for (int i = 0; i < 60*12; ++i) {
        scene.in_base = scene.ear.indoors = i/90 % 2 == 1;
        scene.paused = i/40 % 5 == 4;
        sound.step(scene);
        for (int k = 0; k < kFrame*2; ++k) {
            const float v = sound.buffer[(size_t)k];
            if (i > 0) jump = std::max(jump, std::fabs(v - last[k & 1]));
            peak = std::max(peak, std::fabs(v));
            last[k & 1] = v;
        }
    }
    CHECK_LE(peak, 1.0f);
    CHECK_LE(jump, 0.35f);
}

TEST(som, custo_por_quadro) {
    Sound sound(1.0f, 1.0f);
    Scene scene = walking();
    scene.wind = scene.storm = scene.rain = 1.0f;
    scene.water = scene.lava = scene.volcano = scene.machine = {6.0f, 0.0f, 0.0f, true};
    scene.driving = true;
    scene.rover_speed = 10.0f;
    scene.threat = 2.0f;
    // {quadro do jogo, linha do som}, em ms. Vale o decimo mais rapido: a maquina de testes divide a CPU com outros.
    const auto cost = [&](bool crowded) {
        std::array<std::vector<double>, 2> spent;
        for (int i = 0; i < 600; ++i) {
            if (crowded) for (int s = i % 7; s < (int)Sfx::Count; s += 7) sound.system.play((Sfx)s, 0.6f);
            const auto from = std::chrono::steady_clock::now();
            sound.system.update(kDt, scene);
            const auto middle = std::chrono::steady_clock::now();
            sound.system.render(sound.buffer.data(), kFrame);
            const auto end = std::chrono::steady_clock::now();
            spent[0].push_back(std::chrono::duration<double, std::milli>(middle - from).count());
            spent[1].push_back(std::chrono::duration<double, std::milli>(end - middle).count());
        }
        for (auto& list : spent) std::sort(list.begin(), list.end());
        std::printf("      %s: jogo %.3f ms, linha do som %.3f ms (mediana %.3f)\n", crowded ? "todas as vozes" : "andando", spent[0][60], spent[1][60], spent[1][300]);
        return std::array<double, 2>{spent[0][60], spent[1][60]};
    };
    sound.listen(scene, 2.0f);
    const auto worst = cost(true);
    scene = walking();
    sound.listen(scene, 12.0f);
    const auto common = cost(false);
#ifdef NDEBUG
    CHECK_LE(common[0] + common[1], 0.3);
    CHECK_LE(worst[0], 0.3);
    CHECK_LE(worst[1], 3.0);                    // tudo ao mesmo tempo nao acontece no jogo: so' pega uma piora grosseira
#endif
}

// ============= Mistura de conferencia =============
// Um minuto de cada situacao, exatamente como o jogo toca. Com TERRAFORMA_MISTURA=<pasta>, grava os tres em WAV para
// medir e escutar depois (tools/audio/medir.py); sem ela, so' confere que ha' som e que nada estoura.
namespace {

struct Recorder {
    std::vector<float> samples;

    void save(const std::string& path) const {
        std::ofstream file(path, std::ios::binary);
        const auto put = [&](uint32_t value, int bytes) { file.write((const char*)&value, bytes); };
        const uint32_t size = (uint32_t)samples.size()*2;
        file << "RIFF";
        put(36 + size, 4);
        file << "WAVEfmt ";
        put(16, 4); put(1, 2); put(2, 2); put(kRate, 4); put(kRate*4, 4); put(4, 2); put(16, 2);
        file << "data";
        put(size, 4);
        for (const float v : samples) put((uint32_t)(uint16_t)(int16_t)std::lround(std::clamp(v, -1.0f, 1.0f)*32767.0f), 2);
    }
};

template <class Play>
void record(const char* name, Play play) {
    CASE(name);
    Sound sound(0.6f, 0.8f);                    // os volumes de fabrica
    Recorder tape;
    Scene scene = walking();
    sound.step(scene);
    for (int i = 0; i < 60*60; ++i) {
        play(i, (float)i*kDt, scene, sound.system);
        sound.step(scene);
        tape.samples.insert(tape.samples.end(), sound.buffer.begin(), sound.buffer.end());
    }
    double sum = 0.0;
    float peak = 0.0f;
    for (const float v : tape.samples) {
        sum += (double)v*v;
        peak = std::max(peak, std::fabs(v));
    }
    CHECK(std::sqrt(sum/(double)tape.samples.size()) > 0.01);
    CHECK_LE(peak, 1.0f);
    if (const char* folder = std::getenv("TERRAFORMA_MISTURA")) tape.save(std::string(folder) + "/" + name + ".wav");
}

void feet(int frame, Scene& scene, int pace) {
    const bool left = frame/pace % 2 == 0;
    scene.planted = {left, !left};
}

bool at(int frame, float seconds) { return frame == (int)std::lround(seconds*60.0f); }

}  // namespace

TEST(som, mistura_de_conferencia) {
    record("mistura_andar_ate_a_base", [](int i, float t, Scene& s, System& system) {
        s.wind = 0.15f + 0.1f*std::sin(0.3f*t);
        s.run = t > 16.0f && t < 24.0f ? 1.0f : 0.0f;
        s.ground = t < 12.0f ? Ground::Sand : t < 24.0f ? Ground::Rock : Ground::Metal;
        if (t < 52.0f) feet(i, s, s.run > 0.0f ? 15 : 24);
        s.in_base = s.ear.indoors = t > 27.0f;
        if (t > 20.0f && t < 27.0f) s.machine = {s.ear.x + 30.0f - 4.0f*(t - 20.0f), 0.0f, 4.0f, true};
        if (at(i, 33.0f)) system.speech(6.0f, true);
        if (at(i, 46.0f)) system.play(Sfx::UiConfirm);
        if (at(i, 49.0f)) system.play(Sfx::UiMissionNew);
    });
    record("mistura_luta", [](int i, float t, Scene& s, System& system) {
        s.threat = t > 5.0f && t < 42.0f ? 1.6f : 0.0f;
        s.run = s.threat > 0.0f ? 1.0f : 0.0f;
        s.health = t > 24.0f ? 0.3f : 1.0f;
        feet(i, s, s.run > 0.0f ? 15 : 24);
        const Source beast{12.0f*std::cos(0.4f*t), 0.0f, 12.0f*std::sin(0.4f*t), true};
        if (s.threat <= 0.0f) return;
        if (i % 100 == 0) system.play(Sfx::CreatureAlert, 1.0f, 0.9f, &beast);
        if (i % 100 == 45) system.play(Sfx::CreatureAttack, 1.0f, 0.9f, &beast);
        if (i % 22 == 0) system.play(Sfx::CreatureStep, 1.0f, 1.0f, &beast);
        if (i % 50 < 30 && i % 10 == 0) {
            system.play(t < 25.0f ? Sfx::Laser1 : Sfx::Laser2);
            system.play(i % 20 ? Sfx::CreatureHitSoft : Sfx::CreatureHitHard, 1.0f, 0.9f, &beast);
        }
        if (i % 420 == 200) system.play(Sfx::CreatureDeath, 1.0f, 0.9f, &beast);
        if (i % 500 == 300) system.play(Sfx::Hurt);
        if (at(i, 8.0f)) system.play(Sfx::CreatureHowl, 1.0f, 1.0f, &beast);
    });
    record("mistura_rover_na_tempestade", [](int, float t, Scene& s, System&) {
        s.driving = t > 2.0f && t < 55.0f;
        s.on_foot = !s.driving;
        s.storm_near = std::clamp(t/20.0f, 0.0f, 1.0f);
        s.storm = std::clamp((t - 20.0f)/8.0f, 0.0f, 1.0f);
        s.wind = std::max(0.2f, 0.7f*s.storm_near);
        const float cruise = 9.0f + 3.0f*std::sin(0.5f*t);
        s.rover_speed = std::clamp(std::min((t - 4.0f)*2.5f, (52.0f - t)*9.0f), 0.0f, cruise);
        s.rover_battery = t > 40.0f ? 0.12f : 0.8f;
    });
}
