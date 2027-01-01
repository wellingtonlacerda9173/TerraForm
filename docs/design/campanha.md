# Campanha

O que transforma o jogo de caixa de areia em jogo com começo, meio e fim. Construir e minerar
continuam existindo, como meio para cumprir missão.

## Premissa

2147. A nave-colônia **Aurora** traz 312 pessoas em hibernação. Ao entrar em órbita de Marte, um pulso
vindo da superfície a parte ao meio. A metade com as cápsulas continua em órbita, com energia contada.
Você, no comando da equipe de superfície, cai com o módulo de pouso perto da base automática. Só há um
jeito de salvar os 312: tornar o planeta habitável antes que a energia acabe.

O que derrubou a nave é a **Sementeira**: uma usina planetária antiga, enterrada, feita para dar vida a
Marte e abandonada no meio do trabalho. As criaturas são o sistema de defesa dela. A história leva o
jogador de vítima do planeta a quem termina o que os antigos começaram.

Vozes no rádio:
- **LIA**, sistema da base. Precisa, seca, com humor contido. Guia o começo.
- **Dra. Helena Prado**, geóloga, sobrevivente isolada no Posto Vésper. Curiosa, teimosa, calorosa.
- **Registros da Aurora**: gravações de quem não sobreviveu, espalhadas pelos destroços.

Tom: aventura séria com respiro. Frases curtas. Sem piada em momento de tensão.

## Missões principais

Cada missão tem mecânica dominante própria e muda algo no mundo. Texto exato das falas fica na tabela
de dados do código.

| # | Ato | Missão | O que o jogador faz | O que muda |
|---|---|---|---|---|
| 1 | I | **Impacto** | Acorda ao lado do módulo caído, pega a pistola nos destroços, anda até a base, religa a energia com um painel solar | Aprende a andar, olhar, interagir, construir |
| 2 | I | **Fôlego** | Extrai gelo com oxigênio contado, monta extrator de água e gerador de oxigênio | Base sustenta vida |
| 3 | I | **Caixa-preta** | Conserta o rover, dirige até um pedaço da Aurora, recupera a caixa-preta, escapa de uma emboscada | **Rover** liberado |
| 4 | I | **A primeira noite** | Religa 3 postes do perímetro e segura 3 ondas até o amanhecer | Projeto da pistola Mk II |
| 5 | II | **Voz no ruído** | Sobe a montanha mais alta da região e alinha a antena retransmissora | Contato com Helena; mapa revela locais |
| 6 | II | **Posto Vésper** | Rompe o cerco ao abrigo, traz Helena no rover, constrói o habitat | Helena passa a viver na base |
| 7 | II | **Respirar fundo** | Instala cargas em 3 fendas vulcânicas, se afasta e detona; liga a fábrica de CO2 | Atmosfera engrossa, céu muda de cor, começam tempestades de poeira |
| 8 | II | **Sob a areia** | Acha as ruínas dentro da tempestade usando o scanner, ativa 3 obeliscos na ordem dos símbolos, enfrenta um Alfa | Consegue a **Semente**; entende a Sementeira |
| 9 | III | **O grande degelo** | Finca a sonda térmica no lago congelado e a protege até o gelo ceder | Gelo vira água líquida, primeiros rios |
| 10 | III | **O ninho** | Destrói 4 ninhos numa cratera com explosivos e a pistola | Menos criaturas na região |
| 11 | III | **Coração de fogo** | Sobe o vulcão com o jato, retira o núcleo da cratera com o traje superaquecendo, foge da erupção | Núcleo para os faróis |
| 12 | IV | **Três faróis** | Leva e ativa 3 terraformadores em pontos distantes; cada um atrai um ataque | Vegetação começa, nuvens |
| 13 | IV | **O Guardião** | Chefe em 3 fases na entrada da Sementeira | Usina ligada |
| 14 | IV | **Primeira chuva** | Sai da base sob chuva, vê as cápsulas da Aurora descendo | Fim, créditos, jogo livre continua |

### Estado

Jogável inteira: Atos I a IV (missões 1 a 14), até os créditos; depois deles o jogo segue livre no planeta verde. Quem tinha
parado no fim do Ato III, em jogo livre, retoma sozinho na missão 12. Uma missão futura entra na tabela com `ready = false` e
o motivo em `needs`.

O que o Ato II fixou:

- **Lugares**: obeliscos e bancada do posto entraram no fim de `Site`. Save antigo guarda os seus lugares e ganha os novos
  em volta deles. O chão da antena, do posto e das ruínas é aplainado uma vez por mundo (`prepare_ground`).
- **A pé**: `can_step` mede a inclinação inteira do chão, não só a do passo. Sem isso o pico podia cair onde ninguém sobe.
- **Helena** anda pelo rastro do jogador, embarca se estiver perto do rover e reaparece ao lado de quem se afastar demais.
  Criatura não a ataca: ela nunca é motivo de derrota. O lugar dela sai dos sinais da campanha, não do save.
- **Céu novo**: 60 s de mudança a partir da detonação, gravados no save (`Progress::burst`). Depois disso o clima muda
  sozinho. Até a usina da missão 13 ligar, a atmosfera e o CO₂ têm teto (60 e 40, mais 7 e 3 por farol aceso): a fábrica
  não derrete o gelo que o Ato III usa, e a mudança do planeta fica para a história.
- **Obeliscos**: a ordem muda por mundo e está na parede atrás do altar. Errar apaga só a sequência; na segunda vez LIA
  diz onde olhar.
- **Scanner (T)**: na etapa das ruínas ele responde sempre, sem espera, e o marcador fica 25 s.

O que o Ato III fixou:

- **Escapar** é um tipo de etapa (`StepKind::Escape`): termina quando o perigo passa ou quando o jogador se afasta. O ponto
  de controle espera ele ficar a salvo (`act_three_calm`), então nenhum save guarda uma morte certa.
- **Sonda**: Rastejadores e Brutos da missão atacam o objeto (`creatures_set_target`) e só viram para o jogador que chega
  perto ou atira neles. Sonda quebrada reinicia a contagem, nunca a missão. Longe dela a contagem anda para trás.
- **Degelo**: o gelo vira água coluna por coluna, da sonda para as margens, em cerca de 60 s. Lago e rio são terreno, então
  vão no save com o mundo; `Progress` guarda só o tempo do degelo e o traçado do rio.
- **Rio**: traçado no mundo de verdade, do lago até um ponto mais baixo, longe da base, de obras e dos lugares da história.
  A margem fica sempre pelo menos 0,5 m acima da água. Lugar nenhum da campanha fica ilhado.
- **Ninhos**: são quatro, voltam vivos ao carregar enquanto não caírem (`Progress::nests`) e, destruídos, reduzem a fauna
  solta a menos da metade para sempre; num raio de 200 m não nasce mais nada.
- **Calor**: enche em cerca de 55 s na borda da cratera e esvazia em 16 s longe dela; só fere quando está cheio. O rover corta
  o calor pela metade e o traje térmico, para um quarto; o traje também segura dois terços da queimadura de lava.
- **Erupção**: 100 s. As pedras marcam o chão 2,6 s antes de cair. A lava sobe dentro do poço, sem alcançar a borda.

O que o Ato IV fixou:

- **Triângulo**: uma vez por mundo (`kAct4Ready`) a Sementeira e os três faróis mudam para um lugar com arena plana e os
  faróis em volta dela, a 180 a 320 m, longe do rio, da lava e dos outros lugares. O rio do Ato III também desvia da arena.
- **Faróis**: `Progress::beacon` guarda há quantos segundos cada um está aceso; zero é apagado. Luz, vegetação, nuvens, ar do
  traje e mapa saem daí, em qualquer modo de jogo. Os dois primeiros atraem uma visita curta; o terceiro é defendido em ondas.
  Farol que apaga na defesa recomeça a onda, nunca a missão. Ele se refaz sozinho 5 s depois do último golpe.
- **Arena**: fica 38 m à frente da porta. Quatro pétalas de pedra param o feixe do Guardião e caem quando ele encosta nelas
  (`campaign::petal_stops` e `petal_falls`). Morrer ou recarregar recomeça a luta com todas de pé. A porta só abre quando ele cai.
- **Usina**: 60 s de mudança (`Progress::plant`) até atmosfera 94, CO₂ 72 e 26 °C, com o verde correndo 320 m a partir dela.
  Depois disso ela segura o clima, e o traje não gasta mais oxigênio do lado de fora.
- **Cápsulas**: as 312 não guardam estado; a posição de cada uma sai de `Progress::landing` e de um sorteio fixo. Pousadas,
  viram luzes no vale, para sempre. No ar, são desenhadas perto do olho, na mesma direção: a névoa da chuva apagaria qualquer luz a meio quilômetro.
- **Créditos**: etapa `StepKind::Credits`, sobre a cena viva, desenhada em `src/ui/final_screen.cpp`. Pulam como as cenas, pela
  mesma leitura de tecla (`hold_to_skip`). A lista segue `assets/CREDITS.md`: asset novo de terceiro entra nos dois lugares.
- **Depois dos créditos**: jogo livre no planeta verde. As metas de principiante da colônia são puladas (`colony::planet_saved`);
  ficam só as de legado.
- **Save**: o que é do Ato IV mora no bloco `ATO4`, separado do `CAMP`. Save sem ele abre com tudo apagado.

## Atividades secundárias

- **Registros da Aurora**: 8 gravações, uma em cada destroço do mapa. Contam a queda pelo lado de quem
  estava dentro. Todas reunidas: melhoria do traje.
- **Caçadas**: 3 Alfas com nome e território marcado. Rendem liga refinada.
- **Prospecção**: LIA aponta jazidas raras. Rendem cristal e componentes.

## Progressão

- Pistola Mk I -> II -> III (já existe) ganha papel na campanha: II na missão 4, III na 10.
- Traje: oxigênio, blindagem, jato e térmico, 3 níveis cada, na Oficina.
- Rover: motor, bateria e blindagem, 2 níveis cada.
- Dificuldade: Fácil, Normal, Difícil (dano recebido, quantidade de inimigos, consumo de recursos).

## Regras de projeto

1. Toda missão diz **o quê**, **onde** e **por quê** em uma linha. O marcador no mundo e no mapa sempre
   aponta para a etapa atual.
2. Nunca pedir "colete 50". Quantidade máxima em missão: 12 de algo que se acha no caminho.
3. Nenhuma missão pode travar. Construiu antes da hora? Conta. Perdeu o item? Reaparece. Morreu?
   Volta ao último ponto de controle, no máximo 3 minutos atrás, com vida cheia e comida para se curar.
   Vencida uma luta, quem sobrou foge, inclusive a matilha chamada por um Alfa. Passados quase 3 minutos, o
   ponto é gravado mesmo no meio de um aperto: o save não guarda criaturas, e a volta repõe vida, ar, água e comida.
   Só espera enquanto houver morte certa (pavio aceso, gelo abrindo, erupção, traje superaquecido) e no ar.
   A base acesa nunca fica sem um mínimo de energia, ar, água e comida: a história não pede estufa, e com menos de 40
   de comida o corpo não se cura.
4. Mudança do planeta é evento, não espera: ao fim da missão, clima e céu se transformam em cerca de 60
   segundos, à vista do jogador.
5. Depois de combate, trecho calmo. Depois de trecho longo, paisagem que valha a subida.
6. Fala de rádio nunca trava o controle do jogador, exceto na abertura e no fim, que podem ser puladas.
7. Duração alvo da campanha: 3 a 4 horas. Missão: 8 a 20 minutos.

## Contratos técnicos

- `src/campaign/`: dados das missões em tabela, separados do motor que os executa.
- Tipos de etapa: ir até, interagir (segurar), coletar, construir, eliminar, defender (tempo ou ondas),
  proteger objeto, dirigir, escolher, chefe, escapar, cena, créditos.
- Eventos recebidos: construção, eliminação, coleta, interação, entrada em veículo, onda vencida, morte.
- Locais (`campaign_sites`): calculados a partir do mundo já existente (pico mais alto, destroço, lago,
  vulcão, área plana), sem depender de gerar mundo novo, e gravados no save.
- Save versão 13: missão, etapa, contadores, locais, coletáveis, melhorias, rover. Mundos antigos entram
  na campanha na primeira missão ainda não cumprida; quem já terraformou entra em jogo livre com as
  missões disponíveis para repetir.
