#pragma once

// ============================================================================
// CICLO DE VIDA DE UM MUNDO (entrar, sair, trocar)
// ============================================================================
// Existe porque a sequencia de "entrar num mundo novo" estava DUPLICADA TRES VEZES dentro de
// update_menu_input() (ui_menu.cpp): no clique em "Novo Jogo", na tecla Enter do menu principal
// e na tela de morte. As tres ja tinham divergido - a da tela de morte omitia
// g_collect_popups.clear() e o reset de g_onboarding, e a ordem dos clears diferia entre elas.
// Somar mais um caminho (slots de mundo) criaria a quarta copia divergente.
//
// Alem de deduplicar, esta funcao fecha lacunas de reset que NENHUMA das tres copias tratava e
// que nao tinham como aparecer enquanto so' existia um mundo por sessao. A pior delas eram as
// filas de fluido: elas guardam coordenadas de tile do mundo antigo e sao consumidas todo frame,
// entao trocar de mundo com agua escorrendo aplicava as entradas pendentes ao mundo NOVO -
// corrupcao silenciosa de terreno. Ver reset_fluid_state() em world.cpp.

#include <string>

struct World;

// Uma "semente de agora", no mesmo espirito do que os tres caminhos antigos usavam
// ((unsigned)(GetTime() * 1000000.0)): microssegundos desde InitWindow(). Fica aqui pra que
// qualquer caminho novo (slot vazio, "gerar outro mundo") use a mesma fonte.
unsigned world_seed_now();

// --seed: a partir daqui world_seed_now() devolve sempre esta, inclusive nos "Novo Jogo" do menu.
void fix_world_seed(unsigned seed);

// Gera um mundo do zero e entra nele. Faz o trabalho completo: destroi o mundo anterior, mostra
// a tela de carregamento (a geracao e sincrona e leva segundos), constroi o World, chama
// spawn_player_new_game(), zera todo o estado transitorio de sessao e deixa g_state em Playing.
//
// NAO limpa g_build_slots: spawn_player_new_game() -> generate_base() faz o clear() como PRIMEIRA
// instrucao e em seguida enche o vetor com os slots do anel. Limpar depois orfanava todos eles
// (os tiles Block::BuildSlot continuavam no mundo) e o menu de construcao caia no fallback de
// "criar slot automatico" - por isso o primeiro modulo nascia fora da base.
void start_new_world(unsigned seed);

// Mesma entrada em mundo novo, a partir de um World ja gerado (e ainda sem base). Gerar custa
// segundos e copiar custa milissegundos: e' o que deixa cada cena do modo de verificacao comecar de
// um mundo intacto. `source` nao e' alterado.
void start_world_from_copy(const World& source);

// Zera tudo o que e' "coisa acontecendo agora" (filas, criaturas, drops, avisos). start_new_world()
// ja chama; quem abre um save precisa chamar ANTES de load_game(), que recria g_modules.
void reset_transient_session_state();

// ---- Slots de mundo ----
// Cinco mundos independentes, cada um um ARQUIVO. Nao podem ser cinco objetos World vivos: um
// World pesa ~136 MB (o dominante e' stack_blocks = 4,7 M tiles x kMaxStackExtra 24 = 113 MB),
// entao cinco residentes seriam ~680 MB. Alem disso o cache de malha de terreno
// (terrain_mesh.cpp) e a sondagem de interiores (interiors.cpp) detectam troca de mundo
// comparando o PONTEIRO g_world - reaproveitar/poolar objetos World faria as duas falharem em
// silencio. O padrao `delete g_world; g_world = new World(...)` e' load-bearing.
constexpr int kMaxWorldSlots = 5;

// Caminho do arquivo de um slot (1..kMaxWorldSlots), em saves_dir().
std::string world_slot_path(int slot);

// Backup da versao anterior e arquivo temporario de escrita. A gravacao e' feita no temporario e
// so' depois trocada pelo definitivo, porque save_game() abre com std::ios::trunc: o save antigo e'
// destruido ANTES de o novo existir. Num save manual isso e' aceitavel; num autosave periodico
// seria apostar o unico save do jogador a cada poucos minutos.
std::string world_slot_backup_path(int slot);
std::string world_slot_temp_path(int slot);

// Move um "save_slot0.tf2d" das posicoes antigas (CWD ou ao lado do exe) para o slot 1, se o slot 1
// ainda nao existir. Chamar uma vez no startup - sem isso, quem ja jogava veria os mundos vazios.
void migrate_legacy_save();

// Tela de carregamento de um frame. Promovida de `static` em ui_menu.cpp porque agora tem dois
// donos: a criacao de mundo e o carregamento de um slot (que hoje nao tem tela nenhuma, apesar
// de ser tao lento quanto gerar - load_game() constroi um World inteiro antes de sobrescrever).
void draw_loading_screen(const char* message, float progress = -1.0f);

