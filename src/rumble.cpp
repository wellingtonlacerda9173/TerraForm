#include "rumble.h"

#include "actions.h"
#include "audio.h"
#include "game_state.h"
#include "input.h"
#include "session_state.h"

#include <algorithm>
#include <array>
#include <cmath>

#ifdef _WIN32
#include "platform.h"
#include <Xinput.h>
#endif

extern GameSettings g_settings;

namespace {

// Grave e agudo com força 0 e com força 1, antes do ajuste do jogador.
struct Feel { float low0, low1, high0, high1, seconds; };
constexpr std::array<Feel, (size_t)Rumble::Count> kFeel = {{
    {0.12f, 0.12f, 0.10f, 0.10f, 0.04f},    // Dig
    {0.30f, 0.30f, 0.20f, 0.20f, 0.09f},    // Break
    {0.15f, 0.15f, 0.35f, 0.35f, 0.06f},    // Shot
    {0.00f, 0.12f, 0.02f, 0.30f, 0.05f},    // Charge
    {0.00f, 0.00f, 0.25f, 0.25f, 0.04f},    // Hit
    {0.60f, 0.60f, 0.30f, 0.30f, 0.18f},    // Hurt
    {0.20f, 0.60f, 0.20f, 0.20f, 0.16f},    // Land
    {0.08f, 0.08f, 0.12f, 0.12f, 0.05f},    // Jet
    {0.00f, 0.00f, 0.30f, 0.30f, 0.05f},    // Done
    {0.00f, 0.00f, 0.18f, 0.18f, 0.12f},    // Denied
    {0.40f, 0.90f, 0.30f, 0.30f, 0.20f},    // Crash
    {0.00f, 0.15f, 0.00f, 0.00f, 0.05f},    // Road
    {0.00f, 1.00f, 0.00f, 0.50f, 0.33f},    // Quake
    {0.25f, 0.25f, 0.00f, 0.00f, 0.08f},    // LowAir
    {0.50f, 0.50f, 0.40f, 0.40f, 0.25f},    // Sample
}};

// Um lugar por evento: repetir o mesmo recomeça, e eventos diferentes se cruzam sem um cortar o outro.
struct Pulse { float strength = 0.0f, left = 0.0f; };
using Hands = std::array<Pulse, (size_t)Rumble::Count>;
std::array<Hands, kMaxPlayers> s_hands{};
SESSION_STATE(s_hands);

int s_orders = 0;                       // conta para fora do jogo: fica de fora do estado de sessão

RumbleLevel level_of(Rumble event, const Pulse& pulse) {
    if (pulse.left <= 0.0f) return {};
    const Feel& feel = kFeel[(size_t)event];
    const float part = pulse.left/feel.seconds;
    const bool gap = event == Rumble::Denied && part > 1.0f/3.0f && part < 2.0f/3.0f;
    const float fade = gap ? 0.0f : event == Rumble::Quake ? part : 1.0f;
    return {fade*(feel.low0 + (feel.low1 - feel.low0)*pulse.strength),
            fade*(feel.high0 + (feel.high1 - feel.high0)*pulse.strength)};
}

#ifdef _WIN32
using GetState = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
using SetState = DWORD(WINAPI*)(DWORD, XINPUT_VIBRATION*);

struct XInput {
    GetState get = nullptr;
    SetState set = nullptr;
    XInput() {
        // Só da pasta do Windows: uma cópia largada ao lado do jogo não é carregada.
        for (const char* name : {"xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll"}) {
            const HMODULE module = LoadLibraryExA(name, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
            if (!module) continue;
            get = (GetState)(void*)GetProcAddress(module, "XInputGetState");
            set = (SetState)(void*)GetProcAddress(module, "XInputSetState");
            if (get && set) return;
        }
        get = nullptr;
        set = nullptr;
    }
};
const XInput& xinput() {
    static const XInput api;
    return api;
}

bool speaks_xinput(int pad) {
    const std::string& name = pad_name(pad);
    return pad_connected(pad) && (name.find("Xbox") != std::string::npos || name.find("XInput") != std::string::npos);
}

// A GLFW não conta em que vaga do XInput está cada controle, mas os abre na ordem das vagas: o segundo que fala
// XInput é o da segunda vaga ocupada. Perguntar por vaga vazia custa caro, então só quando os ligados mudam.
int slot_of(int pad) {
    static std::array<int, kPadCount> slots{};
    static unsigned known = ~0u;
    unsigned present = 0;
    for (int i = 0; i < kPadCount; ++i)
        if (speaks_xinput(i)) present |= 1u << i;
    if (present != known) {
        known = present;
        slots.fill(-1);
        int next = 0;
        for (DWORD slot = 0; slot < XUSER_MAX_COUNT; ++slot) {
            XINPUT_STATE ignored{};
            if (xinput().get(slot, &ignored) != ERROR_SUCCESS) continue;
            while (next < kPadCount && !(present >> next & 1u)) ++next;
            if (next < kPadCount) slots[(size_t)next++] = (int)slot;
        }
    }
    return slots[(size_t)pad];
}

void send(int pad, RumbleLevel level) {
    static std::array<RumbleLevel, kPadCount> sent{};
    RumbleLevel& last = sent[(size_t)pad];
    constexpr float kStep = 0.02f;
    const bool silence = level.low == 0.0f && level.high == 0.0f && (last.low > 0.0f || last.high > 0.0f);
    if (!silence && std::fabs(level.low - last.low) < kStep && std::fabs(level.high - last.high) < kStep) return;
    if (!speaks_xinput(pad) || !xinput().set) return;
    const int slot = slot_of(pad);
    if (slot < 0) return;
    last = level;
    XINPUT_VIBRATION order{(WORD)(level.low*65535.0f), (WORD)(level.high*65535.0f)};
    xinput().set((DWORD)slot, &order);
    ++s_orders;
}
#else
void send(int, RumbleLevel) {}
#endif

void send_all() {
    if (input_is_simulated()) return;
    for (int pad = 0; pad < kPadCount; ++pad) {
        RumbleLevel level{};
        for (int player = 0; player < kMaxPlayers; ++player)
            if (pad_of(player) == pad && input_has_focus()) level = rumble_level(player);
        send(pad, level);
    }
}

}  // namespace

void rumble(Rumble event, float strength, int player) {
    play_feel_sound(event, strength);
    if (uses_pad(player) && strength > 0.0f)
        s_hands[(size_t)player][(size_t)event] = {std::clamp(strength, 0.0f, 1.0f), kFeel[(size_t)event].seconds};
}

void rumble_update(float dt) {
    for (Hands& hands : s_hands)
        for (size_t i = 0; i < hands.size(); ++i) {
            const bool silent = !input_has_focus() || (g_state != GameState::Playing && (Rumble)i != Rumble::Sample);
            hands[i].left = silent ? 0.0f : std::max(0.0f, hands[i].left - dt);
        }
    send_all();
}

void rumble_stop() {
    s_hands.fill({});
    send_all();
}

RumbleLevel rumble_level(int player) {
    RumbleLevel level{};
    for (size_t i = 0; i < kFeel.size(); ++i) {
        const RumbleLevel one = level_of((Rumble)i, s_hands[(size_t)player][i]);
        level = {std::max(level.low, one.low), std::max(level.high, one.high)};
    }
    return {level.low*g_settings.pad_vibration, level.high*g_settings.pad_vibration};
}

int rumble_orders() { return s_orders; }
