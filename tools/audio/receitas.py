"""De qual gravacao sai cada som, e com que recorte. Lido por montar.py.

Campos: de (pasta do original), arquivo (parte do nome, se houver varios), trecho ou partes (segundos), entrada/saida
(rampas), graves/agudos (cortes em Hz), tom (1 = original; menos = mais grave e mais lento), esticar (vezes), nivelar
(0..1), sala (segundos, quanto), mono, grupo (volume-alvo), qualidade (Vorbis).
"""

# Volume medio de cada grupo, em LUFS. A musica fica embaixo do mundo: e' trilha, nao radio.
ALVO = {
    "musica": -23.0,
    "laco": -26.0,
    "toque": -20.0,
    "passo": -27.0,
    "interface": -26.0,
    "forte": -15.0,
}

# Um e dois semitons abaixo: o planeta morto soa mais grave e mais lento que o vivo, que fica no tom gravado.
UM, DOIS, TRES = 17 / 18, 49 / 55, 37 / 44
# Todas as faixas na mesma sala; o que muda e' a distancia ate' os musicos.
PERTO, MEIO, LONGE = (3.2, 0.28), (3.2, 0.45), (3.2, 0.85)

# Os cortes caem em pausas da propria execucao (ver lufs_blocos), nunca no meio de uma frase. Sem melodia famosa em
# primeiro plano: da Aria das Goldberg fica a segunda metade; o comeco dela so' aparece dissolvido em explora_eco.
MUSICA = {
    "music/explora_estepes": dict(de="mk_estepes", trecho=(0.4, 139.9), tom=UM, nivelar=0.3, sala=LONGE, entrada=0.8, alvo=-25.0),
    "music/explora_horizonte": dict(de="mk_estepes", trecho=(359.95, 456.0), tom=UM, nivelar=0.3, sala=LONGE, entrada=3.0, alvo=-25.0),
    "music/explora_andantino": dict(de="mk_schubert959_2", trecho=(2.25, 112.5), tom=TRES, graves=45, agudos=3000, nivelar=0.3, sala=LONGE, entrada=0.05, alvo=-26.0),
    "music/explora_vazio": dict(de="mk_aase", trecho=(134.9, 183.1), tom=DOIS, esticar=3.6, agudos=4500, sala=MEIO, entrada=5.0, saida=8.0, alvo=-26.0),
    "music/explora_eco": dict(de="fma_65682", trecho=(1.6, 38.45), tom=DOIS, esticar=4.0, graves=60, agudos=3500, sala=MEIO, entrada=5.0, saida=8.0, alvo=-26.0),
    "music/noite_malinconia": dict(de="mk_malinconia", trecho=(54.4, 225.9), tom=UM, nivelar=0.5, sala=MEIO, entrada=0.1),
    "music/noite_canone": dict(de="fma_65667", partes=[(0.0, 68.9), (137.35, 202.9)], tom=DOIS, graves=45, sala=MEIO, entrada=0.05),
    "music/noite_dissonancia": dict(de="mk_mozart465", trecho=(0.35, 114.35), tom=UM, nivelar=0.5, sala=MEIO, entrada=0.5),
    "music/base_variacao13": dict(de="fma_65669", partes=[(0.0, 62.1), (124.3, 188.1)], tom=DOIS, graves=45, sala=PERTO, entrada=0.05),
    "music/base_variacao9": dict(de="fma_65673", tom=DOIS, graves=45, sala=PERTO, entrada=0.05),
    "music/base_aria": dict(de="fma_65682", trecho=(148.6, 220.9), tom=DOIS, graves=45, sala=MEIO, entrada=0.05),
    "music/vivo_lento": dict(de="mk_dvorak_lento", trecho=(0.2, 237.2), nivelar=0.3, sala=MEIO, entrada=0.3),
    "music/vivo_noturno": dict(de="mk_borodin_noturno", trecho=(0.2, 155.1), nivelar=0.3, sala=MEIO, entrada=0.2),
    "music/vivo_variacao24": dict(de="fma_65658", graves=45, sala=MEIO, entrada=0.05),
    "music/tensao_quarteto1": dict(de="mk_mendel80_1", trecho=(0.35, 162.9), nivelar=0.5, sala=PERTO, entrada=0.05, alvo=-21.0),
    "music/tensao_quarteto2": dict(de="mk_mendel80_2", trecho=(0.2, 132.1), nivelar=0.5, sala=PERTO, entrada=0.05, alvo=-21.0),
    "music/chefe_brahms": dict(de="mk_brahms1_1", trecho=(0.25, 134.8), tom=DOIS, nivelar=0.7, sala=PERTO, entrada=0.05, alvo=-20.0),
    "music/chefe_marcha": dict(de="mk_eroica2", partes=[(587.7, 629.8), (433.5, 559.35)], tom=UM, nivelar=0.6, sala=PERTO, entrada=0.05, alvo=-20.0),
    "music/marco_missao": dict(de="fma_65682", trecho=(264.65, 297.9), tom=DOIS, graves=45, sala=MEIO, entrada=0.06, alvo=-22.0),
    "music/marco_farol": dict(de="mk_estepes", trecho=(188.1, 237.1), tom=UM, nivelar=0.4, sala=MEIO, entrada=0.05, alvo=-20.0),
    "music/marco_chuva": dict(de="mk_brahms1_4", trecho=(128.7, 207.95), nivelar=0.4, sala=MEIO, entrada=0.3, alvo=-20.0),
    "music/marco_creditos": dict(de="mk_suk", trecho=(179.15, 405.3), nivelar=0.3, sala=MEIO, entrada=0.05, alvo=-21.0),
}

def c(de, arquivo="", ganho=0, **resto):
    """Uma camada: `ganho` em dB contra as outras, que chegam todas no mesmo volume."""
    return dict(de=de, arquivo=arquivo, ganho=ganho, **resto)


def som(*camadas, **resto):
    return dict(camadas=list(camadas), **resto)


SFX, SFX2, SCIFI, LACO30 = "oga_100_cc0_sfx", "oga_100_cc0_sfx_2", "oga_50_cc0_sci_fi_sfx", "oga_30_cc0_sfx_loops"
QUEDA, METAL, PANELA = "oga_75_cc0_breaking_falling_hit_sfx", "oga_100_cc0_metal_and_wood_sfx", "oga_33_metal_clang_sounds_cast_iron_pans"
FERA, FERA2, LAMA, AGUA = "oga_80_cc0_creature_sfx", "oga_80_cc0_creture_sfx_2", "oga_25_cc0_mud_sfx", "oga_40_cc0_water_splash_slime_sfx"
SOLO, CHAO, TIROS = "oga_fantozzis_footsteps_grasssand_stone", "oga_different_steps_on_wood_stone_leaves_gra", "oga_25_cc0_bang_firework_sfx"
MATA, TELA, OFICINA = "oga_cc0_nature_rain_water_ambiences_11_long_", "oga_interface_sounds", "oga_68_workshop_sounds"
SINTESE = "sintese"

# ============= Lacos =============
# As camas sao estereo e sem acontecimento nenhum: o que se reconhece na volta vira defeito.
LACOS = {
    "loop_wind_low": som(c("oga_mild_wind_background_noise", trecho=(4.5, 18.5), nivelar=0.7), c("oga_storm_arwen_2022", ganho=-1, trecho=(100.0, 112.0), tom=0.75, nivelar=0.7), graves=45, agudos=900, nivelar=0.5),
    "loop_wind_high": som(c("oga_storm_arwen_2022", trecho=(54.0, 72.0), nivelar=0.5), c("oga_wind", "Wind", -10, tom=0.9, graos=(18, 2.5)), graves=160, agudos=3200, nivelar=0.4),
    "loop_storm": som(c("oga_storm_arwen_2022", trecho=(66.0, 84.0), tom=0.9, nivelar=0.6), c(SOLO, "Fantozzi-SandR3", -9, graos=(20, 0.16), graves=900, agudos=5500), c("oga_rocket_engine", ganho=-7, tom=0.7, graos=(20, 2.0), agudos=260), graves=40),
    "loop_rain_soft": som(c("oga_rain_loopable_1", "3", trecho=(8.0, 26.0)), graves=120, agudos=8000),
    "loop_rain_hard": som(c("oga_rain_loopable_1", "2", trecho=(0.0, 15.0)), graves=80, agudos=8500),
    "loop_water": som(c("oga_sea_and_river_wave_sounds_0", trecho=(72.0, 92.0), nivelar=0.4), graves=90, agudos=5000),
    "loop_river": som(c(MATA, "02_River_High_Flow", trecho=(30.0, 46.0)), graves=70, agudos=7000),
    "loop_lava": som(c("oga_boiling_water_loops_1", tom=0.42, agudos=1800), c("oga_fire_crackling_0", ganho=-6, tom=0.6, graos=(18, 1.4), agudos=2500), c("oga_rocket_engine", ganho=-5, tom=0.6, graos=(18, 2.0), agudos=180), graves=35),
    "loop_volcano": som(c("oga_rocket_engine", tom=0.6, graos=(16, 2.5), agudos=320), c("oga_explosion_somewhere_far", ganho=-5, tom=0.6, graos=(16, 2.0), agudos=300), graves=30),
    "loop_base": som(c(LACO30, "ambient_03", tom=0.85, graos=(14, 2.5), agudos=1400), c(SFX2, "sfx100v2_loop_machine_01", -5, graos=(14, 2.5), agudos=600), graves=45),
    "loop_machine": som(c("oga_electronic_device_loop", tom=0.9, graos=(10, 0.9), agudos=2200), c(SFX2, "sfx100v2_loop_machine_01", -3, graos=(10, 2.0)), c(LACO30, "pump_02", -10, tom=0.7, graos=(10, 1.2), agudos=1800), graves=45, mono=True),
    "loop_night": som(c("oga_wind", "Wind", tom=0.5, esticar=2.2, graos=(26, 5.0), agudos=700), c("oga_mild_wind_background_noise", trecho=(4.5, 18.5), tom=0.55, agudos=400, nivelar=0.7), graves=50, nivelar=0.5),
    "loop_alive": som(c(MATA, "08_Autumn_Forest_Morasko", trecho=(42.0, 60.0), graves=300), graves=180, agudos=7000),
    "loop_jet": som(c("oga_rocket_engine", graos=(8, 1.2), graves=60), c(SFX2, "sfx100v2_air_01", -4, trecho=(0.1, 1.6), tom=0.6, graos=(8, 0.5), graves=250, agudos=3800), mono=True),
    "loop_drill": som(c(OFICINA, "workshop - drill long", trecho=(0.7, 3.0), tom=0.45, graos=(7, 0.8), agudos=2600), c("oga_moving_boulder_1", ganho=-3, graos=(7, 0.35)), c(QUEDA, "bfh1_rock_falling_01", -7, graos=(7, 0.2), agudos=4500), graves=60, mono=True),
    "loop_charge": som(c(SINTESE, "carga"), graves=60, agudos=3000, mono=True),
    "loop_suit": som(c(SFX2, "sfx100v2_loop_machine_01", graos=(12, 2.5), agudos=900), c("oga_ghost_breath", ganho=-8, trecho=(1.0, 2.4), graos=(12, 1.0), agudos=1500), graves=90, mono=True),
    "loop_rover_idle": som(c(SINTESE, "motor_parado", agudos=500), c("oga_electronic_device_loop", ganho=-7, graos=(15, 0.9), agudos=1500), c("oga_enginemechanic_working_sound_1", ganho=-8, graos=(15, 1.2), agudos=500), graves=35, mono=True),
    "loop_rover_run": som(c(SINTESE, "motor_andando", agudos=1400), c(SFX2, "sfx100v2_loop_machine_04", -6, tom=0.55, graos=(15, 1.5), agudos=1500), c("oga_enginemechanic_working_sound_1", ganho=-6, graos=(15, 1.2)), graves=40, mono=True),
    "loop_rover_roll": som(c(SOLO, "Fantozzi-SandL1", tom=0.55, graos=(10, 0.3), agudos=2600), c(CHAO, "gravel", -3, tom=0.6, graos=(10, 0.35), agudos=3000), c("oga_moving_boulder_1", ganho=-4, tom=0.7, graos=(10, 0.5), agudos=400), graves=45, mono=True),
}

# ============= Toques =============
# Quem anda veste cem quilos de traje: todo passo tem um corpo grave por baixo da sola.
SOLA = c(FERA2, "stomp_01", -7, agudos=160)


def passos(nome, fontes, sola=SOLA, **resto):
    return {f"{nome}_{i + 1}": som(f, sola, grupo="passo", saida=0.06, **resto) for i, f in enumerate(fontes)}


def sons(nome, *receitas):
    return {f"{nome}_{i + 1}": r for i, r in enumerate(receitas)} if len(receitas) > 1 else {nome: receitas[0]}


LADOS = ("L1", "R1", "L2", "R2", "L3", "R3")
TOQUES = {
    **passos("step_sand", [c(SOLO, f"Fantozzi-Sand{l}", tom=0.78, agudos=3600) for l in LADOS]),
    **passos("step_rock", [c(SOLO, f"Fantozzi-Stone{l}", tom=0.80, agudos=4200) for l in LADOS]),
    **{f"step_ice_{i + 1}": som(c(SOLO, f"Fantozzi-Sand{l}", tom=1.08, graves=250, agudos=6500), c(QUEDA, q, g, tom=0.9, agudos=6000), SOLA, grupo="passo", saida=0.06)
       for i, (l, q, g) in enumerate((("L2", "bfh1_breaking_03", -8), ("R2", "bfh1_breaking_02", -9), ("L3", "bfh1_glass_breaking_02", -13), ("R3", "bfh1_breaking_02", -11)))},
    **{f"step_metal_{i + 1}": som(c(METAL, m, tom=0.8, agudos=3800), c(SFX2, f"sfx100v2_footstep_wood_0{i + 1}", 2), SOLA, grupo="passo", saida=0.08)
       for i, m in enumerate(("metal_sheet_01", "metal_sheet_04", "metal_sheet_05", "metal_sheet_02"))},
    **{f"step_water_{i + 1}": som(c(AGUA, a, tom=0.85, agudos=5500), c(SFX2, f"sfx100v2_footstep_wet_0{w}", -5, agudos=5500), SOLA, grupo="passo", saida=0.08)
       for i, (a, w) in enumerate((("splash_09", 1), ("splash_10", 2), ("splash_02", 3), ("splash_15", 2), ("splash_14", 3)))},
    **{f"step_grass_{i + 1}": som(c(CHAO, a, tom=0.85, agudos=6000), c(SFX2, f"sfx100v2_footstep_0{b}", -3, tom=0.9, agudos=6000), SOLA, grupo="passo", saida=0.06)
       for i, (a, b) in enumerate((("leaves01", 1), ("leaves02", 2), ("leaves01", 2), ("leaves02", 1)))},
    **sons("land_soft", som(c(SOLO, "Fantozzi-SandR2", tom=0.65, agudos=3000), c(FERA2, "stomp_01", 0), grupo="passo", alvo=-24),
                        som(c(SOLO, "Fantozzi-SandL3", tom=0.62, agudos=3000), c(SFX, "slam_04", -2, agudos=900), grupo="passo", alvo=-24)),
    **sons("land_hard", som(c(SFX, "slam_02", tom=0.8, agudos=1500), c(SOLO, "Fantozzi-StoneR2", -5, tom=0.6), c("oga_mechanical_sounds_3", ganho=-10, atraso=0.03, agudos=3500), alvo=-20),
                        som(c(SFX, "slam_03", tom=0.8), c(SOLO, "Fantozzi-StoneL3", -4, tom=0.6), c("oga_mechanical_sounds_1", ganho=-10, atraso=0.05, agudos=3500), alvo=-20)),
    "jet_start": som(c("oga_rocket_engine", trecho=(0.0, 0.8), entrada=0.02, saida=0.6), c(SFX2, "sfx100v2_air_01", -5, tom=0.6, trecho=(0.0, 0.5), saida=0.35, agudos=3500), c(TIROS, "shot_01", -6, tom=0.7, agudos=900), saida=0.2),
    **sons("breath", som(c("oga_ghost_breath", trecho=(0.05, 1.05), entrada=0.15, saida=0.3, graves=250, agudos=2600), c(FERA, "breath", -12, tom=0.8, agudos=2500), entrada=0.08, saida=0.25, alvo=-28),
                     som(c("oga_ghost_breath", trecho=(1.2, 2.2), entrada=0.15, saida=0.35, graves=250, agudos=2600), entrada=0.08, saida=0.25, alvo=-28),
                     som(c("oga_ghost_breath", trecho=(2.2, 3.3), entrada=0.15, saida=0.35, graves=250, agudos=2600), entrada=0.08, saida=0.25, alvo=-28)),
    **sons("gasp", som(c(FERA, "breath", tom=0.85, graves=200, agudos=3000), entrada=0.01, saida=0.15, alvo=-24),
                   som(c(FERA2, "breath_02", tom=0.72, graves=200, agudos=3000), entrada=0.01, saida=0.15, alvo=-24)),
    "heart": som(c("oga_moving_boulder_0", tom=0.8, trecho=(0.0, 0.25), agudos=110, saida=0.15), c("oga_moving_boulder_0", ganho=-5, tom=0.95, trecho=(0.0, 0.2), agudos=120, saida=0.12, atraso=0.27), graves=30, alvo=-24),

    **sons("tool_hit", som(c(QUEDA, "bfh1_rock_hit_01", tom=0.75), c(QUEDA, "bfh1_rock_falling_02", -4, tom=0.8), c(SFX, "slam_04", -5, agudos=500), agudos=5000),
                       som(c(QUEDA, "bfh1_rock_falling_07", tom=0.75), c(QUEDA, "bfh1_rock_hit_01", -2, tom=0.65), c(SFX, "slam_04", -5, tom=0.9, agudos=500), agudos=5000),
                       som(c(QUEDA, "bfh1_rock_falling_08", tom=0.75), c(QUEDA, "bfh1_rock_hit_01", -2, tom=0.85), c(SFX2, "sfx100v2_wood_hit_01", -6, tom=0.7, agudos=500), agudos=5000),
                       som(c(QUEDA, "bfh1_rock_falling_02", tom=0.7), c("oga_breaking_rock", ganho=-3, tom=0.9), c(SFX2, "sfx100v2_wood_hit_02", -6, tom=0.7, agudos=500), agudos=5000)),
    **sons("rock_break", som(c("oga_breaking_rock", tom=0.72), c(QUEDA, "bfh1_rock_falling_01", -4, tom=0.75, atraso=0.05), c(SFX, "slam_02", -3, tom=0.75, agudos=600), agudos=5500),
                         som(c(QUEDA, "bfh1_rock_breaking_02", trecho=(0.38, 0.86), tom=0.7), c(QUEDA, "bfh1_rock_falling_03", -5, tom=0.75, atraso=0.04), c(SFX, "slam_03", -3, tom=0.8, agudos=600), agudos=5500),
                         som(c(QUEDA, "bfh1_rock_breaking_03", tom=0.65), c(SFX2, "sfx100v2_stones_03", -5, tom=0.7, atraso=0.06), c("oga_moving_boulder_0", ganho=-3, tom=0.9), agudos=5500),
                         som(c("oga_breaking_rock", tom=0.6), c(SFX2, "sfx100v2_stones_01", -6, tom=0.7, atraso=0.08), c("oga_moving_boulder_0", ganho=-3, tom=0.8), agudos=5500)),
    **sons("rock_fall", som(c("oga_cave_in", trecho=(0.25, 2.0), tom=0.85, saida=0.6), c("oga_moving_boulder_0", ganho=-3, tom=0.7, atraso=0.2), agudos=4500),
                        som(c("oga_cave_in", trecho=(1.6, 3.4), tom=0.8, saida=0.7), c("oga_moving_boulder_0", ganho=-4, tom=0.8, atraso=0.35), agudos=4500),
                        som(c(QUEDA, "bfh1_rock_falling_03", tom=0.6), c(QUEDA, "bfh1_rock_falling_01", -2, tom=0.6, atraso=0.22), c("oga_stone_door", ganho=-4, tom=0.9, saida=0.5), agudos=4500),
                        som(c("oga_cave_in", trecho=(2.4, 4.1), tom=0.7, saida=0.7), c("oga_stone_door", ganho=-4, tom=0.8, saida=0.5), agudos=4500)),
    **sons("metal_hit", som(c(QUEDA, "bfh1_metal_hit_02", tom=0.75), c(SFX, "metal_07", -4, tom=0.8), agudos=5000),
                        som(c(QUEDA, "bfh1_metal_hit_04", tom=0.8), c(SFX, "metal_08", -4, tom=0.9), agudos=5000),
                        som(c(QUEDA, "bfh1_metal_hit_06", tom=0.75), c(SFX, "metal_10", -4, tom=0.8), agudos=5000),
                        som(c(METAL, "metal_hit_03", tom=0.75), c(QUEDA, "bfh1_metal_hit_05", -2, tom=0.8), agudos=5000)),
    **sons("metal_break", som(c(METAL, "metal_slam_01", tom=0.75), c(QUEDA, "bfh1_metal_falling_01", -4, tom=0.75, atraso=0.08), c(PANELA, "cast iron clangs - Marker #5", -9, trecho=(0.0, 1.2), saida=0.8), agudos=5000),
                          som(c(METAL, "metal_slam_01", tom=0.65), c(QUEDA, "bfh1_metal_falling_02", -4, tom=0.65, atraso=0.10), c(SFX, "metal_12", -6, tom=0.8), agudos=5000),
                          som(c(SFX, "slam_02", tom=0.75), c(METAL, "metal_falling_01", -6, tom=0.6, agudos=4000, atraso=0.05), c(PANELA, "cast iron clangs - Marker #4", -9, trecho=(0.0, 1.2), saida=0.8), agudos=5000)),
    # Gelo grosso canta: a rachadura corre longe e volta mais grave.
    **{f"ice_crack_{i + 1}": som(c(QUEDA, q, tom=t, agudos=5000), c(QUEDA, v, -9, tom=0.55, agudos=4500, atraso=0.03), c("oga_moving_boulder_0", ganho=-5, tom=0.7), sala=(1.8, 0.35), saida=0.5)
       for i, (q, t, v) in enumerate((("bfh1_breaking_01", 0.50, "bfh1_glass_breaking_02"), ("bfh1_breaking_02", 0.45, "bfh1_glass_breaking_01"),
                                      ("bfh1_breaking_03", 0.42, "bfh1_glass_breaking_02"), ("bfh1_wood_breaking_04", 0.50, "bfh1_glass_breaking_01")))},
    **sons("build", som(c(METAL, "metal_close_01", tom=0.75, agudos=3500), c(SFX, "slam_04", -2)),
                    som(c("oga_mechanical_sounds_0", tom=0.75, agudos=3500), c(METAL, "wood_hammer_01", -2, tom=0.7)),
                    som(c("oga_mechanical_sounds_6", tom=0.75, agudos=3500), c(SFX, "door_close_04", -2, tom=0.8))),
    "build_done": som(c("oga_mechanical_sounds_6", tom=0.7, agudos=3000), c(SFX, "door_close_04", -1, tom=0.7, atraso=0.25), c("oga_electronic_device_loop", ganho=-5, tom=0.8, graos=(1.8, 0.6), entrada=0.9, saida=0.7, atraso=0.3),
                      c(PANELA, "cast iron clangs - Marker #27", -7, atraso=0.45, trecho=(0.0, 2.2), saida=1.5), agudos=5000, saida=0.4),
    "airlock": som(c(SFX2, "sfx100v2_air_01", tom=0.55, trecho=(0.0, 1.0), entrada=0.05, saida=0.9, graves=200, agudos=3200), c(SFX2, "sfx100v2_door_03", -1, tom=0.8), c(SFX, "door_close_04", 0, tom=0.65, atraso=1.25), c(METAL, "metal_close_01", -7, tom=0.7, agudos=2500, atraso=1.2), saida=0.3),

    # A pistola empurra ar e queima: estouro gravado, corpo sintetico embaixo, e o deserto devolvendo.
    "laser_1": som(c(SINTESE, "laser_1"), c(TIROS, "shot_03", -2, tom=0.9), sala=(0.9, 0.16), agudos=6500, saida=0.25, alvo=-18),
    "laser_2": som(c(SINTESE, "laser_2"), c(TIROS, "shot_01", -1, tom=0.85), sala=(1.1, 0.18), agudos=6500, saida=0.3, alvo=-17),
    "laser_3": som(c(SINTESE, "laser_3"), c(TIROS, "cannon_02", -1, tom=0.95, trecho=(0.0, 1.0), saida=0.6), c(TIROS, "shot_01", -4, tom=0.7), sala=(1.4, 0.20), agudos=6500, saida=0.4, alvo=-16),
    "laser_charged": som(c(SINTESE, "laser_carregado"), c(TIROS, "cannon_02", -2, tom=0.72, trecho=(0.0, 1.0), saida=0.6), c(TIROS, "shot_01", -5, tom=0.55), sala=(1.8, 0.22), agudos=5000, saida=0.6, alvo=-17),
    **{f"laser_hit_{i + 1}": som(c(SINTESE, f"chiado_{i + 1}", -3), c(QUEDA, q, tom=0.7, agudos=4500), c(SFX, "slam_04", -5, tom=0.9, agudos=500), saida=0.08)
       for i, q in enumerate(("bfh1_rock_hit_01", "bfh1_rock_falling_07", "bfh1_rock_falling_08"))},

    **{f"creature_step_{i + 1}": som(c(FERA2, "stomp_01", tom=t), c(SOLO, f"Fantozzi-Sand{l}", -6, tom=0.6, agudos=2600), c(LAMA, m, -9, tom=0.7, agudos=2200), grupo="passo", alvo=-24, saida=0.08)
       for i, (t, l, m) in enumerate(((0.85, "L1", "mud_11"), (0.78, "R1", "mud_18"), (0.92, "L2", "mud_11"), (0.82, "R3", "mud_18")))},
    **sons("creature_alert", som(c("oga_monster_snarls_2", trecho=(0.1, 1.5), saida=0.35), agudos=5500, saida=0.15),
                             som(c("oga_monster_snarls_2", trecho=(9.4, 11.0), saida=0.45), agudos=5500, saida=0.15),
                             som(c("oga_monster_snarls_1", trecho=(4.55, 6.0), saida=0.4), agudos=5500, saida=0.15)),
    **sons("creature_attack", som(c("oga_monster_snarls_3", trecho=(3.3, 4.25), saida=0.2), c(LAMA, "mud_04", -8, tom=0.8, agudos=3000, atraso=0.12), agudos=5500),
                              som(c("oga_monster_snarls_3", trecho=(8.75, 9.85), saida=0.25), c(FERA2, "attack_01", -6, tom=0.7, atraso=0.10), agudos=5500),
                              som(c("oga_monster_snarls_3", trecho=(5.15, 6.1), saida=0.2), c(LAMA, "mud_18", -7, tom=0.8, atraso=0.12), agudos=5500)),
    **sons("creature_hit_soft", *[som(c(FERA2, s, tom=0.8, agudos=4000), c(LAMA, m, -2, tom=0.8, agudos=3500), c(SFX, "slam_04", -4, agudos=700), saida=0.08)
                                  for s, m in (("slime_02", "mud_11"), ("slime_07", "mud_18"), ("slime_08", "mud_13"), ("slime_03", "mud_14"))]),
    **sons("creature_hit_hard", *[som(c(QUEDA, q, tom=0.7, agudos=4800), c(METAL, w, -2, tom=0.7), c(SFX2, "sfx100v2_wood_hit_02", -5, tom=0.8, agudos=900), saida=0.06)
                                  for q, w in (("bfh1_rock_hit_01", "wood_hammer_01"), ("bfh1_rock_falling_08", "wood_hammer_02"), ("bfh1_rock_falling_07", "wood_misc_08"), ("bfh1_rock_hit_01", "wood_misc_03"))]),
    **sons("creature_hit_weak", *[som(c(FERA2, d, tom=0.75, agudos=5000), c(QUEDA, b, -4, tom=0.65, agudos=4500), c(SFX, "slam_02", -3, tom=0.9, agudos=700), saida=0.1)
                                  for d, b in (("die_03", "bfh1_breaking_03"), ("monster_10", "bfh1_breaking_02"), ("monster_08", "bfh1_breaking_03"))]),
    **sons("creature_death", som(c("oga_monster_snarls_2", trecho=(2.85, 5.35), tom=0.9, saida=1.2), agudos=5000, saida=0.3),
                             som(c("oga_monster_snarls_4", trecho=(8.85, 10.35), tom=0.85, saida=0.8), c("oga_moving_boulder_0", ganho=-6, tom=0.8, atraso=1.1), agudos=5000, saida=0.2),
                             som(c("oga_monster_or_beast_sounds", "Dieing Beast", tom=0.85), c("oga_monster_snarls_4", ganho=-6, trecho=(2.0, 3.6), tom=0.85, saida=0.8), agudos=5000, saida=0.2),
                             som(c("oga_monster_snarls_4", trecho=(0.25, 1.7), tom=0.8, saida=0.8), c("oga_moving_boulder_0", ganho=-6, tom=0.7, atraso=1.2), agudos=5000, saida=0.2)),
    # Uivo e rugido atravessam a cratera: a sala e' a distancia.
    **sons("creature_howl", som(c("oga_big_scary_troll_sounds_1", trecho=(21.5, 22.75), tom=0.72, saida=0.3), c(FERA, "howl", -6, tom=0.6), sala=(3.5, 0.6), agudos=4500, saida=1.2, alvo=-17),
                            som(c("oga_big_scary_troll_sounds_1", trecho=(23.95, 25.45), tom=0.72, saida=0.3), c(FERA2, "roar_05", -6, tom=0.7), sala=(3.5, 0.6), agudos=4500, saida=1.2, alvo=-17)),
    **sons("guardian_roar", som(c("oga_big_scary_troll_sounds_0", trecho=(1.75, 3.1), tom=0.5, saida=0.4), c("oga_monster_or_beast_sounds", "Beast Growl 4", -3, tom=0.7, saida=0.8), sala=(4.0, 0.6), agudos=4000, saida=1.5, grupo="forte"),
                            som(c("oga_big_scary_troll_sounds_0", trecho=(7.0, 8.9), tom=0.5, saida=0.6), c("oga_monster_or_beast_sounds", "Beast Growl 3", -3, tom=0.6, saida=0.8), sala=(4.0, 0.6), agudos=4000, saida=1.5, grupo="forte")),
    **sons("guardian_step", *[som(c("oga_moving_boulder_0", tom=t), c(SCIFI, "explosion_02", -3, tom=0.8, agudos=500), c(QUEDA, q, -10, tom=0.6, agudos=3500, atraso=0.05), sala=(1.5, 0.22), saida=0.5, grupo="forte")
                              for t, q in ((0.6, "bfh1_rock_falling_01"), (0.55, "bfh1_rock_falling_03"), (0.66, "bfh1_rock_falling_02"))]),
    **sons("hurt", *[som(c(SFX, h, tom=0.75, agudos=2500), c(SFX2, "sfx100v2_wood_hit_01", -3, tom=0.65, agudos=700), c("oga_mechanical_sounds_2", ganho=-10, tom=0.8, agudos=3000, atraso=0.02), saida=0.08, alvo=-18)
                     for h in ("hit_03", "hit_04", "slam_03")]),

    "rover_start": som(c(SINTESE, "motor_liga"), c("oga_enginemechanic_working_sound_0", ganho=-6, agudos=900, saida=0.5), c("oga_mechanical_sounds_2", ganho=-6, tom=0.7, agudos=2500), graves=35, saida=0.5),
    "rover_stop": som(c(SINTESE, "motor_desliga"), c("oga_machine_shutting_down", ganho=-8, tom=0.7, agudos=1800, saida=0.5), c(SFX, "door_close_03", -6, tom=0.8, atraso=1.1), graves=35, saida=0.3),
    **sons("rover_brake", som(c(CHAO, "gravel", tom=0.55, graos=(1.1, 0.2), entrada=0.04, saida=0.7, agudos=3200), c("oga_moving_boulder_1", ganho=-3, tom=0.8, graos=(1.1, 0.4), saida=0.7, agudos=500), saida=0.3, alvo=-23),
                          som(c(SOLO, "Fantozzi-SandR1", tom=0.5, graos=(1.0, 0.25), entrada=0.04, saida=0.6, agudos=3200), c("oga_moving_boulder_1", ganho=-3, tom=0.7, graos=(1.0, 0.4), saida=0.6, agudos=500), saida=0.3, alvo=-23)),
    **sons("rover_crash", som(c(METAL, "metal_slam_01", tom=0.65), c(SFX, "slam_02", -1, tom=0.7), c(QUEDA, "bfh1_metal_falling_01", -7, tom=0.7, atraso=0.12), agudos=5000, grupo="forte"),
                          som(c(METAL, "metal_slam_01", tom=0.55), c(SFX, "slam_03", -1, tom=0.7), c("oga_mechanical_sounds_3", ganho=-8, tom=0.7, atraso=0.10), agudos=5000, grupo="forte"),
                          som(c(SFX, "slam_02", tom=0.6), c(SFX, "metal_08", -3, tom=0.6), c(QUEDA, "bfh1_metal_falling_02", -8, tom=0.6, atraso=0.10), agudos=5000, grupo="forte")),
    "rover_low": som(c(SINTESE, "bateria"), sala=(0.6, 0.15), grupo="interface", saida=0.1),

    **sons("explosion", som(c("oga_chunky_explosion", trecho=(0.35, 4.6), tom=0.85, saida=2.5), c(TIROS, "cannon_02", -3, tom=0.7), agudos=4500, saida=1.0, grupo="forte"),
                        som(c(SCIFI, "explosion_01", tom=0.75, saida=0.8), c(TIROS, "bang_03", -2, tom=0.6), c("oga_cave_in", ganho=-10, trecho=(1.6, 4.1), tom=0.7, saida=1.5, atraso=0.25), sala=(2.5, 0.25), agudos=4500, saida=1.0, grupo="forte"),
                        som(c("oga_chunky_explosion", trecho=(0.35, 4.0), tom=0.7, saida=2.5), c(TIROS, "bang_10", -2, tom=0.6), agudos=4500, saida=1.0, grupo="forte")),
    **sons("rumble", som(c("oga_explosion_somewhere_far", tom=0.55, saida=2.0, entrada=0.3), c("oga_stone_door", ganho=-5, tom=0.45, agudos=400, entrada=0.2, saida=1.0), graves=28, agudos=600, entrada=0.15, saida=1.2),
                     som(c("oga_rocket_engine", trecho=(0.5, 3.2), tom=0.6, entrada=0.7, saida=2.5), c("oga_cave_in", ganho=-6, trecho=(1.6, 4.1), tom=0.45, agudos=500, entrada=0.3, saida=1.5), graves=28, agudos=600, entrada=0.15, saida=1.2)),
    **sons("thunder", som(c("oga_rain_long_thunder", trecho=(21.35, 32.0), saida=5.0), graves=35, agudos=3500, saida=1.0, estereo=True, grupo="forte"),
                      som(c("oga_rain_long_thunder", trecho=(25.0, 36.0), tom=0.8, entrada=1.2, saida=6.0), graves=30, agudos=900, saida=1.0, estereo=True, alvo=-17),
                      som(c(SFX2, "sfx100v2_thunder_01", trecho=(0.6, 4.6), tom=0.7, saida=1.5), sala=(4.0, 0.5), graves=30, agudos=1600, saida=1.5, estereo=True, grupo="forte")),
    **sons("steam", som(c(SFX2, "sfx100v2_air_01", tom=0.62, trecho=(0.0, 1.6), entrada=0.05, saida=1.2, graves=250, agudos=4500), c("oga_boiling_water_loops_0", ganho=-6, trecho=(0.5, 2.2), tom=0.8, saida=1.0), saida=0.3, alvo=-23),
                    som(c(SFX2, "sfx100v2_air_01", tom=0.5, trecho=(0.2, 1.5), entrada=0.08, saida=1.5, graves=200, agudos=4000), c("oga_boiling_water_loops_0", ganho=-5, trecho=(2.2, 4.2), tom=0.7, saida=1.2), saida=0.3, alvo=-23)),
    **sons("spark", *[som(c(SINTESE, f"faisca_{i}"), c("oga_mechanical_sounds_2", ganho=-12, tom=0.9), agudos=6000, saida=0.08) for i in (1, 2, 3)]),
    **sons("splash", *[som(c(AGUA, a, tom=0.72, agudos=5000), c(AGUA, b, -4, tom=0.8, agudos=5000, atraso=0.04), c(FERA2, "stomp_01", -8, agudos=300), saida=0.2)
                       for a, b in (("splash_04", "splash_11"), ("splash_03", "splash_12"), ("splash_04", "splash_05"))]),
    **sons("gust", som(c("oga_wind", "Wind", tom=0.85, entrada=1.0, saida=2.0), graves=90, agudos=2600, saida=0.5, entrada=0.3, estereo=True, alvo=-22),
                   som(c("oga_wind", "Wind2", tom=0.8, entrada=1.0, saida=2.0), graves=90, agudos=2600, saida=0.5, entrada=0.3, estereo=True, alvo=-22),
                   som(c("oga_storm_arwen_2022", trecho=(48.5, 55.0), entrada=2.0, saida=3.0), graves=90, agudos=2600, saida=0.5, entrada=0.3, estereo=True, alvo=-22)),
    "fuse_beep": som(c(SINTESE, "pavio"), sala=(0.5, 0.15), grupo="interface", alvo=-22, saida=0.05),

    # Interface: teclas do traje por perto, ferro fundido para o que marca a historia.
    "ui_focus": som(c(TELA, "select_002", tom=0.75), agudos=3000, grupo="interface", graves=80, saida=0.01),
    "ui_confirm": som(c(TELA, "confirmation_001", tom=0.75), c(TELA, "back_002", -4, tom=0.8), agudos=2600, grupo="interface", saida=0.06),
    "ui_back": som(c(TELA, "back_002", tom=0.72), c(TELA, "select_002", -6, tom=0.6), agudos=2600, grupo="interface", saida=0.02),
    "ui_denied": som(c(TELA, "error_006", tom=0.9), c(TELA, "error_004", -8, tom=0.7, agudos=1500), agudos=2200, grupo="interface", saida=0.05),
    "ui_warning": som(c(SINTESE, "alerta"), sala=(0.5, 0.12), agudos=3000, grupo="interface", alvo=-23, saida=0.08),
    "ui_mission_new": som(c(PANELA, "cast iron clangs - Marker #33", tom=0.8, trecho=(0.0, 2.2), entrada=0.03, saida=1.8), c(PANELA, "cast iron clangs - Marker #27", -4, trecho=(0.0, 2.0), entrada=0.03, saida=1.6, atraso=0.16), sala=(2.5, 0.4), agudos=3000, grupo="interface", estereo=True, saida=0.8, alvo=-24),
    "ui_mission_done": som(c(PANELA, "cast iron clangs - Marker #27", tom=0.85, trecho=(0.0, 2.8), entrada=0.03, saida=2.2), c(PANELA, "cast iron clangs - Marker #31", -3, trecho=(0.0, 3.0), entrada=0.03, saida=2.4), sala=(2.5, 0.4), agudos=2600, grupo="interface", estereo=True, saida=1.0, alvo=-24),
    "ui_checkpoint": som(c(PANELA, "cast iron clangs - Marker #25", trecho=(0.0, 1.0), entrada=0.02, saida=0.9), sala=(1.5, 0.3), agudos=2400, grupo="interface", saida=0.4, alvo=-27),
    "ui_scan": som(c(SINTESE, "sonar"), sala=(2.2, 0.5), agudos=2500, grupo="interface", saida=0.8, alvo=-24),
    **sons("radio", som(c("oga_radio_noise_1", trecho=(3.0, 3.22), entrada=0.01, saida=0.08, graves=450, agudos=2800), c(SINTESE, "canal", -5, atraso=0.05), grupo="interface", saida=0.04),
                    som(c("oga_radio_noise_1", trecho=(11.0, 11.28), entrada=0.01, saida=0.12, graves=450, agudos=2800), c(TELA, "click_003", -4), grupo="interface", saida=0.04)),
}
