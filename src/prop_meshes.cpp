#include "prop_meshes.h"

#include "generated_props.h"
#include "math_core.h"
#include "raylib_platform.h"
#include "textures.h"          // Tile, UvRect, atlas_uv, g_tex_atlas

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <vector>

namespace {

uint32_t hash2(int x, int y, uint32_t seed) {
    uint32_t h = (uint32_t)(x * 374761393) ^ (uint32_t)(y * 668265263) ^ (seed * 2246822519u);
    h ^= h >> 13; h *= 1274126177u; h ^= h >> 16;
    return h;
}

float hash01(int x, int y, uint32_t seed) { return (float)(hash2(x, y, seed) & 0xFFFFFFu) / (float)0x1000000u; }

// `shape` segue a ordem de SCRAP_KINDS em tools/gen_props.py: plate, cone, wedge, bell, cyl, mast, disc.
struct ScrapKind { Block block; int shape; Tile tile; };
constexpr ScrapKind kKinds[] = {
    {Block::RocketHull, 0, Tile::RocketHull},     {Block::RocketDoor, 0, Tile::RocketDoor}, {Block::DomeFrame, 0, Tile::DomeFrame},
    {Block::RocketNose, 1, Tile::RocketNose},     {Block::RocketFin, 2, Tile::RocketFin},   {Block::RocketEngine, 3, Tile::RocketEngine},
    {Block::PipeH, 4, Tile::Pipe},                {Block::PipeV, 4, Tile::Pipe},            {Block::Antenna, 5, Tile::Antenna},
    {Block::RocketWindow, 6, Tile::RocketWindow}, {Block::DomeGlass, 6, Tile::DomeGlass},
};

const ScrapKind* kind_of(Block block) {
    const auto found = std::find_if(std::begin(kKinds), std::end(kKinds), [block](const ScrapKind& k) { return k.block == block; });
    return found == std::end(kKinds) ? nullptr : found;
}

struct Piece {
    float x, y, z, cos_yaw, sin_yaw, size;
    const ScrapKind* kind;
    uint8_t r, g, b, a;
};
std::vector<Piece> s_queue;

uint8_t to_byte(float v) { return (uint8_t)(clamp01(v) * 255.0f); }

}  // namespace

bool scrap_mesh_supported(Block b) { return kind_of(b) != nullptr; }

void scrap_mesh_queue(Block block, int tx, int tz, float base_y, float r, float g, float b, float a) {
    const ScrapKind* kind = kind_of(block);
    if (!kind) return;
    // A forma e' fixa pelo tipo de bloco; so' giro e escala variam, para dois destrocos nao sairem identicos.
    const float yaw = hash01(tx, tz, 0xA2u) * 2.0f * kPi, size = 0.88f + hash01(tx, tz, 0xA1u) * 0.12f;
    s_queue.push_back({(float)tx, base_y, (float)tz, std::cos(yaw), std::sin(yaw), size, kind, to_byte(r), to_byte(g), to_byte(b), to_byte(a)});
}

void scrap_mesh_flush() {
    if (s_queue.empty() || g_tex_atlas == 0) { s_queue.clear(); return; }

    // rlSetTexture vem DEPOIS do rlBegin: ao trocar de primitiva o rlgl grava a textura padrao na entrada
    // nova, e apagaria um atlas ligado antes.
    rlBegin(RL_TRIANGLES);
    rlSetTexture(g_tex_atlas);
    for (const Piece& piece : s_queue) {
        const int shape = piece.kind->shape;
        const float* position = kPropScrapPos[shape];
        const float* uv = kPropScrapUv[shape];
        const uint8_t* color = kPropScrapCol[shape];
        const UvRect rect = atlas_uv(piece.kind->tile);
        for (int k = 0; k < kPropScrapVertexCount[shape]; ++k) {
            const float px = position[k * 3] * piece.size, pz = position[k * 3 + 2] * piece.size;
            rlColor4ub((unsigned char)(color[k * 3] * piece.r / 255), (unsigned char)(color[k * 3 + 1] * piece.g / 255),
                       (unsigned char)(color[k * 3 + 2] * piece.b / 255), piece.a);
            rlTexCoord2f(rect.u0 + uv[k * 2] * (rect.u1 - rect.u0), rect.v0 + uv[k * 2 + 1] * (rect.v1 - rect.v0));
            rlVertex3f(piece.x + px * piece.cos_yaw - pz * piece.sin_yaw, piece.y + position[k * 3 + 1] * piece.size,
                       piece.z + px * piece.sin_yaw + pz * piece.cos_yaw);
        }
    }
    rlEnd();
    rlBegin(RL_QUADS);
    rlSetTexture(g_tex_atlas);
    rlEnd();
    s_queue.clear();
}
