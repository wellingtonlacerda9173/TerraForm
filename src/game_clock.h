#pragma once

// ============================================================================
// RELOGIO UNICO DO JOGO
// ============================================================================
// Todo codigo que precisa saber "que horas sao" ou "quanto durou o quadro" pergunta AQUI, nunca
// direto a raylib. GetTime()/GetFrameTime()/GetFPS() medem o relogio de parede: duas execucoes
// nunca dao o mesmo valor, e qualquer imagem ou simulacao que dependa deles muda de uma execucao
// para outra. O modo de verificacao (verify_mode.h) compara capturas byte a byte, entao um unico
// GetTime() escondido num efeito basta para invalidar a comparacao inteira.
//
// No jogo normal estas funcoes apenas repassam os valores da raylib: nada muda.
//
// tests/test_fontes.cpp varre src/ e reprova quem chamar a raylib direto.

double game_time();         // segundos desde a abertura da janela
float  game_frame_time();   // duracao do ultimo quadro, em segundos
int    game_fps();          // quadros por segundo

// Passo fixo (modo de verificacao): o tempo deixa de correr sozinho e so' anda quando
// game_clock_advance() e' chamado, sempre `step_seconds` por vez. Ligar de novo zera a contagem,
// que e' o que deixa cada cena comecar do mesmo instante, seja qual for a ordem delas.
void game_clock_use_fixed_step(float step_seconds);
bool game_clock_is_fixed();
void game_clock_advance();

// ============= Relogio das animacoes =============
// Ondas, cintilacao, gotas, areia, nuvens, luz piscando. Anda no ritmo do jogo enquanto o mundo anda e para
// com ele (pausa, mapa, menu de construcao). NAO usar g_day_time para isso: a campanha para, freia e
// acelera o dia. Nao da' a volta aqui; quem usa pede o ciclo de que precisa, e a emenda nunca aparece.
void animation_clock_advance(float dt);
// Quanto andou a `speed` por segundo, dando a volta em `cycle` (o padrao serve a seno e cosseno).
float animation_cycle(double speed, double cycle = 6.283185307179586);
