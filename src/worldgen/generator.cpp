#include "worldgen/generator.h"

#include "config_types.h"
#include "world.h"
#include "worldgen/erosion.h"
#include "worldgen/surface.h"
#include "worldgen/water.h"

namespace worldgen {

namespace {

// So' aqui o mundo e' espelhado: tudo antes disto trabalha com o frio ao norte.
void write_to_world(const Surface& surface, const Layout& layout, World& world, int workers) {
    parallel_rows(world.h, workers, [&](int z) {
        const int from_z = layout.flip_z ? world.h - 1 - z : z;
        for (int x = 0; x < world.w; ++x) {
            const int from_x = layout.flip_x ? world.w - 1 - x : x;
            const size_t i = (size_t)z * (size_t)world.w + (size_t)x;
            const Block ground = surface.ground.at(from_x, from_z), object = surface.object.at(from_x, from_z);
            world.heightmap[i] = surface.height.at(from_x, from_z);
            world.ground[i] = ground;
            // Coluna livre repete o solo em `tiles`; rocha nao, porque Stone ali seria um bloco solido.
            world.tiles[i] = object != Block::Air ? object : (is_ground_like(ground) ? ground : Block::Air);
        }
    });
}

}  // namespace

void generate(World& world, const TerrainConfig& config, int workers) {
    world.sea_level = (int)config.sea_height;

    report_world_loading("Formando montanhas e vulcoes", 0.05f);
    const Layout layout = make_layout(world.seed, world.w, world.h, config.mountain_height, config.volcano_height);
    Terrain terrain(layout);
    lay_plains(terrain, layout, workers);
    add_ranges(terrain, layout, workers);
    add_volcanoes(terrain, layout, workers);
    add_mesas(terrain, layout, workers);

    report_world_loading("Abrindo o canion", 0.25f);
    carve_canyon(terrain, layout, config.canyon_depth, workers);
    stamp_crater(terrain, layout.great_crater, layout.seed);
    for (const Crater& crater : layout.craters) stamp_crater(terrain, crater, layout.seed);
    flatten_district(terrain, layout);

    report_world_loading("Escavando vales", 0.35f);
    const std::vector<float> lake_levels = choose_lake_levels(terrain, layout);
    shape_lakes(terrain, layout, lake_levels);
    carve_valleys(terrain, layout, lake_levels, workers);
    add_rock_knolls(terrain, layout);
    settle_slopes(terrain, 12, workers);

    report_world_loading("Erodindo o relevo", 0.50f);
    erode_with_droplets(terrain, layout.seed, 0.55f, workers);
    settle_slopes(terrain, 8, workers);
    add_dunes(terrain, layout, workers);
    scatter_small_craters(terrain, layout);
    shape_lakes(terrain, layout, lake_levels);
    flatten_district(terrain, layout);
    pour_lava(terrain, layout, workers);

    report_world_loading("Assentando solo e rocha", 0.75f);
    Surface surface(layout);
    refine_height(surface, terrain, layout, lake_levels, workers);
    lay_soil(surface, terrain, layout, workers);

    report_world_loading("Distribuindo minerios", 0.90f);
    place_ore(surface, terrain, layout, config.ore_coverage);
    scatter_rocks(surface, terrain, layout, workers);
    place_wrecks(surface, layout);
    write_to_world(surface, layout, world, workers);
    report_world_loading("Mundo pronto", 1.0f);
}

}  // namespace worldgen
