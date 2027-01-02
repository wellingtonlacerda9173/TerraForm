// O som decidido sem placa: o mesmo caminho do jogo (src/audio/system.h), com a cena montada 'a mao e o sinal lido de
// render(). Nada aqui abre o alto-falante.

#include "test_framework.h"

#include "audio.h"
#include "audio/system.h"
#include "camera.h"
#include "campaign/campaign.h"
#include "creatures.h"
#include "game_state.h"
#include "input.h"
#include "interiors.h"
#include "inventory_crafting.h"
#include "modules_building.h"
#include "player_physics.h"
#include "raymath.h"
#include "rumble.h"
#include "terrain/cpu_clock.h"
#include "terrain_surface.h"
#include "weather.h"
#include "win32_platform.h"
#include "world.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <thread>

extern int g_base_x, g_base_y;
extern float g_day_time;

using namespace audio;

namespace {

constexpr float kDt = 1.0f/60.0f;
constexpr int kFrame = kRate/60;

// O que passou pelos ouvidos: energia, pico e o maior degrau entre duas amostras seguidas, que e' o estalo.
struct Heard {
    double sum[2] = {};
    size_t frames = 0;
    float peak = 0.0f, jump = 0.0f, last[2] = {};

    void add(const std::vector<float>& stereo) {
        for (size_t i = 0; i < stereo.size(); ++i) {
            const float v = stereo[i];
            sum[i & 1] += (double)v*v;
            peak = std::max(peak, std::fabs(v));
            if (frames + i/2 > 0) jump = std::max(jump, std::fabs(v - last[i & 1]));
            last[i & 1] = v;
        }
        frames += stereo.size()/2;
    }
    double level(int side) const { return std::sqrt(sum[side]/(double)frames); }
    double level() const { return std::sqrt((sum[0] + sum[1])/(2.0*(double)frames)); }
};

Scene walking() {
    Scene s;
    s.atmosphere = 0.5f;
    s.ear.air = 0.5f;
    return s;
}

struct Speaker {
    System system;
    std::vector<float> buffer = std::vector<float>((size_t)kFrame*2);

    explicit Speaker(float music = 0.0f, float sfx = 1.0f) {
        system.start(true);
        system.volumes(music, sfx, 0.0f);       // a narracao tem testes proprios, em test_voz.cpp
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
    // O mesmo com o jogo parado: a placa puxa som, e ninguem chama update().
    Heard alone(float seconds) {
        Heard heard;
        for (int i = 0; i < (int)std::lround(seconds/kDt); ++i) {
            system.render(buffer.data(), kFrame);
            heard.add(buffer);
        }
        return heard;
    }
};

// So' o mixer, com ondas inventadas.
struct Bench {
    Mixer mixer;
    std::vector<float> buffer = std::vector<float>((size_t)kFrame*2);

    Heard run(float seconds) {
        Heard heard;
        for (int i = 0; i < (int)std::lround(seconds/kDt); ++i) {
            mixer.send(kDt);
            mixer.render(buffer.data(), kFrame);
            heard.add(buffer);
        }
        return heard;
    }
};

Clip tone(float hz, float seconds) {
    Clip clip;
    clip.frames = (int)(seconds*(float)kRate);
    for (int i = 0; i < clip.frames; ++i) clip.samples.push_back((int16_t)(16000.0f*std::sin(6.2831853f*hz*(float)i/(float)kRate)));
    return clip;
}

// O som do jogo inteiro, pedido por audio.h como o resto do jogo pede, sem placa.
struct Game {
    System& system = start_without_card();
    std::vector<float> buffer = std::vector<float>((size_t)kFrame*2);

    Game() { apply_audio_settings(1.0f, true, 1.0f, true, 1.0f, true); }
    ~Game() {
        shutdown_game_audio();
        apply_audio_settings(0.6f, true, 0.8f, true, 0.8f, true);
    }
    Game(const Game&) = delete;
    Game& operator=(const Game&) = delete;

    Heard play(float seconds) {
        Heard heard;
        for (int i = 0; i < (int)std::lround(seconds/kDt); ++i) {
            update_game_audio(kDt);
            system.render(buffer.data(), kFrame);
            heard.add(buffer);
        }
        return heard;
    }
    // Que marco esta' tocando.
    MusicCue milestone() const {
        const int track = system.music().playing();
        return track < 0 ? MusicCue::None : tracks()[(size_t)track].cue;
    }
};

// Planicie de verdade, com o jogador em pe' no meio, de dia e longe da base.
constexpr int kField = 320, kMiddle = 90;
void field() {
    delete g_world;
    g_world = new World(kField, kField, 1, false);
    for (int z = 0; z < kField; ++z)
        for (int x = 0; x < kField; ++x) {
            g_world->set_ground(x, z, Block::Dirt);
            g_world->set_height(x, z, 400);
        }
    g_base_x = g_base_y = -4000;
    g_day_time = 0.5f*kDayLength;
    g_state = GameState::Playing;
    teleport_player_to(kMiddle, kMiddle);
}

void walk(Speaker& sound, Scene scene, float seconds) {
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
    const std::pair<Ground, Sfx> expected[] = {{Ground::Sand, Sfx::StepSand}, {Ground::Rock, Sfx::StepRock}, {Ground::Ice, Sfx::StepIce},
                                               {Ground::Metal, Sfx::StepMetal}, {Ground::Water, Sfx::StepWater}, {Ground::Grass, Sfx::StepGrass}};
    for (const auto& [ground, mine] : expected) {
        CASE("chao " << (int)ground);
        CHECK_EQ(step_sound(ground), mine);
        Speaker sound;
        Scene scene = walking();
        scene.ground = ground;
        walk(sound, scene, 2.0f);
        for (const auto& [other, step] : expected) CHECK_EQ(sound.system.voices().last_variation(step) > 0, step == mine);
    }
    CHECK_EQ(std::string(info(Sfx::StepSand).file), "step_sand");
    CHECK_EQ(std::string(info(Sfx::StepMetal).file), "step_metal");
}

// ============= Cada bicho e cada pistola =============
TEST(som, voz_de_cada_criatura) {
    // Rastejador, Espreitador, Bruto, Alfa, Guardiao: o tom da gravacao para o tom da ficha (creatures/data.cpp).
    constexpr float kThroat[] = {1.197f, 0.970f, 0.751f, 0.644f, 0.486f};
    for (int i = 0; i < 5; ++i) {
        CASE(enemy_archetype((EnemyType)i).name);
        CHECK_NEAR(throat(enemy_archetype((EnemyType)i).sound_pitch), kThroat[i], 0.002f);
    }
    CHECK(throat(0.0f) > 0.1f);

    const Pick alpha = howl_of(1.0f), guardian = howl_of(0.45f);        // como combat.cpp e boss.cpp pedem
    CHECK_EQ(alpha.sound, Sfx::CreatureHowl);
    CHECK_NEAR(alpha.pitch, 1.0f, 0.001f);
    CHECK_EQ(guardian.sound, Sfx::GuardianRoar);
    CHECK_NEAR(guardian.pitch, 1.0f, 0.001f);
    CHECK_EQ(howl_of(0.6f).sound, Sfx::CreatureHowl);

    const Pick slam = stomp_of(0.55f), walk_by = stomp_of(1.8f);
    CHECK_EQ(slam.sound, Sfx::GuardianStep);
    CHECK_NEAR(slam.pitch, 0.865f, 0.001f);
    CHECK_EQ(walk_by.sound, Sfx::CreatureStep);
    CHECK_NEAR(walk_by.pitch, 1.0f, 0.001f);
    CHECK_EQ(stomp_of(1.49f).sound, Sfx::GuardianStep);
    CHECK_EQ(stomp_of(1.5f).sound, Sfx::CreatureStep);
}

TEST(som, tiro_de_cada_pistola) {
    const std::pair<int, Sfx> expected[] = {{0, Sfx::Laser1}, {1, Sfx::Laser1}, {2, Sfx::Laser2}, {3, Sfx::Laser3}, {9, Sfx::Laser3}};
    for (const auto& [level, sound] : expected) {
        CASE("nivel " << level);
        CHECK_EQ(laser_of(level).sound, sound);
        CHECK_EQ(laser_of(level).pitch, 1.0f);
    }
}

TEST(som, o_que_vibra_tambem_soa) {
    Pick pick{};
    float volume = 0.0f;
    const std::pair<Rumble, Sfx> expected[] = {{Rumble::Dig, Sfx::ToolHit}, {Rumble::Break, Sfx::RockBreak}, {Rumble::Done, Sfx::UiConfirm},
                                               {Rumble::Denied, Sfx::UiDenied}, {Rumble::LowAir, Sfx::UiWarning}};
    for (const auto& [event, sound] : expected) {
        CASE("vibracao " << (int)event);
        REQUIRE(feel_of(event, 0.2f, pick, volume));
        CHECK_EQ(pick.sound, sound);
        CHECK_EQ(pick.pitch, 1.0f);
        CHECK_EQ(volume, 1.0f);
    }
    REQUIRE(feel_of(Rumble::Crash, 0.0f, pick, volume));
    CHECK_EQ(pick.sound, Sfx::RoverCrash);
    CHECK_NEAR(pick.pitch, 1.1f, 0.001f);
    CHECK_NEAR(volume, 0.3f, 0.001f);
    REQUIRE(feel_of(Rumble::Crash, 1.0f, pick, volume));
    CHECK_NEAR(pick.pitch, 0.9f, 0.001f);       // batida forte: mais grave e mais alta
    CHECK_NEAR(volume, 1.0f, 0.001f);
    CHECK(!feel_of(Rumble::Quake, 0.3f, pick, volume));
    REQUIRE(feel_of(Rumble::Quake, 0.8f, pick, volume));
    CHECK_EQ(pick.sound, Sfx::Rumble);
    CHECK_NEAR(volume, 0.8f, 0.001f);
    for (const Rumble own : {Rumble::Shot, Rumble::Charge, Rumble::Hit, Rumble::Hurt, Rumble::Land, Rumble::Jet, Rumble::Road}) CHECK(!feel_of(own, 1.0f, pick, volume));
}

TEST(som, passo_nao_repete_a_gravacao) {
    Speaker sound;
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
    Speaker sound;
    const Scene scene = walking();
    for (int burst = 0; burst < 40; ++burst) {
        for (int s = 0; s < (int)Sfx::Count; ++s) sound.system.play((Sfx)s, 0.5f);
        sound.step(scene);
        CHECK_LE(sound.system.voices().playing(), kOneShots);
        for (int s = 0; s < (int)Sfx::Count; ++s) CHECK_LE(sound.system.voices().playing((Sfx)s), info((Sfx)s).limit);
    }
    // Com tudo ocupado por coisa pequena, o que importa ainda entra.
    Speaker crowd;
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

    Speaker sound;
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
    Speaker sound;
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

TEST(som, pausa_e_morte_calam_o_mundo) {
    Scene loud = walking();
    loud.wind = 0.9f;
    loud.driving = true;
    loud.on_foot = false;
    loud.rover_speed = 9.0f;
    loud.water = {4.0f, 0.0f, 0.0f, true};
    for (const bool death : {false, true}) {
        CASE((death ? "morte" : "pausa"));
        Speaker sound;
        const double before = (sound.listen(loud, 6.0f), sound.listen(loud, 1.0f));
        Scene quiet = loud;
        (death ? quiet.dead : quiet.paused) = true;
        sound.listen(quiet, 0.6f);
        CHECK_LE(sound.listen(quiet, 2.0f), 1e-5);
        for (int i = 0; i < (int)Loop::Count; ++i) CHECK(!sound.system.voices().playing((Loop)i));
        CHECK_EQ(sound.system.voices().playing(Sfx::RoverStop), 0);
        sound.listen(loud, 4.0f);               // e volta aos poucos
        CHECK(sound.listen(loud, 1.0f) > 0.6*before);
    }
}

// ============= Tiro carregado =============
namespace {

// Volume percebido de um trecho, com os filtros da ITU-R BS.1770 (os de tools/audio/sinal.py).
class Loudness {
public:
    void add(const std::vector<float>& stereo) {
        for (size_t i = 0; i < stereo.size(); i += 2) {
            double energy = 0.0;
            for (size_t side = 0; side < 2; ++side) {
                const double v = m_low[side](m_shelf[side](stereo[i + side]));
                energy += v*v;
            }
            m_energy.push_back(energy);
            m_mono.push_back(0.5f*(stereo[i] + stereo[i + 1]));
            peak = std::max({peak, std::fabs(stereo[i]), std::fabs(stereo[i + 1])});
        }
    }
    // LUFS dos 400 ms mais altos.
    double loudest() const { return -0.691 + 10.0*std::log10(window(kRate*2/5).second); }
    // Segundos ate' ficar 20 dB abaixo do instante mais alto.
    double seconds() const {
        constexpr size_t kStep = kRate/50;
        const double floor = 0.01*window(kStep).second;
        for (size_t at = m_energy.size()/kStep; at-- > 0;)
            if (mean(at*kStep, kStep) >= floor) return (double)(at + 1)*kStep/kRate;
        return 0.0;
    }
    // Hz medio do comeco, pelas passagens por zero.
    double tone() const {
        int crossings = 0;
        constexpr size_t kPart = kRate/4;
        for (size_t i = 1; i < kPart; ++i) crossings += (m_mono[i] >= 0.0f) != (m_mono[i - 1] >= 0.0f);
        return 2.0*crossings;
    }
    float peak = 0.0f;

private:
    struct Filter {
        double b0, b1, b2, a1, a2, x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;
        double operator()(double x) {
            const double y = b0*x + b1*x1 + b2*x2 - a1*y1 - a2*y2;
            x2 = x1; x1 = x; y2 = y1; y1 = y;
            return y;
        }
    };
    static Filter shelf() {
        const double k = std::tan(3.14159265358979*1681.974450955533/kRate), q = 0.7071752369554196, high = std::pow(10.0, 3.999843853973347/20.0);
        const double band = std::pow(high, 0.4996667741545416), a0 = 1.0 + k/q + k*k;
        return {(high + band*k/q + k*k)/a0, 2.0*(k*k - high)/a0, (high - band*k/q + k*k)/a0, 2.0*(k*k - 1.0)/a0, (1.0 - k/q + k*k)/a0};
    }
    static Filter low_cut() {
        const double k = std::tan(3.14159265358979*38.13547087602444/kRate), q = 0.5003270373238773, a0 = 1.0 + k/q + k*k;
        return {1.0, -2.0, 1.0, 2.0*(k*k - 1.0)/a0, (1.0 - k/q + k*k)/a0};
    }
    double mean(size_t from, size_t count) const {
        double sum = 0.0;
        for (size_t i = from; i < std::min(from + count, m_energy.size()); ++i) sum += m_energy[i];
        return sum/(double)count;
    }
    std::pair<size_t, double> window(size_t count) const {
        std::pair<size_t, double> best{0, 1e-12};
        for (size_t at = 0; at + count <= m_energy.size(); at += kRate/100)
            if (const double now = mean(at, count); now > best.second) best = {at, now};
        return best;
    }
    std::array<Filter, 2> m_shelf{shelf(), shelf()}, m_low{low_cut(), low_cut()};
    std::vector<double> m_energy;
    std::vector<float> m_mono;
};

// Dois jogos iguais, um deles sem a pistola: a diferenca e' so' ela, sem o vento por cima. Volumes de fabrica.
struct Pistol {
    Speaker with{0.0f, 0.8f}, without{0.0f, 0.8f};
    std::vector<float> buffer = std::vector<float>((size_t)kFrame*2);

    Pistol() { listen(walking(), 1.0f); }
    void step(const Scene& scene) {
        with.step(scene);
        without.step(scene);
        for (size_t i = 0; i < buffer.size(); ++i) buffer[i] = with.buffer[i] - without.buffer[i];
    }
    double listen(const Scene& scene, float seconds) {
        Heard heard;
        for (int i = 0; i < (int)std::lround(seconds/kDt); ++i) {
            step(scene);
            heard.add(buffer);
        }
        return heard.level();
    }
};

// Um segundo e meio do que `start` puser a tocar, depois de o anterior se calar.
template <class Start>
Loudness measure(Pistol& pistol, Start start) {
    pistol.listen(walking(), 0.5f);
    start(pistol.with.system);
    Loudness heard;
    for (int i = 0; i < 90; ++i) {
        pistol.step(walking());
        heard.add(pistol.buffer);
    }
    return heard;
}

}  // namespace

// Pesa mais por ser grave e longo, e nao por ser mais alto.
TEST(som, tiro_carregado_no_nivel_dos_outros) {
    Pistol pistol;
    double quietest = 0.0, loudest = -99.0, longest = 0.0, lowest = 1e9;
    for (const Sfx shot : {Sfx::Laser1, Sfx::Laser2, Sfx::Laser3}) {
        const Loudness heard = measure(pistol, [&](System& system) { system.play(shot); });
        quietest = std::min(quietest, heard.loudest());
        loudest = std::max(loudest, heard.loudest());
        longest = std::max(longest, heard.seconds());
        lowest = std::min(lowest, heard.tone());
        std::printf("      tiro comum %d: %.1f LUFS, pico %.2f, %.0f ms, %.0f Hz\n", (int)shot - (int)Sfx::Laser1 + 1, heard.loudest(), heard.peak, 1000.0*heard.seconds(), heard.tone());
    }
    for (const float charge : {0.35f, 1.0f}) {
        CASE("carga " << charge);
        float volume = 0.0f;
        const Pick pick = charged_laser_of(charge, volume);
        CHECK_EQ(pick.sound, Sfx::LaserCharged);
        const Loudness heard = measure(pistol, [&](System& system) { system.play(pick.sound, volume, pick.pitch); });
        std::printf("      carregado a %.0f%%: %.1f LUFS, pico %.2f, %.0f ms, %.0f Hz\n", 100.0f*charge, heard.loudest(), heard.peak, 1000.0*heard.seconds(), heard.tone());
        CHECK_GE(heard.loudest(), quietest - 1.0);
        CHECK_LE(heard.loudest(), loudest + 1.0);
        CHECK_LE(heard.peak, 0.9f);
        CHECK(heard.seconds() > longest);
        CHECK(heard.tone() < lowest);
    }
    const Loudness hum = measure(pistol, [](System& system) { system.charge(1.0f); });
    std::printf("      zumbido da carga cheia: %.1f LUFS, pico %.2f\n", hum.loudest(), hum.peak);
    CHECK_LE(hum.loudest(), quietest - 2.0);
}

TEST(som, carga_sobe_com_o_nivel_e_some_ao_cancelar) {
    Pistol pistol;
    const Scene scene = walking();
    CHECK_EQ(pistol.listen(scene, 0.5f), 0.0);
    double last = 0.005;
    float pitch = 0.0f;
    for (const float level : {0.05f, 0.35f, 1.0f}) {
        CASE("nivel " << level);
        pistol.with.system.charge(level);
        pistol.listen(scene, 0.3f);
        const double now = pistol.listen(scene, 0.5f);
        CHECK(now > 1.2*last);
        CHECK(charge_tone(level).pitch > pitch);
        last = now;
        pitch = charge_tone(level).pitch;
    }
    pistol.with.system.charge(0.0f);
    pistol.listen(scene, 4.0f*kDt);             // 67 ms
    CHECK_LE(pistol.listen(scene, 0.2f), 0.02*last);
}

TEST(som, carga_para_na_pausa_na_morte_e_no_titulo) {
    const Scene playing = walking();
    for (bool Scene::*stop : {&Scene::paused, &Scene::dead, &Scene::title}) {
        CASE((stop == &Scene::paused ? "pausa" : stop == &Scene::dead ? "morte" : "titulo"));
        Pistol pistol;
        pistol.with.system.charge(1.0f);
        REQUIRE(pistol.listen(playing, 0.5f) > 0.01);
        Scene stopped = playing;
        stopped.*stop = true;
        pistol.listen(stopped, 0.5f);
        CHECK_LE(pistol.listen(stopped, 0.5f), 1e-5);
        pistol.listen(stopped, 2.0f);
        pistol.listen(playing, 0.5f);           // e nao volta sozinha
        CHECK(!pistol.with.system.voices().playing(Loop::Charge));
    }
}

// Do gatilho de verdade: o clique soa como sempre, segurar zumbe, soltar dispara o som proprio, trocar de tela cala.
TEST(som, carga_do_gatilho_ao_tiro) {
    Game game;
    field();
    creatures_set_wild_spawns(false);
    const auto trigger = [&](bool down, int frames) {
        simulate_mouse_button(MOUSE_BUTTON_LEFT, down);
        Heard heard;
        for (int i = 0; i < frames; ++i) {
            laser_trigger_frame();
            try_fire_laser_pistol({(float)kMiddle, get_player_render_y() + 1.6f, (float)kMiddle}, {0.0f, 1.0f, 0.0f}, kDt);
            update_creatures(kDt);
            heard = game.play(kDt);
        }
        return heard;
    };
    const Voices& voices = game.system.voices();
    trigger(false, 60);
    trigger(true, 10);
    CHECK_EQ(voices.playing(Sfx::Laser1), 1);
    CHECK(!voices.playing(Loop::Charge));       // ate' aqui foi so' um clique demorado
    trigger(true, 60);
    CHECK(voices.playing(Loop::Charge));
    CHECK_EQ(voices.playing(Sfx::LaserCharged), 0);
    trigger(false, 1);
    CHECK_EQ(voices.playing(Sfx::LaserCharged), 1);
    CHECK_EQ(voices.playing(Sfx::Laser1), 0);

    trigger(false, 120);
    const double silence = game.play(0.5f).level();
    trigger(true, 70);
    REQUIRE(game.play(0.1f).level() > 1.5*silence);
    for (int i = 0; i < 6; ++i) {               // o mapa aberto: ninguem mais le o gatilho
        laser_trigger_frame();
        game.play(kDt);
    }
    CHECK_LE(game.play(0.3f).level(), 1.2*silence);
    CHECK_EQ(voices.playing(Sfx::LaserCharged), 0);
    trigger(false, 1);
}

TEST(som, interface_sem_sala_nem_agua) {
    // Com o mundo calado pela pausa, so' o som da tela se ouve: tem de ser o mesmo sinal em qualquer lugar.
    const auto heard = [](bool base, bool water) {
        Speaker sound;
        Scene scene = walking();
        scene.paused = true;
        scene.in_base = scene.ear.indoors = base;
        scene.submerged = scene.ear.underwater = water;
        sound.step(scene);
        for (const Sfx ui : {Sfx::UiConfirm, Sfx::Radio, Sfx::UiWarning}) CHECK(sound.system.play(ui));
        return sound.listen(scene, 2.0f);
    };
    const double open = heard(false, false);
    CHECK(open > 0.001);
    CHECK_EQ(heard(true, false), open);
    CHECK_EQ(heard(false, true), open);
}

// ============= O jogo de verdade =============
TEST(som, cena_lida_do_mundo) {
    field();
    const auto ground_is = [](Block block, Ground ground) {
        g_world->set_ground(kMiddle, kMiddle, block);
        CHECK_EQ(read_scene().ground, ground);
    };
    ground_is(Block::Ice, Ground::Ice);
    ground_is(Block::Stone, Ground::Rock);
    ground_is(Block::Dirt, Ground::Sand);
    g_physics.in_water = true;
    CHECK_EQ(read_scene().ground, Ground::Water);
    g_physics.in_water = false;

    // O que a camera mostra 'a direita soa 'a direita, para onde quer que ela olhe.
    for (const float yaw : {0.0f, 37.0f, 90.0f, 200.0f, 315.0f}) {
        CASE("camera a " << yaw);
        g_camera.yaw = yaw;
        update_camera_for_frame();
        const Vector3 look{g_camera.target.x - g_camera.position.x, 0.0f, g_camera.target.z - g_camera.position.z};
        const Vector3 right = Vector3Normalize(Vector3CrossProduct(look, {0.0f, 1.0f, 0.0f}));
        const Ear ear = read_scene().ear;
        for (const float side : {-1.0f, 1.0f}) {
            const Shape shape = hear(ear, ear.x + 8.0f*side*right.x, ear.y, ear.z + 8.0f*side*right.z, {4.0f, 40.0f}, true, 1.0f, 1.0f);
            CHECK(side > 0.0f ? shape.right > 2.0f*shape.left : shape.left > 2.0f*shape.right);
        }
    }

    CHECK(!read_scene().night);
    g_day_time = 0.0f;
    CHECK(read_scene().night);
    g_day_time = 0.5f*kDayLength;
    for (const auto& [state, title, paused, dead] : {std::tuple{GameState::Menu, true, false, false}, {GameState::Paused, false, true, false},
                                                     {GameState::Settings, false, true, false}, {GameState::Dead, false, false, true}, {GameState::Playing, false, false, false}}) {
        g_state = state;
        const Scene scene = read_scene();
        CHECK(scene.title == title && scene.paused == paused && scene.dead == dead);
    }

    int x = 0, z = 0;
    CHECK(!read_scene().in_base);
    interior_district_center(x, z);
    teleport_player_to(x, z);
    const Scene home = read_scene();
    CHECK(home.in_base && home.ear.indoors);
    CHECK_EQ(home.ground, Ground::Metal);
}

TEST(som, agua_perto_e_achada_no_mundo) {
    field();
    const auto look = [] {                      // a busca da' a volta em meio segundo
        Scene scene;
        for (int i = 0; i < 70; ++i) scene = read_scene();
        return scene;
    };
    const auto flood = [](int from, int to) {
        for (int z = 1; z < kField - 1; ++z)
            for (int x = from; x < to; ++x) g_world->set_ground(x, z, Block::Water);
    };
    CHECK(!look().water.on);
    flood(kMiddle + 10, kMiddle + 15);          // um rio passando ao lado
    const Scene river = look();
    REQUIRE(river.water.on);
    CHECK_NEAR(river.water.x, (float)kMiddle + 10.5f, 2.0f);
    CHECK(river.flow > 0.9f);
    flood(kMiddle + 3, kField - 1);             // a beira de um lago
    const Scene lake = look();
    REQUIRE(lake.water.on);
    CHECK_NEAR(lake.water.x, (float)kMiddle + 4.0f, 2.0f);
    CHECK_LE(lake.flow, 0.1f);
    for (int z = 1; z < kField - 1; ++z)
        for (int x = kMiddle; x < kField - 1; ++x) g_world->set_ground(x, z, Block::Dirt);
    CHECK(!look().water.on);
}

TEST(som, impacto_do_laser_vem_de_onde_bateu) {
    Game game;
    const auto right_over_left = [&](float away) {
        field();
        g_camera.yaw = 0.0f;
        const Scene scene = read_scene();
        REQUIRE(scene.ear.right_x > 0.99f);
        game.play(1.0f);
        const Vector3 from{scene.ear.x, scene.ear.y + 1.6f, scene.ear.z}, to{scene.ear.x + away, scene.ear.y, scene.ear.z};
        const Vector3 way = Vector3Normalize(Vector3Subtract(to, from));
        for (int i = 0; i < 60; ++i) update_creatures(kDt);     // a pistola esfria do tiro anterior
        for (const bool down : {true, false}) {
            simulate_mouse_button(MOUSE_BUTTON_LEFT, down);
            try_fire_laser_pistol({from.x, from.y, from.z}, {way.x, way.y, way.z}, kDt);
        }
        CHECK_EQ(game.system.voices().playing(Sfx::LaserHit), 1);
        const Heard shot = game.play(0.25f);
        return shot.level(1)/shot.level(0);
    };
    creatures_set_wild_spawns(false);
    const double right = right_over_left(12.0f), left = right_over_left(-12.0f);
    CHECK(right > 1.1*left);
}

// Dentro da base, o tiro que bate a dois passos soa como la' fora, e ainda volta das paredes. Sem vento nem zumbido: so' ele.
TEST(som, impacto_dentro_da_base_nao_atravessa_parede) {
    const auto impact = [](bool base) {
        Speaker sound;
        Scene scene = walking();
        scene.atmosphere = scene.ear.air = 1.0f;
        scene.in_base = scene.ear.indoors = base;
        sound.listen(scene, 6.0f);
        const Source wall{2.0f, 0.0f, 0.0f, true};
        // Cada tiro sorteia uma das gravacoes, umas mais fortes que outras: a media de muitos compara o lugar, e nao o sorteio.
        constexpr int kShots = 24;
        double power = 0.0;
        for (int i = 0; i < kShots; ++i) {
            const double before = sound.listen(scene, 0.3f);
            REQUIRE(sound.system.play(Sfx::LaserHit, 1.0f, 1.0f, &wall));
            const double with = sound.listen(scene, 0.3f);
            power += (with*with - before*before)/kShots;
            sound.listen(scene, 0.6f);
        }
        return std::sqrt(std::max(0.0, power));
    };
    const double outside = impact(false), inside = impact(true);
    std::printf("      impacto fora %.4f, dentro %.4f\n", outside, inside);
    CHECK(outside > 0.002);
    CHECK_GE(inside, 0.85*outside);
}

// ============= Musica =============
TEST(som, titulo_sem_musica) {
    Listener music;
    Moment title;
    title.title = true;
    CHECK_EQ(music.wait_start(title, 900.0f), -1.0f);

    Speaker sound(1.0f, 1.0f);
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

    Speaker sound(1.0f, 1.0f);                    // poste religado vira o tema, sem a campanha pedir
    Scene scene = walking();
    sound.step(scene);
    sound.step(scene);
    CHECK_EQ(sound.system.music().playing(), -1);
    scene.posts = 1;
    sound.step(scene);
    REQUIRE(sound.system.music().playing() >= 0);
    CHECK_EQ((int)tracks()[(size_t)sound.system.music().playing()].cue, (int)MusicCue::Beacon);
}

TEST(som, marco_sobre_marco) {
    const auto cue_of = [](const Listener& music) { return music.director.playing() < 0 ? MusicCue::None : tracks()[(size_t)music.director.playing()].cue; };
    for (const MusicCue cue : {MusicCue::MissionDone, MusicCue::Beacon, MusicCue::FirstRain, MusicCue::Credits}) {
        CASE("o mesmo marco " << (int)cue);     // religar os tres postes e' o mesmo marco tres vezes
        Listener music;
        music.director.cue(cue);
        music.step({});
        REQUIRE(cue_of(music) == cue);
        for (int i = 0; i < 100; ++i) {
            if (i % 30 == 0) music.director.cue(cue);
            music.step({});
            CHECK(!music.order.change);
        }
    }
    for (const MusicCue large : {MusicCue::Beacon, MusicCue::FirstRain, MusicCue::Credits}) {
        CASE("missao cumprida durante o marco " << (int)large);
        Listener music;
        music.director.cue(large);
        music.step({});
        music.director.cue(MusicCue::MissionDone);
        for (int i = 0; i < 200; ++i) {
            music.step({});
            CHECK(!music.order.change);
        }
        CHECK(music.wait_start({}, 400.0f) > 0.0f);
        CHECK_EQ(mood_of(music.director.playing()), Mood::Explore);     // nem tocou depois, atrasada

        Listener waiting;                       // os dois esperando o chefe cair: fica o maior
        Moment boss;
        boss.boss = true;
        waiting.step(boss);
        waiting.director.cue(large);
        waiting.director.cue(MusicCue::MissionDone);
        for (int i = 0; i < 20; ++i) waiting.step(boss);
        waiting.step({});
        CHECK_EQ(cue_of(waiting), large);
    }
    Listener music;                             // ao contrario, o maior entra por cima
    music.director.cue(MusicCue::MissionDone);
    music.step({});
    music.director.cue(MusicCue::Beacon);
    music.step({});
    CHECK_EQ(cue_of(music), MusicCue::Beacon);
}

TEST(som, missao_cumprida_logo_depois_da_luta) {
    Listener music;
    music.length = 200.0f;
    REQUIRE(music.wait_start(fight(), 5.0f) >= 0.0f);
    music.director.cue(MusicCue::MissionDone);
    for (int i = 0; i < 40; ++i) {              // com bicho em volta ela espera
        music.step(fight());
        CHECK(!music.order.change);
    }
    const float waited = music.wait_start({}, 30.0f);
    REQUIRE(waited > 0.0f);
    CHECK_LE(waited, 0.25f);
    CHECK_EQ((int)tracks()[(size_t)music.director.playing()].cue, (int)MusicCue::MissionDone);
    for (int i = 0; i < 150; ++i) {             // e o resto da luta nao volta por cima dela
        music.step({});
        CHECK(!music.order.change);
    }
}

TEST(som, clima_lembra_a_ultima_faixa_dele) {
    Listener music;
    int last = -1;
    for (int i = 0; i < 24; ++i) {              // entre uma luta e outra toca a faixa calma, que nao pode apagar a memoria
        REQUIRE(music.wait_start(fight(), 5.0f) >= 0.0f);
        CHECK(music.director.playing() != last);
        last = music.director.playing();
        REQUIRE(mood_of(last) == Mood::Tension);
        do REQUIRE(music.wait_start({}, 400.0f) >= 0.0f); while (mood_of(music.director.playing()) != Mood::Explore);
    }
}

// A primeira chuva e' da historia: o clima so' chove, e quem chama diz que e' a primeira daquele mundo.
TEST(som, primeira_chuva_e_de_quem_chama) {
    Game game;
    for (int world = 0; world < 2; ++world) {
        CASE("mundo " << world);                // os dois na mesma execucao
        field();
        weather_reset();
        weather_request(Weather::Rain, 20.0f);
        for (int i = 0; i < 300; ++i) {
            weather_update(kDt);
            game.play(kDt);
            CHECK_EQ(game.milestone(), MusicCue::None);
        }
        audio_first_rain();
        game.play(0.1f);
        CHECK_EQ(game.milestone(), MusicCue::FirstRain);
        g_state = GameState::Menu;
        game.play(1.0f);
        CHECK_EQ(game.system.music().playing(), -1);
    }
}

TEST(som, fala_espera_a_pausa_o_mapa_e_a_escolha) {
    for (bool Scene::* stop : {&Scene::paused, &Scene::panel, &Scene::choosing}) {
        CASE((stop == &Scene::paused ? "pausa" : stop == &Scene::panel ? "mapa" : "escolha"));
        Speaker sound(1.0f, 1.0f);
        const Scene scene = walking();
        sound.listen(scene, 1.0f);
        const float full = sound.system.bus_gain(Bus::Music);
        sound.system.speech(6.0f, true);
        sound.listen(scene, 2.0f);
        Scene stopped = scene;
        stopped.*stop = true;
        sound.step(stopped);
        CHECK_EQ(sound.system.voices().playing(Sfx::UiConfirm), stop == &Scene::panel ? 1 : 0);     // so' painel tem som de painel
        sound.listen(stopped, 20.0f);           // o radio do HUD fica onde estava
        sound.listen(scene, 2.0f);
        CHECK_LE(sound.system.bus_gain(Bus::Music), 0.5f*full);
        sound.listen(scene, 5.0f);
        CHECK_NEAR(sound.system.bus_gain(Bus::Music), full, 0.01f);
    }
}

TEST(som, baixa_na_fala_e_na_pausa) {
    Speaker sound(1.0f, 1.0f);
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
        Speaker sound(music, sfx);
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
    apply_audio_settings(0.6f, true, 0.8f, true, 0.8f, true);
}

TEST(som, recursos_liberados) {
    REQUIRE(Stream::alive() == 0);
    for (int i = 0; i < 2; ++i) {
        Speaker sound(1.0f, 1.0f);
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
    Speaker sound(1.0f, 1.0f);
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
    Speaker sound(1.0f, 1.0f);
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

TEST(som, nenhum_estalo_ao_trocar_de_musica) {
    const std::string march = sound_path("music/chefe_marcha");
    Bench bench;
    bench.mixer.music(0, Stream::open(march), 0.05f);
    bench.run(1.0f);
    const float natural = bench.run(8.0f).jump;
    float worst = 0.0f;
    for (int i = 0; i < 40; ++i) {              // a faixa nova entra na mesma casa enquanto a velha ainda some
        bench.mixer.stop_music(0, 8.0f);
        bench.run(0.1f);
        bench.mixer.music(0, Stream::open(march), 0.05f);
        worst = std::max(worst, bench.run(0.5f + 0.01f*(float)i).jump);
    }
    CHECK(natural > 0.0f);
    CHECK_LE(worst, 1.3f*natural);
}

TEST(som, sair_da_base_deixa_o_eco_morrer) {
    const Clip knock = tone(330.0f, 0.1f);
    Shape wet;
    wet.room = 1.0f;
    Bench bench;
    bench.mixer.room(1.3f, 0.45f);
    bench.run(0.2f);
    bench.mixer.play(0, &knock, Bus::Effects, wet, false, 0.0f);
    bench.run(0.3f);                            // o toque acabou: o que se ouve e' so' a sala
    const Heard inside = bench.run(0.1f);
    REQUIRE(inside.level() > 0.005);
    bench.mixer.room(0.0f, 0.45f);
    const Heard leaving = bench.run(0.1f);
    CHECK(leaving.level() > 0.3*inside.level());
    CHECK_LE(leaving.jump, 1.5f*inside.jump);
    bench.run(3.0f);
    CHECK_EQ(bench.run(0.2f).peak, 0.0f);
    bench.mixer.room(1.3f, 0.45f);
    CHECK_EQ(bench.run(2.0f).peak, 0.0f);       // nada da visita anterior
}

// Minimizado, a raylib prende o laco do jogo e a placa continua pedindo som.
TEST(som, jogo_parado_cala_e_a_faixa_espera) {
    Scene scene = walking();
    scene.jet = scene.digging = true;
    scene.wind = 0.8f;
    Speaker world;
    world.listen(scene, 3.0f);
    const double loud = world.listen(scene, 1.0f);
    CHECK(world.alone(0.4f).level() > 0.5*loud);        // um engasgo do jogo nao cala nada
    const Heard fading = world.alone(0.7f);
    CHECK_LE(fading.jump, 0.3f);
    CHECK_EQ(world.alone(30.0f).peak, 0.0f);
    const double back = (world.listen(scene, 0.5f), world.listen(scene, 1.0f));
    CHECK(back > 0.7*loud && back < 1.4*loud);

    Speaker music(1.0f, 0.0f);
    music.system.cue(MusicCue::MissionDone);
    music.listen(walking(), 1.0f);
    const int track = music.system.music().playing();
    REQUIRE(track >= 0);
    music.alone(Stream::open(sound_path(std::string("music/") + tracks()[(size_t)track].file))->seconds() + 5.0f);
    music.listen(walking(), 0.5f);
    CHECK_EQ(music.system.music().playing(), track);
    CHECK(music.listen(walking(), 2.0f) > 0.01);        // a faixa esperou, como o diretor pensa
}

// A placa some (fone desligado) e o jogo segue mandando ordens que ninguem le.
TEST(som, placa_sumida_nao_acumula) {
    Speaker sound(1.0f, 1.0f);
    const Scene scene = walking();
    sound.listen(scene, 1.0f);
    constexpr MusicCue kCues[] = {MusicCue::Beacon, MusicCue::FirstRain, MusicCue::Credits};
    int most = 0;
    for (int i = 0; i < 60*60; ++i) {
        if (i % 90 == 0) sound.system.cue(kCues[i/90 % 3]);
        sound.system.update(kDt, scene);
        most = std::max(most, Stream::alive());
    }
    CHECK_LE(most, 2*kDecks + 1);               // as que o som tem na mao, as do correio e a que acabou de abrir
    CHECK(sound.listen(scene, 1.0f) > 0.001);
    CHECK_LE(Stream::alive(), kDecks);

    const Clip beep = tone(440.0f, 2.0f);
    Shape left, right;
    left.right = right.left = 0.0f;
    Bench bench;
    for (int v = 0; v < kOneShots; ++v) bench.mixer.play(v, &beep, Bus::Effects, left, false, 0.0f);
    bench.mixer.play(kOneShots, &beep, Bus::Ambience, left, true, 0.0f);
    for (int i = 0; i < 120; ++i) {
        bench.mixer.shape(kOneShots, right);
        bench.mixer.send(kDt);
    }
    bench.mixer.play(3, &beep, Bus::Effects, right, false, 0.0f);
    bench.run(0.5f);
    const Heard later = bench.run(0.5f);
    CHECK_LE(later.level(0), 1e-4);             // os toques velhos nao soaram; o laco obedeceu ao ultimo ajuste
    CHECK(later.level(1) > 0.3);
}

// O jogo manda por uma linha e a placa puxa por outra, com troca de faixa e de fala o tempo todo e o fim no meio de tudo.
TEST(som, duas_linhas_ao_mesmo_tempo) {
    REQUIRE(Stream::alive() == 0);
    for (int round = 0; round < 2; ++round) {
        System system;
        system.start(false);
        system.volumes(1.0f, 1.0f, 1.0f);
        std::atomic<bool> closing{false};
        std::atomic<int> broken{0}, sounding{0};
        std::thread card([&] {
            std::vector<float> buffer(2*441);
            while (!closing) {
                system.render(buffer.data(), 441);
                float peak = 0.0f;
                for (const float v : buffer) {
                    if (!(std::fabs(v) <= 1.0f)) ++broken;
                    peak = std::max(peak, std::fabs(v));
                }
                sounding += peak > 0.01f;
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        });
        constexpr MusicCue kCues[] = {MusicCue::Beacon, MusicCue::FirstRain, MusicCue::Credits, MusicCue::MissionDone};
        Scene scene = walking();
        scene.wind = 1.0f;
        int opened = 0, spoken = 0;
        const std::vector<campaign::Line>& lines = campaign::missions().front().steps.front().lines;
        const auto from = std::chrono::steady_clock::now();
        for (int i = 0; std::chrono::steady_clock::now() - from < std::chrono::seconds(3); ++i) {
            if (i % 25 == 0) system.cue(kCues[i/25 % 4]);
            if (i % 20 == 0) system.narrator().say(line_file("lia", lines[(size_t)i/20 % lines.size()].text));
            if (i % 20 == 2) system.narrator().prepare(line_file("lia", lines[(size_t)(i/20 + 1) % lines.size()].text));
            const bool quiet = system.narrator().left() <= 0.0f;
            scene.in_base = scene.ear.indoors = i/60 % 2 == 1;
            scene.paused = i/40 % 7 == 6;
            scene.boss = i/300 % 3 == 2;
            scene.jet = i/17 % 2 == 0;
            system.play((Sfx)(i % (int)Sfx::Count));
            system.update(kDt, scene);
            spoken += quiet && system.narrator().left() > 0.0f;
            opened = std::max(opened, Stream::alive());
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK(spoken > 2);
        system.narrator().say(line_file("lia", lines.front().text));
        system.cue(MusicCue::Beacon);           // fecha com uma faixa soando, outra abrindo e uma fala carregando
        scene.boss = scene.paused = false;
        system.update(kDt, scene);
        closing = true;                         // a raylib solta a placa antes, como em shutdown_game_audio()
        card.join();
        CHECK_EQ((int)broken, 0);
        CHECK(sounding > 20);
        CHECK(opened >= 1 && opened <= 2*kDecks + 2);
    }
    CHECK_EQ(Stream::alive(), 0);
}

// ============= Arquivo estragado e placa =============
namespace {

// A ultima pagina do OGG passa a dizer que o som tem `frames` quadros, com a conta de conferencia refeita.
std::vector<uint8_t> restate(std::vector<uint8_t> ogg, uint64_t frames) {
    size_t page = 0;
    for (size_t i = 0; i + 27 < ogg.size(); ++i)
        if (std::memcmp(&ogg[i], "OggS", 4) == 0) page = i;
    size_t size = 27 + ogg[page + 26];
    for (size_t s = 0; s < ogg[page + 26]; ++s) size += ogg[page + 27 + s];
    for (size_t b = 0; b < 8; ++b) ogg[page + 6 + b] = (uint8_t)(frames >> 8*b);
    for (size_t b = 0; b < 4; ++b) ogg[page + 22 + b] = 0;
    uint32_t sum = 0;
    for (size_t i = page; i < page + size; ++i) {
        sum ^= (uint32_t)ogg[i] << 24;
        for (int bit = 0; bit < 8; ++bit) sum = sum & 0x80000000u ? sum << 1 ^ 0x04C11DB7u : sum << 1;
    }
    for (size_t b = 0; b < 4; ++b) ogg[page + 22 + b] = (uint8_t)(sum >> 8*b);
    return ogg;
}

}  // namespace

TEST(som, ogg_estragado_nao_derruba_a_carga) {
    const std::vector<uint8_t> good = read_file(sound_path("ui_confirm"));
    Clip clip;
    REQUIRE(decode(good, clip));
    Clip same;
    CHECK(decode(restate(good, (uint64_t)clip.frames), same));          // a pagina refeita vale: so' o numero estraga
    CHECK_EQ(same.frames, clip.frames);
    Clip huge;
    CHECK(!decode(restate(good, (uint64_t)((kMaxClipSeconds + 1)*kRate)), huge));
    CHECK(!decode(restate(good, 0xFFFFFFF0u), huge));                   // pedia ate' 17 GB
    CHECK_EQ(huge.samples.capacity(), (size_t)0);

    const std::string path = test_data_dir() + "estragado.ogg";
    const auto write = [&](const std::vector<uint8_t>& bytes) {
        std::ofstream(path, std::ios::binary).write((const char*)bytes.data(), (std::streamsize)bytes.size());
    };
    write(good);
    CHECK(Stream::open(path) != nullptr);
    write(restate(good, 0xFFFFFFF0u));
    CHECK(Stream::open(path) == nullptr);       // uma faixa de 27 horas calaria a musica do jogo inteiro
    write({good.begin(), good.begin() + 40});
    CHECK(Stream::open(path) == nullptr);
    CHECK(read_file(test_data_dir()).empty());
    CHECK_EQ(Stream::alive(), 0);
}

TEST(som, volume_da_placa_desconta_a_raylib) {
    // MixAudioFrames (raudio.c) com o lado no meio, que e' como a raylib cria toda saida.
    constexpr float kPan = 0.5f, kRaylib = 0.5f*kPan*(3.0f - kPan*kPan);
    CHECK_NEAR(kCardGain*kRaylib, 1.0f, 1e-5f);
    Speaker sound(1.0f, 1.0f);
    for (int i = 0; i < 12; ++i) sound.system.play(Sfx::Explosion);
    for (int s = 0; s < (int)Sfx::Count; ++s) sound.system.play((Sfx)s);
    sound.step(walking());
    Heard loud;
    for (int i = 0; i < 60; ++i) {
        sound.step(walking());
        loud.add(sound.buffer);
    }
    CHECK(loud.peak > 0.7f);
    // O limitador segura em 0,89 e, enquanto se recupera, deixa passar um tico a mais. O alto-falante recebe so' isso.
    CHECK_LE(loud.peak*kCardGain*kRaylib, 0.92f);
}

TEST(som, custo_por_quadro) {
    Speaker sound(1.0f, 1.0f);
    Scene scene = walking();
    scene.wind = scene.storm = scene.rain = 1.0f;
    scene.water = scene.lava = scene.volcano = scene.machine = {6.0f, 0.0f, 0.0f, true};
    scene.driving = true;
    scene.rover_speed = 10.0f;
    scene.threat = 2.0f;
    // Tempo de processador desta linha, em ms: no relogio de parede entraria a vez dos outros programas da maquina.
    // Os dois primeiros sao o decimo mais rapido, que tira tambem a disputa pela memoria.
    struct Cost { double game, sound, late; };
    const auto cost = [&](bool crowded) {
        std::array<std::vector<double>, 2> spent;
        for (int i = 0; i < 600; ++i) {
            if (crowded) for (int s = i % 7; s < (int)Sfx::Count; s += 7) sound.system.play((Sfx)s, 0.6f);
            const double from = terrain::thread_cpu_ms();
            sound.system.update(kDt, scene);
            const double middle = terrain::thread_cpu_ms();
            sound.system.render(sound.buffer.data(), kFrame);
            spent[0].push_back(middle - from);
            spent[1].push_back(terrain::thread_cpu_ms() - middle);
        }
        for (auto& list : spent) std::sort(list.begin(), list.end());
        std::printf("      %s: jogo %.3f ms, linha do som %.3f ms (mediana %.3f, p99 %.3f)\n", crowded ? "todas as vozes" : "andando", spent[0][60], spent[1][60], spent[1][300], spent[1][594]);
        return Cost{spent[0][60], spent[1][60], spent[1][594]};
    };
    sound.listen(scene, 2.0f);
    [[maybe_unused]] const Cost worst = cost(true);
    scene = walking();
    sound.listen(scene, 12.0f);
    [[maybe_unused]] const Cost common = cost(false);
#ifdef NDEBUG
    CHECK_LE(common.game + common.sound, 0.3);
    CHECK_LE(worst.game, 0.3);
    CHECK_LE(worst.sound, 3.0);                 // tudo ao mesmo tempo nao acontece no jogo: so' pega uma piora grosseira
    CHECK_LE(worst.late, 5.0);                  // a placa pede 10 ms por vez: passou de 5, falha o som
    CHECK_LE(common.late, 5.0);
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
    Speaker sound(0.6f, 0.8f);                    // os volumes de fabrica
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
