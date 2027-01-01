#pragma once

// ============= Save/Load =============
// Extracted verbatim from main.cpp (original lines ~453-838): the binary save-game
// serializer/deserializer. save_game()/load_game() lost "static": main.cpp's update_game()
// (out of scope for this stage) still calls both by name (via g_pause_selection/
// g_menu_selection input handling and kSavePath, which stay in main.cpp since nothing here
// needs them) - same pattern as g_world/g_camera in earlier extraction stages. These were
// forward-declared near the top of main.cpp (old lines ~198-199); that forward declaration
// is gone now that this header supplies the real one.
//
// A gravacao e' atomica: escreve em .tmp, guarda o anterior em .bak e so' entao troca. Se o arquivo
// principal faltar ou estiver estragado, load_game() abre o .bak e avisa em `from_backup`.
bool save_game(const char* path);

// Ponto de controle: copia a partida agora (alguns ms) e grava o arquivo noutra linha de execucao, sem
// segurar o quadro. false = nao da' para salvar agora. Quem le' ou lista saves espera o fim sozinho.
bool save_game_in_background(const char* path);
void wait_for_background_save();
bool load_game(const char* path, bool* from_backup = nullptr);

// Etapas da gravacao, para os testes simularem uma queda no meio de cada uma.
enum class SaveStep { None, Writing, Backup, Rename };
void save_interrupt_at(SaveStep step);

// --load: desliga o "Salvar" na execucao inteira (save_game() passa a devolver false). O menu grava
// sempre no mundo 1, entao deixa-lo ligado trocaria o mundo do jogador pelo arquivo que so' foi
// aberto para olhar.
void block_saving();
