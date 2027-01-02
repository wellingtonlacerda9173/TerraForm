#pragma once

// Interno a campanha: o estado partilhado entre campaign*.cpp.

#include "campaign/campaign.h"
#include "gfx/gfx.h"

enum class WorldSound : uint8_t;       // audio.h

namespace campaign {

extern Progress g_progress;

// O que nao vai para o save: recomeca do zero ao carregar.
struct Run {
    int line = 0;                 // fala atual da cena
    float line_time = 0.0f;
    float skip = 0.0f;            // Espaco segurado
    float hold = 0.0f;            // E segurado, 0..1
    Site hold_site = Site::None;
    int option = -1;              // escolha segurada
    float option_hold = 0.0f;
    float pause = 0.0f;           // ate' a onda (ou a reposicao) nascer
    bool spawned = false;         // a onda atual ja' entrou em cena
    int misses = 0;               // tentativas seguidas de por uma criatura que nao acharam lugar
    float object_life = 1.0f;     // etapa de proteger
    float object_rest = 0.0f;     // segundos sem golpe no objeto
    float lit = 100.0f;           // segundos desde que a base acendeu
    float since_save = 0.0f;
    bool save_pending = false;
    bool saves = false;           // partida de verdade: grava sozinha
    float day_speed = 1.0f;
    float healing = 0.0f;         // fracao de vida a devolver no intervalo
    bool in_vehicle = false;
    bool release_e = false;       // acabou de interagir: o E ainda apertado nao vira tiro nem picareta
    bool release_skip = false;    // o botao de pular vinha apertado da etapa anterior (salto, jato, a cena de antes): ainda nao pula
    float scan_left = 0.0f;       // segundos que o marcador do scanner ainda fica
    int wrong_order = 0;          // obeliscos errados nesta visita
    float heat = 0.0f;            // calor no traje, 0..1; cheio, comeca a ferir
    float burn = 0.0f;            // fracao de vida que o calor ja' tirou
    int heat_warned = 0;
    bool gauge = false;           // o medidor do alto da tela esta' aceso por nossa conta
    bool nest_guard = false;      // quem mora no ninho ja' apareceu
    float altar = 0.0f;           // garras do altar: 0 fechadas, 1 abertas
    float door = -1.0f;           // folhas da Sementeira: 0 fechadas, 1 abertas; negativo = ainda nao se sabe
    std::array<float, 4> petal_down{9.0f, 9.0f, 9.0f, 9.0f};    // segundos desde que cada petala da arena tombou
    float pod_quiet = 0.0f;       // segundos ate' outro baque de capsula poder soar
    float air_cap = 0.0f, co2_cap = 0.0f;   // ver campaign_world.cpp
    std::optional<Prompt> prompt;
};
extern Run g_run;

const Mission& mission_at(int index);

// ---- Etapas (campaign_steps.cpp) ----
void step_entered(const Step& step);
void step_left(const Step& step);
// true = cumprida.
bool update_step(const Step& step, float dt);
bool update_interactions(float dt);        // true = a etapa atual, de interagir, terminou
bool already_done(const Step& step);
int wave_size(const Step& step, int wave);
int kills_in_wave();
const Creature* nearest_target();
bool crate_needed();
// Sonda e farol, a mesma regra: quem vem ataca o posto enquanto o jogador esta' por perto. Falso = posto abandonado: ele
// nao apanha e nenhuma onda anda.
bool hold_post(SitePos post, void (*hit)(int damage));
void lose_post();                      // quebrou: refaz-se, quem veio vai embora e a onda recomeca

float player_distance(float x, float z);
float player_distance(SitePos at);
// Lampada de um objeto da campanha, `up` metros acima do chao dele.
void add_lamp(std::vector<Light2D>& out, Vec2 at, float up, float radius, float level, float r, float g, float b);

// ---- Fluxo (campaign.cpp) ----
void enter_step(bool speak);
void finish_step();
void apply(Effect effect, Site where);
void keep_out_of_props();              // o corpo do jogador nao atravessa os objetos da campanha
float facing_base(Site s);             // giro de um objeto que olha para a base
Vec2 beside(Site s, float right, float front);      // ponto a partir do pe' do lugar, com a frente para a base
void say(const std::vector<Line>& lines);
const char* recorded_as(Voice voice);  // como play_voice_line chama cada voz
void ask_checkpoint();
// So' este som sai do lugar: o tremor e a morte que vierem no mesmo quadro continuam no jogador.
void sound_from(float x, float z, WorldSound sound, float strength = 1.0f);
void sound_from(Site where, WorldSound sound, float strength = 1.0f);
// As gravacoes somem a poucas centenas de metros; o que se ouve de mais longe vem do lado certo, de um ponto perto.
Vec2 heard_from(float x, float z);

// ---- O que as missoes mudam no mundo (campaign_world.cpp) ----
constexpr float kBurstSeconds = 75.0f;
void update_world_events(float dt);    // todo quadro, inclusive em jogo livre
void level_ground(SitePos at, float behind, float flat, float reach);
void fill_suit(float dt, const char* notice);       // ar de graca perto do posto ou de um farol aceso
Texture2D puff_texture();              // fumaca e fogo; so' com a janela aberta
void prepare_ground();                 // aplaina o posto e as ruinas, uma vez por mundo
void detonate();
void start_boss_calm();                // os obeliscos acesos dispersam a tempestade
void draw_world_events(gfx::Pass pass);
void world_event_lights(std::vector<Light2D>& out);
int obelisk_symbol(int obelisk);       // 0..2, por mundo
int mural_symbol(int place);           // a ordem que a parede mostra
Site next_obelisk();                   // o proximo da ordem; None = todos acesos

// ---- HUD (campaign_hud.cpp) ----
void refresh_map();
void clear_panels();
void show_scene(const Step& step);
void show_choice(const Step& step);
void show_fight(const Step& step);
void announce_mission(const Mission& mission, bool finished);
Site objective_site();                 // lugar para onde a etapa manda ir; None = nenhum

}  // namespace campaign
