// Blocos do save v13: um par gravar/ler por bloco, mais a linha na tabela kBlocks.

#include "save_data.h"

#include "camera.h"
#include "creatures.h"
#include "inventory_crafting.h"
#include "minimap.h"
#include "modules_building.h"
#include "campaign/campaign.h"
#include "campaign/colony.h"
#include "player_physics.h"

#include <algorithm>
#include <istream>

static_assert(sizeof(Block) == 1, "Block must be 1 byte for save format.");

void read_waypoints(SaveReader& in, SaveData& data) {
    const auto count = in.read<uint32_t>();
    if (count > 1000) in.fail();
    for (uint32_t i = 0; in.ok() && i < count; ++i) {
        MapWaypoint mark;
        in.get(mark.x);
        in.get(mark.y);
        in.get(mark.r);
        in.get(mark.g);
        in.get(mark.b);
        mark.visible = in.read<uint8_t>() != 0;
        const auto length = in.read<uint32_t>();
        if (length > in.left()) in.fail();
        else {
            mark.label.resize(length);
            in.get_bytes(mark.label.data(), length);
        }
        data.waypoints.push_back(mark);
    }
}

void read_stacks(SaveReader& in, World& world) {
    const auto count = in.read<uint32_t>();
    for (uint32_t i = 0; in.ok() && i < count; ++i) {
        const auto column = in.read<uint32_t>();
        const auto height = in.read<uint8_t>();
        if (column >= world.stack_height.size() || height > World::kMaxStackExtra) {
            in.fail();
            return;
        }
        world.stack_height[column] = height;
        Block* layers = &world.stack_blocks[(size_t)column * World::kMaxStackExtra];
        in.get_bytes(layers, height);
        // Os saves antigos nao tem soma: um byte estragado nao pode virar um bloco que nao existe.
        std::replace_if(layers, layers + height, [](Block b) { return (int)b >= kBlockTypeCount; }, Block::Stone);
    }
}

// Cada ponteiro tem um valor por tile. Valor fora da faixa (de outra versao) vira o neutro.
void read_terrain(const char* ground, const char* heights, const char* tiles, World& world) {
    auto block = [](char raw, Block fallback) {
        return (uint8_t)raw < (uint8_t)kBlockTypeCount ? (Block)(uint8_t)raw : fallback;
    };
    for (size_t i = 0; i < world.tiles.size(); ++i) {
        if (ground) world.ground[i] = block(ground[i], Block::Dirt);
        if (tiles) world.tiles[i] = block(tiles[i], Block::Air);
        if (heights) {
            int16_t height;
            std::memcpy(&height, heights + i * sizeof(height), sizeof(height));
            world.heightmap[i] = (int16_t)std::clamp((int)height, 0, kMaxTerrainUnits);
        }
    }
}

namespace {

void write_player(SaveWriter& out) {
    out.put(g_player.pos);
    out.put(g_player.vel);
    out.put((int32_t)g_player.hp);
    out.put(g_player.rotation);
    out.put((uint8_t)g_selected);
    out.put(g_suit_integrity);
    out.put(g_player.jetpack_fuel);
    out.put(g_player_oxygen);
    out.put(g_player_water);
    out.put(g_player_food);
}
void read_player(SaveReader& in, SaveData& data) {
    in.get(data.pos);
    in.get(data.vel);
    in.get(data.hp);
    in.get(data.rotation);
    data.selected = in.read<uint8_t>((uint8_t)data.selected);
    in.get(data.suit_integrity);
    in.get(data.jetpack_fuel);
    in.get(data.tank_oxygen);
    in.get(data.tank_water);
    in.get(data.tank_food);
}

void write_inventory(SaveWriter& out) {
    out.put((uint32_t)kBlockTypeCount);
    for (int count : g_inventory) out.put((int32_t)count);
}
void read_inventory(SaveReader& in, SaveData& data) {
    const auto count = in.read<uint32_t>();
    for (uint32_t i = 0; in.ok() && i < count; ++i) {
        const auto value = in.read<int32_t>();
        if (i < (uint32_t)kBlockTypeCount) data.inventory[i] = value;
    }
}

void write_environment(SaveWriter& out) {
    out.put(g_day_time);
    out.put(g_temperature);
    out.put(g_co2_level);
    out.put(g_atmosphere);
    out.put(g_terraform);
    out.put((uint8_t)g_phase);
    out.put((int32_t)g_world->sea_level);
}
void read_environment(SaveReader& in, SaveData& data) {
    in.get(data.day_time);
    in.get(data.temperature);
    in.get(data.co2_level);
    in.get(data.atmosphere);
    in.get(data.terraform);
    data.phase = in.read<uint8_t>((uint8_t)data.phase);
    data.has_sea_level = in.get(data.sea_level);
}

void write_base(SaveWriter& out) {
    out.put((int32_t)g_base_x);
    out.put((int32_t)g_base_y);
    out.put(g_base_energy);
    out.put(g_base_water);
    out.put(g_base_oxygen);
    out.put(g_base_food);
    out.put(g_base_integrity);
}
void read_base(SaveReader& in, SaveData& data) {
    in.get(data.base_x);
    in.get(data.base_y);
    in.get(data.base_energy);
    in.get(data.base_water);
    in.get(data.base_oxygen);
    in.get(data.base_food);
    in.get(data.base_integrity);
}

void write_old_resources(SaveWriter& out) {
    out.put(g_energy);
    out.put(g_water_res);
    out.put(g_oxygen);
    out.put(g_food);
}
void read_old_resources(SaveReader& in, SaveData& data) {
    in.get(data.old_energy);
    in.get(data.old_water);
    in.get(data.old_oxygen);
    in.get(data.old_food);
}

// Um int32 por total, na ordem da lista; desbloqueio novo entra no fim.
template <class Unlocks, class Fn>
void for_each_total(Unlocks& u, Fn&& fn) {
    for (auto* total : {&u.total_stone, &u.total_iron, &u.total_coal, &u.total_copper, &u.total_wood, &u.total_ice,
                        &u.total_crystal, &u.total_metal, &u.total_organic, &u.total_components}) {
        fn(*total);
    }
}

void write_unlocks(SaveWriter& out) {
    const UnlockProgress& u = g_unlocks;
    for_each_total(u, [&](const int& total) { out.put((int32_t)total); });
    for (bool unlocked : {u.solar_unlocked, u.water_extractor_unlocked, u.o2_generator_unlocked, u.greenhouse_unlocked,
                          u.co2_factory_unlocked, u.habitat_unlocked, u.terraformer_unlocked}) {
        out.put((uint8_t)unlocked);
    }
}
void read_unlocks(SaveReader& in, SaveData& data) {
    UnlockProgress& u = data.unlocks;
    for_each_total(u, [&](int& total) { in.get(total); });
    for (bool* unlocked : {&u.solar_unlocked, &u.water_extractor_unlocked, &u.o2_generator_unlocked,
                           &u.greenhouse_unlocked, &u.co2_factory_unlocked, &u.habitat_unlocked,
                           &u.terraformer_unlocked}) {
        *unlocked = in.read<uint8_t>() != 0;
    }
}

void write_camera(SaveWriter& out) {
    out.put(g_camera.distance);
    out.put(g_camera.yaw);
    out.put(g_camera.pitch);
    out.put(g_camera.sensitivity);
}
void read_camera(SaveReader& in, SaveData& data) {
    in.get(data.cam_distance);
    in.get(data.cam_yaw);
    in.get(data.cam_pitch);
    in.get(data.cam_sensitivity);
}

template <class T>
void write_layer(SaveWriter& out, const std::vector<T>& layer) {
    out.put_bytes(layer.data(), layer.size() * sizeof(T));
}

// Camadas do terreno sao obrigatorias e do tamanho exato do mundo.
void read_layer(SaveReader& in, SaveData& data, int layer) {
    const size_t cell = layer == 1 ? sizeof(int16_t) : 1;
    if (in.left() != data.world->tiles.size() * cell) return;
    const SaveReader all = in;
    std::vector<char> raw(all.left());
    in.get_bytes(raw.data(), raw.size());
    read_terrain(layer == 0 ? raw.data() : nullptr, layer == 1 ? raw.data() : nullptr,
                 layer == 2 ? raw.data() : nullptr, *data.world);
    data.terrain_layers |= 1 << layer;
}
void write_ground(SaveWriter& out) { write_layer(out, g_world->ground); }
void write_heights(SaveWriter& out) { write_layer(out, g_world->heightmap); }
void write_objects(SaveWriter& out) { write_layer(out, g_world->tiles); }
void read_ground(SaveReader& in, SaveData& data) { read_layer(in, data, 0); }
void read_heights(SaveReader& in, SaveData& data) { read_layer(in, data, 1); }
void read_objects(SaveReader& in, SaveData& data) { read_layer(in, data, 2); }

void write_stack_block(SaveWriter& out) {
    const World& world = *g_world;
    std::vector<uint32_t> columns;
    for (size_t i = 0; i < world.stack_height.size(); ++i) {
        if (world.stack_height[i] > 0) columns.push_back((uint32_t)i);
    }
    out.put((uint32_t)columns.size());
    for (uint32_t column : columns) {
        const uint8_t height = world.stack_height[column];
        out.put(column);
        out.put(height);
        out.put_bytes(&world.stack_blocks[(size_t)column * World::kMaxStackExtra], height);
    }
}
void read_stack_block(SaveReader& in, SaveData& data) { read_stacks(in, *data.world); }

void write_fog(SaveWriter& out) { write_layer(out, g_minimap.explored); }
void read_fog(SaveReader& in, SaveData& data) {
    if (in.left() != data.world->tiles.size()) return;
    data.explored.resize(in.left());
    in.get_bytes(data.explored.data(), data.explored.size());
}

void write_waypoint_block(SaveWriter& out) {
    out.put((uint32_t)g_minimap.waypoints.size());
    for (const MapWaypoint& mark : g_minimap.waypoints) {
        out.put(mark.x);
        out.put(mark.y);
        out.put(mark.r);
        out.put(mark.g);
        out.put(mark.b);
        out.put((uint8_t)mark.visible);
        out.put((uint32_t)mark.label.size());
        out.put_bytes(mark.label.data(), mark.label.size());
    }
}

void write_objectives(SaveWriter& out) {
    out.put((uint32_t)colony::current());
    out.put((uint32_t)kBlockTypeCount);
    for (int i = 0; i < kBlockTypeCount; ++i) out.put((uint8_t)colony::built_snapshot()[i]);
}
void read_objectives(SaveReader& in, SaveData& data) {
    in.get(data.objective);
    const auto count = in.read<uint32_t>();
    for (uint32_t i = 0; in.ok() && i < count; ++i) {
        const bool built = in.read<uint8_t>() != 0;
        if (i < (uint32_t)kBlockTypeCount) data.ever_built[i] = built;
    }
}

void write_missions(SaveWriter& out) {
    out.put((uint32_t)creature_kills());
    out.put((uint8_t)poi_ever_found());
}
void read_missions(SaveReader& in, SaveData& data) {
    in.get(data.creature_kills);
    data.poi_found = in.read<uint8_t>() != 0;
}

void write_upgrades(SaveWriter& out) {
    for (const Module& module : g_modules) {
        if (!module.upgraded) continue;
        out.put((int32_t)module.x);
        out.put((int32_t)module.y);
    }
}
void read_upgrades(SaveReader& in, SaveData& data) {
    while (in.left() >= 8) {
        const int x = in.read<int32_t>();
        data.upgraded.push_back({x, in.read<int32_t>()});
    }
}

void write_damage(SaveWriter& out) {
    for (const Module& module : g_modules) {
        if (module.health >= 100.0f) continue;
        out.put((int32_t)module.x);
        out.put((int32_t)module.y);
        out.put(module.health);
    }
}
void read_damage(SaveReader& in, SaveData& data) {
    while (in.left() >= 12) {
        SavedHealth module;
        in.get(module.x);
        in.get(module.y);
        in.get(module.health);
        data.damaged.push_back(module);
    }
}

void write_jobs(SaveWriter& out) {
    for (const ConstructionJob& job : g_construction_queue) {
        if (job.slot_index < 0 || job.slot_index >= (int)g_build_slots.size()) continue;
        out.put((int32_t)g_build_slots[job.slot_index].x);
        out.put((int32_t)g_build_slots[job.slot_index].y);
        out.put((uint8_t)job.module_type);
        out.put(job.time_remaining);
        out.put(job.total_time);
    }
}
void read_jobs(SaveReader& in, SaveData& data) {
    while (in.left() >= 17) {
        SavedJob saved;
        in.get(saved.x);
        in.get(saved.y);
        const auto type = in.read<uint8_t>();
        in.get(saved.job.time_remaining);
        in.get(saved.job.total_time);
        if (type >= kBlockTypeCount) continue;
        saved.job.module_type = (Block)type;
        saved.job.active = true;
        data.jobs.push_back(saved);
    }
}

struct SaveBlock {
    char tag[5];
    void (*write)(SaveWriter&);
    void (*read)(SaveReader&, SaveData&);
};

constexpr SaveBlock kBlocks[] = {
    {"JOGA", write_player, read_player},
    {"INVT", write_inventory, read_inventory},
    {"AMBI", write_environment, read_environment},
    {"BASE", write_base, read_base},
    {"RESV", write_old_resources, read_old_resources},
    {"DESB", write_unlocks, read_unlocks},
    {"CAME", write_camera, read_camera},
    {"SOLO", write_ground, read_ground},
    {"RELE", write_heights, read_heights},
    {"OBJT", write_objects, read_objects},
    {"PILH", write_stack_block, read_stack_block},
    {"NEVO", write_fog, read_fog},
    {"MARC", write_waypoint_block, read_waypoints},
    {"OBJE", write_objectives, read_objectives},
    {"CAMP", campaign::write, [](SaveReader& in, SaveData& data) { data.campaign = campaign::read(in); }},
    {"ATO4", campaign::write_act_four, [](SaveReader& in, SaveData& data) { if (data.campaign) campaign::read_act_four(in, *data.campaign); }},
    {"MISS", write_missions, read_missions},
    {"APRI", write_upgrades, read_upgrades},
    {"DANO", write_damage, read_damage},
    {"OBRA", write_jobs, read_jobs},
    {"ROVR", rover::write, [](SaveReader& in, SaveData& data) { data.rover = rover::read(in); }},
};

}  // namespace

void write_blocks(SaveWriter& out) {
    for (const SaveBlock& block : kBlocks) {
        out.begin_block(block.tag);
        block.write(out);
        out.end_block();
    }
}

// `in` vai do fim do cabecalho ate' antes da soma, que quem chama ja conferiu.
bool read_blocks(SaveReader& in, SaveData& data) {
    while (in.ok() && in.left() > 0) {
        char tag[4] = {};
        in.get(tag);
        SaveReader body = in.slice(in.read<uint32_t>());
        for (const SaveBlock& block : kBlocks) {
            if (std::memcmp(tag, block.tag, 4) != 0) continue;
            block.read(body, data);
            break;
        }
    }
    return in.ok() && data.terrain_layers == 7;
}

bool read_block_summary(std::istream& file, SaveSummary& summary) {
    char head[8];
    while (file.read(head, sizeof(head))) {
        uint32_t size = 0;
        std::memcpy(&size, head + 4, sizeof(size));
        if (std::memcmp(head, "SOMA", 4) == 0) return true;
        const bool environment = std::memcmp(head, "AMBI", 4) == 0;
        const bool objectives = std::memcmp(head, "OBJE", 4) == 0;
        const bool story = std::memcmp(head, "CAMP", 4) == 0;
        if ((!environment && !objectives && !story) || size > 4096) {
            file.seekg(size, std::ios::cur);
            continue;
        }
        std::string raw(size, '\0');
        if (!file.read(raw.data(), size)) return false;
        SaveReader body(raw.data(), raw.size());
        if (objectives) {
            body.get(summary.objective);
        } else if (story) {
            const std::optional<campaign::Progress> progress = campaign::read(body);
            if (progress && progress->mode == campaign::Mode::Story) summary.mission = progress->mission;
        } else {
            SaveData data;
            read_environment(body, data);
            summary.day_time = data.day_time;
            summary.terraform = data.terraform;
        }
    }
    return false;   // cortado antes da soma
}
