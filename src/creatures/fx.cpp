#include "creatures/internal.h"

#include "camera.h"
#include "raymath.h"
#include "player_physics.h"
#include "render_primitives.h"
#include "session_state.h"

// Efeitos curtos do combate: faisca, estilhaco, fumaca, poeira, clarao e queimado. Tudo em metros e
// discreto; cor de fogo so' onde ha' calor de verdade.
namespace creatures {
namespace {

enum class Kind : uint8_t { Spark, Chip, Smoke, Flash };

struct Particle {
    Kind kind;
    Vector3 at, velocity, color;
    float size, grow, life, span, alpha, weight;
};
struct Mark { Vector3 at; float size, time; };

constexpr size_t kMaxParticles = 420;
constexpr size_t kMaxMarks = 40;
constexpr float kMarkSeconds = 25.0f;           // pedido do jogador: marcas de queimado que duram

std::vector<Particle> s_particles;
std::vector<Mark> s_marks;
SESSION_STATE(s_particles);
SESSION_STATE(s_marks);

void add(const Particle& particle) {
    if (s_particles.size() >= kMaxParticles) s_particles.erase(s_particles.begin());
    s_particles.push_back(particle);
}

Vector3 scatter(float amount) {
    return {random_between(-amount, amount), random_between(-amount, amount), random_between(-amount, amount)};
}

}  // namespace

void fx_sparks(Vector3 at, Vector3 way, int count, float speed, Vector3 color) {
    for (int i = 0; i < count; ++i) {
        const Vector3 v = Vector3Scale(Vector3Add(way, scatter(0.75f)), speed*random_between(0.4f, 1.0f));
        add({Kind::Spark, at, v, color, random_between(0.010f, 0.022f), 0.0f, 0.0f, random_between(0.14f, 0.38f), 0.9f, 7.0f});
    }
}

void fx_chips(Vector3 at, Vector3 way, int count, float size, Vector3 color) {
    for (int i = 0; i < count; ++i) {
        const Vector3 v = Vector3Scale(Vector3Add(way, scatter(0.8f)), random_between(1.2f, 3.6f)*std::sqrt(size/0.05f));
        const float shade = random_between(0.75f, 1.1f);
        add({Kind::Chip, at, v, Vector3Scale(color, shade), size*random_between(0.5f, 1.2f), 0.0f, 0.0f, random_between(0.7f, 1.5f), 1.0f, 9.0f});
    }
}

void fx_smoke(Vector3 at, Vector3 way, float size, float life, float alpha) {
    const Vector3 v = Vector3Add(Vector3Scale(way, 0.5f), Vector3{random_between(-0.12f, 0.12f), random_between(0.25f, 0.5f), random_between(-0.12f, 0.12f)});
    add({Kind::Smoke, at, v, {0.30f, 0.28f, 0.27f}, size, 1.8f*size, 0.0f, life*random_between(0.8f, 1.2f), alpha, 0.0f});
}

void fx_dust(Vector3 at, float size, int count, float speed) {
    for (int i = 0; i < count; ++i) {
        const float a = (float)i/(float)count*2.0f*PI + random_between(-0.3f, 0.3f), v = speed*random_between(0.5f, 1.0f);
        add({Kind::Smoke, {at.x + 0.3f*size*std::cos(a), at.y + 0.2f*size, at.z + 0.3f*size*std::sin(a)}, {v*std::cos(a), 0.25f*speed*random_between(0.3f, 1.0f), v*std::sin(a)},
             {0.62f, 0.46f, 0.36f}, size*random_between(0.7f, 1.1f), 1.5f*size, 0.0f, random_between(0.7f, 1.5f), 0.26f, 0.0f});
    }
}

void fx_flash(Vector3 at, float radius, Vector3 color, float life) {
    add({Kind::Flash, at, {}, color, radius, radius, 0.0f, life, 0.85f, 0.0f});
}

// Anel de estilhacos rente ao chao (pedido do jogador: efeito de explosao no local do impacto).
void fx_ring(Vector3 at, float radius, int chunks) {
    for (int i = 0; i < chunks; ++i) {
        const float a = (float)i/(float)chunks*2.0f*PI + random_between(-0.2f, 0.2f), v = radius/0.30f*random_between(0.7f, 1.0f);
        add({Kind::Chip, {at.x, at.y + 0.03f, at.z}, {v*std::cos(a), random_between(0.4f, 1.5f), v*std::sin(a)},
             {0.52f, 0.34f, 0.24f}, random_between(0.015f, 0.04f), 0.0f, 0.0f, random_between(0.3f, 0.7f), 1.0f, 9.0f});
    }
}

void fx_scorch(Vector3 at, float size) {
    if (s_marks.size() >= kMaxMarks) s_marks.erase(s_marks.begin());
    s_marks.push_back({at, size, kMarkSeconds});
}

void fx_shake(float amount, Vector3 at) {
    const float d = std::hypot(at.x - g_player.pos.x, at.z - g_player.pos.y);
    camera_shake_add(amount*std::clamp(1.0f - d/45.0f, 0.0f, 1.0f));
}

void fx_update(float dt) {
    for (size_t i = 0; i < s_particles.size();) {
        Particle& p = s_particles[i];
        p.life += dt;
        if (p.life >= p.span) {
            s_particles[i] = s_particles.back();
            s_particles.pop_back();
            continue;
        }
        p.velocity.y -= p.weight*dt;
        if (p.kind == Kind::Smoke) p.velocity = Vector3Scale(p.velocity, std::exp(-1.9f*dt));
        p.at = Vector3Add(p.at, Vector3Scale(p.velocity, dt));
        p.size += p.kind == Kind::Smoke || p.kind == Kind::Flash ? p.grow*dt : 0.0f;
        if (p.kind == Kind::Chip && p.velocity.y < 0.0f) {
            const float floor = ground_height(p.at.x, p.at.z) + 0.4f*p.size;
            if (p.at.y < floor) {
                p.at.y = floor;
                p.velocity = {0.35f*p.velocity.x, -0.3f*p.velocity.y, 0.35f*p.velocity.z};
            }
        }
        ++i;
    }
    for (size_t i = 0; i < s_marks.size();) {
        s_marks[i].time -= dt;
        if (s_marks[i].time <= 0.0f) s_marks.erase(s_marks.begin() + (long)i);
        else ++i;
    }
}

void soft_disc(Vector3 center, float radius, Vector3 color, float alpha) {
    render_glow_disc_3d(v3(center), radius, color.x, color.y, color.z, alpha, 12);
}

void ground_disc(Vector3 center, float radius, Vector3 color, float alpha) {
    constexpr int kSides = 18;
    rlBegin(RL_TRIANGLES);
    for (int i = 0; i < kSides; ++i) {
        const float a = 2.0f*PI*(float)i/(float)kSides, b = 2.0f*PI*(float)(i + 1)/(float)kSides;
        const Vector3 p{center.x + radius*std::cos(a), 0.0f, center.z + radius*std::sin(a)};
        const Vector3 q{center.x + radius*std::cos(b), 0.0f, center.z + radius*std::sin(b)};
        rlColor4f(color.x, color.y, color.z, alpha);
        rlVertex3f(center.x, center.y, center.z);
        rlColor4f(color.x, color.y, color.z, 0.0f);
        rlVertex3f(q.x, center.y, q.z);
        rlVertex3f(p.x, center.y, p.z);
    }
    rlEnd();
}

// Anel que acompanha o relevo, apagado nas duas bordas.
void ground_ring(float x, float z, float radius, float width, Vector3 color, float alpha, float lift) {
    constexpr int kSides = 56;
    Vector3 rim[kSides + 1][3];
    for (int i = 0; i <= kSides; ++i) {
        const float a = 2.0f*PI*(float)i/(float)kSides;
        for (int k = 0; k < 3; ++k) {
            const float r = std::max(radius + (float)(k - 1)*0.5f*width, 0.0f);
            const float px = x + r*std::cos(a), pz = z + r*std::sin(a);
            rim[i][k] = {px, ground_height(px, pz) + (k == 1 ? lift : 0.04f), pz};
        }
    }
    // Vista de dentro e de fora com uma face so': duas coincidentes brigavam entre si e serrilhavam a onda.
    rlDrawRenderBatchActive();
    rlDisableBackfaceCulling();
    rlBegin(RL_TRIANGLES);
    auto vertex = [&](Vector3 p, float a) { rlColor4f(color.x, color.y, color.z, a); rlVertex3f(p.x, p.y, p.z); };
    for (int i = 0; i < kSides; ++i)
        for (int k = 0; k < 2; ++k) {
            const float in = k == 0 ? 0.0f : alpha, out = k == 0 ? alpha : 0.0f;
            const Vector3 a = rim[i][k], b = rim[i][k + 1], c = rim[i + 1][k], d = rim[i + 1][k + 1];
            vertex(a, in); vertex(c, in); vertex(b, out);
            vertex(b, out); vertex(c, in); vertex(d, out);
        }
    rlEnd();
    rlDrawRenderBatchActive();
    rlEnableBackfaceCulling();
}

void fx_draw(bool glow) {
    if (!glow) {
        for (const Mark& mark : s_marks)
            ground_disc({mark.at.x, mark.at.y + 0.02f, mark.at.z}, mark.size, {0.05f, 0.04f, 0.03f}, 0.75f*std::min(mark.time/6.0f, 1.0f));
        for (const Particle& p : s_particles) {
            const float t = p.life/p.span;
            if (p.kind == Kind::Smoke) soft_disc(p.at, p.size, p.color, p.alpha*std::min(8.0f*t, 1.0f)*(1.0f - t));
            else if (p.kind == Kind::Chip) {
                const float s = p.size*std::min(4.0f*(1.0f - t), 1.0f);
                render_box_oriented_3d(v3(p.at), s, 0.7f*s, s, 9.0f*p.life + p.size*300.0f, p.color.x, p.color.y, p.color.z, 1.0f);
            }
        }
        return;
    }
    for (const Particle& p : s_particles) {
        const float t = p.life/p.span;
        if (p.kind == Kind::Spark) {
            const Vector3 tail = Vector3Subtract(p.at, Vector3Scale(p.velocity, 0.028f));
            render_beam_3d(v3(tail), v3(p.at), p.size, p.color.x, p.color.y, p.color.z, p.alpha*(1.0f - t));
        } else if (p.kind == Kind::Flash) {
            soft_disc(p.at, p.size, p.color, p.alpha*(1.0f - t));
        }
    }
}

void fx_reset() {
    s_particles.clear();
    s_marks.clear();
}

}  // namespace creatures
