#pragma once

// Morrer: a partida para, a tela diz o que houve e oferece voltar ao ultimo ponto.

#include <string>

enum class DeathCause { Oxygen, Thirst, Creature, Lava, Fall, Base, Heat, Blast, Bomb };

void player_died(DeathCause cause, const char* killer = nullptr);   // killer: nome da criatura
std::string death_text(int meters_from_base);
