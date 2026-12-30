#include "verify_mode.h"

#include "app_options.h"
#include "ui/hud.h"
#include "game_clock.h"
#include "game_state.h"
#include "gfx/gfx.h"
#include "input.h"
#include "raylib_platform.h"
#include "save_load.h"
#include "session_state.h"
#include "terrain/terrain.h"
#include "ui_hud.h"
#include "user_paths.h"
#include "verify_scenes.h"
#include "version.h"
#include "win32_platform.h"
#include "world.h"
#include "world_slots.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

// A raylib nao expoe estas duas. Declaradas a mao porque <GL/gl.h> exige <windows.h>, que colide com
// raylib.h (ver user_paths.h).
#ifdef _WIN32
#define VERIFY_GL_IMPORT extern "C" __declspec(dllimport)
#define VERIFY_GL_CALL __stdcall
#else
#define VERIFY_GL_IMPORT extern "C"
#define VERIFY_GL_CALL
#endif
VERIFY_GL_IMPORT void VERIFY_GL_CALL glFinish();
VERIFY_GL_IMPORT const unsigned char* VERIFY_GL_CALL glGetString(unsigned int name);
static constexpr unsigned kGlRenderer = 0x1F01;
static constexpr unsigned kGlVersion = 0x1F02;

extern int g_mouse_x;
extern int g_mouse_y;
extern float g_capture_scale;       // main.cpp

namespace {

constexpr float kStepSeconds = 1.0f / 60.0f;
constexpr int kMeasuredFrames = 120;

// Uma cena lenta demais (o mapa-mundi custa segundos por quadro) para de ser medida quando estoura
// este tempo, desde que ja tenha o minimo de quadros para as estatisticas dizerem algo.
constexpr double kMeasureBudgetMs = 6000.0;
constexpr int kMinMeasuredFrames = 5;

// Mundo com lago, montanha, areia e vulcao todos perto da base.
constexpr unsigned kDefaultSeed = 42;

// Uma cena que ainda nao ficou pronta depois disto nao vai ficar (10 s de jogo).
constexpr int kMaxWarmupSteps = 600;

using Clock = std::chrono::steady_clock;

double elapsed_ms(Clock::time_point from, Clock::time_point to) {
    return std::chrono::duration<double, std::milli>(to - from).count();
}

struct FrameStats {
    double mean = 0.0, min = 0.0, p50 = 0.0, p95 = 0.0, max = 0.0;
};

FrameStats summarize(std::vector<double> samples) {
    std::sort(samples.begin(), samples.end());
    auto percentile = [&](double p) { return samples[(size_t)(p * (double)(samples.size() - 1) + 0.5)]; };
    double sum = 0.0;
    for (double sample : samples) sum += sample;
    return {sum / (double)samples.size(), samples.front(), percentile(0.50), percentile(0.95), samples.back()};
}

struct SceneResult {
    std::string name;
    std::string error;      // vazio = deu certo
    int warmup_steps = 0;
    int measured_frames = 0;
    FrameStats cpu;         // simular + montar e enviar os comandos
    FrameStats total;       // idem + esperar a GPU terminar
    FrameStats jump;        // so' em cena com percurso: quanto cada quadro difere do anterior (0 a 255)
    double worst_jump = 0;  // o maior salto isolado, em vezes a diferenca dos quadros vizinhos (1 = nenhum)
    gfx::Timings gfx{};     // parcelas do motor de desenho, em mediana por quadro
    terrain::Cost ground{};
    struct Plants { double gpu_without = 0.0, gpu_with = 0.0, cpu_without = 0.0, cpu_with = 0.0; int triangles = 0; } plants;    // ms por quadro
};

// De onde vem o mundo de cada cena: copia de um mundo recem-gerado, ou o save de --load.
struct WorldSource {
    std::unique_ptr<World> generated;
    std::string save_path;
    double generation_ms = 0.0;
};

void enter_world(const WorldSource& source) {
    if (source.generated) {
        start_world_from_copy(*source.generated);
    } else {
        reset_transient_session_state();
        if (!load_game(source.save_path.c_str())) throw SceneError("nao foi possivel abrir o save");
        g_state = GameState::Playing;
    }

    // Avisos de abertura e dicas de primeiro contato tampariam a cena que interessa.
    ui::hud_reiniciar();
    g_onboarding = OnboardingState{true, true, true, true, true, true, true, true, true, true};
}

void simulate_step(const VerifyScene& scene) {
    game_clock_advance();
    if (scene.step) scene.step();
    // No jogo quem copia o mouse para estas globais e' process_input_events(), que aqui nao roda.
    const Vec2 mouse = mouse_position();
    g_mouse_x = (int)mouse.x;
    g_mouse_y = (int)mouse.y;
    update_game(kStepSeconds);
}

void draw_frame(const AppOptions& options) {
    BeginDrawing();
    render_world(options.width, options.height);
    rlDrawRenderBatchActive();
}

void save_screenshot(const AppOptions& options, const std::string& path) {
    Image image{};
    image.data = rlReadScreenPixels(options.width, options.height);
    image.width = options.width;
    image.height = options.height;
    image.mipmaps = 1;
    image.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    const bool saved = image.data && ExportImage(image, path.c_str());
    UnloadImage(image);
    if (!saved) throw SceneError("nao foi possivel gravar " + path);
}

void warm_up_and_capture(const VerifyScene& scene, const AppOptions& options, SceneResult& result) {
    for (;;) {
        simulate_step(scene);
        draw_frame(options);
        ++result.warmup_steps;

        const bool ready = result.warmup_steps >= scene.warmup_steps && terrain::stats().waiting == 0 &&
                           (!scene.ready || scene.ready());
        if (ready) save_screenshot(options, options.out_dir + scene.name + ".png");
        EndDrawing();
        if (ready) return;
        if (result.warmup_steps >= kMaxWarmupSteps) throw SceneError("a cena nao ficou pronta a tempo");
    }
}

struct Timing {
    FrameStats cpu, total;
    int frames = 0;
};

Timing time_frames(const VerifyScene& scene, const AppOptions& options, int frames, Clock::time_point deadline) {
    std::vector<double> cpu, total;
    for (int i = 0; i < frames && (i < kMinMeasuredFrames || Clock::now() < deadline); ++i) {
        const auto start = Clock::now();
        simulate_step(scene);
        draw_frame(options);
        const auto submitted = Clock::now();
        glFinish();
        const auto finished = Clock::now();
        EndDrawing();   // fora da medida: a troca de quadro espera o compositor do Windows
        cpu.push_back(elapsed_ms(start, submitted));
        total.push_back(elapsed_ms(start, finished));
    }
    return {summarize(cpu), summarize(total), (int)total.size()};
}

// Tela reduzida a blocos de 8x8 pixels, em luminancia: basta para ver o que pisca ou salta.
std::vector<float> small_frame(const AppOptions& options) {
    constexpr int kCell = 8;
    unsigned char* pixels = rlReadScreenPixels(options.width, options.height);
    const int columns = options.width / kCell, rows = options.height / kCell;
    std::vector<float> small((size_t)columns * (size_t)rows, 0.0f);
    for (int y = 0; y < rows * kCell; ++y) {
        for (int x = 0; x < columns * kCell; ++x) {
            const unsigned char* p = pixels + ((size_t)y * (size_t)options.width + (size_t)x) * 4;
            small[(size_t)(y / kCell) * (size_t)columns + (size_t)(x / kCell)] += (0.30f * p[0] + 0.59f * p[1] + 0.11f * p[2]) / (kCell * kCell);
        }
    }
    MemFree(pixels);
    return small;
}

// Percurso da cena: compara cada quadro com o anterior. Troca de nivel ou solo que pisca aparece como um
// quadro muito mais diferente que os vizinhos. Grava uma imagem a cada dez avos do caminho.
void film(const VerifyScene& scene, const AppOptions& options, SceneResult& result) {
    std::vector<double> jumps;
    std::vector<float> previous;
    for (int frame = 0; frame < scene.film_frames; ++frame) {
        simulate_step(scene);
        draw_frame(options);
        std::vector<float> now = small_frame(options);
        if (frame % (scene.film_frames / 10) == 0)
            save_screenshot(options, options.out_dir + scene.name + "_" + std::to_string(frame) + ".png");
        EndDrawing();
        if (!previous.empty()) {
            double sum = 0.0;
            for (size_t i = 0; i < now.size(); ++i) sum += std::abs(now[i] - previous[i]);
            jumps.push_back(sum / (double)now.size());
        }
        previous = std::move(now);
    }
    result.jump = summarize(jumps);
    // O chao passa mais depressa perto de uma pedra ou numa descida; salto e' o quadro que destoa dos dois ao lado.
    for (size_t i = 1; i + 1 < jumps.size(); ++i)
        result.worst_jump = std::max(result.worst_jump, jumps[i] / std::max(0.05, std::max(jumps[i - 1], jumps[i + 1])));
}

void measure(const VerifyScene& scene, const AppOptions& options, SceneResult& result) {
    const auto deadline = Clock::now() + std::chrono::milliseconds((int)kMeasureBudgetMs);
    gfx::take_timings();    // descarta as do aquecimento
    terrain::take_cost();
    const Timing steady = time_frames(scene, options, kMeasuredFrames, deadline);
    result.gfx = gfx::take_timings();
    result.ground = terrain::take_cost();
    result.cpu = steady.cpu;
    result.total = steady.total;
    result.measured_frames = steady.frames;
}

// Quanto a vegetacao custa: com e sem ela, intercalado, na mesma cena. Outro programa usando a placa atrasa o
// quadro, nunca adianta: na GPU vale o quadro mais rapido de cada lado. Na CPU vale a rodada mais rapida, pela media
// dos quadros dela, porque a escolha das plantas so' e' refeita em alguns.
void measure_plants(const VerifyScene& scene, const AppOptions& options, SceneResult& result) {
    constexpr int kPairs = 14, kSettle = 4, kFrames = 8;
    result.plants.triangles = terrain::stats().plant_triangles;
    if (!result.plants.triangles) return;
    const auto no_deadline = Clock::now() + std::chrono::minutes(5);
    std::vector<double> gpu[2], cpu[2];
    for (int pair = 0; pair < kPairs; ++pair) {
        for (const int shown : {pair % 2, 1 - pair % 2}) {
            terrain::show_plants(shown == 1);
            time_frames(scene, options, kSettle, no_deadline);
            gfx::take_timings();
            double sum = 0.0;
            for (int frame = 0; frame < kFrames; ++frame) {
                sum += time_frames(scene, options, 1, no_deadline).cpu.mean;
                const gfx::Timings timings = gfx::take_timings();
                if (timings.scene_gpu > 0.0 && timings.shadow_gpu > 0.0) gpu[shown].push_back(timings.scene_gpu + timings.shadow_gpu);
            }
            cpu[shown].push_back(sum/kFrames);
        }
    }
    terrain::show_plants(true);
    if (gpu[0].empty() || gpu[1].empty()) return;
    result.plants.gpu_without = summarize(gpu[0]).min;
    result.plants.gpu_with = summarize(gpu[1]).min;
    result.plants.cpu_without = summarize(cpu[0]).min;
    result.plants.cpu_with = summarize(cpu[1]).min;
}

SceneResult run_scene(const VerifyScene& scene, const WorldSource& source, const AppOptions& options) {
    SceneResult result;
    result.name = scene.name;
    try {
        session_state_restore();
        input_simulation_start();
        simulate_mouse_position(options.width * 0.5f, 0.0f);   // no alto da tela, onde nao mira em nada
        game_clock_use_fixed_step(kStepSeconds);
        if (scene.in_world) {
            enter_world(source);
        } else {
            delete g_world;
            g_world = nullptr;
        }
        scene.prepare();
        warm_up_and_capture(scene, options, result);
        if (scene.film_frames) film(scene, options, result);
        measure(scene, options, result);
        measure_plants(scene, options, result);
    } catch (const SceneError& error) {
        result.error = error.what();
    }
    return result;
}

std::string json_string(const std::string& text) {
    std::string out = "\"";
    for (char c : text) {
        if (c == '"' || c == '\\') out += '\\';
        out += c;
    }
    return out + "\"";
}

std::string json_stats(const FrameStats& stats) {
    char text[160];
    std::snprintf(text, sizeof(text),
                  "{\"media\": %.2f, \"min\": %.2f, \"p50\": %.2f, \"p95\": %.2f, \"max\": %.2f}",
                  stats.mean, stats.min, stats.p50, stats.p95, stats.max);
    return text;
}

bool write_report(const std::string& path, const AppOptions& options, const WorldSource& source,
                  const std::vector<SceneResult>& results) {
    std::ofstream file(path);
    file << "{\n"
         << "  \"jogo\": " << json_string(std::string(kGameName) + " " + kGameVersion) << ",\n"
         << "  \"resolucao\": \"" << options.width << "x" << options.height << "\",\n"
         << "  \"escala_da_cena\": " << options.scale_percent << ",\n"
         << "  \"gpu\": " << json_string((const char*)glGetString(kGlRenderer)) << ",\n"
         << "  \"opengl\": " << json_string((const char*)glGetString(kGlVersion)) << ",\n";
    if (source.generated) {
        file << "  \"semente\": " << source.generated->seed << ",\n"
             << "  \"geracao_mundo_ms\": " << (long long)source.generation_ms << ",\n";
    } else {
        file << "  \"save\": " << json_string(source.save_path) << ",\n";
    }
    file << "  \"hud\": " << (options.no_hud ? "false" : "true") << ",\n"
         << "  \"cenas\": [\n";
    for (size_t i = 0; i < results.size(); ++i) {
        const SceneResult& result = results[i];
        file << "    {\"nome\": " << json_string(result.name);
        if (result.error.empty()) {
            file << ", \"ok\": true, \"aquecimento_passos\": " << result.warmup_steps
                 << ", \"quadros_medidos\": " << result.measured_frames
                 << ", \"cpu_ms\": " << json_stats(result.cpu)
                 << ", \"total_ms\": " << json_stats(result.total);
            if (result.jump.max > 0.0)
                file << ", \"diferenca_entre_quadros\": " << json_stats(result.jump) << ", \"maior_salto\": " << result.worst_jump;
            char gfx_ms[320];
            std::snprintf(gfx_ms, sizeof(gfx_ms),
                          ", \"sombra_cpu_ms\": %.2f, \"sombra_gpu_ms\": %.2f, \"cena_gpu_ms\": %.2f, \"pos_gpu_ms\": %.2f",
                          result.gfx.shadow_cpu, result.gfx.shadow_gpu, result.gfx.scene_gpu, result.gfx.post_gpu);
            file << gfx_ms;
            const terrain::Cost& g = result.ground;
            std::snprintf(gfx_ms, sizeof(gfx_ms),
                          ", \"solo\": {\"cpu\": %.2f, \"sombra_solo\": %.2f, \"sombra_pedras\": %.2f, \"solo\": %.2f, \"pedras\": %.2f, \"agua\": %.2f, \"memoria_mb\": %.0f}",
                          g.cpu, g.shadow_ground, g.shadow_rocks, g.ground, g.rocks, g.water, g.memory);
            file << gfx_ms;
            std::snprintf(gfx_ms, sizeof(gfx_ms), ", \"plantas\": {\"gpu_sem\": %.2f, \"gpu_com\": %.2f, \"cpu_sem\": %.2f, \"cpu_com\": %.2f, \"triangulos\": %d, \"sombra\": %.2f, \"passe\": %.2f, \"cpu\": %.2f}",
                          result.plants.gpu_without, result.plants.gpu_with, result.plants.cpu_without, result.plants.cpu_with, result.plants.triangles, g.shadow_plants, g.plants, g.plants_cpu);
            file << gfx_ms;
        } else {
            file << ", \"ok\": false, \"erro\": " << json_string(result.error);
        }
        file << "}" << (i + 1 < results.size() ? "," : "") << "\n";
    }
    file << "  ]\n}\n";
    return file.good();
}

bool select_scenes(const AppOptions& options, std::vector<VerifyScene>& out) {
    if (options.scenes.empty()) {
        out = verify_scenes();
        return true;
    }
    for (const std::string& name : options.scenes) {
        const auto& all = verify_scenes();
        auto found = std::find_if(all.begin(), all.end(),
                                  [&](const VerifyScene& scene) { return name == scene.name; });
        if (found == all.end()) {
            std::fprintf(stderr, "cena inexistente: %s (use --list)\n", name.c_str());
            return false;
        }
        out.push_back(*found);
    }
    return true;
}

// Uma pasta de dados so' desta verificacao. Os JSON que sobraram de uma execucao anterior saem antes,
// senao a mesma cena dependeria do que foi salvo nela.
bool use_isolated_data_dir(const std::string& out_dir) {
    const std::string data_dir = out_dir + "_dados_verificacao";
    if (!set_user_data_dir(data_dir)) return false;
    std::error_code ignored;
    for (const auto& entry : std::filesystem::directory_iterator(data_dir, ignored)) {
        if (entry.path().extension() == ".json") std::filesystem::remove(entry.path(), ignored);
    }
    return true;
}

bool open_hidden_window(const AppOptions& options) {
    SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags(FLAG_WINDOW_HIDDEN | FLAG_WINDOW_UNDECORATED | FLAG_WINDOW_UNFOCUSED);
    InitWindow(options.width, options.height, kGameName);
    if (!IsWindowReady()) {
        std::fprintf(stderr, "nao foi possivel abrir a janela com OpenGL 3.3\n");
        return false;
    }
    if (GetRenderWidth() != options.width || GetRenderHeight() != options.height) {
        std::fprintf(stderr, "o Windows limitou a janela a %dx%d (pedido: %dx%d)\n", GetRenderWidth(),
                     GetRenderHeight(), options.width, options.height);
        return false;
    }
    return true;
}

}  // namespace

void list_verify_scenes() {
    for (const VerifyScene& scene : verify_scenes()) std::printf("%-26s %s\n", scene.name, scene.shows);
}

int run_verify_mode(const AppOptions& requested) {
    std::vector<VerifyScene> scenes;
    if (!select_scenes(requested, scenes)) return 2;

    AppOptions options = requested;
    std::error_code error;
    std::filesystem::create_directories(options.out_dir, error);
    options.out_dir = std::filesystem::absolute(options.out_dir, error).string() + "\\";
    if (error || (!user_data_dir_is_custom() && !use_isolated_data_dir(options.out_dir))) {
        std::fprintf(stderr, "nao foi possivel usar a pasta %s\n", options.out_dir.c_str());
        return 1;
    }

    if (!open_hidden_window(options)) return 1;
    block_saving();
    g_hide_hud = options.no_hud;
    g_capture_scale = (float)options.scale_percent / 100.0f;
    load_game_systems(false);
    session_state_capture();

    WorldSource source;
    source.save_path = options.load_path;
    if (source.save_path.empty()) {
        const auto start = Clock::now();
        source.generated = std::make_unique<World>(kWorldWidth, kWorldHeight,
                                                   options.has_seed ? options.seed : kDefaultSeed);
        source.generation_ms = elapsed_ms(start, Clock::now());
        std::printf("mundo %u gerado em %.1f s\n", source.generated->seed, source.generation_ms / 1000.0);
    }

    std::vector<SceneResult> results;
    int failures = 0;
    for (const VerifyScene& scene : scenes) {
        const SceneResult result = run_scene(scene, source, options);
        if (result.error.empty()) {
            std::printf("%-26s %6.1f ms por quadro (p95 %.1f)\n", scene.name, result.total.mean, result.total.p95);
        } else {
            ++failures;
            std::fprintf(stderr, "%-26s FALHOU: %s\n", scene.name, result.error.c_str());
        }
        std::fflush(stdout);
        results.push_back(result);
    }

    if (!write_report(options.out_dir + "report.json", options, source, results)) {
        std::fprintf(stderr, "nao foi possivel gravar o report.json\n");
        ++failures;
    }
    unload_game_systems();
    return failures == 0 ? 0 : 1;
}
