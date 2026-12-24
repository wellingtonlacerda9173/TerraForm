#include "world_parts.h"

#include "blocks.h"
#include "camera.h"             // camera_occluder_alpha_for_tile
#include "math_core.h"
#include "prop_meshes.h"        // ore_mesh_queue, ore_mesh_flush
#include "render_primitives.h"
#include "terrain/terrain.h"
#include "terrain_surface.h"
#include "textures.h"
#include "world.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

extern float g_day_time;

namespace {

// Dentro deste raio, em tiles, o minerio e' massa rochosa; alem dele, o cubo texturizado. Curto porque
// o custo cresce com a area.
constexpr int kOreMeshRadius = 32;
// Ate aqui a rocha tem 80 faces; dai em diante, 20. Medido num campo de carvao denso: 80 faces em tudo
// saia mais caro que os cubos que ela substituiu.
constexpr int kOreDetailRadius = 13;

// A sombra e' gravada por quadrado deste lado: mexer num bloco regrava so' o dele.
constexpr int kCellTiles = 32;

struct ObjectTile {
    int tx, tz, distance2;
    float ground;
    Block object;               // Air: so' a pilha
    int stack;
};
std::vector<ObjectTile> s_tiles;        // agrupados por quadrado

struct Cell {
    int x, z;
    size_t first, last;         // em s_tiles
    uint64_t content;           // muda quando algum bloco do quadrado muda
    float low, high;            // alturas entre as quais cabe tudo
};
std::vector<Cell> s_cells;
int s_radius2 = 0;

// Folga para o maior raio de visao: dois quadrados visiveis nunca disputam a mesma gaveta.
constexpr int kCacheSide = 24;
gfx::ShadowCache s_shadows[kCacheSide*kCacheSide];

// Movel e' colisao invisivel (quem o desenha e' base_interior.cpp) e modulo tem modelo proprio
// (module_models.cpp).
bool drawn_here(Block b) { return b != Block::Air && !is_invisible_collider(b) && !is_module(b) && !terrain::draws(b); }

BlockTex textures_of(Block block) {
    BlockTex tex = block_tex(block);
    if (tex.is_water) {
        const int frame = (int)std::floor(g_day_time * 4.0f) & 3;
        tex.top = tex.side = tex.bottom = (Tile)((int)Tile::Water0 + frame);
    }
    return tex;
}

struct Tint { float r = 1.0f, g = 1.0f, b = 1.0f, a = 1.0f; };

Tint tint_of(Block block, const BlockTex& tex, int tz) {
    Tint t;
    if (!tex.uses_tint && !tex.transparent) return t;
    float r, g, b, a;
    block_color(block, tz, g_world->h, r, g, b, a);
    if (tex.uses_tint) { t.r = r; t.g = g; t.b = b; }
    if (tex.transparent) t.a = a;
    return t;
}

// Cada peca pertence a um passe so': a sombra ignora o que e' transparente, e o bloco entre a camera e
// o jogador desvanece mas continua projetando sombra.
bool belongs(gfx::Pass pass, float own_alpha, float occluder_alpha) {
    if (pass == gfx::Pass::Shadow) return own_alpha >= 1.0f;
    return (own_alpha*occluder_alpha < 1.0f) == (pass == gfx::Pass::Transparent);
}

void draw_object(const ObjectTile& o, gfx::Pass pass, float occluder) {
    const BlockTex tex = textures_of(o.object);
    const Tint t = tint_of(o.object, tex, o.tz);
    if (!belongs(pass, t.a, occluder)) return;
    const float x = (float)o.tx, z = (float)o.tz, a = t.a*occluder;
    if (o.object == Block::Leaves) {
        render_plane_3d_tex(x, o.ground + 0.60f, z, 1.0f, tex.top, t.r, t.g, t.b, a);
    } else if (o.object == Block::Water) {
        const float wave = 0.05f*std::sin(g_day_time*2.0f + x*0.5f + z*0.3f);
        render_plane_3d_tex(x, o.ground - 0.18f + wave, z, 1.0f, tex.top, t.r, t.g, t.b, a);
    } else if (ore_mesh_supported(o.object) && (pass == gfx::Pass::Shadow || o.distance2 <= kOreMeshRadius*kOreMeshRadius)) {
        // So' entra na fila: a rocha e' de triangulos, e trocar de primitiva a cada tile abriria
        // centenas de desenhos. A sombra usa a de 20 faces a qualquer distancia, porque a malha gravada
        // nao pode depender de onde o jogador esta.
        ore_mesh_queue(o.object, o.tx, o.tz, o.ground, t.r, t.g, t.b, a,
                       pass == gfx::Pass::Shadow || o.distance2 > kOreDetailRadius*kOreDetailRadius);
    } else {
        render_cube_3d_tex(x, o.ground + 0.5f, z, 1.0f, tex.top, tex.side, tex.bottom, t.r, t.g, t.b, a);
    }
}

// Bloco que ocupa a altura `y` na coluna vizinha (Air = nada ali).
Block stacked_at_height(int tx, int tz, float y) {
    if (!g_world->in_bounds(tx, tz)) return Block::Air;
    const int count = g_world->stack_height_at(tx, tz);
    if (count <= 0) return Block::Air;
    const float base = terrain_grid_y(*g_world, 2*tx, 2*tz) + get_block_height(object_block_at(*g_world, tx, tz));
    const int layer = (int)std::floor(y - base + 0.5f);
    return layer >= 0 && layer < count ? g_world->stack_block_at(tx, tz, layer) : Block::Air;
}

// Vidro nao tapa a parede atras dele, e colisao invisivel nao tapa nada.
bool hides_faces(Block b) {
    if (b == Block::Air || is_invisible_collider(b)) return false;
    const BlockTex tex = block_tex(b);
    return !tex.transparent && !tex.is_water;
}

// Pilha construida: um cubo por camada, so' com as faces que alguem pode ver. E' o que faz um volume
// macico custar a casca. O fundo assenta sempre em alguma coisa, entao nunca aparece.
void draw_stack(const ObjectTile& o, gfx::Pass pass, float occluder) {
    const float base = o.ground + get_block_height(o.object);
    for (int layer = 0; layer < o.stack; ++layer) {
        const Block block = g_world->stack_block_at(o.tx, o.tz, layer);
        if (block == Block::Air || is_invisible_collider(block)) continue;
        const BlockTex tex = textures_of(block);
        const Tint t = tint_of(block, tex, o.tz);
        if (!belongs(pass, t.a, occluder)) continue;

        const float y = base + (float)layer + 0.5f;
        uint8_t faces = kFaceAll & ~kFaceBottom;
        if (layer + 1 < o.stack && hides_faces(g_world->stack_block_at(o.tx, o.tz, layer + 1))) faces &= ~kFaceTop;
        // Na sombra gravada nao: a vizinha pode ser de outro quadrado e mudar sem este saber.
        if (pass != gfx::Pass::Shadow) {
            if (hides_faces(stacked_at_height(o.tx, o.tz + 1, y))) faces &= ~kFaceZPos;
            if (hides_faces(stacked_at_height(o.tx, o.tz - 1, y))) faces &= ~kFaceZNeg;
            if (hides_faces(stacked_at_height(o.tx - 1, o.tz, y))) faces &= ~kFaceXNeg;
            if (hides_faces(stacked_at_height(o.tx + 1, o.tz, y))) faces &= ~kFaceXPos;
        }
        if (faces)
            render_cube_3d_tex((float)o.tx, y, (float)o.tz, 1.0f, tex.top, tex.side, tex.bottom, t.r, t.g, t.b, t.a*occluder, faces);
    }
}

void draw_tiles(const Cell& cell, gfx::Pass pass) {
    rlSetTexture(g_tex_atlas);
    for (size_t i = cell.first; i < cell.last; ++i) {
        const ObjectTile& o = s_tiles[i];
        const float half = 0.5f*(float)(o.stack + 1);
        if (pass != gfx::Pass::Shadow && o.distance2 > s_radius2) continue;
        if (!gfx::visible({(float)o.tx, o.ground + half, (float)o.tz}, half + 0.8f)) continue;
        const float occluder = camera_occluder_alpha_for_tile(o.tx, o.tz);
        if (drawn_here(o.object)) draw_object(o, pass, occluder);
        if (o.stack > 0) draw_stack(o, pass, occluder);
    }
    ore_mesh_flush();
}

}  // namespace

void objects_collect(int center_x, int center_z, int radius) {
    s_tiles.clear();
    s_cells.clear();
    if (g_tex_atlas == 0) return;
    const int x0 = std::max(0, center_x - radius), x1 = std::min(g_world->w - 1, center_x + radius);
    const int z0 = std::max(0, center_z - radius), z1 = std::min(g_world->h - 1, center_z + radius);
    for (int cz = z0/kCellTiles; cz <= z1/kCellTiles; ++cz) {
        for (int cx = x0/kCellTiles; cx <= x1/kCellTiles; ++cx) {
            Cell cell{cx, cz, s_tiles.size(), 0, 0, 1e9f, -1e9f};
            auto mix = [&cell](uint64_t value) { cell.content = (cell.content ^ value)*0x100000001B3ull; };
            mix(((uint64_t)cx << 32) | (uint64_t)cz);
            // O quadrado entra inteiro, mesmo com a borda alem do raio: assim andar nao muda o conteudo.
            for (int tz = cz*kCellTiles; tz < std::min(g_world->h, (cz + 1)*kCellTiles); ++tz) {
                for (int tx = cx*kCellTiles; tx < std::min(g_world->w, (cx + 1)*kCellTiles); ++tx) {
                    const Block object = object_block_at(*g_world, tx, tz);
                    const int stack = g_world->stack_height_at(tx, tz);
                    if (!drawn_here(object) && stack <= 0) continue;
                    const int dx = tx - center_x, dz = tz - center_z, height = g_world->height_at(tx, tz);
                    // Bloco de água boia na superfície; o resto assenta no solo.
                    float ground = 0.0f;
                    if (object != Block::Water || !terrain_water_level(*g_world, (float)tx, (float)tz, ground))
                        ground = terrain_grid_y(*g_world, 2*tx, 2*tz);
                    s_tiles.push_back({tx, tz, dx*dx + dz*dz, ground, object, stack});
                    cell.low = std::min(cell.low, ground);
                    cell.high = std::max(cell.high, ground + (float)stack + 1.5f);
                    mix(((uint64_t)(uint16_t)height << 32) | ((uint64_t)object << 16) | (uint64_t)((tz - cz*kCellTiles)*kCellTiles + tx - cx*kCellTiles));
                    mix((uint64_t)std::llround(ground*1000.0f));
                    for (int layer = 0; layer < stack; ++layer) mix((uint64_t)g_world->stack_block_at(tx, tz, layer) + 1);
                }
            }
            cell.last = s_tiles.size();
            if (cell.last > cell.first) s_cells.push_back(cell);
        }
    }
    s_radius2 = radius*radius;
}

void objects_draw(gfx::Pass pass) {
    for (const Cell& cell : s_cells) {
        // Antes de tudo, tambem para nao gravar a sombra de quem a cascata nem alcanca: subindo de
        // jetpack entram dezenas de quadrados distantes de uma vez.
        const float side = (float)kCellTiles, half_height = 0.5f*(cell.high - cell.low);
        const Vector3 center{((float)cell.x + 0.5f)*side - 0.5f, cell.low + half_height, ((float)cell.z + 0.5f)*side - 0.5f};
        if (!gfx::visible(center, std::sqrt(0.5f*side*side + half_height*half_height) + 0.5f)) continue;
        if (pass == gfx::Pass::Shadow)
            s_shadows[(cell.z % kCacheSide)*kCacheSide + cell.x % kCacheSide].draw(cell.content, [&cell] { draw_tiles(cell, gfx::Pass::Shadow); });
        else
            draw_tiles(cell, pass);
    }
    rlSetTexture(rlGetTextureIdDefault());
}
