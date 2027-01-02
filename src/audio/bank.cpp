#include "audio/bank.h"

#include "audio/music.h"
#include "user_paths.h"

#include <array>
#include <exception>

namespace audio {

namespace {

constexpr Reach kSelf{1.0f, 2.0f};              // colado no jogador: o alcance nao e' usado
constexpr Bus kFx = Bus::Effects, kUi = Bus::Interface, kAmb = Bus::Ambience;

// Os volumes ja' vem iguais do arquivo (tools/audio): `gain` e' so' o lugar de cada um na mistura.
constexpr std::array<SfxInfo, (size_t)Sfx::Count> kSfx = {{
    {Sfx::StepSand, "step_sand", 6, kFx, 0.70f, 0.07f, kSelf, 3, 0.09f, 3},
    {Sfx::StepRock, "step_rock", 6, kFx, 0.70f, 0.07f, kSelf, 3, 0.09f, 3},
    {Sfx::StepIce, "step_ice", 4, kFx, 0.70f, 0.08f, kSelf, 3, 0.09f, 3},
    {Sfx::StepMetal, "step_metal", 4, kFx, 0.65f, 0.06f, kSelf, 3, 0.09f, 3},
    {Sfx::StepWater, "step_water", 5, kFx, 0.75f, 0.08f, kSelf, 3, 0.09f, 3},
    {Sfx::StepGrass, "step_grass", 4, kFx, 0.65f, 0.08f, kSelf, 3, 0.09f, 3},
    {Sfx::LandSoft, "land_soft", 2, kFx, 0.70f, 0.06f, kSelf, 1, 0.20f, 5},
    {Sfx::LandHard, "land_hard", 2, kFx, 0.95f, 0.05f, kSelf, 1, 0.20f, 6},
    {Sfx::JetStart, "jet_start", 1, kFx, 0.60f, 0.05f, kSelf, 1, 0.15f, 5},
    {Sfx::Breath, "breath", 3, kFx, 0.40f, 0.05f, kSelf, 1, 0.50f, 4},
    {Sfx::Gasp, "gasp", 2, kFx, 0.60f, 0.05f, kSelf, 1, 0.50f, 6},
    {Sfx::Heart, "heart", 1, kFx, 0.60f, 0.02f, kSelf, 1, 0.30f, 6},
    {Sfx::ToolHit, "tool_hit", 4, kFx, 0.55f, 0.08f, {4.0f, 40.0f}, 3, 0.06f, 4},
    {Sfx::RockBreak, "rock_break", 4, kFx, 0.80f, 0.07f, {5.0f, 60.0f}, 3, 0.05f, 5},
    {Sfx::RockFall, "rock_fall", 4, kFx, 0.70f, 0.08f, {6.0f, 80.0f}, 3, 0.10f, 4},
    {Sfx::MetalHit, "metal_hit", 4, kFx, 0.65f, 0.07f, {5.0f, 60.0f}, 3, 0.06f, 4},
    {Sfx::MetalBreak, "metal_break", 3, kFx, 0.85f, 0.06f, {6.0f, 80.0f}, 2, 0.10f, 5},
    {Sfx::IceCrack, "ice_crack", 4, kFx, 0.85f, 0.10f, {10.0f, 140.0f}, 3, 0.08f, 5},
    {Sfx::Build, "build", 3, kFx, 0.65f, 0.05f, {5.0f, 50.0f}, 2, 0.08f, 5},
    {Sfx::BuildDone, "build_done", 1, kFx, 0.70f, 0.02f, {8.0f, 70.0f}, 2, 0.20f, 6},
    {Sfx::Airlock, "airlock", 1, kFx, 0.50f, 0.03f, {6.0f, 40.0f}, 1, 0.50f, 6},
    {Sfx::Laser1, "laser_1", 1, kFx, 0.42f, 0.04f, kSelf, 4, 0.04f, 6},
    {Sfx::Laser2, "laser_2", 1, kFx, 0.46f, 0.04f, kSelf, 4, 0.04f, 6},
    {Sfx::Laser3, "laser_3", 1, kFx, 0.50f, 0.04f, kSelf, 4, 0.04f, 6},
    {Sfx::LaserCharged, "laser_charged", 1, kFx, 0.46f, 0.03f, kSelf, 2, 0.10f, 7},
    {Sfx::LaserHit, "laser_hit", 3, kFx, 0.42f, 0.09f, {6.0f, 70.0f}, 4, 0.03f, 4},
    {Sfx::CreatureStep, "creature_step", 4, kFx, 0.55f, 0.10f, {4.0f, 34.0f}, 4, 0.05f, 2},
    {Sfx::CreatureAlert, "creature_alert", 3, kFx, 0.65f, 0.09f, {8.0f, 70.0f}, 3, 0.15f, 7},
    {Sfx::CreatureAttack, "creature_attack", 3, kFx, 0.75f, 0.08f, {7.0f, 60.0f}, 3, 0.08f, 7},
    {Sfx::CreatureHitSoft, "creature_hit_soft", 4, kFx, 0.50f, 0.09f, {7.0f, 70.0f}, 4, 0.03f, 5},
    {Sfx::CreatureHitHard, "creature_hit_hard", 4, kFx, 0.50f, 0.09f, {7.0f, 70.0f}, 4, 0.03f, 5},
    {Sfx::CreatureHitWeak, "creature_hit_weak", 3, kFx, 0.65f, 0.07f, {8.0f, 90.0f}, 3, 0.03f, 6},
    {Sfx::CreatureDeath, "creature_death", 4, kFx, 0.75f, 0.08f, {8.0f, 80.0f}, 3, 0.08f, 7},
    {Sfx::CreatureHowl, "creature_howl", 2, kFx, 0.95f, 0.05f, {20.0f, 220.0f}, 2, 0.60f, 8},
    {Sfx::GuardianRoar, "guardian_roar", 2, kFx, 1.00f, 0.04f, {30.0f, 260.0f}, 2, 0.60f, 9},
    {Sfx::GuardianStep, "guardian_step", 3, kFx, 1.00f, 0.06f, {16.0f, 160.0f}, 3, 0.08f, 8},
    {Sfx::Hurt, "hurt", 3, kFx, 0.85f, 0.06f, kSelf, 2, 0.12f, 9},
    {Sfx::RoverStart, "rover_start", 1, kFx, 0.45f, 0.02f, kSelf, 1, 0.50f, 7},
    {Sfx::RoverStop, "rover_stop", 1, kFx, 0.40f, 0.02f, kSelf, 1, 0.50f, 7},
    {Sfx::RoverBrake, "rover_brake", 2, kFx, 0.55f, 0.06f, kSelf, 1, 0.70f, 5},
    {Sfx::RoverCrash, "rover_crash", 3, kFx, 0.95f, 0.06f, kSelf, 2, 0.15f, 8},
    {Sfx::RoverLow, "rover_low", 1, kUi, 0.55f, 0.0f, kSelf, 1, 2.00f, 7},
    {Sfx::Explosion, "explosion", 3, kFx, 1.00f, 0.06f, {30.0f, 400.0f}, 3, 0.10f, 9},
    {Sfx::Rumble, "rumble", 2, kFx, 0.85f, 0.06f, {40.0f, 400.0f}, 2, 0.60f, 6},
    {Sfx::Thunder, "thunder", 3, kAmb, 0.90f, 0.06f, kSelf, 2, 3.00f, 7},
    {Sfx::Steam, "steam", 2, kFx, 0.55f, 0.08f, {5.0f, 40.0f}, 3, 0.15f, 3},
    {Sfx::Spark, "spark", 3, kFx, 0.60f, 0.10f, {5.0f, 45.0f}, 3, 0.06f, 3},
    {Sfx::Splash, "splash", 3, kFx, 0.75f, 0.08f, {5.0f, 50.0f}, 3, 0.10f, 5},
    {Sfx::Gust, "gust", 3, kAmb, 0.60f, 0.06f, kSelf, 2, 2.00f, 2},
    {Sfx::FuseBeep, "fuse_beep", 1, kFx, 0.45f, 0.0f, {12.0f, 80.0f}, 1, 0.20f, 8},
    {Sfx::UiFocus, "ui_focus", 1, kUi, 0.30f, 0.02f, kSelf, 2, 0.03f, 8},
    {Sfx::UiConfirm, "ui_confirm", 1, kUi, 0.50f, 0.01f, kSelf, 2, 0.05f, 9},
    {Sfx::UiBack, "ui_back", 1, kUi, 0.45f, 0.01f, kSelf, 2, 0.05f, 9},
    {Sfx::UiDenied, "ui_denied", 1, kUi, 0.50f, 0.01f, kSelf, 1, 0.20f, 9},
    {Sfx::UiWarning, "ui_warning", 1, kUi, 0.60f, 0.0f, kSelf, 1, 3.50f, 9},
    {Sfx::UiMissionNew, "ui_mission_new", 1, kUi, 0.60f, 0.0f, kSelf, 1, 1.00f, 9},
    {Sfx::UiMissionDone, "ui_mission_done", 1, kUi, 0.65f, 0.0f, kSelf, 1, 1.00f, 9},
    {Sfx::UiCheckpoint, "ui_checkpoint", 1, kUi, 0.45f, 0.0f, kSelf, 1, 1.00f, 9},
    {Sfx::UiScan, "ui_scan", 1, kUi, 0.55f, 0.0f, kSelf, 1, 0.30f, 8},
    {Sfx::Radio, "radio", 2, kUi, 0.50f, 0.03f, kSelf, 1, 0.40f, 9},
}};

constexpr std::array<LoopInfo, (size_t)Loop::Count> kLoopTable = {{
    {Loop::WindLow, "loop_wind_low", kAmb, 0.95f},
    {Loop::WindHigh, "loop_wind_high", kAmb, 0.75f},
    {Loop::Storm, "loop_storm", kAmb, 1.20f},
    {Loop::RainSoft, "loop_rain_soft", kAmb, 0.80f},
    {Loop::RainHard, "loop_rain_hard", kAmb, 1.00f},
    {Loop::Water, "loop_water", kAmb, 0.80f},
    {Loop::River, "loop_river", kAmb, 0.90f},
    {Loop::Lava, "loop_lava", kAmb, 0.85f},
    {Loop::Volcano, "loop_volcano", kAmb, 1.20f},
    {Loop::BaseHum, "loop_base", kAmb, 0.45f},
    {Loop::Machine, "loop_machine", kAmb, 0.60f},
    {Loop::Night, "loop_night", kAmb, 0.45f},
    {Loop::Alive, "loop_alive", kAmb, 0.55f},
    {Loop::Jet, "loop_jet", kFx, 0.85f},
    {Loop::Drill, "loop_drill", kFx, 0.70f},
    {Loop::Charge, "loop_charge", kFx, 0.65f},
    {Loop::Suit, "loop_suit", kFx, 0.16f},
    {Loop::RoverIdle, "loop_rover_idle", kFx, 0.75f},
    {Loop::RoverRun, "loop_rover_run", kFx, 1.00f},
    {Loop::RoverRoll, "loop_rover_roll", kFx, 0.90f},
}};

// A linha de cada som tem de estar no lugar do proprio numero.
template <class Table>
constexpr bool in_order(const Table& table) {
    for (size_t i = 0; i < table.size(); ++i)
        if ((size_t)table[i].id != i) return false;
    return true;
}
static_assert(in_order(kSfx) && in_order(kLoopTable));

std::string file_of(const SfxInfo& about, int variation) {
    return about.variations > 1 ? std::string(about.file) + "_" + std::to_string(variation + 1) : about.file;
}

// Roda na linha de carga, onde uma excecao solta fecha o jogo: o arquivo que falhar fica mudo, e os outros carregam.
void load_clip(const std::string& file, Clip& out) {
    const char* why = "ausente ou estragado";
    try {
        if (decode(read_file(sound_path(file)), out)) return;
    } catch (const std::exception&) {
        why = "não coube na memória";
    }
    out = Clip{};
    log_line("som %s fica mudo: %s", file.c_str(), why);
}

}  // namespace

const SfxInfo& info(Sfx sound) { return kSfx[(size_t)sound]; }
const LoopInfo& info(Loop loop) { return kLoopTable[(size_t)loop]; }

std::string sound_path(const std::string& file) { return exe_dir() + "assets/sounds/" + file + ".ogg"; }

std::vector<std::string> all_files() {
    std::vector<std::string> files;
    for (const SfxInfo& about : kSfx)
        for (int v = 0; v < about.variations; ++v) files.push_back(file_of(about, v));
    for (const LoopInfo& about : kLoopTable) files.push_back(about.file);
    for (const Track& track : tracks()) files.push_back(std::string("music/") + track.file);
    return files;
}

void Bank::load() {
    for (const SfxInfo& about : kSfx) {
        std::vector<Clip>& clips = m_sfx[(size_t)about.id];
        clips.assign((size_t)about.variations, {});
        for (int v = 0; v < about.variations && !m_cancel; ++v) load_clip(file_of(about, v), clips[(size_t)v]);
    }
    for (const LoopInfo& about : kLoopTable)
        if (!m_cancel) load_clip(about.file, m_loops[(size_t)about.id]);
    m_ready = !m_cancel;
}

void Bank::load_in_background() {
    unload();
    m_loader = std::thread([this] { load(); });
}

void Bank::unload() {
    m_cancel = true;
    if (m_loader.joinable()) m_loader.join();
    m_cancel = false;
    m_ready = false;
    for (auto& clips : m_sfx) std::vector<Clip>().swap(clips);
    for (Clip& clip : m_loops) clip = Clip{};
}

const Clip* Bank::clip(Sfx sound, int variation) const {
    if (!m_ready) return nullptr;
    const std::vector<Clip>& clips = m_sfx[(size_t)sound];
    return variation < (int)clips.size() && clips[(size_t)variation].frames > 0 ? &clips[(size_t)variation] : nullptr;
}

const Clip* Bank::clip(Loop loop) const {
    return m_ready && m_loops[(size_t)loop].frames > 0 ? &m_loops[(size_t)loop] : nullptr;
}

int Bank::loaded() const {
    int count = 0;
    if (!m_ready) return 0;
    for (const auto& clips : m_sfx)
        for (const Clip& clip : clips) count += clip.frames > 0;
    for (const Clip& clip : m_loops) count += clip.frames > 0;
    return count;
}

size_t Bank::bytes() const {
    size_t total = 0;
    if (!m_ready) return 0;
    for (const auto& clips : m_sfx)
        for (const Clip& clip : clips) total += clip.samples.size()*sizeof(int16_t);
    for (const Clip& clip : m_loops) total += clip.samples.size()*sizeof(int16_t);
    return total;
}

}  // namespace audio
