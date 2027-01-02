# TERRAFORMA: especificação da interface

A geometria (posições, raios, tamanhos) está no código, em `src/ui/`. Os nomes de função (`mostrador()`) e de tela (`titulo.html`) abaixo são os das maquetes originais, que saíram do repositório e continuam no histórico do git. História e nomes: `campanha.md`. Controle (Xbox, PlayStation) e dois jogadores: `controle-e-cooperativo.md`.

## 1. Ideia visual
1. A interface é o instrumento de pulso do traje: aros e réguas graduadas (`aro()`, `regua()`), sem janelas nem caixas retangulares.
2. Osso sobre tinta quente; verde-lume para foco, missão e jogador; âmbar e vermelho só para atenção e perigo.
3. A tela fica limpa: só o necessário agora; a tecla Q mostra o resto.

## 2. Fundamentos

### 2.1 Cores (RGBA 0-255; o alfa de cada uso está na função)
| Nome (`COR`) | RGBA | Uso |
|---|---|---|
| osso | 242,236,221,255 | texto e traço principal |
| osso2 | 206,197,180,255 | texto secundário |
| osso3 | 160,150,134,255 | item desabilitado |
| tinta | 18,12,9,255 | cápsulas (alfa .72), véus, contorno de texto |
| lume | 200,255,96,255 | foco, missão, jogador, LIA |
| ambar | 255,190,84,255 | atenção (<=25), falta de recurso, marcador do jogador |
| sinal | 255,104,84,255 | crítico (<=10), inimigo, dano, chefe |
| helena | 255,200,160,255 | voz da Dra. Prado |
| registro | 176,208,226,255 | Registros da Aurora |

Tintas dos elementos: tabela `ELEM` (ordem de `kElementSlots`). Atmosfera sem cor nunca: todo estado crítico tem também ícone (`alerta`/`critico`/triângulo) ou texto.

### 2.2 Texto
Bahnschrift (reserva: Segoe UI), peso regular. `TX`: marca 104, titulo 64, tela 44, item 30, corpo 24, apoio 20, rotulo 18. Rótulos curtos em caixa alta com espaçamento (`esp` 2 a 6). Piso: nunca menos de 13 px reais (`tam()`). Números que mudam usam célula fixa (`num()`). `₂` é desenhado como "2" menor (`pedacos()`). Contorno: `SOMBRA`. Carregar a fonte no raylib com os caracteres do português, `…`, `°`, `–`, `×`, `·` (`LoadFontEx` com lista de codepoints), em 2 tamanhos-base (64 e 128) com filtro bilinear.

### 2.3 Escala, margem e âncoras
- Unidade: px de referência com altura 1080. `S = altura / 1080 * escala`; `VW = largura / S`, `VH = altura / S` (`preparar()`).
- Margem de segurança `M` = 48 na HUD; 96 nos menus e no mapa.
- Escala da interface: 0,75 a 1,5. Vale inteira na HUD. Nos menus de tela cheia e no mapa use `min(escala, 1)`, senão as listas saem da tela.
- 1280x720 a 3840x2160: nada muda de layout, só `S`. Nunca use posição em px reais.
- Proporção: os fundos cobrem a tela (corta o excedente). Menus ficam presos à esquerda. Até 21:9 a HUD vai aos cantos reais; acima de 2,4:1 limite a HUD a uma área central de `VH * 2.4` de largura.

| Âncora | Elementos |
|---|---|
| baixo esquerda | `mostrador()`, `satelites()` |
| baixo direita | `emMaos()`, `barraElementos()`, `coleta()`, `painelRover()` |
| alto esquerda | `rastreador()` |
| alto direita | `base()` |
| alto centro | `planeta()`, `ondas()`, `chefe()`, `aviso()`, `anuncio()` |
| baixo centro | `radio()`, `escolha()` |
| no mundo | `marcadorMundo()`, `obra()`, `interacao()`, `vidaInimigo()`, números de dano |
| no cursor / em volta do centro | `mira()` / `dano()` |

- `VW < 1600` (escala alta): `planeta()` desce 76 px; `radio()` quebra em `min(800, VW - 900)`, mínimo 480.
- Elemento no mundo que sairia da tela: prenda dentro da margem 72 (`setaBorda()` para o objetivo; os demais somem).

### 2.4 Tempos e curvas
`sair = 1-(1-t)^3` (entrada), `entrar = t^3` (saída), `suave = t*t*(3-2t)`.
| Caso | Entra | Sai |
|---|---|---|
| Cápsula, satélite, placa | 140 ms, alfa + 12 px vindos da âncora, `sair` | 260 ms, alfa, `entrar` |
| Barra de elementos (cauda que estica) | 160 ms, `sair` | 220 ms |
| Valor de anel/régua | 250 ms, `suave` | |
| `anuncio()` | 420 ms (faixa, depois texto +80 ms) | 600 ms |
| `radio()` | 220 ms; texto a 40 letras/s | 300 ms |
| Menus | 120 ms (alfa); foco da lista desliza 90 ms | 90 ms |
| Troca de atenção/crítico | pisca 3x em 600 ms e fica fixo | |

Crítico fixo: pulso de alfa 0,75 a 1,0 a 1 Hz só no ícone. Nada de tela vermelha e nenhum clarão de tela inteira (saem `g_screen_flash_red/green`).

## 3. Visibilidade, pulso e prioridades

**Sempre visível jogando:** mostrador (mapa local + aro de O₂), botão da ferramenta, marcador do objetivo (no mundo ou `setaBorda()`), objetivo atual (`rastreador()`). Exceções: cena (`cinema()`), morte, menus, mapa, construção.

**Pulso (Q):** um toque mostra tudo por 4 s; segurando, fica enquanto segurar e mais 2 s. Novo toque reinicia os 4 s. Revela: planeta, satélites com números (`n:1`), nome e quantidade em mãos, rastreador, base, `o2n`. Não revela por cima de chefe/ondas (eles ocupam o lugar de planeta e rastreador). "Interface na tela = Sempre visível" equivale a Q permanente.
Hoje `q` já é lida só no menu (`q_pressed`); no jogo passa a ser o pulso, e nos menus troca de aba.

**Disputa de lugar (o maior vence; o outro espera na fila ou some):**
| Lugar | Ordem |
|---|---|
| alto centro | chefe > ondas > anúncio > aviso > planeta. Com chefe/ondas o aviso desce 76 px (`aviso(..., y=76)`) |
| baixo centro | escolha > rádio > legenda de som. Rádio nunca cobre escolha: pausa e retoma |
| alto esquerda | rastreador; com chefe, compacto em tela larga e escondido em tela estreita |
| alto direita | base só fora de combate (nenhum inimigo agressivo há 4 s) |
| baixo direita | painel do rover > barra de elementos > em mãos. No rover não há ferramenta |
| junto à interação | veículo/porta > escanear/pegar > obra > módulo (aprimorar) |

## 4. Elementos

Limiares: normal > 25, atenção <= 25 (âmbar), crítico <= 10 (vermelho) em `nivel()`. Para reservas, usa percentual do máximo.

| Elemento | Dado | Aparece / some | Estados e observações | Evento de som |
|---|---|---|---|---|
| `mostrador()` | posição, yaw da câmera, mapa local, inimigos, módulos, base, marcadores; `g_player_oxygen` | sempre | norte fixo para cima; lado 128 blocos (+/- trocam 64/128/256). Aro: 60 marcas = O₂. `o2n` (número) com O₂ <= 25 ou pulso. Inimigo ponto vermelho, elite maior; objetivo fora vira seta na borda; inimigo fora do raio não aparece | `o2_low`, `o2_critical` |
| `satelites()` vida, traje, água, comida, jato | `g_player.hp`, `g_suit_integrity`, `g_player_water`, `g_player_food`, `g_player.jetpack_fuel` | ao mudar 5 pontos ou mais (fica 3 s), enquanto <= 25, ou no pulso. Vida e traje: 6 s após dano. Jato: enquanto usa e até encher | posição fixa (`SAT`); número só com `n` ou <= 25 | `vital_low` (1x por travessia) |
| `marcadorMundo()` | alvo da etapa da missão; marcador do mapa (âmbar, `sec`) | com alvo; some a menos de 4 blocos | secundário sem miolo. Alfa .4 quando a mira está a menos de 60 px | `waypoint_reached` |
| `setaBorda()` | mesmo alvo | alvo fora da tela ou atrás | um só: missão; senão o último marcador | |
| `rastreador()` | missão, etapa, contador ou tempo | sempre que há objetivo. Inteiro por 9 s ao mudar (6 s secundário), no pulso e com contagem de tempo; depois compacto (ícone menor, só objetivo e contador, alfa .85). Com chefe, só compacto e só se sobrarem 360 px até a barra | anel: passos divididos, tempo restante ou vazio. `sec` troca o ícone. Largura 30% de `VW`, até duas linhas, sem reticências. A pausa repete o objetivo por extenso | `objective_step` |
| `planeta()` | sol, hora, `g_temperature`, `g_phase`, `g_terraform` | pulso; 5 s ao mudar de fase | fases: Congelado, Aquecendo, Degelo, Habitável, Terraformado. Em tempestade: texto "Tempestade de poeira" no lugar da fase, ícone `tempestade` | `phase_change` |
| `base()` | `g_base_*` e saldo por minuto medido | pulso; dentro do complexo/interior; 6 s quando uma reserva cruza 25 ou 10 | saldo negativo âmbar com seta para baixo; integridade é o instrumento grande | `base_alert` |
| `obra()` | `g_construction_queue` (`time_remaining/total_time`), posição do espaço | até a entrega; fora da tela some (continua no mapa) | uma placa por obra; com 3+ na tela, só a mais próxima com texto, as outras só o anel | `build_start`, `build_done` |
| `emMaos()` | item selecionado e quantidade; pistola e `weapon_level()` | sempre | pontos = Mk I/II/III; nome do item no pulso e 2 s ao trocar. Quantidade 0 com alfa .45 | `tool_switch` |
| `barraElementos()` | 13 elementos, `hud_elements_scroll()` | ao rolar a roda sobre ela, tecla 1-6 ou passar o mouse no botão; fica 2,5 s após o último uso | 6 de 13; roda rola de 1 em 1; clique escolhe; sobre a barra a roda não dá zoom nem o clique minera | `tool_switch` |
| `coleta()` | popups de coleta | 2,0 s por linha; repetido soma e reinicia | máximo 4 linhas, a mais nova embaixo | `item_pickup` |
| `interacao()` | alvo sob a mira/proximidade: porta (`interior_prompt()`), veículo, objeto de missão, módulo, rocha | enquanto possível | anel = tempo segurando; soltar zera em 200 ms. Sem recurso: texto âmbar "Faltam 4 Metal". Módulo: "R  Aprimorar (custo)" ou "Aprimorado" | `interact_start`, `interact_done`, `interact_denied` |
| `aviso()` | ver 6.1 | 3 s; críticos 5 s | um por vez; fila de 3; mesmo texto não repete em 20 s. Crítico fura a fila | `warn`, `warn_critical` |
| `radio()` | tabela de falas da campanha | duração: 1,5 s + 60 ms por letra | nunca trava o controle; fila sem cortar; cor = quem fala; legenda Grande = `TX.corpo+8`; Desligadas só mostra o nome | `radio_open`, `radio_close` |
| `anuncio()` | missão/ato, prêmio | início 4 s; conclusão 5 s | espera o combate acabar | `mission_start`, `mission_done` |
| `escolha()` | pergunta e 2 opções | até escolher | tecla 1 ou 2 **segurada** 0,8 s (anel), com "Segure para escolher" embaixo. O jogo não pausa | `choice_confirm` |
| `cinema()` | cena | abertura e fim | barras 2,39:1; Espaço segurado 1,2 s pula | |
| `mira()` | cursor, calor do laser (`laser_cooldown_fraction()`) | pistola na mão | abre 3 px ao atirar; X por 120 ms no acerto; calor âmbar >= 75, vermelho em 100 | `laser_fire`, `laser_hit`, `laser_overheat` |
| `vidaInimigo()` | hp, tipo | só em combate: some 4 s após o último dano; alfa 0 além de 40 blocos | 1 comum, 2 pesado, 3 elite; nome (e ícone de blindado) só 2 e 3; trecho branco = perda recente (300 ms) | `creature_death` |
| número de dano | dano aplicado | 700 ms, sobe 30 px, `sair` | `TX.corpo`, osso (crítico lume); máximo 8 vivos | |
| `dano()` | `g_player_hit_dir_x/z` | 900 ms a partir do golpe | até 3 cunhas; golpe novo na mesma direção (±20°) reinicia. O valor do dano não aparece: o satélite de vida mostra | `player_hit` |
| `ondas()` | onda atual, total, restantes | durante defesa | anel = restantes | `wave_start`, `wave_done` |
| `chefe()` | nome, vida, fase 1-3 | do início ao fim da luta | 90 marcas, longa a cada fase | `boss_phase` |
| `painelRover()` | km/h, bateria, casco, autonomia, farol | dentro do rover | escala 0-60; casco por extenso só <= 50 | `rover_low_battery` |

Sons de meteoro, vapor e criaturas seguem como hoje (`audio.h`).

## 5. Menus

### 5.1 Regras comuns
- Teclado: W/S ou setas escolhem (dão a volta), A/D ou setas ajustam, Enter confirma, Esc volta um nível. Segurar repete após 350 ms, a cada 80 ms (30 ms após 1,5 s).
- Mouse: passar por cima move o foco; clique confirma; clique ou arraste na régua ajusta no passo dela; roda rola a lista. Área clicável: a linha inteira, altura mínima 48 px de referência.
- Sempre há um foco (nunca "nada selecionado"). Ao voltar, o foco retorna ao item de onde se saiu. Entrada: Continuar.
- Som: `ui_move`, `ui_confirm`, `ui_back`, `ui_denied`.
- Destrutivo: nunca no primeiro toque. Menu principal e Sair do jogo com progresso não salvo: a descrição sob o item diz "O que não foi salvo se perde. Confirme de novo para sair." (`pausa_confirmar.jpg`); mover o foco cancela. Carregar por cima de jogo não salvo: idem, "Confirme de novo para carregar." Apagar mundo: segurar Del 1,5 s. Novo mundo só ocupa espaço vazio.
- Jogo pausado em: pausa, configurações, mapa, construção (como hoje; confirmar no código antes de mudar).

### 5.2 Telas
- **Título** (`titulo.html`): Continuar (só se houver save; descrição: mundo, missão, sol), Novo mundo, Carregar mundo, Configurações, Sair do jogo. `marca()`: o O acende com a terraformação do mundo mais recente.
- **Mundos** (`mundos.html`): `kMaxWorldSlots` = 5. Novo mundo abre a mesma lista com dificuldade no espaço vazio. Sem espaço vazio: aviso "Os 5 espaços estão cheios. Apague um mundo."
- **Carregamento**: régua de 0 a 100 com o nome da etapa; uma dica (6.2), troca a cada 6 s. Etapas: "Preparando o mundo", "Esculpindo o relevo", "Abrindo crateras", "Espalhando minérios", "Montando a base", "Quase lá".
- **Pausa**: Continuar, Salvar jogo, Carregar jogo, Configurações, Menu principal; à direita planeta (temperatura, atmosfera, CO₂). A lista de controles que hoje aparece na pausa vai para Configurações > Teclado.
- **Construção** (B ou Tab): categorias (A/D), módulos (W/S), detalhe, custo com "você tem/faltam", reservas com saldo. Sem recurso: Enter toca `ui_denied` e pisca a linha que falta. Ao construir, fecha e nasce `obra()`.
- **Mapa** (M): ver 7. Zoom 1x a 16x pela roda, centrado no cursor; W A S D movem. Ponto a menos de 110 px da borda de baixo mostra só o ícone, sem nome (ali ficam o rodapé e a régua do zoom).
- **Morte**: causa em uma frase (6.1), "Voltar ao último ponto", Carregar jogo, Menu principal. Entrada de 800 ms; teclas ignoradas por 1 s.
- **Fim**: números da campanha e créditos; Enter continua em jogo livre.

### 5.3 Configurações (abas Q/E ou clique; "Tudo é salvo na hora")
"Padrão" = valor de fábrica. Além destas, as abas **Controle** e **Botões** estão em `controle-e-cooperativo.md` 1.9; a antiga "Controles" passa a se chamar **Teclado**.

| Aba | Item | Faixa e passo | Padrão | Campo atual |
|---|---|---|---|---|
| Jogo | Dificuldade | Fácil, Normal, Difícil | Normal | novo |
| Jogo | Sensibilidade da câmera | 0,06 a 0,50, passo 0,02 (22 marcas) | 0,30 | `camera_sensitivity` (hoje limita em 0,05: passar a 0,06) |
| Jogo | Inverter eixo vertical | Não, Sim | Não | `invert_y` |
| Jogo | Girar câmera sempre com o mouse | Desligado, Ligado | **Desligado** | novo |
| Jogo | Foco no alvo | Desligado, Leve, Forte | Forte | `target_focus` (o `pad_aim_assist` antigo só vale se estiver em 0, desligado) |
| Jogo | Tremor de câmera | Desligado, Ligado | Ligado | novo |
| Jogo | Interface na tela | Automática, Sempre visível | Automática | novo |
| Jogo | Legendas | Desligadas, Normais, Grandes | Normais | novo |
| Vídeo | Qualidade gráfica | Baixa, Média, Alta | Média | novo (em `GameSettings`; `g_render_quality` é o raio de visão adaptativo, outra coisa) |
| Vídeo | Tela cheia | Não, Sim | Sim | novo |
| Vídeo | Sincronia vertical | Desligada, Ligada | Ligada | novo |
| Vídeo | Brilho | 50% a 150%, passo 10% | 100% | `brightness` |
| Vídeo | Escala da interface | 75% a 150%, passo 5% | 100% | `ui_scale` (hoje passo 10%) |
| Vídeo | Iluminação | Desligada, Ligada | Ligada | `lighting_enabled` |
| Vídeo | Sombras | Desligadas, Ligadas | Ligadas | `lighting_shadows_enabled` |
| Vídeo | Clarão das luzes | 0% a 100%, passo 5% | 55% | `lighting_bloom_intensity` (hoje passo 10%) |
| Vídeo | Vinheta | 0% a 60%, passo 5% | 30% | `lighting_vignette_intensity` (hoje passo 10%) |
| Áudio | Música | Desligada, Ligada | Ligada | `music_enabled` |
| Áudio | Volume da música | 0% a 100%, **passo 2%** (50 marcas) | 60% | `music_volume` |
| Áudio | Efeitos sonoros | Desligados, Ligados | Ligados | `sfx_enabled` |
| Áudio | Volume dos efeitos | 0% a 100%, **passo 2%** | 80% | `sfx_volume` |
| Áudio | Narração | Desligada, Ligada | Ligada | `narration_enabled` |
| Áudio | Volume da narração | 0% a 100%, **passo 2%** | 80% | `narration_volume` |

Qualidade gráfica muda distância de visão e detalhe; não apaga as escolhas de Iluminação/Sombras. O texto de ajuda embaixo muda conforme o item focado (uma frase). Vinheta e clarão: o número mostrado é o valor real (30% = 0,30).
Câmera: gira só com o botão do meio pressionado; exceção enquanto se segura a mira. A opção "Girar sempre" é a única outra forma.

Teclado (somente leitura): a lista `TECLAS` de `configuracoes.html` (3 colunas de 8). P fabrica a pistola quando não existe e, depois, alterna com a ferramenta (hoje só fabrica; equipar é clicando no ícone, que continua valendo). F3, F4, F6, F7 são de desenvolvimento e não aparecem; no build final não disparam avisos.

## 6. Textos

### 6.1 Avisos (substituem `set_toast`, `add_alert`, popups)
| Situação | Texto | Tipo |
|---|---|---|
| módulo bloqueado | Módulo bloqueado. Colete mais recursos. | aviso |
| sem recursos (geral) | Faltam recursos. | aviso |
| sem recursos com custo | Faltam: {custo} | aviso |
| fábrica de CO₂ colocada | Fábrica de CO₂ ligada. Marte vai esquentar. | info |
| empilhar alto demais | Não dá para empilhar mais. | aviso |
| sem espaço | Sem espaço na base para construir. | aviso |
| já em obra | Esse módulo já está em obra. | aviso |
| obra iniciada | Obra iniciada: {módulo}, {s} s, {d} m a {direção}. | info |
| módulo pronto | {módulo} funcionando. {ganho} | info |
| módulo aprimorado | {módulo} aprimorado. | info |
| sem energia | {módulo} parado: falta energia. | aviso |
| estufa sem água | Estufa parada: falta água. | aviso |
| terraformador parado | Terraformador parado: faltam recursos. | aviso |
| O₂ da base < 20 | Pouco oxigênio na base. | aviso |
| O₂ da base zerado | A base ficou sem oxigênio. | crítico |
| energia < 20 | Pouca energia na base. | aviso |
| energia zerada | Sem energia. Módulos desligados. | crítico |
| módulos danificados | {n} módulos danificados. Construa uma Oficina. (singular: 1 módulo danificado.) | aviso |
| integridade < 30 | Base avariada. Construa uma Oficina. | aviso |
| integridade 0 | A base está caindo. | crítico |
| O₂ do jogador < 15 | Oxigênio acabando. A base está a {d} m. | crítico |
| O₂ zerado | Sem oxigênio! Dano em {s} s. | crítico |
| água < 15 | Pouca água. Construa um Extrator de água. | aviso |
| água zerada | Sem água! Dano em {s} s. | crítico |
| traje <= 30 | Traje danificado. Aperte F para reparar. | aviso |
| traje intacto | O traje já está inteiro. | info |
| traje reparado | Traje reparado: +25%. | info |
| lava | Lava! Saia daí. | crítico |
| meteoro | Meteoro por perto. Há ferro na cratera. | info |
| voltou à base (H) | Você voltou à base. | info |
| mundo antigo | Mundo antigo: esta base não tem salas internas. | info |
| saiu para o exterior | Fora da base | info |
| refinar sem Oficina | Mire numa Oficina para refinar. | aviso |
| fabricar sem Oficina | Mire numa Oficina para fabricar. | aviso |
| oficina recarregando | Oficina ocupada. | aviso |
| oficina danificada | Oficina danificada. Repare antes. | aviso |
| liga produzida | +{n} Liga refinada | coleta |
| componentes | +{n} Componentes | coleta |
| sem pistola | Você não tem a pistola. | aviso |
| já tem pistola | Você já tem a pistola. | info |
| pistola fabricada | Pistola de laser pronta. | info |
| arma no máximo | A pistola já está no Mk III. | info |
| aprimorar sem Oficina | Chegue perto de uma Oficina. | aviso |
| arma aprimorada | Pistola aprimorada: {Mk}. | info |
| criatura abatida | {nome} abatido (só elite e chefe; comum não avisa) | info |
| desbloqueio | Novo projeto: {módulo}. Aperte B. | info |
| objetivo / fase | (vira `anuncio()`) | |
| destroço | Destroço encontrado. Registro anotado. | info |
| scanner recarregando | Scanner recarregando. | aviso |
| scanner vazio | Nada por perto. | info |
| scanner achou | Scanner: vulcão ativo / estrutura / metal / cobre por perto. | info |
| marcador criado | Marcador colocado. | info |
| limite de marcadores | Limite de marcadores. Remova um. | aviso |
| já há marcador ali | Já há um marcador aí. | aviso |
| marcador removido | Marcador removido. | info |
| nenhum marcador | Não há marcadores. | info |
| longe do marcador | Aponte mais perto do marcador. | aviso |
| limpar todos | Marcadores apagados. | info |
| chegou no marcador | Você chegou: {nome}. | info |
| salvar / falha | Jogo salvo. / Não deu para salvar. Tente de novo. | info / crítico |
| carregar / falha | Jogo carregado. / Não deu para carregar este mundo. | info / crítico |
| sem save | Nenhum mundo salvo ainda. | info |
| novo jogo | (sem aviso) | |
| recarregar configs (F7) | (sem aviso no build final) | |

Ícone/cor: info `info`/lume, aviso `alerta`/âmbar, crítico `critico`/sinal. Morte: "O oxigênio acabou a {d} m da base." / "A sede venceu a {d} m da base." / "Um {criatura} te derrubou." / "A lava te alcançou." / "A queda foi grande demais." / "A base desabou."
Nomes: Rastejador, Espreitador, Bruto, Alfa (hoje CRAWLER, STALKER, BRUTE, ALPHA). Nomes de salas e módulos com acento (Saguão Central, Laboratório, Dormitório, Gerador de oxigênio, Fábrica de CO₂).

### 6.2 Dicas de carregamento
1. O aro do seu pulso é o seu ar. Quando as marcas ficam âmbar, comece a voltar.
2. Segure Q para ver o pulso: corpo, base e planeta.
3. Aperte H para voltar à base.
4. Gelo vira água, e água vira oxigênio.
5. O scanner (T) aponta a jazida mais próxima.
6. Segure o botão do meio para girar a câmera.
7. No mapa, clique para marcar um lugar.
8. Uma Oficina conserta os módulos avariados.
9. Meteoro que cai deixa ferro na cratera.
10. O frio não mata. A falta de ar, sim.
11. Aperte F para remendar o traje em qualquer lugar.
12. O jato gasta combustível. Guarde um pouco para descer.
13. Bruto é lento. Ande em círculo e atire.
14. Os registros da Aurora contam o que aconteceu.

### 6.3 Dicas de primeiro contato (`g_onboarding`)
Aparecem como `interacao()` sem posição (centro baixo, `VH - 180`), uma vez por mundo, 5 s ou até a ação ser feita.
| Flag | Tecla | Texto |
|---|---|---|
| início | W A S D | Andar. Espaço pula. |
| `shown_first_mine` | botão esquerdo | Segure para minerar |
| `shown_first_collect` | B | Abrir construção |
| `shown_first_build_menu` | Enter | Construir (W/S escolhem) |
| `shown_return_to_base` | H | Voltar à base para respirar |
| `shown_low_oxygen` | B | Um Gerador de oxigênio te deixa ir longe |
| `shown_low_water` | botão esquerdo | Quebre gelo para ter água |
| novo | Q | Olhar o pulso |

## 7. Tela de hoje -> substituída por
| Hoje | Passa a ser |
|---|---|
| Título "Centro de operações" (Novo, Carregar, Sair) | `titulo.html`, com Continuar e Configurações |
| Painel TRAJE (O2, H2O, comida, jetpack, traje) e vida | aro do `mostrador()` + `satelites()` |
| Armazenamento da base e "Na base, recarregando" | `base()` (recarga: anéis sobem) |
| Painel de clima (fase, temp, CO2, atmosfera, terraformação) | `planeta()`; detalhe na pausa |
| Barra de terraformação no topo | anel de `planeta()`; medidor na pausa |
| Caixa "Objetivo N/13 / Legado" | `rastreador()`; objetivos antigos viram secundários até a campanha existir; legado vira jogo livre |
| Caixas de direção [H] base e marcador | setas na borda do mostrador, `setaBorda()`, `marcadorMundo()` |
| Ameaças próximas | pontos vermelhos no mostrador + `dano()` |
| Minimapa "MAPA [M]", zoom | `mostrador()` |
| Mapa: clique esquerdo marca, direito remove, C limpa, WASD, roda, M/Esc | `mapa.html`, mesmos comandos; R sobre o marcador continua removendo |
| Legenda do mapa (base, módulos, jogador, água, gelo, marcador, carvão) | legenda nova; água, gelo e fendas de carvão continuam desenhados no terreno: acrescente as 3 entradas à legenda |
| Posição e contagem "Waypoints n/max" | coordenadas na moldura; contagem no rodapé só ao chegar no limite (aviso) |
| Barra de elementos, 13 com rolagem e 1-6 | `barraElementos()` |
| Fileira de módulos na barra (colocar/remover módulo) | tecla B: construção. Nenhum módulo se coloca pela barra |
| Botão da arma e nível | `emMaos()` com pontos de Mk |
| "Alvo: {bloco}" e "[R] Aprimorar" | `interacao()` no objeto |
| Aviso de porta [V] | `interacao()` |
| Fila de obra | `obra()` no mundo; na construção, "Em obra, n s"; no mapa |
| Popups de coleta | `coleta()` |
| Alertas e toasts | `aviso()` |
| Popup "Desbloqueado / Objetivo concluído" | `aviso()` / `anuncio()` |
| Cunha, borda colorida e "-N" de dano | `dano()` + satélite de vida |
| Flash de tela verde/vermelho | removido |
| Nome e vida de criatura, números de dano | `vidaInimigo()` + número de dano |
| Refino (G), componentes (N), arma (U, P), reparo (F) | mesmas teclas; `interacao()` na Oficina mostra "G Refinar · N Componentes · U Aprimorar arma"; resultado em `coleta()` |
| Ganhos e perdas da base por minuto | saldo em `base()` e nas reservas da construção |
| Overlays "Marte Terraformado!" e "Legado Completo!" | `anuncio()`; fim da campanha `fim.html` |
| Dicas de primeiro contato | 6.3 |
| Pausa com lista de controles | `pausa.html` + aba Teclado |
| Atalhos da pausa: Q menu principal, L carregar | saem (Q é pulso/abas); F5 e F9 continuam |
| Botão "Sair" do título | "Sair do jogo" |
| Menu de configurações de 13 linhas | 6 abas (5.3 e `controle-e-cooperativo.md` 1.9) |
| Morte "Enter novo jogo" | `morte.html`: voltar ao último ponto. Novo jogo só pelo título |
| Debug (F3, F4, F6, F7, texto XZ) | igual, só em build de desenvolvimento |

## 8. Ícones
`assets/ui/icons.png` + `icons.json` (células de 64 px, brancas, tingidas no desenho). Um único atlas, filtro bilinear com mipmap.
