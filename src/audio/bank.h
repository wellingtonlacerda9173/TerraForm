#pragma once

#include "audio/ear.h"

#include <array>
#include <atomic>
#include <string>
#include <thread>
#include <vector>

// Os sons curtos e os lacos: que arquivo, em que grupo, a que alcance. Carrega em segundo plano.
namespace audio {

enum class Sfx : uint8_t {
    StepSand, StepRock, StepIce, StepMetal, StepWater, StepGrass,
    LandSoft, LandHard, JetStart, Breath, Gasp, Heart,
    ToolHit, RockBreak, RockFall, MetalHit, MetalBreak, IceCrack, Build, BuildDone, Airlock,
    Laser1, Laser2, Laser3, LaserCharged, LaserHit,
    CreatureStep, CreatureAlert, CreatureAttack, CreatureHitSoft, CreatureHitHard, CreatureHitWeak, CreatureDeath,
    CreatureHowl, GuardianRoar, GuardianStep, Hurt,
    RoverStart, RoverStop, RoverBrake, RoverCrash, RoverLow,
    Explosion, Rumble, Thunder, Steam, Spark, Splash, Gust, FuseBeep,
    UiFocus, UiConfirm, UiBack, UiDenied, UiWarning, UiMissionNew, UiMissionDone, UiCheckpoint, UiScan, Radio,
    Count
};

struct SfxInfo {
    Sfx id;
    const char* file;           // em assets/sounds, sem extensao; com variacoes, sem o numero
    int variations;             // 1 = arquivo unico; mais = file_1, file_2...
    Bus bus;
    float gain;
    float jitter;               // quanto o tom varia a cada toque, para os dois lados
    Reach reach;
    int limit;                  // quantos do mesmo ao mesmo tempo
    float gap;                  // segundos minimos entre dois toques
    int priority;               // com as vozes cheias, sai o de menor prioridade
};
const SfxInfo& info(Sfx sound);

enum class Loop : uint8_t {
    WindLow, WindHigh, Storm, RainSoft, RainHard, Water, River, Lava, Volcano,
    BaseHum, Machine, Night, Alive,
    Jet, Drill, Charge, Suit,
    RoverIdle, RoverRun, RoverRoll,
    Count
};
struct LoopInfo {
    Loop id;
    const char* file;
    Bus bus;
    float gain;
};
const LoopInfo& info(Loop loop);

std::string sound_path(const std::string& file);            // assets/sounds/<file>.ogg
std::vector<std::string> all_files();                       // todo arquivo que as tabelas citam, musica inclusive

class Bank {
public:
    ~Bank() { unload(); }
    void load();                                            // espera terminar
    void load_in_background();
    bool ready() const { return m_ready; }
    void unload();                                          // so' com o mixer ja' limpo

    const Clip* clip(Sfx sound, int variation) const;       // nullptr = ainda nao carregou, ou falta o arquivo
    const Clip* clip(Loop loop) const;
    int loaded() const;
    size_t bytes() const;

private:
    std::array<std::vector<Clip>, (size_t)Sfx::Count> m_sfx;
    std::array<Clip, (size_t)Loop::Count> m_loops;
    std::atomic<bool> m_ready{false}, m_cancel{false};
    std::thread m_loader;
};

}  // namespace audio
