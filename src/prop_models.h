#pragma once

#include "anim/skeleton.h"
#include "gfx/model.h"

#include <initializer_list>
#include <vector>

// Objetos de engenharia (base, módulos, equipamento, destroços, rover), desenhados pelo nome do arquivo em
// assets/models/props/. Uso, uma vez por passe:
//
//     PropPlace at = prop_place({x, y, z}, giro);          // frente do modelo (+Z) em (sen giro, cos giro)
//     at.look.glow = tem_energia ? 1.0f : 0.0f;
//     prop_draw(pass, "mod_generator", at, {{"fan", {0, 0, angulo}}});
//
// Cuida de corte pela câmera e de nível de detalhe. GLB que não carrega vai para o log, e no lugar dele sai uma
// caixa cinza do tamanho da peça: o jogo segue e nada que tem colisão fica invisível.

// Parte móvel do modelo: giro em graus e deslocamento em metros, nos eixos do próprio modelo.
struct PropPart {
    const char* bone;
    Vector3 degrees{};
    Vector3 shift{};
};

constexpr Vector3 kPropHidden{0.0f, -1000.0f, 0.0f};   // deslocamento que tira a parte de vista

struct PropPlace {
    anim::Joint at;                         // origem do modelo no mundo
    float scale = 1.0f;
    gfx::ModelLook look;                    // poeira na parte baixa, gelo, fuligem, brilho das luzes e janelas
    float built = 1.0f;                     // em obra: quanto da altura já está de pé
};
PropPlace prop_place(Vector3 position, float yaw = 0.0f);

void props_load();
void props_unload();

// Modelo com vidro transparente tem um segundo arquivo, <nome>_glass, que sai sozinho no passe transparente.
void prop_draw(gfx::Pass pass, const char* name, const PropPlace& place, std::initializer_list<PropPart> parts = {});

// Encaixe do modelo no mundo; falso se o modelo ou o encaixe não existir.
bool prop_socket(const char* name, const char* socket, const PropPlace& place, anim::Joint& out);

// O que o jogo usa e o tamanho de cada um (m), para a caixa de reserva e para os testes.
struct PropInfo {
    const char* name;
    Vector3 size;
    int triangles;                          // limite do nível de perto
};
const std::vector<PropInfo>& prop_list();

// Modelos parados no mundo só para fotografar (modo de verificação).
struct PropStatue {
    const char* name;
    PropPlace place;
};
extern std::vector<PropStatue> g_prop_statues;
void prop_statues_draw(gfx::Pass pass);
