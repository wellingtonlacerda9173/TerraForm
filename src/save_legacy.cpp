// Leitura dos saves v1 a v12: campos em sequencia, sem blocos nem soma. O arquivo tem que acabar
// exatamente onde a versao dele diz - e' o unico jeito de notar que veio cortado ou de outra versao.

#include "save_data.h"

#include <algorithm>
#include <cmath>
#include <istream>

namespace {

void read_counts(SaveReader& in, uint32_t count, SaveData& data) {
    for (uint32_t i = 0; in.ok() && i < count; ++i) {
        const auto value = in.read<int32_t>();
        if (i < (uint32_t)kBlockTypeCount) data.inventory[i] = value;
    }
}

void read_inventory_and_resources(SaveReader& in, uint32_t version, SaveData& data) {
    if (version == 1) {
        read_counts(in, (uint32_t)Block::Iron + 1, data);
        return;
    }
    const auto count = in.read<uint32_t>();
    if (count > 4096) in.fail();
    read_counts(in, count, data);
    in.get(data.old_energy);
    in.get(data.old_water);
    in.get(data.old_oxygen);
    in.get(data.day_time);
}

void read_world_state(SaveReader& in, uint32_t version, SaveData& data) {
    in.get(data.base_x);
    in.get(data.base_y);
    in.get(data.old_food);
    in.get(data.temperature);
    in.get(data.co2_level);
    in.get(data.atmosphere);
    in.get(data.terraform);
    data.phase = in.read<uint8_t>();

    UnlockProgress& u = data.unlocks;
    in.get(u.total_stone);
    in.get(u.total_iron);
    in.get(u.total_coal);
    in.get(u.total_copper);
    in.get(u.total_wood);
    const auto flags = in.read<uint8_t>();
    bool* unlocked[] = {&u.solar_unlocked, &u.water_extractor_unlocked, &u.o2_generator_unlocked,
                        &u.greenhouse_unlocked, &u.co2_factory_unlocked, &u.habitat_unlocked, &u.terraformer_unlocked};
    for (int i = 0; i < 7; ++i) *unlocked[i] = (flags >> i) & 1;
    if (version == 3) in.read<float>();   // combustivel do jetpack antigo
}

void read_camera(SaveReader& in, SaveData& data) {
    in.get(data.cam_distance);
    in.get(data.cam_yaw);
    in.get(data.cam_pitch);
    in.get(data.cam_sensitivity);
    in.get(data.rotation);
}

bool read_world(SaveReader& in, const SaveHeader& header, SaveData& data) {
    const size_t tiles = (size_t)header.w * header.h;
    // Antes de alocar: um cabecalho estragado pediria centenas de MB por um arquivo de poucos bytes.
    if (in.left() < tiles * (header.version >= 5 ? 4 : 1)) return false;
    data.world = std::make_unique<World>((int)header.w, (int)header.h, header.seed, false);

    std::vector<char> ground, heights, objects(tiles);
    if (header.version >= 5) {
        ground.resize(tiles);
        heights.resize(tiles * sizeof(int16_t));
        in.get_bytes(ground.data(), ground.size());
        in.get_bytes(heights.data(), heights.size());
    }
    in.get_bytes(objects.data(), objects.size());
    World& world = *data.world;
    read_terrain(ground.empty() ? nullptr : ground.data(), heights.empty() ? nullptr : heights.data(),
                 objects.data(), world);
    if (header.version < 5) {
        // Mundo "plano": o solo e' o proprio tile onde da' para andar.
        for (size_t i = 0; i < tiles; ++i) {
            const Block top = world.tiles[i];
            world.ground[i] = (top != Block::Air && is_ground_like(top)) ? top : Block::Dirt;
        }
    }
    return in.ok();
}

void read_map(SaveReader& in, SaveData& data) {
    const auto explored = in.read<uint32_t>();
    if (explored != 0 && explored != data.world->tiles.size()) in.fail();
    else {
        data.explored.resize(explored);
        in.get_bytes(data.explored.data(), explored);
    }
    read_waypoints(in, data);
}

void read_objectives(SaveReader& in, SaveData& data) {
    in.get(data.objective);
    const auto count = in.read<uint32_t>();
    for (uint32_t i = 0; in.ok() && i < count; ++i) {
        const bool built = in.read<uint8_t>() != 0;
        if (i < (uint32_t)kBlockTypeCount) data.ever_built[i] = built;
    }
}

void read_suit(SaveReader& in, SaveData& data) {
    in.get(data.suit_integrity);
    const auto count = in.read<uint32_t>();
    for (uint32_t i = 0; in.ok() && i < count; ++i) {
        const int x = in.read<int32_t>();
        data.upgraded.push_back({x, in.read<int32_t>()});
    }
}

template <class T>
T peek(std::istream& file) {
    T value{};
    file.read(reinterpret_cast<char*>(&value), sizeof(value));
    return value;
}

void skip(std::istream& file, long long size) { file.seekg(size, std::ios::cur); }

}  // namespace

bool read_legacy(SaveReader& in, const SaveHeader& header, SaveData& data) {
    const uint32_t version = header.version;
    in.get(data.pos);
    in.get(data.vel);
    in.get(data.hp);
    data.selected = in.read<uint8_t>();
    read_inventory_and_resources(in, version, data);
    if (version >= 3) read_world_state(in, version, data);
    if (version >= 4) read_camera(in, data);
    if (!in.ok() || !read_world(in, header, data)) return false;
    if (version >= 6) read_map(in, data);
    if (version >= 7) read_objectives(in, data);
    if (version >= 8) read_stacks(in, *data.world);
    if (version >= 9) read_suit(in, data);
    if (version >= 10) {
        UnlockProgress& u = data.unlocks;
        in.get(u.total_ice);
        in.get(u.total_crystal);
        in.get(u.total_metal);
        in.get(u.total_organic);
        in.get(u.total_components);
    }
    if (version >= 11) {
        in.get(data.creature_kills);
        data.poi_found = in.read<uint8_t>() != 0;
    }
    if (version >= 12) data.has_sea_level = in.get(data.sea_level);
    return in.ok() && in.left() == 0 && std::isfinite(data.pos.x) && std::isfinite(data.pos.y);
}

// `file` vem posicionado logo depois do cabecalho.
bool read_legacy_summary(std::istream& file, const SaveHeader& header, SaveSummary& summary) {
    if (header.version < 2) return true;
    skip(file, 2 * sizeof(Vec2) + 4 + 1);            // posicao, velocidade, hp, selecionado
    skip(file, 4LL * peek<uint32_t>(file) + 12);     // inventario, energia, agua, oxigenio
    summary.day_time = peek<float>(file);
    skip(file, 24);                                  // base, comida, temperatura, co2, atmosfera
    summary.terraform = peek<float>(file);
    if (!file) return false;
    if (header.version < 7) return true;

    skip(file, 1 + 5 * 4 + 1 + 5 * 4);               // fase, desbloqueios, camera e rotacao
    skip(file, 4LL * header.w * header.h);           // solo, relevo e topo
    skip(file, peek<uint32_t>(file));                // nevoa do mapa
    const auto marks = peek<uint32_t>(file);
    for (uint32_t i = 0; file && i < marks && i < 1000; ++i) {
        skip(file, 2 * 4 + 3 * 4 + 1);
        skip(file, peek<uint32_t>(file));
    }
    const auto objective = peek<int32_t>(file);
    if (!file) return false;
    summary.objective = objective;
    return true;
}
