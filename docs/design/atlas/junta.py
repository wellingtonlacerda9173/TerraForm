# Junta os icones novos (novos.png, novos.json) ao atlas do jogo, no fim, sem mexer nos que ja existem.
# Uso, na raiz do repositorio: python docs/design/atlas/junta.py        Rodar de novo so atualiza os mesmos.
import json
from pathlib import Path
from PIL import Image

AQUI, JOGO = Path(__file__).parent, Path(__file__).parents[3] / "assets" / "ui"
atlas = json.loads((JOGO / "icons.json").read_text(encoding="utf-8"))
novos = json.loads((AQUI / "novos.json").read_text(encoding="utf-8"))
CELULA, COLUNAS = atlas["celula"], atlas["colunas"]
icones = atlas["icones"]
livre = max(linha * COLUNAS + coluna for coluna, linha in icones.values()) + 1
for nome in novos["icones"]:
    if nome not in icones:
        icones[nome] = [livre % COLUNAS, livre // COLUNAS]
        livre += 1
atlas["linhas"] = (livre + COLUNAS - 1) // COLUNAS

velha = Image.open(JOGO / "icons.png").convert("RGBA")
folha = Image.new("RGBA", (COLUNAS * CELULA, atlas["linhas"] * CELULA), (255, 255, 255, 0))
folha.paste(velha, (0, 0))
origem = Image.open(AQUI / "novos.png").convert("RGBA")
for nome, (c, l) in novos["icones"].items():
    recorte = origem.crop((c * CELULA, l * CELULA, (c + 1) * CELULA, (l + 1) * CELULA))
    folha.paste(recorte, tuple(v * CELULA for v in icones[nome]))
folha.save(JOGO / "icons.png", optimize=True)

linhas = ",\n".join(f'    "{nome}": [{c}, {l}]' for nome, (c, l) in icones.items())
cabeca = "".join(f'  "{k}": {json.dumps(atlas[k])},\n' for k in ("imagem", "celula", "colunas", "linhas"))
(JOGO / "icons.json").write_text("{\n" + cabeca + '  "icones": {\n' + linhas + "\n  }\n}\n", encoding="utf-8", newline="\n")
print(f"{len(icones)} icones, {atlas['linhas']} linhas")
