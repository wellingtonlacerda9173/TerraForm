#include "menu_data.h"

#include "blocks.h"
#include "game_state.h"
#include "objectives.h"
#include "save_format.h"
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

// Os titulos de objectives.cpp estao sem acento (a fonte antiga da HUD nao tem).
std::string dado_missao(int objetivo) {
    static const char* kNomes[kMainObjectiveCount] = {
        "Restabelecer energia", "Encontrar água",  "Respirar",   "Ampliar a rede",      "Energia contínua",
        "Semear a colônia",     "Manutenção",      "Abrigo",     "Despertar o planeta", "Terraformar Marte"};
    if (objetivo < 0) return "Missão não registrada";
    return objetivo < kMainObjectiveCount ? kNomes[objetivo] : "Jogo livre";
}

std::string dado_etapa(int objetivo) {
    if (objetivo < 0 || objetivo >= kMainObjectiveCount) return "Jogo livre";
    return "Objetivo " + std::to_string(objetivo + 1) + " de " + std::to_string(kMainObjectiveCount);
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

// O jogo ainda nao registra o que matou o jogador.
std::string dado_causa_da_morte(int distancia_m) {
    return "Você caiu a " + std::to_string(distancia_m) + " m da base.";
}

std::string dado_ponto_de_retorno(const Mundo& mundo) {
    return mundo.existe ? "Último salvamento, " + mundo.data : "Na base";
}

}  // namespace ui
