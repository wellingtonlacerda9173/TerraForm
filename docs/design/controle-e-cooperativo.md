# TERRAFORMA: controle e cooperativo local

Complementa `interface.md` (cores, unidades, lugares e tempos continuam valendo). As peças foram desenhadas em maquetes que não fazem parte do repositório: os nomes `controle.js`, `coop.js`, `controle_*` e `coop_*` citados adiante são delas. As imagens do jogo saem das cenas `ctl_*` de `--verify`.

| Parte | Situação |
|---|---|
| 1. Controle | fechada: pode implementar |
| 2. Cooperativo local | em desenho |

# Parte 1. Controle

## 1.1 As regras que organizam os botões
1. **O gatilho esquerdo prepara, o direito faz.** Com a pistola: LT mira, RT atira. Com a ferramenta: RT minera; segurando LT aparece onde o bloco vai ficar e RT coloca. Ninguém gasta material por apertar LT achando que vai mirar.
2. **Cada botão tem um só sentido por vez.** Interagir (X) e entrar/sair (Y) ficam separados porque os dois podem estar disponíveis no mesmo lugar: junto do rover, com um parceiro caído ou um objeto da missão ao lado, um botão só faria a coisa errada.
3. **O que se usa o tempo todo não tira o polegar do analógico**: gatilhos, ombros e cliques. O que pede um instante de calma fica no direcional e nos botões da direita.
4. **O que é raro mora na roda (LB)**, sempre no mesmo setor, com nome, custo e o motivo quando não dá.
5. **Botão que abriu ou fechou uma tela só volta a valer depois de solto.** O B que fecha a construção não a abre de novo; o A de "Continuar" não vira pulo.

## 1.2 Tabela de botões
Nome interno por posição, para um só mapa servir aos dois tipos: sul, leste, oeste, norte. Entre parênteses, o arquivo do glifo em `icones/`.

### A pé
| Ação | Teclado e mouse | Xbox | PlayStation | Como funciona |
|---|---|---|---|---|
| Andar | W A S D | analógico esquerdo (`pad_ls`) | analógico esquerdo | a inclinação dá a velocidade: 25% a 100% |
| Correr | Shift | clique do esquerdo (`pad_l3`) | L3 | um clique liga. Desliga com outro clique, ao mirar ou ao aliviar o analógico abaixo de 50% |
| Olhar em volta | botão do meio | analógico direito (`pad_rs`) | analógico direito | gira direto, sem segurar nada (1.3) |
| Distância da câmera | roda do mouse | clique do direito (`pad_r3`) | R3 | perto 3,2 m, normal 4,8 m, longe 8 m; volta ao começo |
| Pular | Espaço | A (`pad_a`) | ✕ (`pad_xis`) | toque |
| Jato | Espaço segurado | A segurado | ✕ segurado | no ar, enquanto houver combustível |
| Subir na água | Espaço | A segurado | ✕ segurado | |
| Mergulhar | Ctrl | B segurado (`pad_b`) | ○ segurado (`pad_bola`) | só dentro da água |
| Interagir | E segurado | X segurado (`pad_x`) | □ segurado (`pad_quadrado`) | o anel enche: 0,9 a 4 s |
| Minerar | botão esquerdo ou E | RT segurado (`pad_rt`) | R2 segurado (`pad_r2`) | com a ferramenta |
| Atirar | botão esquerdo ou E | RT | R2 | com a pistola; o tiro sai ao apertar. Segurar carrega (de 0,25 s a 1,1 s) e soltar com 35% ou mais dispara o tiro carregado |
| Mirar | botão direito | LT segurado (`pad_lt`) | L2 segurado (`pad_l2`) | com a pistola |
| Colocar elemento | botão direito | LT segurado mostra, RT coloca | L2 mostra, R2 coloca | segurar RT repete a cada 0,25 s |
| Ferramenta ou pistola | P | RB (`pad_rb`) | R1 (`pad_r1`) | sem pistola, faz o mesmo que P: fabrica se houver material |
| Trocar de elemento | 1 a 6, roda sobre a barra | direcional ← → (`pad_cruz_h`) | direcional ← → | o primeiro toque já troca e abre a barra; segurar repete; dá a volta nos 13 |
| Entrar e sair (porta, rover) e chamar o rover | V | Y (`pad_y`) | △ (`pad_triangulo`) | |
| Olhar o pulso | Q | direcional ↑ (`pad_cima`) | direcional ↑ | toque: 4 s. Segurar: enquanto segurar e mais 2 s |
| Scanner | T | direcional ↓ (`pad_baixo`) | direcional ↓ | |
| Construção | B ou Tab | B | ○ | em terra firme; na água o mesmo botão mergulha |
| Mapa | M | View (`pad_view`) | Create (`pad_create`) | |
| Pausa | Esc | Menu (`pad_menu`) | Options (`pad_options`) | |
| Roda de ações | (cada uma tem sua tecla) | LB segurado (`pad_lb`) | L1 segurado (`pad_l1`) | 1.6 |

### Na roda de ações
| Setor (sentido horário, do alto) | Teclado | A pé | No rover |
|---|---|---|---|
| 1 | F | Reparar o traje | Reparar o casco |
| 2 | G | Refinar liga | apagado: "Saia do rover primeiro." |
| 3 | N | Fabricar componentes | apagado |
| 4 | R | Aprimorar módulo | apagado |
| 5 | U | Aprimorar a pistola (sem pistola: Fabricar a pistola) | apagado |
| 6 | + − | Alcance do mapa local: 64, 128, 256 m | igual |
| 7 | H | Voltar à base | Voltar à base, com o rover |
| 8 | V / R | Chamar o rover | Desvirar o rover (preso: Soltar o rover) |

### No rover
| Ação | Teclado | Xbox | PlayStation | Como funciona |
|---|---|---|---|---|
| Acelerar | W | RT | R2 | pela força do gatilho |
| Frear, dar ré | S | LT | L2 | freia; parado há 0,25 s, dá ré |
| Virar | A D | analógico esquerdo ← → (`pad_ls_h`) | igual | pela inclinação |
| Olhar em volta | botão do meio | analógico direito | igual | R3 muda a distância |
| Freio de mão | Espaço | A | ✕ | |
| Farol | L | RB | R1 | |
| Sair | V | Y | △ | abaixo de 3 m/s |
| Pulso, scanner, construção, mapa, pausa, roda | Q T B M Esc | iguais a pé | iguais a pé | |

### Menus, mapa, construção e campanha
| Ação | Teclado e mouse | Xbox | PlayStation |
|---|---|---|---|
| Escolher | W S, setas | direcional ou analógico esquerdo (`pad_cruz_v`) | igual |
| Ajustar | A D, setas | direcional ← → (`pad_cruz_h`) | igual |
| Confirmar | Enter, clique | A | ✕ |
| Voltar | Esc | B | ○ |
| Trocar de aba ou categoria | Q E | LB RB | L1 R1 |
| Apagar mundo | Del segurado 1,5 s | Y segurado 1,5 s | △ segurado 1,5 s |
| Fechar a pausa | Esc | B ou Menu | ○ ou Options |
| Mapa: mover, aproximar | W A S D, roda | analógico esquerdo, RT e LT | igual, R2 e L2 |
| Mapa: marcar, remover | botão esquerdo, direito | A, X | ✕, □ |
| Mapa: limpar marcadores | C | Y segurado 1,5 s | △ segurado 1,5 s |
| Mapa: ponto anterior, próximo | | LB RB | L1 R1 |
| Fechar o mapa | M, Esc | B ou View | ○ ou Create |
| Escolha da campanha | 1 ou 2 segurado 0,8 s | direcional ← ou → segurado 0,8 s | igual |
| Pular a cena | Espaço segurado 1,2 s | A segurado 1,2 s | ✕ segurado 1,2 s |

Sem botão de propósito: F5 e F9 (Salvar e Carregar estão na pausa), F3, F4, F6 e F7 (desenvolvimento). O painel de toque do controle PlayStation não faz nada.

**Por que assim, onde havia outra saída**
- Y para entrar e sair é o costume de quem joga com veículo, e deixa X livre para levantar o parceiro ao lado do rover (Parte 2).
- RB troca a arma ao lado do gatilho: em combate o polegar não sai da câmera.
- B abre a construção porque em terra ele não tinha função e porque a tecla já é B. O direcional ficou só com "olhar e escolher": pulso, scanner e elementos.
- Direcional na escolha da campanha: a seta aponta para a opção na tela. X e B são usados logo antes (interagir) e confirmariam sem querer.

## 1.3 Andar e olhar
- **Zona morta** radial (padrão 16%, ajustável), borda externa em 95%; entre as duas a inclinação é reescalada de 0 a 1.
- **Andar**: velocidade = 25% + 75% da inclinação; a passada da animação acompanha. Direção sempre em relação à câmera.
- **Câmera**: curva de expoente 1,8. A 100% de sensibilidade: 150°/s na horizontal e 100°/s na vertical; com o analógico no fim do curso por 0,25 s, sobe até 220°/s. Mirando, vale o fator 0,55 que já existe, vezes "Sensibilidade ao mirar".
- **A regra do mouse não muda**: com mouse a câmera só gira com o botão do meio (ou mirando). O analógico direito é, ele mesmo, o "botão do meio": solto, volta ao centro e a câmera para. Não há giro sozinho.

## 1.4 Mirar sem cursor
Com o controle em uso, o ponto de mira é o centro da tela.

1. **O corpo sai da frente.** A câmera desloca 0,65 m para a direita (posição e alvo juntos), em 250 ms, e volta ao centro com teclado e mouse. O astronauta fica cerca de 100 px à esquerda do centro. Em vista de cima (inclinação de 35° a 75°) o ponto de mira avança até 1,2 m à frente, para não cair no próprio pé.
2. **Sempre há um alvo.** Se o centro da tela aponta para longe demais (mais de 4,2 m), o alvo é a coluna a 3 m do jogador, na direção da câmera. Minerar nunca falha por olhar para o horizonte.
3. **O alvo é visível.** `anelAlvo()`: anel de 24 marcas e 66 cm de raio, deitado na coluna alvo, 2 cm acima do solo, em osso; na tinta do elemento quando há minério (`controle_alvo`, `controle_minerando`). Só com a ferramenta na mão; some ao correr e no rover.
4. **Atração leve.** Dentro de 0,35 m do ponto de mira, o que tem valor ganha do chão comum, nesta ordem: item no chão, minério e cristal, gelo, módulo, solo. O anel desliza para lá em 90 ms; a câmera não se mexe.
5. **Nome só do que interessa.** `nomeAlvo()` mostra ícone e nome de minério, gelo, cristal, item e módulo. Terra e pedra comuns não têm nome.
6. **Progresso no ponto.** `pontoFerramenta()`: ponto pequeno no centro; ao minerar, um anel de 24 marcas enche em lume. Substitui a barra amarela quando se joga com controle.
7. **Colocar** (`blocoFantasma()`, telas `controle_colocar` e `controle_naocabe`). Segurando LT, o bloco aparece em linhas sobre a coluna, em lume. Se não couber, em âmbar com o motivo: "Não dá para empilhar mais.", "Você está em cima.", "Acabou: Pedra.". RT coloca. A barra de elementos fica aberta enquanto LT estiver segurado.
8. **Pistola** (`controle_mira`). Mira no centro, sem anel no chão. LT aproxima como hoje. Sem LT, o tiro também sai para o centro.

## 1.5 Foco no alvo
Com controle ou mouse, só com a pistola na mão. Substitui a "Ajuda de mira". O tiro continua sendo do jogador: a bala nunca curva.

| Opção (aba Jogo) | Ao mirar | Enquanto mira | Sem mirar, no controle |
|---|---|---|---|
| Desligado | só aproxima | nada | nada |
| Leve | vira para a criatura a até 20° da mira, uma vez, em 0,2 s | nada | câmera 40% mais lenta a menos de 3° da criatura |
| **Forte** (padrão) | o mesmo | acompanha a criatura | 60% mais lenta a menos de 5° |

- Mirar fecha o campo de visão em 25%. Vale para criaturas à vista até 40 m do jogador; paredes e morros escondem. No chefe, com o núcleo aberto, o ponto é ele.
- **Movimento pequeno** do mouse ou do analógico anda com a mira dentro do corpo. **Movimento forte** (22° pedidos num instante pelo mouse; 90% do curso do analógico, vindo do meio) passa à criatura mais perto naquela direção.
- **Solta** ao soltar a mira, com 0,6 s atrás de um obstáculo ou além de 45 m. Morto o alvo, 0,25 s depois passa à criatura a até 12° do centro; sem nenhuma, a vista fica livre até mirar de novo.
- Na tela, quatro arcos em volta do alvo; no ponto fraco eles fecham e ficam em lume.

## 1.6 Roda de ações
`roda()` em `controle.js`; telas `controle_roda*.jpg`.

- **Segurar LB** por 150 ms abre. O jogo não para e não fica mais lento; o analógico esquerdo continua andando e o direito passa a escolher (a câmera espera).
- Abre sem nada escolhido. Inclinar além de 50% escolhe o setor; ao soltar o analógico a escolha fica.
- **Soltar LB faz.** B cancela. Soltar sem escolher só fecha.
- **Toque rápido em LB** (menos de 150 ms) faz o que a cápsula na tela oferece, quando ela mostra LB: junto de um módulo, "LB  Aprimorar (custo)". Sem cápsula, o toque não faz nada.
- **Na Oficina** há várias ações: a cápsula diz "Segure: ações da Oficina", e os setores 2, 3 e 5 acendem.
- Setor indisponível fica apagado, mas pode ser apontado: fica âmbar e diz o motivo no centro. Soltar ali só fecha, com `ui_denied`.
- Repetir: reparar o traje de 40% a 100% são três voltas; depois de cada uma a roda reabre com o mesmo setor marcado se LB for apertado em até 2 s.
- Fecha sozinha se o jogador for atingido, entrar em cena ou abrir uma tela.

| Ação | Centro da roda quando dá | Motivo quando não dá |
|---|---|---|
| Reparar o traje | De 78% para 100% + custo | O traje já está inteiro. / Faltam: … |
| Refinar liga | 5 Liga refinada + custo | Mire numa Oficina. / Oficina ocupada. / Oficina danificada. / Faltam: … |
| Fabricar componentes | 8 Componentes + custo | os mesmos |
| Aprimorar módulo | nome do módulo + custo | Mire num módulo da base. / Já aprimorado. / Faltam: … |
| Aprimorar a pistola | Mk I para Mk II + custo | Chegue perto de uma Oficina. / A pistola já está no Mk III. / Faltam: … |
| Alcance do mapa local | Agora 128 m. Troca para 256 m | sempre dá |
| Voltar à base | A base está a 640 m | A base está sem energia. / Não responde durante um ataque. / Uma criatura está caçando você. |
| Chamar o rover | Ele vem até a vaga | Vá até a vaga do rover, na base. / O rover já está aqui perto. |
| Reparar o casco | De 63% para 88% + custo | O casco já está inteiro. / Faltam: … |
| Desvirar o rover | Põe de pé no lugar firme mais perto | Pare o rover antes. |

## 1.7 Glifos e troca de dicas
- **Botão de controle é forma cheia com a letra vazada; tecla continua contornada.** Dá para saber de que aparelho é a dica sem ler. Sem cor de marca: verde, âmbar e vermelho já têm sentido neste jogo.
- 35 glifos em `icones/pad_*.svg` (grade 24, legíveis a 22 px), mais `botoes.svg` e `controle_fora.svg`. Já rasterizados em `atlas/novos.png` e `novos.json`; para pôr no jogo: `python docs/design/atlas/junta.py`. O script acrescenta os que faltam no fim de `assets/ui/icons.png` e `icons.json` e não mexe nos existentes. Pode rodar de novo.
- O desenho grande do controle é `icones/desenho_xbox.svg` e `desenho_play.svg` (640 x 420, linhas brancas); os botões por cima são os próprios glifos (`DESENHO` tem os pontos).
- Tamanhos de uso: 28 em rodapé e linha de dicas, 34 na cápsula do mundo, 38 na escolha. Atrás da letra vai um calço de tinta (`botao()`), que garante a leitura sobre qualquer fundo.
- **Troca**: vale o último aparelho usado, na hora, em toda a tela. Mouse só conta depois de 12 px em 200 ms; analógico, acima da zona morta mais 10%. No mínimo 0,5 s entre duas trocas. Com o controle em uso, o cursor some.
- **Xbox ou PlayStation**: pelo nome que o controle informa; na dúvida, Xbox. O ajuste "Desenho dos botões" corrige.
- Uma dica pode ter mais de um botão (`dicas()`), e o texto pode ter um botão no meio (`txtB()`).
- A dica do começo do jogo some quando a **ação** é feita, em qualquer aparelho. Hoje `ui/hud.cpp` compara a letra da tecla.

## 1.8 Navegação por controle
Regras comuns (além de `interface.md` 5.1): sempre há um foco, com a seta de lume; direcional ou analógico esquerdo movem (o analógico conta acima de 55% e solta abaixo de 35%, só no eixo maior); segurar repete após 350 ms, a cada 80 ms, e a cada 30 ms depois de 1,5 s; a lista dá a volta; o cursor do mouse some e volta quando o mouse se mexe.

| Tela | Com controle | Imagem |
|---|---|---|
| Título | A confirma; B não faz nada (não sai do jogo por engano) | `controle_titulo` |
| Mundos | A carrega; Y segurado 1,5 s apaga, com o anel vermelho enchendo no próprio botão; no novo mundo, ← → troca a dificuldade | `controle_mundos`, `controle_mundos_apagar`, `controle_mundos_novo` |
| Pausa | B ou Menu volta ao jogo. "Confirme de novo para sair." | `controle_pausa`, `controle_pausa_confirmar` |
| Configurações | LB RB trocam de aba; ← → ajustam | `controle_ajustes`, `controle_ajustes_sem`, `controle_botoes*` |
| Construção | ↑ ↓ módulo, LB RB categoria, A constrói, B fecha | `controle_construcao` |
| Mapa | o cursor fica no centro e o mapa corre por baixo; ímã de 28 px nos ícones; A marca, X remove, LB RB pulam de ponto em ponto (missão, base, rover, marcadores) | `controle_mapa` |
| Escolha da campanha | segurar ← ou → por 0,8 s; embaixo, "Segure para escolher" (também com teclado) | `controle_escolha` |
| Cena | segurar A por 1,2 s | `controle_cena` |
| Morte | A confirma; botões ignorados por 1 s | `controle_morte` |
| Fim e créditos | A continua em jogo livre, B vai ao menu principal | `controle_fim` |

## 1.9 Configurações
Seis abas: Jogo, Vídeo, Áudio, **Controle**, **Botões**, Teclado. "Controle" é ajuste; "Botões" é o desenho do controle com as funções, em três vistas (a pé, no rover, nos menus); "Teclado" é a tabela de teclas de hoje.
Na aba Jogo, os três itens do mouse passam a dizer mouse: "Sensibilidade do mouse", "Inverter eixo vertical do mouse", "Girar câmera sempre com o mouse".

| Item | Faixa e passo | Padrão | Ajuda embaixo |
|---|---|---|---|
| Sensibilidade da câmera | 50% a 200%, passo 10% | 100% | Quanto mais marcas acesas, mais rápido o analógico direito gira a câmera. |
| Sensibilidade ao mirar | 50% a 200%, passo 10% | 100% | Vale com a pistola apontada. Mais baixa ajuda a acertar de longe. |
| Inverter eixo vertical | Não, Sim | Não | Com Sim, empurrar o analógico para cima passa a olhar para baixo. |
| Ajuda de mira | Desligada, Leve, Forte | Leve | A mira freia sobre a criatura e puxa um pouco para ela. O tiro continua sendo seu. |
| Vibração | 0% a 100%, passo 10% | 100% | Em 0% o controle não vibra. Ao mudar, ele dá uma amostra. |
| Zona morta | 0% a 40%, passo 2% | 16% | Se a câmera anda sozinha com o analógico solto, aumente até ela parar. |
| Desenho dos botões | Automático, Xbox, PlayStation | Automático | Troque se os botões na tela não forem os do seu controle. |

À direita, o teste ao vivo: os dois analógicos com o círculo da zona morta e os dois gatilhos. Sem controle ligado: "Nenhum controle ligado / Ligue um a qualquer momento." Abaixo de 1700 px de largura de referência o teste some.

## 1.10 Ligar e desligar
| Situação | O que acontece |
|---|---|
| Controle ligado | cápsula no lugar do aviso, 3 s: "Controle conectado". Não troca as dicas nem pausa |
| Controle em uso desligado, jogando | o jogo pausa na hora. Título "Controle desconectado", texto "Ligue o controle de novo para continuar.", item "Continuar com teclado e mouse" (Enter) |
| Voltou | a mesma tela: "Controle de volta" e "A  Continuar". Nunca volta a jogar sozinho |
| Desligado em menu ou com o teclado em uso | só a cápsula: "Controle desconectado" |

## 1.11 Vibração
Grave = motor esquerdo, agudo = direito, de 0 a 1, antes do ajuste do jogador.

| Momento | Grave | Agudo | Duração |
|---|---|---|---|
| Batida da mineração | 0,12 | 0,10 | 40 ms |
| Bloco quebrou | 0,30 | 0,20 | 90 ms |
| Tiro | 0,15 | 0,35 | 60 ms |
| Carga da pistola | 0 a 0,12 pela carga | 0,02 a 0,30 pela carga | enquanto carregar |
| Acerto | 0 | 0,25 | 40 ms |
| Golpe levado | 0,60 | 0,30 | 180 ms |
| Queda | 0,2 a 0,6 pela altura | 0,20 | 160 ms |
| Jato | 0,08 | 0,12 | enquanto durar |
| Interação pronta | 0 | 0,30 | 50 ms |
| Recusado | 0 | 0,18 | 2 toques de 40 ms |
| Rover: batida | 0,4 a 0,9 pela velocidade | 0,30 | 200 ms |
| Rover: terreno | 0 a 0,15 pela velocidade | 0 | enquanto andar |
| Tremor, meteoro, chefe | o mesmo valor de `camera_shake_add` | metade | a mesma |
| O₂ crítico | 0,25 | 0 | 80 ms a cada 2 s |

Zera na pausa, em telas, sem foco da janela, ao desligar e nos testes. "Tremor de câmera" desligado não desliga a vibração: são ajustes separados.

## 1.12 Textos que citavam tecla
Regra: o texto cita a **ação**, e o jogo desenha a tecla ou o botão no lugar. Abaixo, `[Ação]` é esse lugar. Quando a ação mora na roda, a frase inteira muda com controle.

| Onde | Texto novo (serve aos dois) |
|---|---|
| LIA, pistola | [Mirar] mira, [Atirar] atira. |
| LIA, painel solar | Aperte [Construção], escolha o Painel solar e confirme. Os braços da base fazem o resto. |
| LIA, extrator | Projeto liberado: Extrator de água. Aperte [Construção] em qualquer lugar perto da base. |
| LIA, tempestade | Andar às cegas não ajuda. O scanner aponta o sinal: [Scanner]. |
| Objetivo, ruínas | Ache as ruínas dentro da tempestade com o scanner |
| Dicas da campanha | [Minerar] Segure para quebrar o gelo · [Construção] Abrir construção · [Scanner] Usar o scanner: ele aponta o sinal por alguns segundos |
| Metas da colônia | Aprimore 3 módulos · Produza 20 de Liga refinada (sem tecla) |
| Desbloqueio | Novo projeto: {módulo}. Aperte [Construção]. |
| Primeira mineração | [Minerar] Segure para minerar |
| Falta de ar, falta de água | [Construção] Um Gerador de oxigênio te deixa ir longe · [Minerar] Quebre gelo para ter água |
| Pulso | [Pulso] Olhar o pulso |
| Portas e rover | [Entrar e sair] Entrar: {lugar} · Sair: {lugar} · Entrar no rover · Sair do rover · Chamar o rover |
| Cena | [Pular a cena] Segure para pular |
| Oficina, na lista de construção | Conserta os módulos e fabrica componentes. |
| Construção sem recurso | Consiga mais {n} de {elemento}. O scanner [Scanner] mostra a jazida mais próxima. |
| Confirmação | O que não foi salvo se perde. Confirme de novo para sair. / …para carregar. |
| Ajuda dos volumes | Cada marca vale 2%. Segure para ir mais rápido. |
| Carregamento | Segure [Pulso] para ver corpo, base e planeta. · O scanner [Scanner] aponta a jazida mais próxima. |

| Situação | Teclado e mouse | Controle |
|---|---|---|
| Começo do jogo | [W A S D] Andar. Espaço pula. | [analógico esquerdo] Andar  [A] Pular |
| Câmera | Andar. Segure o botão do meio para olhar em volta | [analógico direito] Olhar em volta |
| Traje danificado | Traje danificado. Aperte F para reparar. | Traje danificado. Segure [Roda] e escolha Reparar o traje. |
| Sem ar longe da base | [H] Voltar à base para respirar | Segure [Roda] e escolha Voltar à base |
| Módulo ao alcance | [R] Aprimorar (custo) | [Roda] Aprimorar (custo) |
| Oficina ao alcance | [G] Refinar  [N] Componentes  [U] Aprimorar arma | [Roda] Segure: ações da Oficina |
| Rover na água funda | …Aperte R para voltar à margem. | …Segure [Roda] e escolha Desvirar o rover. |
| Rover tombado, preso | …Aperte R para desvirar. / …para soltar. | …Segure [Roda] e escolha Desvirar o rover. / …Soltar o rover. |
| Casco avariado, sem casco | …Aperte F para reparar. | …Segure [Roda] e escolha Reparar o casco. |
| Sem lugar firme | …Aperte H para voltar à base. | …Segure [Roda] e escolha Voltar à base. |
| Ao entrar no rover | [W A S D] Dirigir. Espaço freia, L acende o farol, V sai | [RT] Acelerar  [LT] Frear  [RB] Farol  [Y] Sair |
| Construção, menu aberto | [Enter] Construir (W/S escolhem) | [A] Construir  [direcional] Escolher |
| Carregamento | Aperte H para voltar à base. | Segure [Roda] e escolha Voltar à base. |
| Carregamento | Segure o botão do meio para girar a câmera. | Clique o analógico direito para mudar a distância da câmera. |
| Carregamento | No mapa, clique para marcar um lugar. | No mapa, [Confirmar] marca um lugar. |
| Carregamento | Aperte F para remendar o traje em qualquer lugar. | Segure [Roda] para remendar o traje em qualquer lugar. |

No rádio as letras surgem a 40 por segundo; um botão no meio da fala conta como uma letra.

## 1.13 Telas e peças
Fora as da tabela 1.8: `controle_dicas` (a mesma dica nos três aparelhos), `controle_glifos` (todos os botões, com o nome do arquivo), `controle_alvo`, `controle_minerando`, `controle_colocar`, `controle_naocabe`, `controle_mira`, `controle_elementos`, `controle_rover`, `controle_roda`, `controle_roda_motivo`, `controle_roda_rover`, `controle_roda_play`, `controle_ligado`, `controle_desligado`, `controle_devolta`.
Qualquer tela de `interface.md` mostra as dicas do controle quando é ele o aparelho em uso, com os botões de Xbox ou de PlayStation.

| Peça em `controle.js` | Onde entra no jogo |
|---|---|
| `PAD`, `TROCA` | a tabela 1.2 em forma de dado: nome do glifo por ação e tipo |
| `dicas()`, `dicaB()`, `txtB()`, `avisoB()` | linha de dicas, texto com botão no meio, aviso com botão |
| `pontoFerramenta()`, `anelAlvo()`, `blocoFantasma()`, `nomeAlvo()` | mira da ferramenta (1.4) |
| `roda()`, `RODA_PE`, `RODA_ROVER` | roda de ações (1.6) |
| `desenhoControle()`, `legenda()` | aba Botões |
| `analogico()` | teste ao vivo da aba Controle |

## 1.14 Está pronto quando
1. Dá para abrir o jogo, criar um mundo, jogar uma missão, construir, usar o mapa, morrer, voltar e sair sem tocar no teclado.
2. Toda ação das tabelas 1.2 funciona nos dois tipos de controle, e nenhuma tecla aparece na tela com o controle em uso.
3. Trocar de aparelho muda as dicas em até um quadro; esbarrar no mouse não muda.
4. Com o analógico solto a câmera fica parada, mesmo com controle gasto (zona morta).
5. Teclado e mouse continuam iguais: mesma mira pelo cursor, câmera só com o botão do meio.
6. Desligar o controle no meio do combate pausa antes do próximo golpe.
7. Reparar, refinar, fabricar, aprimorar, voltar à base e desvirar saem da roda, e cada recusa diz o motivo.
