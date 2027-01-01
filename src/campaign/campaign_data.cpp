#include "campaign/campaign_data.h"

namespace campaign {
namespace {

constexpr Voice Lia = Voice::Lia, Helena = Voice::Helena, Aurora = Voice::Aurora;

// ---- Um construtor por tipo de etapa: so' o que aquele tipo precisa ----

Step make(StepKind kind, const char* text, Site site) {
    Step s;
    s.kind = kind;
    s.text = text;
    s.site = site;
    return s;
}
Step scene() { return make(StepKind::Scene, "", Site::None); }
// Cena com o que olhar: as falas se espalham pelos segundos dela.
Step watch(float seconds) {
    Step s = scene();
    s.seconds = seconds;
    return s;
}
Step go_to(const char* text, Site site, float radius) {
    Step s = make(StepKind::GoTo, text, site);
    s.radius = radius;
    return s;
}
Step drive_to(const char* text, Site site, float radius) {
    Step s = go_to(text, site, radius);
    s.kind = StepKind::Drive;
    return s;
}
// Segurar E em `count` lugares seguidos da lista de Site, em qualquer ordem (ver Step::in_order).
Step interact(const char* text, const char* action, Site site, float hold, int count = 1) {
    Step s = make(StepKind::Interact, text, site);
    s.action = action;
    s.seconds = hold;
    s.count = count;
    return s;
}
Step collect(const char* text, Block item, int count, Site site) {
    Step s = make(StepKind::Collect, text, site);
    s.block = item;
    s.count = count;
    return s;
}
Step build(const char* text, Block module) {
    Step s = make(StepKind::Build, text, Site::None);
    s.block = module;
    return s;
}
// Em volta do jogador ou, com `site`, em volta do lugar.
Step kill(const char* text, Wave squads, Site site = Site::None) {
    Step s = make(StepKind::Kill, text, site);
    s.waves = {std::move(squads)};
    return s;
}
Step defend(const char* text, Site site, std::vector<Wave> waves, float pause) {
    Step s = make(StepKind::Defend, text, site);
    s.waves = std::move(waves);
    s.seconds = pause;
    return s;
}
Step protect(const char* text, Site site, float seconds, std::vector<Wave> waves) {
    Step s = make(StepKind::Protect, text, site);
    s.seconds = seconds;
    s.waves = std::move(waves);
    return s;
}
// Termina quando o perigo passa ou quando o jogador se afasta o bastante dele.
Step escape(const char* text, Site site, Site danger = Site::None, float by = 0.0f) {
    Step s = make(StepKind::Escape, text, site);
    s.leave = danger;
    s.leave_by = by;
    s.checkpoint = false;
    return s;
}
Step choose(const char* question, Option first, Option second) {
    Step s = make(StepKind::Choose, question, Site::None);
    s.options[0] = first;
    s.options[1] = second;
    return s;
}
Step boss(const char* text, const char* name, Site site) {
    Step s = make(StepKind::Boss, text, site);
    s.action = name;
    s.waves = {{{EnemyType::Alpha, 1}}};
    return s;
}

constexpr EnemyType Crawler = EnemyType::Crawler, Stalker = EnemyType::Stalker, Brute = EnemyType::Brute,
                    Alpha = EnemyType::Alpha;

// ============================================================================ ATO I: um unico dia

Mission impact() {
    return {1, "Impacto", "Você caiu perto da base. Chegue até ela.", true, "",
        {{"energia", "Base com energia"}, {"pistola", "Pistola de laser"}},
        {
            scene().at(0.170f, 0.205f).unsaved()
                .say(Lia, "Comando, aqui é LIA, da base. Se está me ouvindo, você sobreviveu à queda.")
                .say(Lia, "A Aurora se partiu em órbita. Lá em cima, 312 pessoas ainda dormem.")
                .say(Lia, "Vamos por partes. Primeiro, você. Levante."),
            interact("Desligue o alarme no painel do módulo caído", "Desligar o alarme", Site::Lander, 0.9f)
                .at(0.170f, 0.205f)
                .say(Lia, "Seu tanque de oxigênio trincou na queda. Sobrou um terço. Eu contaria os passos.")
                .then(Lia, "Melhor assim. O silêncio de Marte volta a ser só silêncio."),
            interact("Pegue a pistola na caixa de emergência, entre os destroços", "Pegar a pistola", Site::Weapon, 0.9f)
                .anytime().at(0.170f, 0.205f).gives(Effect::GivePistol)
                .say(Lia, "A caixa de emergência caiu por perto. Tem uma pistola dentro. Gostaria que fosse exagero.")
                .then(Lia, "{mirar} mira, {usar} atira."),
            kill("Derrube a criatura no caminho da base", {{Crawler, 1}}, Site::Panel)
                .at(0.170f, 0.205f)
                .say(Lia, "Movimento entre você e a base. Não é equipamento meu.")
                .then(Lia, "Registrei como fauna local. O manual garantia que não havia fauna local."),
            go_to("Siga até a base: o ar que resta está lá", Site::Panel, 13.0f)
                .at(0.170f, 0.205f)
                .say(Lia, "A base fica em frente. Deveria estar acesa. Não está."),
            interact("Religue a energia no painel ao lado da eclusa", "Religar a energia", Site::Panel, 2.0f)
                .at(0.170f, 0.210f).gives(Effect::LightBase)
                .say(Lia, "O impacto derrubou minha rede. Tenho processadores, não mãos. Use as suas.")
                .then(Lia, "Luz. Obrigada. Detesto conversar no escuro."),
            interact("Pegue as peças na caixa de suprimentos, perto da eclusa", "Abrir a caixa", Site::Supplies, 0.9f)
                .anytime().at(0.235f, 0.265f, 14.0f).gives(Effect::GiveBuildKit)
                .say(Lia, "A bateria segura algumas horas. Um painel solar segura o resto da vida útil dela."),
            build("Construa um Painel solar para manter a base ligada", Block::SolarPanel)
                .at(0.265f, 0.300f)
                .say(Lia, "Aperte {construir}, escolha o Painel solar e confirme. Os braços da base fazem o resto.")
                .then(Lia, "Energia estável. Uma preocupação a menos. Restam quarenta e uma."),
        }};
}

Mission breath() {
    return {1, "Fôlego", "A base tem ar para poucas horas. Fabrique mais.", true, "",
        {{"oxigenio", "Ar próprio na base"}, {"traje", "Tanque consertado"}},
        {
            collect("Pegue gelo na cratera: ele vira água e ar", Block::Ice, 12, Site::Ice)
                .at(0.300f, 0.400f).gives(Effect::GiveIceKit)
                .say(Lia, "Minha reserva enche o seu tanque uma vez. Talvez duas. Precisamos de gelo.")
                .say(Lia, "Seu tanque vaza: são uns quatro minutos por carga. Volte à base para encher.")
                .then(Lia, "Doze blocos bastam. Completo o resto com a minha reserva."),
            interact("Abra a cápsula de carga caída perto da cratera: traz metal e cobre", "Abrir a cápsula", Site::Cargo, 0.9f)
                .anytime().at(0.330f, 0.420f).gives(Effect::GiveBuildKit)
                .say(Lia, "Uma cápsula de carga da Aurora caiu aí perto. O remetente não vai reclamar."),
            build("Construa o Extrator de água: ele derrete e filtra o gelo", Block::WaterExtractor)
                .at(0.360f, 0.440f)
                .say(Lia, "Projeto liberado: Extrator de água. Aperte {construir} em qualquer lugar perto da base.")
                .then(Lia, "Água corrente. Em Marte, isso é notícia de primeira página."),
            build("Construa o Gerador de oxigênio: a base volta a respirar", Block::OxygenGenerator)
                .at(0.380f, 0.460f)
                .say(Lia, "Agora o Gerador de oxigênio. Depois dele, paro de contar cada respiração sua.")
                .then(Lia, "Pressão subindo. A base voltou a respirar."),
            interact("Conserte o tanque do traje no painel da eclusa", "Consertar o tanque", Site::Panel, 1.6f)
                .at(0.400f, 0.480f).gives(Effect::FixSuit)
                .say(Lia, "Traga o traje ao painel da eclusa. Enfim tenho pressão para selar essa trinca.")
                .then(Lia, "Pronto. Ar fabricado aqui, com gelo daqui. Respire fundo, você mereceu."),
        }};
}

Mission black_box() {
    return {1, "Caixa-preta", "Descubra o que derrubou a Aurora.", true, "",
        {{"registro", "Registro da Aurora"}, {"farol", "Lâmpadas de perímetro"}},
        {
            drive_to("Vá até o destroço da Aurora: a caixa-preta sabe o que a derrubou", Site::Aurora, 16.0f)
                .at(0.480f, 0.590f)
                .say(Lia, "Localizei um pedaço da Aurora. Longe, mas dá para ir a pé.")
                .say(Lia, "A caixa-preta deve estar nele. Quero saber por que caímos.")
                .then(Lia, "Corredor da ala C. Vinte e seis cápsulas. Todas saíram antes da queda. Eu conferi."),
            interact("Retire a caixa-preta do casco", "Retirar a caixa-preta", Site::Aurora, 1.8f)
                .at(0.540f, 0.600f).gives(Effect::TakeBlackBox)
                .then(Aurora, "Aurora, quatro e onze. Órbita estável. O café continua péssimo.")
                .then(Aurora, "Comandante, há um sinal na superfície. Não é da base. Vem de baixo dela.")
                .then(Aurora, "Pulso! Perdemos a espinha da nave, perdemos a…"),
            interact("Pegue as lâmpadas de perímetro na caixa ao lado do casco", "Pegar as lâmpadas", Site::AuroraCrate, 0.9f)
                .anytime().at(0.550f, 0.620f).gives(Effect::GivePostParts)
                .say(Lia, "Há lâmpadas de perímetro na caixa ao lado. Leve. Vou precisar delas à noite."),
            go_to("Leve a caixa-preta de volta à base", Site::Panel, 14.0f)
                .leaving(Site::Aurora, 45.0f).at(0.570f, 0.630f).unsaved(),
            kill("Emboscada! Derrube as criaturas", {{Crawler, 2}, {Stalker, 1}})
                .at(0.580f, 0.640f)
                .say(Lia, "Atrás de você! Vários contatos. Vieram pelo som da gravação.")
                .then(Lia, "Limpo. Respire. Elas não caçavam comida: queriam a caixa."),
            interact("Ligue a caixa-preta no painel da base", "Ligar a caixa-preta", Site::Panel, 1.8f)
                .at(0.600f, 0.660f)
                .then(Aurora, "…repetindo o sinal captado. Três tons, pausa, três tons.")
                .then(Lia, "Conheço esse ritmo. É o das criaturas, batendo na minha cerca desde ontem.")
                .then(Lia, "O pulso saiu do chão, comando. Alguma coisa mirou."),
        }};
}

Mission first_night() {
    return {1, "A primeira noite", "Elas atacam no escuro. Prepare a base.", true, "",
        {{"pistola", "Pistola Mk II"}, {"sol", "Uma noite vencida"}},
        {
            interact("Religue os 3 postes do perímetro antes do anoitecer", "Religar o poste", Site::Post1, 1.5f, 3)
                .nightfall(0.660f, 0.760f, 150.0f).gives(Effect::LightPost)
                .say(Lia, "O sol se põe em poucos minutos, e é no escuro que elas saem.")
                .say(Lia, "Os postes do perímetro caíram com a rede. Com luz, ninguém chega perto sem ser visto.")
                .then(Lia, "Perímetro aceso. Agora parece um lugar onde mora gente."),
            choose("Sobrou energia para uma coisa só esta noite.",
                   {"Reforçar os postes", "Mais tempo entre os ataques"},
                   {"Alimentar o traje", "Você se recupera nos intervalos"})
                .at(0.720f, 0.775f),
            defend("Segure a base até o amanhecer", Site::Base,
                   {{{Crawler, 4}}, {{Crawler, 2}, {Stalker, 2}}, {{Crawler, 3}, {Brute, 1}}}, 14.0f)
                .at(0.800f, 0.960f, 240.0f)
                .say(Lia, "Contatos em volta de toda a base. Fique perto da luz e deixe que venham.")
                .then(Lia, "Acabou. Elas recuaram. Olhe para leste."),
            interact("Monte a Mk II no painel da eclusa: o projeto ficou pronto", "Montar a Mk II", Site::Panel, 2.0f)
                .at(0.262f, 0.300f, 60.0f).gives(Effect::PistolMk2)
                .say(Lia, "Noite um, todos vivos. Vou anotar isso em algum lugar importante.")
                .say(Lia, "Passei a noite medindo os seus tiros. Desenhei uma pistola melhor. Venha ao painel da eclusa.")
                .then(Lia, "Mk II. Mais dano, menos espera. Por favor, não aponte para mim.")
                .then(Lia, "Os 312 continuam lá em cima. Cada módulo que você erguer compra tempo para eles."),
        }};
}

// ============================================================================ ATO II

Mission voice_in_noise() {
    return {2, "Voz no ruído", "Alguém está chamando. Ache o sinal.", true, "",
        {{"mapa", "Mapa atualizado"}, {"radio", "Novo contato: Helena"}},
        {
            go_to("Suba o pico mais alto da região: só de lá o sinal passa", Site::Peak, 12.0f)
                .say(Lia, "Há uma voz no meio do ruído. Humana. Preciso de uma antena mais alta que a minha.")
                .then(Lia, "Vista bonita. Pode olhar um minuto. Eu cubro o ponto.")
                .at(0.300f, 0.400f),
            interact("Alinhe a antena retransmissora com a base", "Alinhar a antena", Site::Peak, 3.0f)
                .then(Helena, "…alguém na escuta? Aqui é Helena Prado, do Posto Vésper. Por favor, não desligue a antena.")
                .then(Helena, "Estou sozinha há dezenove dias. Trouxe um baralho. Já perdi duas vezes para mim mesma.")
                .at(0.330f, 0.420f).gives(Effect::AlignAntenna),
            kill("Derrube as criaturas atraídas pela antena", {{Stalker, 2}, {Crawler, 2}})
                .say(Lia, "A antena está cantando na frequência delas. Companhia chegando.")
                .then(Helena, "Eu ouvi tiros. Isso foi um sim? Vou considerar que foi um sim.")
                .at(0.350f, 0.430f),
            go_to("Volte à base com as coordenadas do Posto Vésper", Site::Panel, 14.0f)
                .at(0.380f, 0.460f),
        },
        Effect::RevealRegion};
}

Mission vesper() {
    return {2, "Posto Vésper", "Helena está cercada. Traga-a para casa.", true, "",
        {{"habitat", "Helena vive na base"}, {"componentes", "6 Componentes"}},
        {
            drive_to("Vá até o Posto Vésper: Helena não aguenta outra noite", Site::Vesper, 30.0f)
                .say(Helena, "Elas aprenderam a abrir a porta de fora. Falta a de dentro. Sem pressa, claro.")
                .at(0.470f, 0.640f),
            defend("Rompa o cerco ao Posto Vésper", Site::Vesper,
                   {{{Crawler, 4}}, {{Stalker, 3}}, {{Brute, 1}, {Crawler, 3}}}, 12.0f)
                .then(Helena, "Você é real. Desculpe, precisava conferir.")
                .at(0.640f, 0.690f).gives(Effect::MeetHelena),
            choose("Helena quer voltar pelos dados do laboratório. O cerco está fechando.",
                   {"Buscar os dados", "Mais um ataque, mais 4 componentes"},
                   {"Partir agora", "Caminho livre até a base"})
                .at(0.660f, 0.690f),
            interact("Pegue os dados na bancada, ao lado do posto", "Pegar os dados", Site::VesperLab, 2.0f)
                .if_chose(0).at(0.670f, 0.700f).gives(Effect::TakeLabData),
            kill("Segure o último ataque ao posto", {{Stalker, 2}, {Crawler, 3}})
                .say(Lia, "Elas também querem os dados. Ou o almoço.")
                .if_chose(0).at(0.680f, 0.710f),
            drive_to("Leve Helena até a base", Site::Panel, 14.0f)
                .say(Helena, "Vá com calma. Estou segurando dezenove dias de amostras.")
                .at(0.700f, 0.750f).gives(Effect::HelenaHome),
            build("Construa um Habitat: Helena precisa de um teto", Block::Habitat)
                .then(Helena, "Um quarto com porta que fecha. Vou chorar um pouco, não repare.")
                .at(0.720f, 0.770f),
        },
        Effect::GiveComponents};
}

Mission breathe_deep() {
    return {2, "Respirar fundo", "Marte guarda gás no subsolo. Solte-o.", true, "",
        {{"atmosfera", "Atmosfera mais densa"}, {"fabrica_co2", "Céu em mudança"}},
        {
            interact("Instale as cargas nas 3 fendas vulcânicas", "Instalar a carga", Site::Fissure1, 2.0f, 3)
                .say(Helena, "Há gás carbônico preso embaixo dessas fendas desde antes de existir gente.")
                .say(Lia, "A doutora propõe explodir o chão. Refiz a conta. Infelizmente ela tem razão.")
                .at(0.300f, 0.440f),
            go_to("Afaste-se das fendas antes de detonar", Site::Panel, 40.0f).leaving(Site::Fissure2, 120.0f)
                .at(0.400f, 0.470f),
            interact("Detone as cargas pelo painel da base", "Detonar", Site::Panel, 2.5f)
                .say(Lia, "Linha limpa. Quando acionar, olhe na direção do vulcão.")
                .then(Helena, "Olha o céu. Olha a cor do céu!")
                .at(0.420f, 0.500f).gives(Effect::Detonate),
            build("Construa a Fábrica de CO₂: ela sustenta o que as fendas soltaram", Block::CO2Factory)
                .then(Lia, "Pressão subindo no planeta inteiro. Vem poeira junto. Avisei.")
                .at(0.430f, 0.540f),
        }};
}

Mission under_sand() {
    return {2, "Sob a areia", "Há algo antigo dentro da tempestade.", true, "",
        {{"semente", "A Semente"}, {"registro", "A verdade sobre o pulso"}},
        {
            go_to("Ache as ruínas dentro da tempestade com o scanner", Site::Ruins, 18.0f)
                .say(Helena, "O sinal de três tons vem de lá. Leve o scanner, porque os olhos não vão servir.")
                .scanned().at(0.450f, 0.600f).gives(Effect::FindRuins),
            interact("Ative os 3 obeliscos na ordem dos símbolos da parede", "Ativar o obelisco", Site::Obelisk1, 1.5f, 3)
                .say(Helena, "Uma parede com três sinais. Um ponto, dois pontos, três pontos. Isso é uma ordem.")
                .then(Helena, "Isto não é um templo. É uma usina. Uma usina de fazer planetas.")
                .in_order().at(0.500f, 0.620f),
            boss("Derrube o guarda das ruínas", "Alfa das ruínas", Site::Ruins)
                .then(Lia, "As criaturas são o sistema de segurança. Nós somos os invasores.")
                .at(0.560f, 0.640f),
            interact("Pegue a Semente no centro das ruínas", "Pegar a Semente", Site::Ruins, 2.0f)
                .then(Helena, "A Sementeira. Começaram a dar vida a Marte e pararam no meio. Por quê?")
                .at(0.580f, 0.650f).gives(Effect::TakeSeed),
            go_to("Leve a Semente até a base", Site::Panel, 14.0f)
                .at(0.600f, 0.700f),
        }};
}

// ============================================================================ ATO III

Mission great_thaw() {
    return {3, "O grande degelo", "Transforme gelo em rio.", true, "",
        {{"agua", "Primeiros rios"}, {"sonda", "Sonda térmica"}},
        {
            interact("Finque a sonda térmica no lago congelado", "Fincar a sonda", Site::FrozenLake, 2.5f)
                .at(0.300f, 0.440f)
                .say(Lia, "Desmontei a broca reserva da base e montei uma sonda térmica. Ela está no seu traje.")
                .say(Helena, "Trezentos metros de gelo. Embaixo, água que não vê o sol há três bilhões de anos."),
            protect("Proteja a sonda até o gelo ceder: elas vêm quebrar o aparelho", Site::FrozenLake, 80.0f,
                    {{{Crawler, 3}}, {{Crawler, 3}, {Stalker, 1}}, {{Crawler, 2}, {Brute, 1}}})
                .at(0.360f, 0.480f).gives(Effect::Thaw)
                .say(Lia, "A broca faz barulho, e barulho atrai visita. Elas vão direto nela, não em você.")
                .then(Lia, "Fratura em toda a superfície. Sugiro margem. Agora."),
            escape("Saia de cima do gelo: ele está abrindo", Site::Panel)
                .at(0.420f, 0.520f)
                .then(Helena, "Está correndo. Está mesmo correndo. Marte tem um rio."),
        }};
}

Mission nest() {
    return {3, "O ninho", "Elas saem de algum lugar. Feche-o.", true, "",
        {{"pistola", "Pistola Mk III"}, {"cacada", "Menos criaturas na região"}},
        {
            go_to("Desça à cratera do ninho", Site::Nest, 25.0f)
                .at(0.480f, 0.620f)
                .say(Lia, "Todas as rotas das criaturas passam por esta cratera. Traga munição e bom senso."),
            interact("Plante o explosivo no meio dos quatro ninhos", "Armar o explosivo", Site::Nest, 1.5f)
                .at(0.560f, 0.640f).gives(Effect::PlantCharge)
                .say(Lia, "Quatro ninhos, uma carga. Doze segundos de contagem. Use todos para correr."),
            escape("Saia da cratera antes que o explosivo estoure", Site::None)
                .at(0.570f, 0.640f),
            defend("Resista à revoada", Site::Nest, {{{Crawler, 6}}, {{Crawler, 3}, {Stalker, 2}}, {{Brute, 1}, {Stalker, 1}, {Crawler, 2}}}, 10.0f)
                .at(0.590f, 0.640f)
                .say(Lia, "Ninhos destruídos. As donas estavam fora e não gostaram.")
                .then(Helena, "Elas estavam protegendo a usina. A gente precisa que ela funcione, não que ela durma.")
                .then(Lia, "Com o que sobrou do ninho dá para fazer uma Mk III. Use com carinho."),
        },
        Effect::PistolMk3};
}

Mission heart_of_fire() {
    return {3, "Coração de fogo", "A usina precisa de um núcleo. Ele está no vulcão.", true, "",
        {{"vulcao", "Núcleo térmico"}, {"traje", "Traje térmico"}},
        {
            go_to("Suba o vulcão até a borda da cratera", Site::Volcano, 20.0f)
                .at(0.540f, 0.620f)
                .say(Helena, "O núcleo está na borda. Os antigos deixaram ali para carregar. Por muito tempo.")
                .say(Lia, "O traje aguenta menos de um minuto na borda. Se esquentar demais, afaste-se e espere."),
            interact("Retire o núcleo antes que o traje superaqueça", "Retirar o núcleo", Site::Volcano, 4.0f)
                .at(0.560f, 0.630f).gives(Effect::TakeCore)
                .then(Lia, "Tremor. Isso não é aplauso. Corra."),
            // Ainda dia: na fuga o jogador precisa ver onde pisa.
            escape("Fuja da erupção: desça o vulcão", Site::Panel, Site::Volcano, 200.0f)
                .at(0.580f, 0.640f)
                .then(Lia, "Você superou uma nuvem de cinza a pé. Vou parar de duvidar em voz alta.")
                .then(Helena, "O calor do núcleo cabe num forro. Refiz o seu traje com o que aprendi dele."),
        },
        Effect::ThermalSuit};
}

// ============================================================================ ATO IV

Mission three_beacons() {
    return {4, "Três faróis", "Ligue o planeta à usina.", true, "",
        {{"farol", "Rede de faróis"}, {"organico", "Primeiras plantas"}},
        {
            interact("Pegue os três faróis na bancada, ao lado da eclusa", "Pegar os faróis e o núcleo", Site::CoreStand, 2.0f)
                .at(0.300f, 0.450f).gives(Effect::TakeBeacons)
                .say(Helena, "Três faróis, um triângulo, e a Sementeira no meio. Eles já tinham o mapa pronto.")
                .then(Helena, "O núcleo aquece os três. Leve-o no traje: ele acende cada farol na hora de montar."),
            interact("Monte e ative os três faróis em volta da Sementeira", "Ativar o farol", Site::Lighthouse1, 3.0f, 3)
                .at(0.350f, 0.800f).gives(Effect::LightBeacon),
            // O lugar verdadeiro e' o do ultimo farol aceso (last_beacon), e a noite mostra os tres de longe.
            defend("Defenda o último farol enquanto ele acorda", Site::Lighthouse3,
                   {{{Crawler, 5}}, {{Stalker, 3}, {Brute, 1}}, {{Alpha, 1}}}, 12.0f)
                .at(0.860f, 0.970f)
                .say(Lia, "O último farol fecha o triângulo. E acordou a vizinhança inteira. Não deixe encostarem nele.")
                .then(Helena, "Verde. Tem verde no chão. Eu trouxe um livro inteiro de botânica por otimismo."),
        }};
}

Mission guardian() {
    return {4, "O Guardião", "A porta da Sementeira tem dono.", true, "",
        {{"terraformacao", "Sementeira ligada"}},
        {
            go_to("Vá até a entrada da Sementeira", Site::Seeder, 55.0f)
                .at(0.300f, 0.500f)
                .say(Lia, "Sinal de três tons, forte. Alguma coisa responde quando você se aproxima."),
            boss("Derrote o Guardião", "O Guardião", Site::Seeder)
                .at(0.350f, 0.600f)
                .say(Lia, "O núcleo abre quando ele carrega. Espere e atire. As pétalas de pedra param o feixe."),
            interact("Ponha a Semente no coração da usina", "Pôr a Semente", Site::Seeder, 4.0f)
                .at(0.360f, 0.620f).gives(Effect::StartPlant)
                .say(Helena, "A porta abriu. Ele não guardava a usina de nós. Guardava para nós.")
                .then(Helena, "Eles não abandonaram Marte. Estavam esperando alguém terminar."),
            go_to("Saia e veja o planeta mudar", Site::None, 0.0f)
                .leaving(Site::Seeder, 32.0f).at(0.380f, 0.640f)
                .say(Lia, "Pressão subindo. Temperatura subindo. Saia daí e olhe para o céu."),
        }};
}

Mission first_rain() {
    return {4, "Primeira chuva", "Saia. Olhe para cima.", true, "",
        {{"capsula", "312 pessoas"}},
        {
            go_to("Volte para a base", Site::Panel, 14.0f)
                .at(0.460f, 0.660f)
                .say(Lia, "Volte para a base. Tenho uma ligação para fazer, e quero testemunha."),
            interact("Chame as cápsulas da Aurora pelo painel da eclusa", "Chamar as cápsulas", Site::Panel, 2.5f)
                .at(0.600f, 0.700f).gives(Effect::CallPods)
                .say(Lia, "Ar, água, chão firme. A lista fecha. Falta alguém com mãos apertar o botão.")
                .then(Lia, "Sinal enviado. Trezentas e doze cápsulas responderam. Nenhuma faltou."),
            go_to("Saia de perto da base e olhe para cima", Site::Post1, 8.0f)
                .leaving(Site::Base, 22.0f).at(0.700f, 0.745f)
                .say(Lia, "Comando, há água caindo do meu teto. Do lado de fora. Venha ver."),
            watch(30.0f).at(0.745f, 0.790f)
                .say(Helena, "Trezentas e doze luzes. Conta comigo.")
                .say(Lia, "Trezentas e doze. Conferi. Conferi de novo.")
                .say(Lia, "Bem-vindos a Marte. Tragam casaco."),
            make(StepKind::Credits, "", Site::None).at(0.780f, 0.880f).unsaved(),
        }};
}

}  // namespace

const std::vector<Mission>& missions() {
    static const std::vector<Mission> all = {
        impact(), breath(), black_box(), first_night(),
        voice_in_noise(), vesper(), breathe_deep(), under_sand(),
        great_thaw(), nest(), heart_of_fire(),
        three_beacons(), guardian(), first_rain(),
    };
    return all;
}

const char* site_name(Site s) {
    switch (s) {
        case Site::Base:        return "Base";
        case Site::Panel:       return "Painel da eclusa";
        case Site::Supplies:    return "Suprimentos";
        case Site::Lander:      return "Módulo de pouso";
        case Site::Weapon:      return "Caixa de emergência";
        case Site::Ice:         return "Cratera de gelo";
        case Site::Cargo:       return "Cápsula de carga";
        case Site::Aurora:      return "Destroço da Aurora";
        case Site::AuroraCrate: return "Caixa da Aurora";
        case Site::Post1: case Site::Post2: case Site::Post3: return "Poste do perímetro";
        case Site::Peak:        return "Pico";
        case Site::Vesper:      return "Posto Vésper";
        case Site::Fissure1: case Site::Fissure2: case Site::Fissure3: return "Fenda";
        case Site::Ruins:       return "Ruínas";
        case Site::FrozenLake:  return "Lago congelado";
        case Site::Nest:        return "Ninho";
        case Site::Volcano:     return "Vulcão";
        case Site::Lighthouse1: case Site::Lighthouse2: case Site::Lighthouse3: return "Farol";
        case Site::Seeder:      return "Sementeira";
        case Site::Obelisk1: case Site::Obelisk2: case Site::Obelisk3: return "Obelisco";
        case Site::VesperLab:   return "Laboratório";
        case Site::CoreStand:   return "Bancada dos faróis";
        default:                return "";
    }
}

const char* site_icon(Site s) {
    switch (s) {
        case Site::Aurora:      return "destroco";
        case Site::Lander:      return "capsula";
        case Site::Ice:         return "gelo";
        case Site::Post1: case Site::Post2: case Site::Post3: case Site::CoreStand: return "farol";
        case Site::Lighthouse1: case Site::Lighthouse2: case Site::Lighthouse3: return "farol";
        case Site::Peak:        return "antena";
        case Site::Vesper: case Site::VesperLab: return "posto";
        case Site::Fissure1: case Site::Fissure2: case Site::Fissure3: return "fenda";
        case Site::Ruins: case Site::Obelisk1: case Site::Obelisk2: case Site::Obelisk3: return "obelisco";
        case Site::Nest:        return "ninho";
        case Site::Volcano:     return "vulcao";
        case Site::FrozenLake:  return "gelo";
        case Site::Seeder:      return "semente";
        default:                return "ir_ate";
    }
}

float site_top(Site s) {
    switch (s) {
        case Site::Panel: case Site::VesperLab: case Site::AuroraCrate: case Site::Aurora: case Site::Cargo: return 1.7f;
        case Site::Supplies: case Site::Weapon: return 1.0f;
        case Site::Ruins: return 2.8f;
        case Site::Lander: case Site::FrozenLake: case Site::Volcano: return 3.5f;
        case Site::Obelisk1: case Site::Obelisk2: case Site::Obelisk3: case Site::Post1: case Site::Post2: case Site::Post3: return 4.8f;
        case Site::Peak: case Site::Vesper: return 6.2f;
        case Site::CoreStand: return 2.2f;
        case Site::Lighthouse1: case Site::Lighthouse2: case Site::Lighthouse3: return 9.0f;
        case Site::Seeder: return 26.0f;
        default: return 0.0f;
    }
}

}  // namespace campaign
