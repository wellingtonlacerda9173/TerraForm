#pragma once

// ============================================================================
// CAMINHOS: DIRETORIO DO EXE (leitura) x DIRETORIO DO USUARIO (escrita)
// ============================================================================
// Antes disso o jogo era inteiramente dependente do DIRETORIO DE TRABALHO do processo:
//
//   - os 7 configs eram procurados em "<f>", "..\<f>", "..\..\<f>", "..\..\..\<f>" - relativos ao
//     CWD, nunca ao exe. Lancado de outra pasta, nenhum era encontrado e o jogo caia nos defaults
//     compilados EM SILENCIO (reload_config usa `Cfg cfg = Cfg{}`), sem nada na tela;
//   - o save era o literal "save_slot0.tf2d" entregue cru a um ofstream, sem nenhum fallback:
//     abrir por um atalho com "Iniciar em" diferente dava um save DIFERENTE, e o mundo do jogador
//     "desaparecia";
//   - game_settings.json era escrito no CWD, e a falha de escrita era engolida (`if (!f) return;`).
//
// Numa instalacao Steam isso quebra de tres formas ao mesmo tempo: o CWD e' a pasta de instalacao,
// que normalmente NAO e' gravavel (Program Files); a cadeia "..\..\..\" ESCAPA da instalacao para
// steamapps\common\ e steamapps\, podendo carregar um JSON solto de outro lugar; e nada fica num
// caminho por usuario, entao dois usuarios do Windows disputam o mesmo save e a Steam Cloud nao
// tem diretorio nenhum para sincronizar.
//
// A separacao aqui e' a regra padrao de aplicacao desktop:
//   exe_dir()       -> dados do JOGO, somente leitura (os configs de tuning distribuidos)
//   user_data_dir() -> dados do JOGADOR, gravaveis (saves, settings, log)

#include <string>

// Pasta onde o executavel esta, com barra final. Resolvida por GetModuleFileNameA, portanto
// independente do CWD. Cacheada na primeira chamada.
const std::string& exe_dir();

// %APPDATA%\TerraForm\ (com barra final), criada se nao existir. Cacheada.
//
// Usa a variavel de ambiente APPDATA em vez de SHGetKnownFolderPath de proposito: esta ultima
// exigiria linkar ole32/shell32 explicitamente, e o CMakeLists deste projeto documenta um LNK2005
// reproduzivel causado justamente por adicionar libs do sistema a mao ao lado das que o alvo do
// raylib ja traz. GetEnvironmentVariableA/CreateDirectoryA sao kernel32, ja linkado.
//
// Se APPDATA nao existir (ambiente de servico, shell exotico), tenta USERPROFILE\AppData\Roaming e,
// em ultimo caso, cai em exe_dir() - o que degrada para o comportamento portatil antigo em vez de
// perder o save.
const std::string& user_data_dir();

// Troca user_data_dir() por outra pasta (--data-dir), criando-a se faltar. So' vale antes do primeiro
// uso de user_data_dir()/saves_dir(), que guardam o caminho; devolve false se a pasta nao puder ser
// criada ou se ja for tarde.
//
// Com pasta propria a execucao fica ISOLADA: nada e' procurado no diretorio de trabalho (configs,
// save antigo), senao o resultado dependeria da pasta de onde o jogo foi chamado.
bool set_user_data_dir(const std::string& dir);
bool user_data_dir_is_custom();

// user_data_dir() + "saves\", criada se nao existir. E' o diretorio que a Steam Cloud aponta.
const std::string& saves_dir();

// Junta user_data_dir() com um nome de arquivo.
std::string user_data_path(const char* filename);

// Registra uma linha no log do jogador (user_data_dir()\log.txt, modo append, com carimbo de
// hora). Existe porque o jogo e' linkado com /SUBSYSTEM:WINDOWS: nao ha console, nao havia arquivo
// de log e nenhuma chamada de log propria, entao TODA falha de save/load/config era invisivel -
// um relatorio de bug de jogador seria inacionavel. Aceita printf-style.
void log_line(const char* fmt, ...);

// Move/renomeia um arquivo, permitindo cruzar volumes. `replace_existing` sobrescreve o destino.
//
// Envolve MoveFileExA de proposito: raylib.h e <windows.h> colidem em varios simbolos (Rectangle,
// CloseWindow, ShowCursor, DrawText, LoadImage), entao os arquivos que ja incluem raylib nao devem
// incluir windows.h tambem. Todo o Win32 do projeto fica confinado neste par de arquivos, que nao
// inclui raylib.
bool move_file_replace(const std::string& from, const std::string& to, bool replace_existing);

// Cria (ou zera) o arquivo, grava tudo, manda o sistema descarregar em disco e confere o tamanho.
// So' devolve true com os bytes de fato no arquivo.
bool write_file_durable(const std::string& path, const std::string& bytes);

// Codigo do ultimo erro do Win32 (GetLastError), para registrar no log sem incluir windows.h.
unsigned long last_os_error();

// Liga stdout/stderr ao console de quem chamou o jogo. O exe e' /SUBSYSTEM:WINDOWS, entao aberto de
// um terminal ele nao tem console e um --help nao apareceria. Saida redirecionada (arquivo, pipe)
// fica como esta.
void attach_parent_console();

// Uma queda do processo termina so' com codigo de erro, sem a janela "parou de funcionar" do Windows por
// cima do que o dono da maquina esta fazendo. Para os modos que rodam sem ninguem olhando.
void silence_crash_dialogs();
