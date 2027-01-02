// Menus e configuracoes novas: o que o jogador perde se quebrar.

#include "test_framework.h"

#include "camera.h"
#include "config_io.h"
#include "player_physics.h"
#include "game_state.h"
#include "input.h"
#include "ui/hud_estado.h"
#include "raylib_platform.h"
#include "modules_building.h"
#include "ui/menu_state.h"
#include "ui_menu.h"
#include "world.h"
#include "user_paths.h"
#include "world_slots.h"

#include <filesystem>
#include <fstream>

extern GameSettings g_settings;

static constexpr float kDt = 1.0f / 60.0f;

static void segurar(int tecla, float segundos) {
    simulate_key(tecla, true);
    for (float t = 0.0f; t < segundos; t += kDt) update_menu_input(kDt);
    simulate_key(tecla, false);
    update_menu_input(kDt);
}

static void tocar(int tecla) { segurar(tecla, kDt); }

TEST(interface, configuracoes_salvam_e_voltam) {
    reload_game_settings(true);
    g_settings.difficulty = 2;
    g_settings.mouse_look_always = true;
    g_settings.camera_shake = false;
    g_settings.hud_always_visible = true;
    g_settings.subtitles = 0;
    g_settings.graphics_quality = 2;
    g_settings.fullscreen = false;
    g_settings.vsync = false;
    g_settings.music_volume = 0.42f;
    g_settings.narration_volume = 0.34f;
    g_settings.narration_enabled = false;
    save_game_settings();

    g_settings = GameSettings{};
    CHECK(reload_game_settings(false));
    CHECK_EQ(g_settings.difficulty, 2);
    CHECK(g_settings.mouse_look_always);
    CHECK(!g_settings.camera_shake);
    CHECK(g_settings.hud_always_visible);
    CHECK_EQ(g_settings.subtitles, 0);
    CHECK_EQ(g_settings.graphics_quality, 2);
    CHECK(!g_settings.fullscreen);
    CHECK(!g_settings.vsync);
    CHECK_NEAR(g_settings.music_volume, 0.42f, 0.001f);
    CHECK_NEAR(g_settings.narration_volume, 0.34f, 0.001f);
    CHECK(!g_settings.narration_enabled);
    std::filesystem::remove(user_data_path("game_settings.json"));
}

TEST(interface, arquivo_antigo_abre_com_os_padroes) {
    std::ofstream(user_data_path("game_settings.json")) << "{ \"music_volume\": 0.3, \"invert_y\": true }\n";
    CHECK(reload_game_settings(false));
    CHECK(g_settings.invert_y);
    CHECK_NEAR(g_settings.music_volume, 0.3f, 0.001f);
    CHECK_NEAR(g_settings.narration_volume, 0.8f, 0.001f);
    CHECK(g_settings.narration_enabled);
    CHECK_EQ(g_settings.difficulty, 1);
    CHECK(!g_settings.mouse_look_always);
    CHECK(g_settings.camera_shake);
    CHECK(!g_settings.hud_always_visible);
    CHECK_EQ(g_settings.subtitles, 1);
    CHECK_EQ(g_settings.graphics_quality, 1);
    CHECK(g_settings.fullscreen);
    CHECK(g_settings.vsync);
    std::filesystem::remove(user_data_path("game_settings.json"));
}

TEST(interface, volume_anda_de_2_em_2) {
    reload_game_settings(true);
    g_state = GameState::Settings;
    menu_preview_settings(2, 1);
    update_menu_input(kDt);
    g_settings.music_volume = 0.60f;
    tocar(KEY_D);
    CHECK_NEAR(g_settings.music_volume, 0.62f, 0.0001f);
    tocar(KEY_A);
    tocar(KEY_A);
    CHECK_NEAR(g_settings.music_volume, 0.58f, 0.0001f);
    std::filesystem::remove(user_data_path("game_settings.json"));
}

TEST(interface, apagar_mundo_exige_segurar) {
    const std::string caminho = world_slot_path(3);
    std::ofstream(caminho) << "x";
    g_state = GameState::Menu;
    menu_preview_worlds(false);
    update_menu_input(kDt);
    segurar(KEY_DELETE, 1.0f);
    CHECK(file_exists(caminho));
    segurar(KEY_DELETE, 1.6f);
    CHECK(!file_exists(caminho));
}

TEST(interface, falha_ao_carregar_na_pausa_mantem_a_partida) {
    World plain(256, 256, 7, false);
    start_world_from_copy(plain);
    std::ofstream(world_slot_path(1)) << "estragado";
    ui::g_menu.mundo_atual = 1;
    g_construction_queue.push_back({Block::Habitat, 0, 11.0f, 30.0f, true});
    const World* world = g_world;
    g_state = GameState::Paused;
    update_menu_input(kDt);
    tocar(KEY_F9);
    tocar(KEY_F9);   // confirma
    CHECK(g_state == GameState::Paused);
    CHECK(g_world == world);
    CHECK_EQ(g_construction_queue.size(), size_t{1});
    CHECK(ui::g_menu.aviso_tempo > 0.0f);
    std::filesystem::remove(world_slot_path(1));
}

TEST(interface, falha_ao_apagar_mundo_avisa) {
    // Uma pasta com conteudo no lugar do arquivo nao sai com remove().
    const std::filesystem::path caminho = world_slot_path(4);
    std::filesystem::create_directories(caminho / "ocupado");
    g_state = GameState::Menu;
    menu_preview_worlds(false);
    ui::g_menu.foco_mundo = 3;
    update_menu_input(kDt);
    ui::g_menu.aviso_tempo = 0.0f;
    segurar(KEY_DELETE, 1.6f);
    CHECK(ui::g_menu.aviso_tempo > 0.0f);
    std::filesystem::remove_all(caminho);
}

TEST(interface, sair_sem_salvar_exige_confirmar) {
    g_state = GameState::Paused;
    update_menu_input(kDt);
    for (int i = 0; i < 4; ++i) tocar(KEY_S);   // Menu principal
    tocar(KEY_ENTER);
    CHECK(g_state == GameState::Paused);
    tocar(KEY_W);                               // mover o foco cancela
    tocar(KEY_S);
    tocar(KEY_ENTER);
    CHECK(g_state == GameState::Paused);
    tocar(KEY_ENTER);
    CHECK(g_state == GameState::Menu);
}

// ---- HUD ----

static void segurar_q(ui::Pulso& p, float segundos, bool apertado) {
    for (float t = 0.0f; t < segundos - kDt / 2; t += kDt) p.passo(apertado, kDt);
}

TEST(interface, pulso_toque_dura_4s_e_segurado_mais_2s) {
    ui::Pulso p;
    segurar_q(p, 0.1f, true);
    segurar_q(p, 3.7f, false);
    CHECK(p.ativo());
    segurar_q(p, 0.4f, false);
    CHECK(!p.ativo());

    segurar_q(p, 8.0f, true);
    CHECK(p.ativo());
    segurar_q(p, 1.8f, false);
    CHECK(p.ativo());
    segurar_q(p, 0.4f, false);
    CHECK(!p.ativo());
}

TEST(interface, avisos_tem_prioridade_fila_de_3_e_nao_repetem) {
    ui::FilaAvisos f;
    CHECK(f.empurrar("a", ui::TipoAviso::Info));
    CHECK(!f.empurrar("a", ui::TipoAviso::Info));
    CHECK(f.empurrar("b", ui::TipoAviso::Aviso));
    CHECK(f.empurrar("c", ui::TipoAviso::Info));
    CHECK(f.empurrar("d", ui::TipoAviso::Info));    // um na tela e 3 esperando
    CHECK(!f.empurrar("e", ui::TipoAviso::Info));
    CHECK(f.empurrar("urgente", ui::TipoAviso::Critico));
    CHECK_EQ(f.atual()->texto, std::string("urgente"));
    CHECK_NEAR(f.atual()->resta, 5.0f, 0.01f);
    for (int i = 0; i < 6 * 60; ++i) f.passo(kDt, true);
    CHECK_EQ(f.atual()->texto, std::string("a"));
    for (int i = 0; i < 20 * 60; ++i) f.passo(kDt, true);
    CHECK(f.atual() == nullptr);
    CHECK(f.empurrar("a", ui::TipoAviso::Info));
}

TEST(interface, o_maior_vence_a_disputa_de_lugar) {
    ui::Pedidos p;
    p.chefe = p.ondas = p.anuncio = p.aviso = p.planeta = p.rastreador = p.base = p.combate = true;
    const ui::Lugares luta = ui::disputar(p);
    CHECK(luta.chefe);
    CHECK(!luta.ondas);
    CHECK(!luta.anuncio);
    CHECK(luta.aviso);
    CHECK(!luta.planeta);
    CHECK(!luta.rastreador);
    CHECK(!luta.base);

    ui::Pedidos calmo;
    calmo.planeta = calmo.anuncio = calmo.aviso = true;
    const ui::Lugares l = ui::disputar(calmo);
    CHECK(l.anuncio);
    CHECK(!l.aviso);
    CHECK(!l.planeta);
}

TEST(interface, reservas_mudam_em_25_e_10) {
    CHECK(ui::reserva(26) == ui::Reserva::Normal);
    CHECK(ui::reserva(25) == ui::Reserva::Atencao);
    CHECK(ui::reserva(11) == ui::Reserva::Atencao);
    CHECK(ui::reserva(10) == ui::Reserva::Critico);

    ui::Sinal s;
    s.passo(80, kDt);
    CHECK(!s.visivel(80));
    s.passo(74, kDt);
    CHECK(s.visivel(74));
    for (int i = 0; i < 4 * 60; ++i) s.passo(74, kDt);
    CHECK(!s.visivel(74));
    s.passo(25, kDt);
    for (int i = 0; i < 10 * 60; ++i) s.passo(25, kDt);
    CHECK(s.visivel(25));
}

TEST(interface, vida_de_inimigo_some_4s_apos_o_combate) {
    CHECK_NEAR(ui::alfa_vida_inimigo(0.0f, 10.0f), 1.0f, 0.01f);
    CHECK_NEAR(ui::alfa_vida_inimigo(3.0f, 10.0f), 1.0f, 0.01f);
    CHECK_NEAR(ui::alfa_vida_inimigo(4.0f, 10.0f), 0.0f, 0.01f);
    CHECK_NEAR(ui::alfa_vida_inimigo(0.0f, 41.0f), 0.0f, 0.01f);
}

TEST(interface, tremor_ao_tomar_dano_respeita_a_opcao) {
    const bool antes = g_settings.camera_shake;
    const int hp = g_player.hp;

    for (const bool ligado : {true, false}) {
        g_settings.camera_shake = ligado;
        g_player.hp = 100;
        camera_shake_update(kDt);
        g_player.hp = 80;
        camera_shake_update(kDt);
        CHECK(ligado ? camera_shake_amount() > 0.0f : camera_shake_amount() == 0.0f);
        for (int i = 0; i < 60; ++i) camera_shake_update(kDt);
        CHECK(camera_shake_amount() == 0.0f);   // curto: some em menos de um segundo
    }

    g_settings.camera_shake = antes;
    g_player.hp = hp;
}

static ui::Objetivo meta(const char* texto) {
    ui::Objetivo o;
    o.ativo = true;
    o.titulo = "Voz no ruido";
    o.texto = texto;
    return o;
}

// Roda o relogio do objetivo por `segundos` e devolve onde ele fica na tela.
static ui::Lugares passar(ui::RelogioObjetivo& r, const ui::Objetivo& o, float segundos, bool pulso = false,
                          float largura_da_tela = 1920.0f, bool chefe = false) {
    ui::Pedidos p;
    p.rastreador = o.ativo;
    p.chefe = chefe;
    p.cabe_com_chefe = ui::rastreador_cabe_com_chefe(largura_da_tela);
    for (float t = 0.0f; t < segundos; t += kDt) p.rastreador_inteiro = r.passo(o, pulso, kDt);
    return ui::disputar(p);
}

TEST(interface, objetivo_parado_continua_na_tela_compacto) {
    ui::RelogioObjetivo r;
    const ui::Objetivo o = meta("Religue a antena");
    CHECK(passar(r, o, 1.0f).rastreador_inteiro);
    const ui::Lugares depois = passar(r, o, 60.0f);
    CHECK(depois.rastreador);
    CHECK(!depois.rastreador_inteiro);
}

TEST(interface, objetivo_novo_abre_inteiro_e_volta_a_compacto) {
    ui::RelogioObjetivo r;
    passar(r, meta("Religue a antena"), 20.0f);
    const ui::Objetivo novo = meta("Volte para a base");
    CHECK(passar(r, novo, 8.5f).rastreador_inteiro);
    CHECK(!passar(r, novo, 1.0f).rastreador_inteiro);

    ui::Objetivo secundario = meta("Junte metal");
    secundario.secundario = true;
    CHECK(passar(r, secundario, 5.5f).rastreador_inteiro);
    CHECK(!passar(r, secundario, 1.0f).rastreador_inteiro);
}

TEST(interface, pulso_e_prazo_abrem_o_objetivo) {
    ui::RelogioObjetivo r;
    ui::Objetivo o = meta("Religue a antena");
    passar(r, o, 20.0f);
    CHECK(passar(r, o, 0.1f, true).rastreador_inteiro);
    CHECK(!passar(r, o, 0.1f).rastreador_inteiro);
    o.com_tempo = true;
    CHECK(passar(r, o, 20.0f).rastreador_inteiro);
    CHECK(!passar(r, ui::Objetivo{}, 0.1f).rastreador);
}

TEST(interface, objetivo_com_chefe_fica_compacto_so_em_tela_larga) {
    ui::RelogioObjetivo r;
    const ui::Objetivo o = meta("Derrote o Guardiao");
    const ui::Lugares larga = passar(r, o, 1.0f, true, 1920.0f, true);
    CHECK(larga.rastreador);
    CHECK(!larga.rastreador_inteiro);
    // A caixa termina antes da barra de 800 no centro.
    CHECK(48.0f + ui::largura_do_rastreador(1920.0f, true) < 1920.0f / 2 - 400.0f);
    CHECK(!passar(r, o, 1.0f, false, 1280.0f, true).rastreador);   // 1920 com interface a 150%
}
