#include "menu_data.h"

#include "blocks.h"
#include "game_state.h"
#include "campaign/campaign.h"
#include "campaign/colony.h"
#include "campaign/death.h"
#include "save_format.h"
#include "save_load.h"
#include "world_slots.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <sys/stat.h>

namespace ui {
namespace {

bool espiar(const std::string& caminho, Mundo& m) {
    SaveSummary resumo;
    if (!read_save_summary(caminho, resumo)) return false;
    m.sol = dado_sol(resumo.day_time);
    m.terraformacao = (int)std::clamp(resumo.terraform, 0.0f, 100.0f);
    m.objetivo = resumo.objective;
    m.missao = resumo.mission;
    return true;
}

std::string formatar_data(long long quando) {
    const time_t t = (time_t)quando;
    std::tm local{};
    if (localtime_s(&local, &t) != 0) return "";
    char s[32];
    std::snprintf(s, sizeof(s), "%02d/%02d, %02d:%02d", local.tm_mday, local.tm_mon + 1, local.tm_hour, local.tm_min);
    return s;
}

}  // namespace

std::vector<Mundo> ler_mundos() {
    wait_for_background_save();   // e o .tmp dela que se apaga abaixo
    std::vector<Mundo> mundos(kMaxWorldSlots);
    for (int i = 0; i < kMaxWorldSlots; ++i) {
        std::string caminho = world_slot_path(i + 1);
        const std::string copia = world_slot_backup_path(i + 1);
        std::remove(world_slot_temp_path(i + 1).c_str());   // sobra de uma gravacao interrompida
        struct _stat64 info{};
        if (_stat64(caminho.c_str(), &info) != 0) {
            caminho = copia;
            if (_stat64(caminho.c_str(), &info) != 0) continue;
        }
        Mundo& m = mundos[i];
        m.existe = true;
        m.gravado = (long long)info.st_mtime;
        m.data = formatar_data(m.gravado);
        if (!espiar(caminho, m)) espiar(copia, m);
    }
    return mundos;
}

int mundo_mais_recente(const std::vector<Mundo>& mundos) {
    int melhor = -1;
    for (int i = 0; i < (int)mundos.size(); ++i) {
        if (mundos[i].existe && (melhor < 0 || mundos[i].gravado > mundos[melhor].gravado)) melhor = i;
    }
    return melhor;
}

static std::string nome_da_missao(int missao, int objetivo) {
    if (missao >= 0 && missao < (int)campaign::missions().size()) return campaign::missions()[(size_t)missao].title;
    if (objetivo < 0) return "Missão não registrada";
    return objetivo < colony::kMainGoals ? colony::text(objetivo).title : "Jogo livre";
}

std::string dado_missao(const Mundo& mundo) { return nome_da_missao(mundo.missao, mundo.objetivo); }

std::string dado_missao_atual() {
    return nome_da_missao(campaign::story() ? campaign::progress().mission : -1, colony::current());
}

std::string dado_etapa_atual() {
    if (campaign::story()) return "Missão " + std::to_string(campaign::progress().mission + 1);
    if (colony::won()) return "Jogo livre";
    return "Meta da colônia, " + std::to_string(colony::current() + 1) + " de " + std::to_string(colony::kMainGoals);
}

int dado_sol(float hora_do_jogo) { return 1 + (int)(std::max(0.0f, hora_do_jogo) / kDayLength); }

std::string dado_relogio(float hora_do_jogo) {
    const int minutos = (int)(std::fmod(std::max(0.0f, hora_do_jogo), kDayLength) / kDayLength * 24.0f * 60.0f);
    char s[16];
    std::snprintf(s, sizeof(s), "%02d:%02d", minutos / 60, minutos % 60);
    return s;
}

std::string dado_fase(int fase) {
    static const char* kFases[] = {"Marte está congelado", "Marte está aquecendo", "O gelo está derretendo",
                                   "Marte já é habitável", "Marte está terraformado"};
    return kFases[std::clamp(fase, 0, 4)];
}

std::string dado_causa_da_morte(int distancia_m) { return death_text(distancia_m); }

std::string dado_ponto_de_retorno(const Mundo& mundo) {
    return mundo.existe ? "Último salvamento, " + mundo.data : "Na base";
}

}  // namespace ui
