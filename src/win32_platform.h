#pragma once

struct AppOptions;

// ============= Platform Layer (raylib main loop) =============
// Migrated from Win32 (WinMain/WindowProc/WGL context setup) to raylib's InitWindow()/
// WindowShouldClose()/CloseWindow(). O main() do executavel mora em app_main.cpp; aqui fica o laco
// do jogo e a abertura/fechamento dos sistemas, que o modo de verificacao (verify_mode.cpp) tambem
// usa: se cada um abrisse o jogo do seu jeito, as capturas mostrariam um jogo que ninguem joga.

// O jogo de sempre: janela, menu, laco principal. Devolve o codigo de saida do processo.
int run_game(const AppOptions& options);

// Tudo entre "a janela existe" e o primeiro quadro: atlas, modelos, fonte, audio e configs.
// with_audio=false nao abre o dispositivo de som.
void load_game_systems(bool with_audio);

// So' a parte de load_game_systems() que nao precisa de janela: os configs de ajuste (fisica, terreno,
// ceu, camera, mineracao, corpo do jogador). E' o que os testes usam.
void load_game_configs();

// Libera o mundo e o que load_game_systems() criou, e fecha a janela.
void unload_game_systems();

// Um passo e um quadro do jogo. Definidas em main.cpp.
void update_game(float dt);
void render_world(int win_w, int win_h);

// Leva g_settings para camera, luz, audio e janela.
void apply_game_settings();
