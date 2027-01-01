#pragma once

// As missoes como dados. Quem executa e' campaign.cpp; aqui so' se diz o que ha' para fazer, onde e o
// que se ouve. Para acrescentar uma missao: mais um item em missions() (campaign_data.cpp).

#include "blocks.h"
#include "creatures.h"   // EnemyType

#include <cstdint>
#include <vector>

namespace campaign {

// Lugares do mundo. A ordem vai para o save: lugar novo entra no fim.
enum class Site : uint8_t {
    None, Base, Panel, Supplies,
    Lander, Weapon, Ice, Cargo, Aurora, AuroraCrate, Post1, Post2, Post3,
    Peak, Vesper, Fissure1, Fissure2, Fissure3, Ruins, FrozenLake, Nest, Volcano,
    Lighthouse1, Lighthouse2, Lighthouse3, Seeder,
    Obelisk1, Obelisk2, Obelisk3, VesperLab,
    CoreStand,
    Count
};
constexpr int kSiteCount = (int)Site::Count;
static_assert(kSiteCount <= 32);             // Progress::used guarda um bit por lugar

enum class StepKind : uint8_t {
    GoTo, Interact, Collect, Build, Kill, Defend, Protect, Drive, Choose, Boss, Scene,
    Escape,         // sair de um perigo que ja' comecou (campaign_act3.h)
    Credits         // a tela final (ui/final_screen.cpp)
};

enum class Voice : uint8_t { Lia, Helena, Aurora };
struct Line { Voice voice; const char* text; };

struct Squad { EnemyType type; int count; };
using Wave = std::vector<Squad>;

struct Option { const char* label; const char* detail; };

// O que o fim de uma etapa muda no jogo.
enum class Effect : uint8_t {
    None, GivePistol, LightBase, GiveIceKit, GiveBuildKit, FixSuit, TakeBlackBox, GivePostParts, LightPost, PistolMk2,
    AlignAntenna, RevealRegion, MeetHelena, TakeLabData, HelenaHome, GiveComponents, Detonate, FindRuins, TakeSeed,
    Thaw, PlantCharge, PistolMk3, TakeCore, ThermalSuit,
    TakeBeacons, LightBeacon, StartPlant, CallPods
};

// Relogio do ceu durante a etapa, em fracao do dia. O Ato I inteiro e' um dia so': a etapa diz entre que
// horas ele fica, e o sol espera o jogador em vez de o contrario.
struct Sky {
    float from = -1.0f, to = -1.0f;
    float seconds = 0.0f;                // 0 = devagar; senao, atravessa a faixa neste tempo
    bool countdown = false;              // o rastreador mostra quanto falta
};

struct Step {
    StepKind kind;
    const char* text;                    // o que, onde e por que, numa linha
    Site site = Site::None;
    int count = 1;                       // lugares seguidos a partir de `site`, itens ou abates
    float radius = 3.0f;                 // a que distancia o lugar conta
    float seconds = 0.0f;                // de segurar E, de resistir ou entre ondas
    const char* action = "";             // "Religar a energia"
    Block block = Block::Air;            // coletar e construir
    bool early = false;                  // pode ser feita antes da hora
    std::vector<Wave> waves;
    std::vector<Line> lines, after;      // ao comecar e ao terminar
    Option options[2] = {};
    Effect effect = Effect::None;
    Sky sky;
    Site leave = Site::None;             // ir ate': tambem termina ao se afastar `leave_by` m deste lugar
    float leave_by = 0.0f;
    bool checkpoint = true;
    int chosen = -1;                     // so' existe para quem escolheu esta opcao na missao
    bool ordered = false;                // interagir na ordem certa; errar recomeca a sequencia
    bool by_scanner = false;             // o marcador so' aparece quando o jogador usa o scanner

    // Encadeados na tabela.
    Step& say(Voice v, const char* t) { lines.push_back({v, t}); return *this; }
    Step& then(Voice v, const char* t) { after.push_back({v, t}); return *this; }
    Step& gives(Effect e) { effect = e; return *this; }
    Step& at(float from, float to, float in = 0.0f) { sky = {from, to, in, false}; return *this; }
    Step& nightfall(float from, float to, float in) { sky = {from, to, in, true}; return *this; }
    Step& leaving(Site s, float by) { leave = s; leave_by = by; return *this; }
    Step& anytime() { early = true; return *this; }
    Step& unsaved() { checkpoint = false; return *this; }
    Step& if_chose(int option) { chosen = option; return *this; }
    Step& in_order() { ordered = true; return *this; }
    Step& scanned() { by_scanner = true; return *this; }
};

struct Reward { const char* icon; const char* text; };

struct Mission {
    int act;
    const char* title;
    const char* goal;                    // subtitulo do anuncio
    bool ready;                          // false: escrita, mas depende de sistema que ainda nao existe
    const char* needs;                   // o que falta para ficar pronta
    std::vector<Reward> rewards;
    std::vector<Step> steps;
    Effect done = Effect::None;          // ao concluir, seja qual for a ultima etapa
};

const std::vector<Mission>& missions();

const char* site_name(Site s);
const char* site_icon(Site s);           // nome em assets/ui/icons.json
float site_top(Site s);                  // altura do objeto que marca o lugar, em metros; 0 = so' o chao

}  // namespace campaign
