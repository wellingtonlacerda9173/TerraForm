#include "action_text.h"

#include "actions.h"
#include "session_state.h"
#include "ui_canvas.h"

#include <array>

namespace ui {
namespace {

int s_jogador = 0;
SESSION_STATE(s_jogador);

constexpr int kLB = GAMEPAD_BUTTON_LEFT_TRIGGER_1, kRB = GAMEPAD_BUTTON_RIGHT_TRIGGER_1,
              kLT = GAMEPAD_BUTTON_LEFT_TRIGGER_2, kRT = GAMEPAD_BUTTON_RIGHT_TRIGGER_2;

// Tecla e botão vêm da ação; os campos seguintes valem no lugar deles.
struct Marcador {
    const char* nome;
    Act acao = Act::Count;
    const char* tecla = nullptr;
    const char* mouse = nullptr;        // ícone para as dicas; na frase vale o nome
    int botao = 0, outro = 0;
};
constexpr Marcador kMarcadores[] = {
    {"andar", Act::Count, "W A S D", nullptr, kAnalogicoE},
    {"olhar", Act::Count, "botão do meio", "#mouse_roda", kAnalogicoD},
    {"correr", Act::Run},
    {"pular", Act::Jump},
    {"descer", Act::Descend},
    {"interagir", Act::Interact},
    {"usar", Act::Use, nullptr, "#mouse_esq"},
    {"mirar", Act::Aim, nullptr, "#mouse_dir"},
    {"arma", Act::SwapWeapon},
    {"entrar", Act::EnterExit},
    {"pulso", Act::Pulse},
    {"scanner", Act::Scanner},
    {"construir", Act::Build},
    {"mapa", Act::Map},
    {"roda", Act::Wheel},
    {"camera", Act::CameraRange, nullptr, "#mouse_roda"},
    {"traje", Act::RepairSuit},
    {"refinar", Act::Refine},
    {"componentes", Act::MakeParts},
    {"aprimorar", Act::UpgradeModule},
    {"pistola", Act::UpgradeWeapon},
    {"base", Act::Recall},
    {"virar", Act::Count, "A D", nullptr, kAnalogicoEH},
    {"acelerar", Act::Count, "W", nullptr, kRT},
    {"frear", Act::Count, "S", nullptr, kLT},
    {"farol", Act::Headlight},
    {"opcao1", Act::OptionOne},
    {"opcao2", Act::OptionTwo},
    {"cena", Act::SkipScene},
    {"escolher", Act::Count, "W S", nullptr, kCruzV},
    {"ajustar", Act::Count, "A D", nullptr, kCruzH},
    {"confirmar", Act::Confirm},
    {"voltar", Act::Back},
    {"abas", Act::Count, "Q E", nullptr, kLB, kRB},
    {"categoria", Act::Count, "A D", nullptr, kLB, kRB},
    {"apagar", Act::Erase},
    {"mover", Act::Count, "W A S D", nullptr, kAnalogicoE},
    {"marcar", Act::MapMark, nullptr, "#mouse_esq"},
    {"desmarcar", Act::MapUnmark, nullptr, "#mouse_dir"},
    {"limpar", Act::MapClear},
    {"zoom", Act::Count, "roda", "#mouse_roda", kLT, kRT},
    {"pontos", Act::Count, "", nullptr, kLB, kRB},
    {"elemento_antes", Act::PrevElement},
    {"elemento_depois", Act::NextElement},
};

const Marcador* achar(const std::string& nome) {
    for (const Marcador& m : kMarcadores)
        if (nome == m.nome) return &m;
    return nullptr;
}

std::string letra_do_botao(int codigo) { return {'\xEE', '\x80', (char)(0x80 + codigo)}; }

std::string botoes_de(const Marcador& m) {
    // Ação sem botão próprio mora na roda.
    int codigo = m.botao ? m.botao : act_button(m.acao);
    if (!codigo) codigo = act_button(Act::Wheel);
    return letra_do_botao(codigo) + (m.outro ? letra_do_botao(m.outro) : "");
}
const char* tecla_de(const Marcador& m) { return m.tecla ? m.tecla : act_key(m.acao); }

bool comeca_frase(const std::string& antes) {
    return antes.empty() || (antes.size() > 1 && antes.back() == ' ' && std::string(".!?").find(antes[antes.size() - 2]) != std::string::npos);
}

// O calço escuro atrás do botão garante a letra vazada sobre qualquer fundo.
enum class Calco { Nenhum, Face, Pequeno, Ombro, Gatilho, Analogico, Clique };
struct Glifo { const char* xbox; const char* play; Calco calco; Calco calco_play; };
constexpr std::array<Glifo, 38> kGlifos = {{
    {},
    {"pad_cima", "pad_cima", Calco::Nenhum, Calco::Nenhum},
    {"pad_dir", "pad_dir", Calco::Nenhum, Calco::Nenhum},
    {"pad_baixo", "pad_baixo", Calco::Nenhum, Calco::Nenhum},
    {"pad_esq", "pad_esq", Calco::Nenhum, Calco::Nenhum},
    {"pad_y", "pad_triangulo", Calco::Face, Calco::Face},
    {"pad_b", "pad_bola", Calco::Face, Calco::Face},
    {"pad_a", "pad_xis", Calco::Face, Calco::Face},
    {"pad_x", "pad_quadrado", Calco::Face, Calco::Face},
    {"pad_lb", "pad_l1", Calco::Ombro, Calco::Ombro},
    {"pad_lt", "pad_l2", Calco::Gatilho, Calco::Gatilho},
    {"pad_rb", "pad_r1", Calco::Ombro, Calco::Ombro},
    {"pad_rt", "pad_r2", Calco::Gatilho, Calco::Gatilho},
    {"pad_view", "pad_create", Calco::Face, Calco::Pequeno},
    {},
    {"pad_menu", "pad_options", Calco::Face, Calco::Pequeno},
    {"pad_l3", "pad_l3", Calco::Clique, Calco::Clique},
    {"pad_r3", "pad_r3", Calco::Clique, Calco::Clique},
    {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {},
    {"pad_ls", "pad_ls", Calco::Analogico, Calco::Analogico},
    {"pad_ls_h", "pad_ls_h", Calco::Analogico, Calco::Analogico},
    {"pad_rs", "pad_rs", Calco::Analogico, Calco::Analogico},
    {"pad_cruz", "pad_cruz", Calco::Nenhum, Calco::Nenhum},
    {"pad_cruz_h", "pad_cruz_h", Calco::Nenhum, Calco::Nenhum},
    {"pad_cruz_v", "pad_cruz_v", Calco::Nenhum, Calco::Nenhum},
}};

}  // namespace

void dicas_para(int jogador) { s_jogador = jogador; }
bool dicas_de_controle() { return uses_pad(s_jogador); }

std::string traduzir(const std::string& texto) {
    if (texto.find_first_of("{<") == std::string::npos) return texto;
    const bool controle = dicas_de_controle();
    std::string pronto;
    for (size_t i = 0; i < texto.size();) {
        const size_t barra = texto.find('|', i), fim = texto.find(texto[i] == '<' ? '>' : '}', i);
        if (texto[i] == '<' && barra < fim && fim != std::string::npos) {
            pronto += traduzir(controle ? texto.substr(barra + 1, fim - barra - 1) : texto.substr(i + 1, barra - i - 1));
            i = fim + 1;
            continue;
        }
        const Marcador* m = texto[i] == '{' && fim != std::string::npos ? achar(texto.substr(i + 1, fim - i - 1)) : nullptr;
        if (!m) {
            pronto += texto[i++];
            continue;
        }
        std::string dito = controle ? botoes_de(*m) : tecla_de(*m);
        if (!controle && comeca_frase(pronto) && !dito.empty() && dito[0] >= 'a' && dito[0] <= 'z') dito[0] -= 'a' - 'A';
        pronto += dito;
        i = fim + 1;
    }
    return pronto;
}

std::string tecla_da_dica(const std::string& marcador) {
    const bool um_so = marcador.size() > 2 && marcador.front() == '{' && marcador.find('}') == marcador.size() - 1;
    const Marcador* m = um_so ? achar(marcador.substr(1, marcador.size() - 2)) : nullptr;
    if (!m) return traduzir(marcador);
    return dicas_de_controle() ? botoes_de(*m) : m->mouse ? m->mouse : tecla_de(*m);
}

int botao_da_letra(const std::string& s, size_t i) {
    if (i + kLetraBotao > s.size() || s[i] != '\xEE' || s[i + 1] != '\x80') return 0;
    const int codigo = (unsigned char)s[i + 2] - 0x80;
    return codigo > 0 && codigo < (int)kGlifos.size() && kGlifos[(size_t)codigo].xbox ? codigo : 0;
}

void botao(int codigo, float cx, float cy, float t, Color cor, float a) {
    const Glifo& g = kGlifos[(size_t)codigo];
    const bool play = pad_style(s_jogador) == PadStyle::PlayStation;
    constexpr float kCalco = 0.92f;
    switch (play ? g.calco_play : g.calco) {
        case Calco::Nenhum: break;
        case Calco::Face: disco(cx, cy, t * 0.40f, kTinta, kCalco * a); break;
        case Calco::Pequeno: disco(cx, cy, t * 0.28f, kTinta, kCalco * a); break;
        case Calco::Ombro: ret(cx - t * 0.38f, cy - t * 0.22f, t * 0.76f, t * 0.44f, kTinta, kCalco * a); break;
        case Calco::Gatilho: ret(cx - t * 0.36f, cy - t * 0.08f, t * 0.72f, t * 0.46f, kTinta, kCalco * a); break;
        case Calco::Analogico: disco(cx, cy, t * 0.26f, kTinta, kCalco * a); break;
        case Calco::Clique: disco(cx, cy + t * 0.14f, t * 0.28f, kTinta, kCalco * a); break;
    }
    icone(play ? g.play : g.xbox, cx, cy, t, cor, a);
}

}  // namespace ui
