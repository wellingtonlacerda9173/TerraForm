#pragma once

#include "blocks.h"

#include <array>
#include <string>

// ============= Inventory / Crafting =============
// Extracted verbatim from main.cpp (original lines ~255-258, 1729-1740, 1856-1890,
// 1898-1918, 2068-2136): the CraftCost struct, the cost-lookup functions (a second, cheaper
// `module_cost()` was found to be a real cost-exploit and removed; get_module_cost() is now the
// only cost function), and the can_afford/spend_cost/refund_cost trio.
//
// g_inventory/g_selected move here too: they are read/written far outside crafting logic
// (mining grants items, HUD/build-menu rendering reads them, save/load serializes them),
// but this is their most natural owner among the modules extracted so far - same
// reasoning that made world.cpp the owner of g_world.

struct CraftCost {
    int stone = 0;
    int iron = 0;
    int coal = 0;
    int wood = 0;
    int copper = 0;
    int ice = 0;
    int crystal = 0;
    int metal = 0;
    int organic = 0;
    int components = 0;
};

// O unico inventario/selecao do jogo. Definidos (nao-static) em inventory_crafting.cpp;
// main.cpp e player_physics.cpp continuam usando g_inventory/g_selected diretamente
// (mineracao, HUD, hotbar, save/load, starter kit) atraves desta declaracao extern -
// mesmo padrao de g_world/g_camera nos estagios anteriores.
extern std::array<int, kBlockTypeCount> g_inventory;
extern Block g_selected;

// Custo de construcao de um modulo - unica fonte de verdade, usada tanto pelo menu de
// construcao (modules_building.cpp) quanto pela colocacao instantanea via clique direito
// (building_interaction.cpp). Ate esta sessao existia um segundo `module_cost()` com custos
// ~10x mais baratos so pro caminho de clique direito - um exploit real, ja removido (o
// clique direito continua instantaneo/sem fila, mas agora cobra o mesmo preco).
CraftCost get_module_cost(Block b);

// Os custos abaixo sao das acoes raras (rare_actions.cpp).
//
// Upgrade de 1 nivel de um modulo ja construido - mais barato que construir do zero, pesado em
// Metal/Components/Crystal (a MESMA carteira do reparo de traje abaixo - a tensao de escolha entre
// os dois e o ponto).
CraftCost get_module_upgrade_cost(Block b);

// Um "topup" de reparo do traje (ver g_suit_integrity em main.cpp) - mesma carteira do upgrade de
// modulo acima, de proposito.
CraftCost get_suit_repair_cost();

// Um lote de refino numa Oficina: consome minerio bruto, produz Block::RefinedAlloy. Da ao Metal seu
// 2o uso de verdade (o 1o sendo upgrade/reparo).
CraftCost get_refine_cost();

// Um lote de Componentes fabricados na Oficina.
CraftCost get_components_cost();

// Fabricar a Pistola de Laser. So se paga 1x - g_inventory[LaserPistol] vira 1 (posse), nao um
// contador que soma. Item de tecnologia avancada: pesado em Metal/Componentes/Cristal.
CraftCost get_weapon_cost();

// Upgrade da Pistola de Laser por nivel destino (2 ou 3) - ver kWeaponTiers (creatures/data.cpp).
CraftCost get_weapon_upgrade_cost(int to_level);

bool can_afford(const CraftCost& c);
void spend_cost(const CraftCost& c);
void refund_cost(const CraftCost& c);

// ============= Desdobramento de custo por recurso =============
// Uma linha por recurso exigido, com o que o jogador TEM e o que PRECISA. Existe porque a UI do
// menu de construcao precisa desenhar "check Ferro 30/30" / "x Cobre 12/25" com marca e cor por
// linha. A UI nao deve saber QUAIS campos existem em CraftCost; ela so' percorre as linhas.
struct ResourceReq {
    Block block;      // pra desenhar o icone e o nome
    int have;
    int need;
};

// Preenche `out` com as linhas do custo de construcao (apenas campos > 0) e devolve quantas.
int module_cost_breakdown(Block module_type, ResourceReq* out, int max_out);
