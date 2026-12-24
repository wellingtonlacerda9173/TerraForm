#pragma once

// Os dados que os menus mostram. Uma funcao por dado: quando a campanha existir, so' estas mudam.

#include <string>
#include <vector>

namespace ui {

struct Mundo {
    bool existe = false;
    int terraformacao = 0;
    int sol = 1;
    int objetivo = -1;          // meta da colonia; -1 = o save nao diz
    int missao = -1;            // missao da historia; -1 = jogo livre
    long long gravado = 0;      // data do arquivo, para saber qual e' o mais recente
    std::string data;
};

std::vector<Mundo> ler_mundos();
int mundo_mais_recente(const std::vector<Mundo>& mundos);   // indice, ou -1

std::string dado_missao(const Mundo& mundo);
std::string dado_missao_atual();
std::string dado_etapa_atual();
int dado_sol(float hora_do_jogo);
std::string dado_relogio(float hora_do_jogo);
std::string dado_fase(int fase);
std::string dado_causa_da_morte(int distancia_m);
std::string dado_ponto_de_retorno(const Mundo& mundo);

}  // namespace ui
