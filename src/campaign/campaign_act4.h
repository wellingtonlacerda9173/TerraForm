#pragma once

// O Ato IV por dentro: os farois (campaign_beacons.cpp), a Sementeira (campaign_plant.cpp), a chuva com as capsulas
// (campaign_rain.cpp) e o desenho de tudo (campaign_act4_draw.cpp). O que persiste mora em Progress (campaign.h).

#include "campaign/campaign_state.h"

namespace campaign {

constexpr int kBeaconMission = 11, kPlantMission = 12, kRainMission = 13;

// Vale todo quadro, inclusive em jogo livre: o planeta continua verde depois dos creditos.
void prepare_act_four();                   // da' lugar 'a Sementeira e aos farois, uma vez por mundo
void update_act_four(float dt);
void draw_act_four(gfx::Pass pass);
void act_four_lights(std::vector<Light2D>& out);
void act_four_obstacles(std::vector<Obstacle>& out);

// ---- Farois ----
constexpr int kBeacons = 3;
constexpr float kBeaconOpenSeconds = 4.2f;      // do nucleo encaixado 'a lampada acesa
constexpr float kBeaconAirSeconds = 45.0f;      // quanto cada farol leva para mudar o ar
constexpr float kAirPerBeacon = 7.0f, kCo2PerBeacon = 3.0f;
Site beacon_site(int index);
bool beacon_lit(int index);
int beacons_lit();
Site last_beacon();                        // o ultimo que acendeu: e' o que se defende
bool defending_beacon();
void place_triangle();                     // campaign_beacons.cpp: move Site::Seeder e os farois
void light_beacon(Site where);
bool guard_beacon(float dt);               // na defesa; falso = o jogador esta' longe demais (hold_post)
void update_beacons(float dt);

// ---- Sementeira ----
// O lugar gravado fica dentro da camara; a porta e a arena ficam do lado da base.
constexpr float kGateFront = 4.5f, kArenaFront = 38.0f, kArenaFlat = 31.0f;
constexpr float kPlantSeconds = 60.0f;          // regra do projeto: o planeta muda em ~60 s, 'a vista
constexpr int kPetals = 4;
constexpr float kPetalHeight = 4.4f, kPetalFallSeconds = 0.9f;
struct Petal { float x, z, yaw; };         // `yaw`: para onde olha a face concava, a de quem se esconde
Petal arena_petal(int index);
Vec2 arena_center();
bool gate_open();
void raise_petals();                       // a luta recomeca com todas de pe'
void start_plant();
void update_plant(float dt);

// ---- Chuva e capsulas ----
constexpr int kPodGroups = 26, kPodsPerGroup = 12;       // 312
constexpr float kLandingSeconds = 80.0f;
constexpr float kPodRest = 0.6f;                         // do chao ao ponto que pod_at() da' para uma pousada
// `from`: por onde vinha ha' pouco; `burn`: forca do freio, 0 = pousada; `above`: metros ate' o chao.
struct Pod { Vec3 at, from; float burn, above; };
void call_pods();
void update_rain(float dt);
bool pod_at(int index, Pod& out);          // falso = ainda nao apontou no ceu
void forget_landings();                    // mundo novo: os lugares de pouso saem de novo
void watch_the_sky(float t, float dt);     // a camera das cenas finais

}  // namespace campaign
