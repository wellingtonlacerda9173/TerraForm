#include "prop_meshes.h"

#include "gfx/gfx.h"
#include "raylib_platform.h"
#include "raymath.h"          // MatrixScale/RotateY/Translate/Multiply - unico uso no projeto,
                              // mantido local a este arquivo para nao espalhar os nomes de
                              // raymath (Clamp/Lerp/Normalize) pelo resto da base.
#include "generated_props.h"   // kPropRock*  (gerado por tools/gen_props.py)
#include "math_core.h"         // kHeightScale
#include "blocks.h"            // Block, is_base_structure
#include "textures.h"          // Tile, UvRect, atlas_uv, g_tex_atlas, kAtlasSizePx
#include "world.h"             // World, g_world
#include "render_primitives.h" // FrameFogParams, g_frame_fog
#include "camera.h"            // g_camera
#include "lighting.h"          // g_lighting, sample_lightmap, compute_depth_factor, apply_color_grading
#include "player_physics.h"    // get_player_render_y

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <algorithm>
#include <vector>

namespace {

Mesh g_rock_mesh[kPropRockVariants];
bool g_uploaded = false;
Material g_prop_material{};
bool g_material_ready = false;

// Hash de posicao. Mesma familia do noise2_u32 de textures.cpp: inteiro, determinista e sem
// estado - e' o que garante que a mesma pedra apareca no mesmo lugar a cada frame e a cada
// sessao, sem guardar um byte no mundo nem no save.
uint32_t hash2(int x, int y, uint32_t seed) {
    uint32_t h = (uint32_t)(x * 374761393) ^ (uint32_t)(y * 668265263) ^ (seed * 2246822519u);
    h ^= h >> 13; h *= 1274126177u; h ^= h >> 16;
    return h;
}

float hash01(int x, int y, uint32_t seed) {
    return (float)(hash2(x, y, seed) & 0xFFFFFFu) / (float)0x1000000u;
}

} // namespace

void prop_meshes_init() {
    if (g_uploaded) return;

    UvRect uv = atlas_uv(Tile::Stone);
    const float du = uv.u1 - uv.u0;
    const float dv = uv.v1 - uv.v0;

    for (int i = 0; i < kPropRockVariants; ++i) {
        const int vcount = kPropRockVertexCount[i];
        Mesh m{};
        m.vertexCount = vcount;
        m.triangleCount = vcount / 3;   // sopa de triangulos: sem indices, como o gerador emite
        m.vertices  = (float*)malloc((size_t)vcount * 3 * sizeof(float));
        m.texcoords = (float*)malloc((size_t)vcount * 2 * sizeof(float));
        m.colors    = (unsigned char*)malloc((size_t)vcount * 4 * sizeof(unsigned char));
        std::memcpy(m.vertices, kPropRockPos[i], (size_t)vcount * 3 * sizeof(float));

        // As UV vem em espaco de TILE (0..1) e sao remapeadas aqui para o retangulo do atlas.
        // Fazer isso em runtime, e nao no gerador, e' o que impede o header de ficar errado
        // quando um tile novo muda o layout do atlas.
        for (int k = 0; k < vcount; ++k) {
            m.texcoords[k * 2 + 0] = uv.u0 + kPropRockUv[i][k * 2 + 0] * du;
            m.texcoords[k * 2 + 1] = uv.v0 + kPropRockUv[i][k * 2 + 1] * dv;
        }
        // O gerador emite RGB; a raylib quer RGBA.
        for (int k = 0; k < vcount; ++k) {
            m.colors[k * 4 + 0] = kPropRockCol[i][k * 3 + 0];
            m.colors[k * 4 + 1] = kPropRockCol[i][k * 3 + 1];
            m.colors[k * 4 + 2] = kPropRockCol[i][k * 3 + 2];
            m.colors[k * 4 + 3] = 255;
        }
        UploadMesh(&m, false);
        g_rock_mesh[i] = m;
    }

    if (!g_material_ready) {
        g_prop_material = LoadMaterialDefault();
        // Mesma reconstrucao de Texture2D a partir do id cru que terrain_mesh.cpp ja faz -
        // g_tex_atlas so guarda o id, e o resto dos campos e' conhecido de sobra.
        Texture2D atlas_tex{};
        atlas_tex.id = g_tex_atlas;
        atlas_tex.width = kTextureAtlasSizePx;
        atlas_tex.height = kTextureAtlasSizePx;
        atlas_tex.mipmaps = 1;
        atlas_tex.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
        g_prop_material.maps[MATERIAL_MAP_DIFFUSE].texture = atlas_tex;
        g_material_ready = true;
    }

    g_uploaded = true;
}

int prop_meshes_render(int player_tile_x, int player_tile_z, int radius) {
    if (!g_uploaded || g_world == nullptr || g_tex_atlas == 0) return 0;

    const int r2 = radius * radius;
    const float rpy = get_player_render_y();
    int drawn = 0;
    g_prop_material.shader = gfx::mesh_shader();

    for (int tz = player_tile_z - radius; tz <= player_tile_z + radius; ++tz) {
        for (int tx = player_tile_x - radius; tx <= player_tile_x + radius; ++tx) {
            const int dx = tx - player_tile_x, dz = tz - player_tile_z;
            if (dx * dx + dz * dz > r2) continue;
            if (!g_world->in_bounds(tx, tz)) continue;

            // ~1 tile em 48. Densidade escolhida para ler como campo pedregoso e nao como
            // calcamento: mais que isso e a pedra vira o terreno em vez de quebra-lo.
            const uint32_t h = hash2(tx, tz, 0x7A1Eu);
            if ((h % 48u) != 0u) continue;

            // So em chao natural exposto. Nada sobre agua/gelo/lava, nada dentro da base
            // (is_base_structure) e nada num tile com coisa em cima ou pilha - senao a pedra
            // atravessaria um bloco solido, que e' o pior artefato possivel aqui, ja que ela
            // nao tem colisao para justificar.
            const Block ground = g_world->get_ground(tx, tz);
            if (ground != Block::Stone && ground != Block::Dirt && ground != Block::Sand) continue;
            if (is_base_structure(ground)) continue;
            // CUIDADO com a semantica: World::get() NAO e' um slot de objeto que fica Air
            // quando vazio - ele guarda o bloco de SUPERFICIE, e num tile sem nada por cima
            // ele e' IGUAL ao get_ground(). Testar contra Block::Air rejeitava o mundo
            // inteiro (medido: 45 candidatos, 45 rejeitados aqui). Tile livre e' get()==ground.
            if (g_world->get(tx, tz) != ground) continue;
            if (g_world->stack_height_at(tx, tz) > 0) continue;

            const float base_y = (float)g_world->height_at(tx, tz) * kHeightScale;
            const float wx = (float)tx + (hash01(tx, tz, 0x11u) - 0.5f) * 0.6f;
            const float wz = (float)tz + (hash01(tx, tz, 0x22u) - 0.5f) * 0.6f;

            // Iluminacao e neblina por INSTANCIA, na cor do material: o sombreado por face ja
            // esta assado nas cores de vertice (o projeto nao manda normais para a GPU em
            // nenhum caminho de malha), entao o que sobra e' modular a peca inteira -
            // exatamente o que terrain_mesh.cpp faz por tile.
            float tr = 1.0f, tg = 1.0f, tb = 1.0f;
            if (g_lighting.enabled) {
                float lr, lg, lb;
                sample_lightmap(wx, wz, lr, lg, lb);
                const float depth = compute_depth_factor(base_y, rpy);
                tr *= lr * depth; tg *= lg * depth; tb *= lb * depth;
                apply_color_grading(tr, tg, tb);
            }
            if (g_frame_fog.enabled) {
                const float ddx = wx - g_camera.position.x;
                const float ddy = base_y - g_camera.position.y;
                const float ddz = wz - g_camera.position.z;
                const float d = std::sqrt(ddx * ddx + ddy * ddy + ddz * ddz);
                const float f = std::clamp((d - g_frame_fog.start) /
                                           std::max(1e-3f, g_frame_fog.end - g_frame_fog.start),
                                           0.0f, 1.0f);
                tr = tr + (g_frame_fog.r - tr) * f;
                tg = tg + (g_frame_fog.g - tg) * f;
                tb = tb + (g_frame_fog.b - tb) * f;
            }
            Color tint;
            tint.r = (unsigned char)(std::clamp(tr, 0.0f, 1.0f) * 255.0f);
            tint.g = (unsigned char)(std::clamp(tg, 0.0f, 1.0f) * 255.0f);
            tint.b = (unsigned char)(std::clamp(tb, 0.0f, 1.0f) * 255.0f);
            tint.a = 255;
            g_prop_material.maps[MATERIAL_MAP_DIFFUSE].color = tint;

            const int variant = (int)((h >> 8) % (uint32_t)kPropRockVariants);
            const float scale = 0.45f + hash01(tx, tz, 0x33u) * 0.40f;
            const float yaw = hash01(tx, tz, 0x44u) * 2.0f * PI;

            // A pedra e' gerada com a base em y = 0, entao basta pousar em base_y.
            Matrix xf = MatrixMultiply(MatrixMultiply(MatrixScale(scale, scale, scale),
                                                      MatrixRotateY(yaw)),
                                       MatrixTranslate(wx, base_y, wz));
            DrawMesh(g_rock_mesh[variant], g_prop_material, xf);
            ++drawn;
        }
    }
    return drawn;
}

void prop_meshes_shutdown() {
    if (!g_uploaded) return;
    for (int i = 0; i < kPropRockVariants; ++i) UnloadMesh(g_rock_mesh[i]);
    g_uploaded = false;
}

// ============= MINERIO COMO MASSA ROCHOSA =============

namespace {

struct OreInstance {
    float wx, by, wz;     // ja com o jitter aplicado
    float cs, sn;         // cosseno e seno do yaw, pre-calculados
    // Escala SEPARADA por eixo, de proposito. A horizontal e' livre (nada no jogo mede a
    // largura desenhada), mas a vertical nao: colisao, overlay de rachadura e a base da pilha
    // leem get_block_height() = 1.0 fixo, entao um topo abaixo de ~0.92 faz o jogador flutuar,
    // a rachadura boiar no ar e o bloco empilhado ficar com vao embaixo. Quem da variedade de
    // ALTURA sao os satelites, que sao pequenos e nao seguram o topo do tile.
    float scale_xz, scale_y;
    uint8_t variant;
    uint8_t lod;          // 0 = 80 faces, 1 = 20 faces
    uint8_t tile;         // indice na tabela kOreTiles abaixo
    uint8_t scrap;        // 0 = rocha (usa `lod`); 1 = sucata (variant e' o arquetipo)
    uint8_t tr, tg, tb, ta;   // tint ja com iluminacao e neblina; alpha do block_color
};

std::vector<OreInstance> g_ore_queue;

// Os blocos que viram rocha, na ordem usada por ore_tile_index(). A arte e' a que ja existe
// (textures.cpp) - pedra cinza com pintas da cor do minerio -, entao a identidade visual de
// cada um nao muda ao virar malha.
//
// Block::Stone entra aqui apesar de nao ser minerio: e' o pedregulho decorativo que a geracao
// espalha pelo terreno (world.cpp:1011), mais o rebordo das chamines vulcanicas (world.cpp:1225)
// e a ejecta de meteoro (main.cpp). Pela formula do gerador ele cobre entre 0,5% e 1,5% do mapa,
// ou seja e' o MAIOR volume de rocha do mundo - e continuava sendo desenhado como cubo, que e'
// a laje cinza quadrada que aparecia no terreno.
constexpr int kOreKinds = 6;
const Block   kOreBlocks[kOreKinds] = { Block::Coal, Block::Iron, Block::Copper,
                                        Block::Crystal, Block::Metal, Block::Stone };
const Tile    kOreTiles[kOreKinds]  = { Tile::CoalOre, Tile::IronOre, Tile::CopperOre,
                                        Tile::CrystalOre, Tile::MetalOre, Tile::Stone };
UvRect        g_ore_uv[kOreKinds];
bool          g_ore_uv_ready = false;

// Os blocos dos pontos de interesse. Nao sao rocha, entao cada um aponta para um ARQUETIPO da
// familia Scrap (a ordem e' a de SCRAP_KINDS em tools/gen_props.py: plate, cone, wedge, bell,
// cyl, mast, disc). Sao ~55 tiles no mapa inteiro, entao o custo e' irrelevante.
constexpr int kScrapKinds = 11;
const Block kScrapBlocks[kScrapKinds] = {
    Block::RocketHull, Block::RocketDoor, Block::DomeFrame, Block::RocketNose, Block::RocketFin,
    Block::RocketEngine, Block::PipeH, Block::PipeV, Block::Antenna, Block::RocketWindow,
    Block::DomeGlass
};
const uint8_t kScrapArch[kScrapKinds] = { 0, 0, 0, 1, 2, 3, 4, 4, 5, 6, 6 };
const Tile kScrapTiles[kScrapKinds] = {
    Tile::RocketHull, Tile::RocketDoor, Tile::DomeFrame, Tile::RocketNose, Tile::RocketFin,
    Tile::RocketEngine, Tile::Pipe, Tile::Pipe, Tile::Antenna, Tile::RocketWindow, Tile::DomeGlass
};
UvRect g_scrap_uv[kScrapKinds];

int scrap_index(Block b) {
    for (int i = 0; i < kScrapKinds; ++i) if (kScrapBlocks[i] == b) return i;
    return -1;
}

int ore_tile_index(Block b) {
    for (int i = 0; i < kOreKinds; ++i) if (kOreBlocks[i] == b) return i;
    return -1;
}

} // namespace

bool ore_mesh_supported(Block b) { return ore_tile_index(b) >= 0 || scrap_index(b) >= 0; }

void ore_mesh_queue(Block ore, int tx, int tz, float base_y, float tr, float tg, float tb, float ta, bool far_lod) {
    const int si = scrap_index(ore);
    const int ti = (si >= 0) ? -1 : ore_tile_index(ore);
    if (si < 0 && ti < 0) return;
    if (!g_ore_uv_ready) {
        for (int i = 0; i < kOreKinds; ++i) g_ore_uv[i] = atlas_uv(kOreTiles[i]);
        for (int i = 0; i < kScrapKinds; ++i) g_scrap_uv[i] = atlas_uv(kScrapTiles[i]);
        g_ore_uv_ready = true;
    }

    const uint8_t cr = (uint8_t)(std::clamp(tr, 0.0f, 1.0f) * 255.0f);
    const uint8_t cg = (uint8_t)(std::clamp(tg, 0.0f, 1.0f) * 255.0f);
    const uint8_t cb = (uint8_t)(std::clamp(tb, 0.0f, 1.0f) * 255.0f);
    const uint8_t ca = (uint8_t)(std::clamp(ta, 0.0f, 1.0f) * 255.0f);

    // Preenche os campos comuns e empilha. Tudo sai de hash da coordenada, entao a mesma pedra
    // aparece igual a cada frame e a cada sessao sem guardar um byte no mundo nem no save.
    auto push = [&](float ox, float oz, float sxz, float sy, float yaw, int variant, bool lod) {
        OreInstance in;
        in.wx = (float)tx + ox;
        in.by = base_y;
        in.wz = (float)tz + oz;
        in.cs = std::cos(yaw);
        in.sn = std::sin(yaw);
        in.scale_xz = sxz;
        in.scale_y = sy;
        in.variant = (uint8_t)variant;
        in.lod = lod ? (uint8_t)1 : (uint8_t)0;
        in.tile = (uint8_t)(si >= 0 ? si : ti);
        in.scrap = (si >= 0) ? (uint8_t)1 : (uint8_t)0;
        in.tr = cr; in.tg = cg; in.tb = cb; in.ta = ca;
        g_ore_queue.push_back(in);
    };

    const uint32_t h = hash2(tx, tz, 0x3C5Du);

    // ---- Sucata dos POIs: uma peca so', sem aglomerado ----
    // O arquetipo e' fixo pelo tipo de bloco (uma ogiva tem de ser uma ogiva); o que varia por
    // tile e' so' a rotacao e uma escala leve, para dois destrocos iguais nao ficarem identicos.
    if (si >= 0) {
        const float ssz = 0.88f + hash01(tx, tz, 0xA1u) * 0.12f;
        push(0.0f, 0.0f, ssz, ssz, hash01(tx, tz, 0xA2u) * 2.0f * PI, (int)kScrapArch[si], false);
        return;
    }

    // ---- Lump principal ----
    // Escala horizontal livre, e o JITTER e' acoplado a ela: a peca cabe num cilindro de raio
    // 0.50 * scale_xz, entao o deslocamento maximo que ainda a mantem dentro do tile e'
    // 0.50 * (1 - scale_xz). Quanto menor a pedra, mais ela pode andar - que e' exatamente o que
    // dissolve a leitura de grade. A AABB de mira e' tile_min..tile_max (+-0.5) e nao perdoa.
    const float sxz = 0.78f + hash01(tx, tz, 0x91u) * 0.22f;
    const float room = 0.50f * (1.0f - sxz);
    const float ox = (hash01(tx, tz, 0x92u) - 0.5f) * 2.0f * room;
    const float oz = (hash01(tx, tz, 0x93u) - 0.5f) * 2.0f * room;
    // Vertical quase intacta: 0.95..1.00 mantem o topo em 1.00..1.05.
    const float sy = 0.95f + hash01(tx, tz, 0x94u) * 0.05f;
    push(ox, oz, sxz, sy, hash01(tx, tz, 0x95u) * 2.0f * PI,
         (int)(h % (uint32_t)kPropOreVariants), far_lod);

    // ---- Satelites ----
    // So' de perto: de longe eles nao somam nada e dobrariam a contagem de instancias. Sempre na
    // malha de 20 faces - a 0.3 de escala ninguem distingue, e e' o que paga o orcamento.
    if (far_lod) return;
    const int sat_count = (int)((h >> 16) & 1u);       // 0 ou 1
    for (int i = 0; i < sat_count; ++i) {
        const uint32_t sh = hash2(tx * 7 + i * 31, tz * 13 - i * 17, 0x5EA1u);
        const float ssz = 0.22f + (float)((sh >> 4) & 0xFFu) / 255.0f * 0.28f;
        const float sroom = 0.50f - 0.50f * ssz;
        const float sox = ((float)((sh >> 12) & 0xFFu) / 255.0f - 0.5f) * 2.0f * sroom;
        const float soz = ((float)((sh >> 20) & 0xFFu) / 255.0f - 0.5f) * 2.0f * sroom;
        push(sox, soz, ssz, ssz, (float)(sh & 0xFFFu) / 4096.0f * 2.0f * PI,
             (int)(sh % (uint32_t)kPropOreLodVariants), true);
    }
}

int ore_mesh_flush() {
    const int count = (int)g_ore_queue.size();
    if (count == 0 || g_tex_atlas == 0) { g_ore_queue.clear(); return 0; }

    // ORDEM INVERTIDA DE PROPOSITO: rlSetTexture vem DEPOIS do rlBegin, ao contrario de
    // render_cube_3d_tex (main.cpp). Motivo, lido no rlgl.h: quando rlBegin troca o modo de
    // desenho, ele grava RLGL.State.defaultTextureId na entrada de draw nova (rlgl.h:1477).
    // Ligar o atlas ANTES seria apagado por essa linha. Chamado depois, com vertexCount ainda
    // zero, rlSetTexture so' grava o id - nao abre entrada nova nem insere padding de
    // alinhamento (rlgl.h:1651, que so' fecha a entrada se vertexCount > 0).
    rlBegin(RL_TRIANGLES);
    rlSetTexture(g_tex_atlas);

    for (const OreInstance& in : g_ore_queue) {
        // Dois niveis, escolhidos pelo chamador por distancia. Sao a MESMA rocha (mesmo seed,
        // mesmas ondas de deformacao), so' que uma com 80 faces e outra com 20 - por isso a
        // troca de nivel nao muda a silhueta e nao pisca.
        const bool scrap = (in.scrap != 0);
        const bool lod = (in.lod != 0);
        const float* pos = scrap ? kPropScrapPos[in.variant]
                                 : (lod ? kPropOreLodPos[in.variant] : kPropOrePos[in.variant]);
        const float* uv  = scrap ? kPropScrapUv[in.variant]
                                 : (lod ? kPropOreLodUv[in.variant]  : kPropOreUv[in.variant]);
        const uint8_t* col = scrap ? kPropScrapCol[in.variant]
                                   : (lod ? kPropOreLodCol[in.variant] : kPropOreCol[in.variant]);
        const int vcount = scrap ? kPropScrapVertexCount[in.variant]
                                 : (lod ? kPropOreLodVertexCount[in.variant] : kPropOreVertexCount[in.variant]);
        const UvRect& r = scrap ? g_scrap_uv[in.tile] : g_ore_uv[in.tile];
        const float du = r.u1 - r.u0, dv = r.v1 - r.v0;

        for (int k = 0; k < vcount; ++k) {
            // Rotacao LIVRE em Y, nao mais quartos de volta. E' seguro porque o gerador
            // normaliza cada variante por RAIO no plano XZ (0.50), entao a peca cabe no tile em
            // qualquer angulo - normalizar por caixa deixaria a diagonal chegar a 1.41.
            const float px = pos[k * 3 + 0] * in.scale_xz;
            const float ly = pos[k * 3 + 1] * in.scale_y;
            const float pz = pos[k * 3 + 2] * in.scale_xz;
            const float lx = px * in.cs - pz * in.sn;
            const float lz = px * in.sn + pz * in.cs;
            rlColor4ub((unsigned char)((int)col[k * 3 + 0] * (int)in.tr / 255),
                       (unsigned char)((int)col[k * 3 + 1] * (int)in.tg / 255),
                       (unsigned char)((int)col[k * 3 + 2] * (int)in.tb / 255), in.ta);
            rlTexCoord2f(r.u0 + uv[k * 2 + 0] * du, r.v0 + uv[k * 2 + 1] * dv);
            rlVertex3f(in.wx + lx, in.by + ly, in.wz + lz);
        }
    }
    rlEnd();

    // Devolve o lote a RL_QUADS COM o atlas ligado. Sem isto o proximo render_cube_3d_tex
    // faria rlSetTexture(atlas) - no-op, porque a entrada de draw atual ja tem o atlas - e
    // so' entao rlBegin(RL_QUADS), que trocaria o modo e AI apagaria a textura. O resultado
    // seria terreno branco/cinza achatado, a assinatura ja documentada em main.cpp.
    rlBegin(RL_QUADS);
    rlSetTexture(g_tex_atlas);
    rlEnd();

    g_ore_queue.clear();
    return count;
}
