#pragma once

// Menus: titulo, mundos, pausa, configuracoes e morte. Entrada e acoes em ui_menu.cpp, desenho em
// ui/menu_screens.cpp.

void render_menus(int win_w, int win_h);

// Chamar em todo quadro, inclusive jogando: a deteccao de borda das teclas precisa acompanhar.
// true = um menu consumiu o quadro.
bool update_menu_input(float dt);

// Um controle ligou ou desligou. Perder o que esta' em uso, jogando, pausa na hora; o resto e' so' noticia.
void menu_pad_news();

// Ponto de controle: grava no espaco em uso, sem mensagem. false = nao gravou.
bool save_checkpoint();
void refresh_saved_worlds();   // a data do ultimo ponto, para a tela de morte

// Um menu cobre o mundo: a HUD nao e' desenhada por baixo.
bool menu_covers_screen();

// Telas que o modo de verificacao precisa abrir direto.
void menu_preview_worlds(bool novo);
void menu_preview_loading(float progresso);
void menu_preview_exit_confirm();
void menu_preview_settings(int aba, int foco);
