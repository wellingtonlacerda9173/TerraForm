#include "terrain/lava_fx.h"

#include "game_clock.h"
#include "math_core.h"
#include "raymath.h"

#include <algorithm>
#include <cmath>

namespace terrain {
namespace {

constexpr float kEmberReach = 90.0f, kSmokeReach = 1400.0f;

float column_hash(const LavaPoint& p) {
    const float h = std::sin(p.x*12.9898f + p.z*78.233f)*43758.5453f;
    return h - std::floor(h);
}

}  // namespace

// Tufo de fumaça: bolas macias somadas, com a beira irregular.
Texture2D make_puff() {
    constexpr int kSize = 128;
    Image image = GenImageColor(kSize, kSize, BLANK);
    ImageFormat(&image, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    auto* pixels = (Color*)image.data;
    for (int y = 0; y < kSize; ++y) {
        for (int x = 0; x < kSize; ++x) {
            const float u = ((float)x + 0.5f)/kSize*2.0f - 1.0f, v = ((float)y + 0.5f)/kSize*2.0f - 1.0f;
            float density = 0.0f, shade = 0.0f;
            for (int i = 0; i < 11; ++i) {
                const float angle = (float)i*2.399f, away = 0.17f*std::sqrt((float)i);
                const float cx = std::cos(angle)*away, cy = std::sin(angle)*away, r = 0.40f - 0.018f*(float)i;
                const float d = ((u - cx)*(u - cx) + (v - cy)*(v - cy))/(r*r);
                const float blob = std::max(0.0f, 1.0f - d);
                density += blob*blob;
                shade += blob*blob*(0.75f - 0.45f*(v - cy)/r);      // cada bola é mais clara em cima
            }
            const float alpha = 1.0f - std::exp(-1.1f*density);
            const float light = density > 0.0f ? std::clamp(shade/density, 0.0f, 1.0f) : 0.7f;
            const auto grey = (unsigned char)std::lround(255.0f*light);
            pixels[y*kSize + x] = {grey, grey, grey, (unsigned char)std::lround(255.0f*alpha)};
        }
    }
    Texture2D texture = LoadTextureFromImage(image);
    UnloadImage(image);
    SetTextureFilter(texture, TEXTURE_FILTER_BILINEAR);
    return texture;
}

Smoking smoking_share(const LavaBlocks& whole_world) {
    int crater = 0, tip = 0;
    for (const auto* points : whole_world) {
        for (const LavaPoint& p : *points) {
            crater += p.kind == LavaPoint::Crater;
            tip += p.kind == LavaPoint::Tip;
        }
    }
    return {std::min(0.12f, 30.0f/(float)std::max(crater, 1)), std::min(1.0f, 16.0f/(float)std::max(tip, 1))};
}

void LavaFx::draw(const LavaBlocks& visible, const Smoking& smoking, Vector3 eye) {
    if (visible.empty()) return;
    if (!m_puff.id) m_puff = make_puff();
    const float time = (float)game_time();
    const Matrix view = rlGetMatrixModelview();
    const Vector3 right{view.m0, view.m4, view.m8}, up{view.m1, view.m5, view.m9};

    static std::vector<Puff> puffs;
    puffs.clear();
    gfx::begin_glow();
    rlBegin(RL_QUADS);
    for (const auto* points : visible) {
        for (const LavaPoint& p : *points) {
            const float hash = column_hash(p), away = Vector3Distance({p.x, p.y, p.z}, eye);
            if (hash > 0.80f && away < kEmberReach) {
                // Brasa subindo, uma a cada cinco colunas.
                const float t = std::fmod(time*0.45f + hash*31.0f, 1.0f), sway = std::sin(time*1.6f + hash*90.0f)*0.22f;
                const Vector3 at{p.x + sway, p.y + 0.1f + t*2.6f, p.z + 0.6f*sway};
                const float half = 0.028f*(1.0f - 0.6f*t)*(0.7f + 1.5f*std::fmod(hash*57.0f, 1.0f));
                rlColor4f(1.0f, 0.55f, 0.14f, (1.0f - t)*(1.0f - away/kEmberReach));
                const float corners[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
                for (const auto& c : corners) {
                    const Vector3 v = Vector3Add(at, Vector3Add(Vector3Scale(right, c[0]*half), Vector3Scale(up, c[1]*half)));
                    rlVertex3f(v.x, v.y, v.z);
                }
            }
            const bool crater = p.kind == LavaPoint::Crater;
            if (p.kind == LavaPoint::Flow || hash >= (crater ? smoking.crater : smoking.tip) || away > kSmokeReach) continue;
            const int count = crater ? 6 : 3;
            const float plume = crater ? 1.0f : 0.6f;
            for (int i = 0; i < count; ++i) {
                const float t = std::fmod(time*0.055f + hash*5.0f + (float)i/(float)count, 1.0f);
                const float drift = t*t*(4.0f + 16.0f*plume), sway = std::sin(time*0.35f + hash*12.0f + 5.0f*t)*(0.3f + 1.4f*t)*plume;
                Puff puff;
                puff.at = {p.x + drift + sway, p.y + 0.3f + t*(4.0f + 26.0f*plume), p.z + 0.35f*drift + 0.6f*sway};
                puff.size = (0.6f + 3.4f*t)*(0.45f + 1.1f*plume);
                puff.turn = hash*6.28f + (float)i*1.7f + 0.5f*t;
                puff.grey = 0.20f + 0.20f*t;
                puff.alpha = 0.50f*smoothstep01(0.0f, 0.12f, t)*(1.0f - smoothstep01(0.35f, 1.0f, t));
                puffs.push_back(puff);
            }
        }
    }
    rlEnd();
    gfx::end_glow();
    draw_puffs(m_puff, puffs, eye);
}

void draw_puffs(Texture2D texture, std::vector<Puff>& puffs, Vector3 eye) {
    const Matrix view = rlGetMatrixModelview();
    const Vector3 right{view.m0, view.m4, view.m8}, up{view.m1, view.m5, view.m9};
    for (Puff& puff : puffs) puff.depth = Vector3DistanceSqr(puff.at, eye);
    std::sort(puffs.begin(), puffs.end(), [](const Puff& a, const Puff& b) { return a.depth > b.depth; });
    rlSetTexture(texture.id);
    rlBegin(RL_QUADS);
    rlNormal3f(0.0f, 1.0f, 0.0f);
    for (const Puff& puff : puffs) {
        const float c = std::cos(puff.turn)*puff.size, s = std::sin(puff.turn)*puff.size;
        const Vector3 x = Vector3Add(Vector3Scale(right, c), Vector3Scale(up, s)), y = Vector3Add(Vector3Scale(right, -s), Vector3Scale(up, c));
        // A coordenada passada de 4 diz ao lit.fs quanto o quadro brilha sozinho.
        const float lit = puff.fire > 0.0f ? 4.0f*(1.0f + std::round(2.0f*std::min(puff.fire, 1.0f))) : 0.0f;
        if (puff.fire > 0.0f) rlColor4f(1.0f, 0.24f + 0.32f*puff.fire, 0.03f + 0.10f*puff.fire, puff.alpha);
        else rlColor4f(puff.grey, puff.grey*0.95f, puff.grey*0.92f, puff.alpha);
        const float corners[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
        for (const auto& k : corners) {
            const Vector3 v = Vector3Add(puff.at, Vector3Add(Vector3Scale(x, k[0]), Vector3Scale(y, k[1])));
            rlTexCoord2f(lit + 0.5f + 0.5f*k[0], 0.5f - 0.5f*k[1]);
            rlVertex3f(v.x, v.y, v.z);
        }
    }
    rlEnd();
    rlSetTexture(0);
}

void LavaFx::unload() {
    if (m_puff.id) UnloadTexture(m_puff);
    m_puff = {};
}

}  // namespace terrain
