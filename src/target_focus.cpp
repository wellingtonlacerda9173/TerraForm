#include "target_focus.h"

#include "aim_camera.h"
#include "anim/spring.h"
#include "camera.h"
#include "creatures.h"
#include "creatures/rig.h"
#include "game_state.h"
#include "session_state.h"

#include <algorithm>
#include <cmath>

extern GameSettings g_settings;

namespace {

constexpr float kDegrees = 180.0f/kPi;
constexpr float kReach = 40.0f, kLetGo = 45.0f;             // metros, a partir do jogador
constexpr float kCone = 20.0f, kNextCone = 12.0f;           // graus, a partir do corpo da criatura
constexpr float kHiddenSeconds = 0.6f, kNextSeconds = 0.25f;

struct Focus {
    uint32_t id = 0;                    // 0 = vista livre
    Vec3 mark;                          // do pé da criatura ao ponto que a vista segue, sem o balanço da passada
    Vec2 aside;                         // ajuste do jogador dentro do corpo: metros para a direita e para cima
    Vec2 behind;                        // graus que faltam para a vista chegar: giro e inclinação
    bool fresh = false;                 // trocou agora: o que falta ainda não foi medido
    bool arriving = true;               // ainda indo até ela: gira mais depressa do que acompanhando
    bool close = false;                 // perto demais para a vista acompanhar
    float grip = 1.0f;                  // 0..1: volta aos poucos a acompanhar quem estava perto demais
    float spare = 0.0f;                 // graus que a vista ainda pode girar neste quadro do jogo
    float asked = 0.0f;                 // graus que o jogador pediu: passam por cima do limite
    float hidden = 0.0f;                // há quanto tempo está atrás de um obstáculo
    float next = 0.0f;                  // o alvo caiu: falta isto para procurar outro
    float settle = 0.0f;                // o resto do gesto que trocou de alvo não mexe na mira
};
Focus s_focus;
SESSION_STATE(s_focus);

struct Mark { Vec3 at; float radius; };

bool core_shown(const Creature& c) { return c.type == EnemyType::Guardian && boss_state().core_open; }

Mark mark_of(const Creature& c) {
    const creatures::Rig* rig = c.body.rig();
    const float scale = enemy_archetype(c.type).scale;
    if (!c.body.ready() || !rig->hit) return {{c.x, c.y + 0.5f*scale, c.z}, 0.4f*scale};
    // Com o núcleo do Guardião aberto, é nele que se atira.
    const bool core = rig->core && core_shown(c);
    const Vector3 at = c.body.at(core ? rig->core : rig->hit).position;
    return {{at.x, at.y, at.z}, core ? rig->core_radius : rig->hit_radius};
}

Vec3 foot_of(const Creature& c) { return {c.x, c.y + c.hop, c.z}; }

Vec3 player_eye() {
    constexpr float kEyes = 1.6f;
    const Vec2 body = get_player_render_pos();
    return {body.x, get_player_render_y() + kEyes, body.y};
}

bool in_sight(const Vec3& from, const Vec3& to) {
    const Vec3 way = vec3_sub(to, from);
    const float length = vec3_length(way);
    for (float t = 0.8f; t < length - 0.6f; t += 0.5f)
        if (aim_blocked(vec3_add(from, vec3_scale(way, t/length)), 0.0f)) return false;
    return true;
}

// Giro e inclinação de uma direção, na convenção da câmera.
struct Heading { float yaw, pitch; };
Heading heading_of(const Vec3& way) {
    return {std::atan2(-way.x, -way.z)*kDegrees, std::asin(std::clamp(-way.y/vec3_length(way), -1.0f, 1.0f))*kDegrees};
}

bool can_focus(const Creature& c, const Vec3& from) {
    return c.hp > 0 && !c.gone && vec3_length(vec3_sub(mark_of(c).at, from)) <= kReach;
}

// A criatura à vista mais perto da linha `view`, a no máximo `within` graus dela.
const Creature* nearest(const Vec3& eye, const Vec3& view, float within) {
    const Vec3 from = player_eye();
    const Creature* found = nullptr;
    for (const Creature& c : g_creatures) {
        if (!can_focus(c, from)) continue;
        const Mark mark = mark_of(c);
        const Vec3 to = vec3_sub(mark.at, eye);
        const float away = std::max(vec3_length(to), 0.01f);
        const float angle = std::acos(std::clamp(vec3_dot(to, view)/(away*vec3_length(view)), -1.0f, 1.0f));
        const float off = (angle - std::atan2(mark.radius, away))*kDegrees;
        if (off >= within || !in_sight(from, mark.at)) continue;
        within = off;
        found = &c;
    }
    return found;
}

const Creature* focused() {
    if (s_focus.id == 0) return nullptr;
    for (const Creature& c : g_creatures)
        if (c.id == s_focus.id) return c.hp > 0 && !c.gone ? &c : nullptr;
    return nullptr;
}

Vec3 view_line() { return vec3_sub(g_camera.target, g_camera.position); }

Vec3 focus_point(const Creature& c) { return vec3_add(foot_of(c), s_focus.mark); }

// Do jogador à criatura, na horizontal.
float apart(const Creature& c) {
    const Vec3 at = focus_point(c);
    const Vec2 body = get_player_render_pos();
    return std::hypot(at.x - body.x, at.z - body.y);
}

void hold(const Creature& c) {
    s_focus = {};
    s_focus.id = c.id;
    s_focus.mark = vec3_sub(mark_of(c).at, foot_of(c));
    s_focus.fresh = true;
    s_focus.close = apart(c) < kNearestAim;
}

// Para onde a vista aponta quando o centro da tela cai no ponto focado.
Heading heading_to_aim(const Creature& c) {
    constexpr float kBeside = 0.7f;     // de perto, um ajuste para o lado levaria o ponto para onde nenhum giro alcança
    const Vec3 at = focus_point(c), to = vec3_sub(at, g_camera.position);
    const float away = std::max(std::hypot(to.x, to.z), 0.01f), room = std::max(0.0f, apart(c) - kBeside);
    const float aside = std::clamp(s_focus.aside.x, -room, room);
    const Heading there = heading_of({to.x - to.z/away*aside, to.y + s_focus.aside.y, to.z + to.x/away*aside});
    return {there.yaw, std::clamp(there.pitch, GameCamera::min_pitch, GameCamera::max_pitch)};
}

// Giro e inclinação de uma direção à outra, pelo caminho mais curto.
Vec2 turn_between(const Heading& from, const Heading& to) { return {anim::angle_delta(from.yaw, to.yaw), to.pitch - from.pitch}; }

}  // namespace

Vec3 view_direction(float yaw, float pitch) {
    const float y = yaw/kDegrees, p = pitch/kDegrees;
    return {-std::sin(y)*std::cos(p), -std::sin(p), -std::cos(y)*std::cos(p)};
}

FocusLevel target_focus_level() { return (FocusLevel)std::clamp(g_settings.target_focus, 0, 2); }

std::optional<Vec3> target_focus_begin(const Vec3& eye, const Vec3& ray) {
    s_focus = {};
    if (target_focus_level() == FocusLevel::Off) return std::nullopt;
    const Creature* found = nearest(eye, ray, kCone);
    if (!found) return std::nullopt;
    if (target_focus_level() == FocusLevel::Follow) hold(*found);
    return mark_of(*found).at;
}

void target_focus_end() { s_focus = {}; }
bool target_focus_held() { return focused() != nullptr; }
bool target_focus_leads() { return target_focus_held() && !s_focus.close; }

void target_focus_nudge(float yaw, float pitch) {
    const Creature* c = focused();
    if (!c || s_focus.settle > 0.0f) return;
    const Heading before = heading_to_aim(*c);
    const float away = vec3_length(vec3_sub(focus_point(*c), g_camera.position));
    s_focus.aside.x -= yaw/kDegrees*away;
    s_focus.aside.y -= pitch/kDegrees*away;
    // Do pé ao alto da cabeça, e pouco além dos ombros.
    const bool body = c->body.ready();
    const float scale = enemy_archetype(c->type).scale;
    const float height = body ? c->body.rig()->height : scale, wide = body ? 0.5f*std::min(height, c->body.rig()->length) : 0.5f*scale;
    s_focus.aside.x = std::clamp(s_focus.aside.x, -wide, wide);
    s_focus.aside.y = std::clamp(s_focus.aside.y, 0.1f*height - s_focus.mark.y, std::max(0.0f, height - s_focus.mark.y));
    s_focus.asked += vec2_length(turn_between(before, heading_to_aim(*c)));
}

void target_focus_fling(const Vec2& way) {
    const Creature* now = focused();
    if (!now || s_focus.settle > 0.0f || vec2_length(way) < 1e-4f) return;
    constexpr float kHalfFan = 0.5f, kWidest = 75.0f, kSettle = 0.25f;      // cosseno de 60 graus; graus
    const Vec3 eye = g_camera.position, from = player_eye();
    const Heading here = heading_of(s_focus.close ? view_line() : vec3_sub(focus_point(*now), eye));
    const Creature* found = nullptr;
    float least = 0.0f;
    for (const Creature& c : g_creatures) {
        if (c.id == now->id || !can_focus(c, from)) continue;
        const Heading there = heading_of(vec3_sub(mark_of(c).at, eye));
        const Vec2 off{-anim::angle_delta(here.yaw, there.yaw), here.pitch - there.pitch};
        const float turn = vec2_length(off);
        const float along = (off.x*way.x + off.y*way.y)/std::max(turn*vec2_length(way), 1e-4f);
        const float cost = turn*(2.0f - along);         // a mais perto, e de preferência bem naquela direção
        if (along < kHalfFan || turn > kWidest || (found && cost >= least) || !in_sight(from, mark_of(c).at)) continue;
        least = cost;
        found = &c;
    }
    if (!found) return;
    hold(*found);
    s_focus.settle = kSettle;
}

void target_focus_update(float dt) {
    constexpr float kArrive = 0.045f, kSteady = 0.08f;      // meias-vidas: chegar ao alvo; balanço do corpo dele
    constexpr float kArriving = 360.0f, kFollowing = 220.0f, kGripSeconds = 0.25f;      // graus por segundo
    const Creature* c = focused();
    if (!c) {
        if (s_focus.id != 0) {
            s_focus = {};
            s_focus.next = kNextSeconds;
        }
        if (s_focus.next <= 0.0f) return;
        s_focus.next -= dt;
        if (s_focus.next > 0.0f) return;
        if (const Creature* next = nearest(g_camera.position, view_line(), kNextCone)) hold(*next);
        return;
    }
    const Vec3 mark = mark_of(*c).at, from = player_eye();
    s_focus.hidden = in_sight(from, mark) ? 0.0f : s_focus.hidden + dt;
    if (s_focus.hidden >= kHiddenSeconds || vec3_length(vec3_sub(mark, from)) > kLetGo) return target_focus_end();
    const Vec3 wanted = vec3_sub(mark, foot_of(*c));
    s_focus.mark = vec3_add(s_focus.mark, vec3_scale(vec3_sub(wanted, s_focus.mark), anim::ease_rate(kSteady, dt)));
    s_focus.behind = vec2_scale(s_focus.behind, 1.0f - anim::ease_rate(kArrive, dt));
    s_focus.arriving = s_focus.arriving && (s_focus.fresh || vec2_length(s_focus.behind) > 1.0f);
    s_focus.grip = std::min(1.0f, s_focus.grip + dt/kGripSeconds);
    s_focus.spare = (s_focus.arriving ? kArriving : kFollowing)*s_focus.grip*dt;
    s_focus.settle = std::max(0.0f, s_focus.settle - dt);
}

// A conta sai da posição final da lente: onde quer que a câmera tenha cabido, o centro da tela cai no ponto focado. Roda
// mais de uma vez por quadro, e por isso o quanto a vista pode girar vem de target_focus_update().
void target_focus_apply() {
    constexpr float kFollowAgain = 1.3f;
    const Creature* c = focused();
    if (!c) return;
    s_focus.close = apart(*c) < (s_focus.close ? kFollowAgain : kNearestAim);
    if (s_focus.close) {
        s_focus.fresh = true;
        s_focus.arriving = false;
        s_focus.grip = s_focus.asked = 0.0f;
        return;
    }
    const Vec3 view = view_line();
    const Heading here = heading_of(view), there = heading_to_aim(*c);
    if (s_focus.fresh) s_focus.behind = turn_between(there, here);
    s_focus.fresh = false;
    s_focus.spare += s_focus.asked;
    s_focus.asked = 0.0f;
    const Heading wanted{there.yaw + s_focus.behind.x, std::clamp(there.pitch + s_focus.behind.y, GameCamera::min_pitch, GameCamera::max_pitch)};
    Vec2 turn = turn_between(here, wanted);
    if (const float degrees = vec2_length(turn); degrees > s_focus.spare) {
        turn = vec2_scale(turn, s_focus.spare/degrees);
        s_focus.behind = turn_between(there, {here.yaw + turn.x, here.pitch + turn.y});
    }
    s_focus.spare -= vec2_length(turn);
    g_camera.yaw = here.yaw + turn.x;
    g_camera.yaw -= 360.0f*std::floor(g_camera.yaw/360.0f);
    g_camera.pitch = here.pitch + turn.y;
    g_camera.target = vec3_add(g_camera.position, vec3_scale(view_direction(g_camera.yaw, g_camera.pitch), vec3_length(view)));
}

float target_focus_friction(const Vec3& eye, const Vec3& view) {
    switch (target_focus_level()) {
        case FocusLevel::Turn: return nearest(eye, view, 3.0f) ? 0.60f : 1.0f;
        case FocusLevel::Follow: return nearest(eye, view, 5.0f) ? 0.40f : 1.0f;
        default: return 1.0f;
    }
}

std::optional<FocusMark> target_focus_mark() {
    const Creature* c = focused();
    if (!c) return std::nullopt;
    const bool body = c->body.ready(), core = core_shown(*c);
    const float whole = body ? 0.5f*c->body.rig()->height : 0.5f*enemy_archetype(c->type).scale;
    return FocusMark{focus_point(*c), core && body ? 1.6f*c->body.rig()->core_radius : whole,
                     creature_weak_ahead(*c, g_camera.position, vec3_normalize(view_line()))};
}
