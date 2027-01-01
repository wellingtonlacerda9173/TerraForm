#pragma once

// O Ato III por dentro: degelo (campaign_thaw.cpp), ninhos (campaign_nest.cpp), vulcao (campaign_volcano.cpp) e o
// desenho dos tres (campaign_act3_draw.cpp). O que persiste mora em Progress (campaign.h).

#include "campaign/campaign_state.h"

#include <string>
#include <vector>

struct World;

namespace campaign {

constexpr int kThawMission = 8, kNestMission = 9, kFireMission = 10;

// Vale todo quadro, inclusive em jogo livre: o rio acaba de correr e o vulcao de se acalmar depois da missao.
void update_act_three(float dt);
void draw_act_three(gfx::Pass pass);
void act_three_lights(std::vector<Light2D>& out);
void act_three_obstacles(std::vector<Obstacle>& out);
void prepare_act_three();                  // sonda no gelo e chao dos lugares, uma vez por mundo; esquece o mundo anterior
bool escaped(const Step& step);            // StepKind::Escape terminou
std::string escape_counter(const Step& step);      // "faltam 40 m", "explode em 9 s"
bool act_three_calm();                     // falso = perigo que um ponto de controle nao pode guardar

// Sorteio fixo por lugar: o mesmo mundo racha sempre do mesmo jeito.
float place_hash(int a, int b);

// ---- Degelo ----
// Regra do projeto: o planeta muda em ~60 s, 'a vista.
constexpr float kMeltGrace = 6.0f, kMeltSpread = 56.0f, kThawSeconds = 80.0f, kFloeSeconds = 200.0f;
constexpr float kRiverFrom = 12.0f, kRiverSeconds = 58.0f;
void forget_lake();
void start_thaw();
void update_thaw(float dt);
void probe_hit(int damage);                // uma criatura acertou a sonda
bool on_lake(float x, float z);            // dentro da margem, congelado ou nao
bool lake_solid(float x, float z);         // ainda e' gelo aqui
float lake_height();                       // altura do gelo, em metros
struct Crack { float x0, z0, x1, z1, width, away; };
const std::vector<Crack>& lake_cracks();   // `away`: metros da sonda ate' ela, seguindo a rachadura
struct Floe { float x, z, size, turn, freed; };
const std::vector<Floe>& lake_floes();     // os pedacos que sobram boiando a partir do segundo `freed`
std::vector<RiverNode> trace_river(SitePos probe);     // termina a busca comecada por update_thaw(); vazio = nao ha' por onde
int river_front();                         // ate' que metro do rio a agua ja' chegou

float river_foam_y(const RiverNode& node);   // altura, em metros, da espuma sobre aquele trecho

// ---- Ninhos ----
constexpr int kNests = 4;
constexpr float kFuseSeconds = 12.0f, kSmokeSeconds = 45.0f;
struct NestSpot { float x, z, turn; };
NestSpot nest_spot(int index);
bool nest_down(int index);
void plant_charge();
void update_nests(float dt);

// ---- Vulcao ----
constexpr float kEruptionSeconds = 100.0f;
void forget_crater();
void take_core();
void update_volcano(float dt);
float crater_heat();                       // 0..1: quanto o ar queima onde o jogador esta'
SitePos place_on_rim(SitePos old);         // a borda mais perto da lava a que se chega andando
bool crater_center(float& x, float& z);    // o meio do lago de lava; falso = mundo sem vulcao
constexpr float kBombFlight = 2.6f, kBombRadius = 2.4f, kBombGlow = 1.2f;
struct Bomb { float x, z, from_x, from_y, from_z, time; };
const std::vector<Bomb>& lava_bombs();

}  // namespace campaign
