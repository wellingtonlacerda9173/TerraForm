"""O que a voz diz e quem diz. Fala sem nada especial e' lida como esta' na tela e nao aparece aqui."""

# Texto da tela -> texto falado: numero por extenso e no genero certo, botao que so' a tela sabe qual e'.
# A chave e' a fala exata do codigo; se ela mudar la', `voz.py --conferir` acusa a linha orfa.
FALADO = {
    "A Aurora se partiu em órbita. Lá em cima, 312 pessoas ainda dormem.":
        "A Aurora se partiu em órbita. Lá em cima, trezentas e doze pessoas ainda dormem.",
    "Os 312 continuam lá em cima. Cada módulo que você erguer compra tempo para eles.":
        "Os trezentos e doze continuam lá em cima. Cada módulo que você erguer compra tempo para eles.",
    "{mirar} mira, {usar} atira.":
        "Um botão mira, o outro atira.",
    "Aperte {construir}, escolha o Painel solar e confirme. Os braços da base fazem o resto.":
        "Abra a construção, escolha o painel solar e confirme. Os braços da base fazem o resto.",
    "Projeto liberado: Extrator de água. Aperte {construir} em qualquer lugar perto da base.":
        "Projeto liberado: extrator de água. Construa em qualquer lugar perto da base.",
    "Andar às cegas não ajuda. O scanner aponta o sinal: {scanner}.":
        "Andar às cegas não ajuda. Use o scanner: ele aponta o sinal.",
    "Corredor da ala C. Vinte e seis cápsulas. Todas saíram antes da queda. Eu conferi.":
        "Corredor da ala cê. Vinte e seis cápsulas. Todas saíram antes da queda. Eu conferi.",
}

# Vale em qualquer fala. O que sobrar de algarismo, chave ou simbolo depois disto faz a ferramenta parar.
SIGLAS = (("LIA", "Lia"), ("Mk III", "Mark três"), ("Mk II", "Mark dois"))

# Palavra que o espeak acentua errado -> grafia que sai certa. So' a sintese ve'.
PRONUNCIA = {"scanner": "escâner"}

# `timbre` diz de quem e' a voz e `prosodia`, como ela entoa: misturas de vozes do Kokoro. `tom` em semitons.
# pf_dora e' a unica mulher brasileira do modelo: as outras pegam dela a entoacao, que e' onde mora o sotaque, e trazem outro timbre.
VOZES = {
    "lia": dict(timbre={"pf_dora": 1}, prosodia={"pf_dora": 1}, ritmo=0.95, radio="sistema"),
    "helena": dict(timbre={"af_bella": 1}, prosodia={"pf_dora": 0.7, "af_bella": 0.3}, ritmo=1.0, radio="capacete"),
    "piloto": dict(timbre={"pm_alex": 1}, prosodia={"pm_alex": 1}, ritmo=1.0, radio="antiga"),
    "oficial": dict(timbre={"bf_emma": 1}, prosodia={"pf_dora": 1}, ritmo=1.0, radio="antiga"),
    "comandante": dict(timbre={"pm_santa": 1}, prosodia={"pm_santa": 1}, ritmo=1.0, radio="antiga"),
}

# Quem fala em cada gravacao da Aurora. Fala nova sem dono para a ferramenta.
AURORA = {
    "Aurora, quatro e onze. Órbita estável. O café continua péssimo.": "piloto",
    "Comandante, há um sinal na superfície. Não é da base. Vem de baixo dela.": "oficial",
    "Pulso! Perdemos a espinha da nave, perdemos a…": "comandante",
    "…repetindo o sinal captado. Três tons, pausa, três tons.": "oficial",
}

# Ajuste de uma fala so', quando a leitura comum nao convenceu: `ritmo` multiplica o da voz; `dita` e' a pontuacao que
# a sintese recebe no lugar do texto falado.
TOMADAS = {}
