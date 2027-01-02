"""Grava as falas do radio da campanha em assets/sounds/voz e confere o que esta' la'.

    python voz.py --conferir                                      falha se faltar, sobrar ou envelhecer arquivo
    python -I voz.py <pasta do Kokoro> [--ouvir <pasta do Whisper>] [--so <expressao regular>]

O segundo jeito grava so' as falas que faltam ou mudaram; com --so, refaz as que casam com a expressao. Com --ouvir, o Whisper
transcreve cada arquivo gravado e sai a tabela de acertos, a pior primeiro. A pasta do Kokoro tem model.onnx, tokenizer.json e voices/*.bin de
https://huggingface.co/onnx-community/Kokoro-82M-v1.0-ONNX. Pacotes em voz_requirements.txt.

O nome do arquivo e' <voz>_<hash>.ogg: voz e' lia, helena ou aurora, e o hash e' o FNV-1a de 64 bits, em 16 digitos hexadecimais
minusculos, dos bytes UTF-8 da fala exata do codigo (Line::text), com as chaves de {botao}. O jogo acha a gravacao pela mesma conta.
"""
import argparse
import json
import pathlib
import re
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from voz_falas import AURORA, FALADO, PRONUNCIA, SIGLAS, TOMADAS, VOZES

RAIZ = pathlib.Path(__file__).resolve().parents[2]
PASTA = RAIZ / "assets/sounds/voz"
LISTA = PASTA / "falas.json"

CADEIA = r'"(?:[^"\\]|\\.)*"'
FALA = re.compile(rf"(?:\.(?:say|then)\(|Voice::)\s*(Lia|Helena|Aurora)\s*,\s*((?:{CADEIA}\s*)+)")
MENCAO = re.compile(r"\.(?:say|then)\(\s*(?:Lia|Helena|Aurora)\b|\{\s*(?:campaign::)?Voice::(?:Lia|Helena|Aurora)\s*,")


def fnv1a(texto):
    h = 0xCBF29CE484222325
    for byte in texto.encode("utf8"):
        h = (h ^ byte) * 0x100000001B3 & 0xFFFFFFFFFFFFFFFF
    return f"{h:016x}"


def falas_do_codigo():
    """[(voz, texto)] na ordem em que aparecem. As cenas de verificacao (verify_*) repetem falas e ficam de fora."""
    achadas = {}
    for arquivo in sorted((RAIZ / "src").rglob("*")):
        if arquivo.suffix not in (".cpp", ".h") or arquivo.name.startswith("verify_"):
            continue
        codigo = re.sub(rf"({CADEIA})|//[^\n]*|/\*.*?\*/", lambda m: m[1] or " ", arquivo.read_text(encoding="utf8"), flags=re.S)
        falas = FALA.findall(codigo)
        if len(falas) != len(MENCAO.findall(codigo)):
            raise SystemExit(f"{arquivo.name}: ha' fala que nao e' texto fixo; a gravacao depende do texto exato")
        for voz, cadeias in falas:
            texto = "".join(json.loads(c) for c in re.findall(CADEIA, cadeias))
            achadas.setdefault((voz.lower(), texto))
    return list(achadas)


def falado(texto):
    dito = FALADO.get(texto, texto)
    for sigla, por_extenso in SIGLAS:
        dito = re.sub(rf"\b{sigla}\b", por_extenso, dito)
    if re.search(r"[^A-Za-zÀ-ü\s.,:;!?…-]|[A-Z]{2}", dito):
        raise SystemExit(f"falta a versao falada em voz_falas.py: {texto}")
    return dito


def roteiro():
    falas = falas_do_codigo()
    textos = {texto for _, texto in falas}
    orfas = [t for tabela in (FALADO, AURORA, TOMADAS) for t in tabela if t not in textos]
    if orfas:
        raise SystemExit("voz_falas.py cita fala que nao esta' no codigo: " + " / ".join(orfas))
    sem_dono = [t for voz, t in falas if voz == "aurora" and t not in AURORA]
    if sem_dono:
        raise SystemExit("gravacao da Aurora sem dono em voz_falas.py: " + " / ".join(sem_dono))
    feito = [dict(voz=voz, texto=texto, falado=falado(texto), arquivo=f"{voz}_{fnv1a(texto)}.ogg") for voz, texto in falas]
    if len({f["arquivo"] for f in feito}) != len(feito):
        raise SystemExit("duas falas com o mesmo hash")
    return feito


def lista_gravada():
    return {f["arquivo"]: f for f in json.loads(LISTA.read_text(encoding="utf8"))} if LISTA.exists() else {}


def anotar(falas, gravadas):
    """Na ordem do codigo. Chamada a cada fala: se a gravacao for interrompida, o que ja' saiu vale."""
    prontas = [gravadas[f["arquivo"]] for f in falas if f["arquivo"] in gravadas]
    LISTA.write_text(json.dumps(prontas, ensure_ascii=False, indent=1) + "\n", encoding="utf8", newline="\n")


def em_dia(fala, gravadas):
    """A gravacao existe e foi feita com o texto falado de hoje."""
    antes = gravadas.get(fala["arquivo"])
    return bool(antes) and (PASTA / fala["arquivo"]).exists() and all(antes[c] == fala[c] for c in ("voz", "texto", "falado"))


def conferir(falas):
    gravadas, problemas = lista_gravada(), []
    esperados = {f["arquivo"] for f in falas}
    for f in falas:
        if not em_dia(f, gravadas):
            problemas.append(f"falta gravar {f['arquivo']}: {f['texto']}")
    for arquivo in sorted({p.name for p in PASTA.glob("*") if p != LISTA} | set(gravadas)):
        if arquivo not in esperados:
            problemas.append(f"sobra {arquivo}: {gravadas.get(arquivo, {}).get('texto', 'fora de falas.json')}")
    print(*problemas, f"{len(falas)} falas, {len(problemas)} problema(s)", sep="\n")
    return 1 if problemas else 0


def gravar(falas, kokoro, escolhidas):
    import voz_estudio
    gravadas, locutor, ruins = lista_gravada(), voz_estudio.Locutor(kokoro), 0
    PASTA.mkdir(parents=True, exist_ok=True)
    for f in falas:
        if f not in escolhidas:
            continue
        voz, tomada = VOZES[AURORA.get(f["texto"], f["voz"])], TOMADAS.get(f["texto"], {})
        dito = tomada.get("dita", f["falado"])
        for palavra, grafia in PRONUNCIA.items():
            dito = re.sub(rf"\b{palavra}\b", grafia, dito)
        m = voz_estudio.gravar(locutor, PASTA / f["arquivo"], dito, voz, voz["ritmo"] * tomada.get("ritmo", 1.0),
                               int(fnv1a(f["texto"]), 16), f["falado"].endswith("…"))
        falhas = voz_estudio.defeitos(m)
        ruins += bool(falhas)
        gravadas[f["arquivo"]] = dict(f, segundos=round(m["segundos"], 2))
        anotar(falas, gravadas)
        print(f"{f['arquivo']}  {m['segundos']:5.2f}s  {m['lufs']:6.1f} LUFS  pico {m['pico']:5.1f}  {f['falado'][:60]}"
              f"{'  << ' + ', '.join(falhas) if falhas else ''}", flush=True)
    for sobra in PASTA.glob("*.ogg"):
        if sobra.name not in {f["arquivo"] for f in falas}:
            sobra.unlink()
    anotar(falas, gravadas)
    return ruins


def ouvir(escolhidas, whisper):
    import voz_escuta
    import voz_estudio
    ouvinte, notas = voz_escuta.Ouvinte(whisper), []
    for f in escolhidas:
        ouvido = ouvinte.ouvir(voz_estudio.ler(PASTA / f["arquivo"]), voz_estudio.TAXA)
        notas.append((voz_escuta.acerto(f["falado"], ouvido), f, ouvido))
        print(f"{len(notas)}/{len(escolhidas)}  {100 * notas[-1][0]:4.0f}%  {ouvido}", flush=True)
    for nota, f, ouvido in sorted(notas, key=lambda n: n[0]):
        print(f"{100 * nota:4.0f}%  {f['arquivo']}  {f['falado']}" + (f"\n       ouvido: {ouvido}" if nota < 1 else ""))
    print(f"media {100 * sum(n[0] for n in notas) / len(notas):.1f}%, {sum(n[0] < 0.9 for n in notas)} abaixo de 90%")
    return sum(n[0] < 0.9 for n in notas)


def main():
    sys.stdout.reconfigure(encoding="utf8")
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("kokoro", type=pathlib.Path, nargs="?")
    p.add_argument("--conferir", action="store_true")
    p.add_argument("--ouvir", type=pathlib.Path, metavar="WHISPER")
    p.add_argument("--so", metavar="EXPRESSAO")
    a = p.parse_args()
    falas = roteiro()
    if a.conferir or not a.kokoro:
        return conferir(falas)
    # O modelo vem da rede: isolado, nada que esteja na pasta dele ou na corrente e' importado.
    if not sys.flags.isolated:
        raise SystemExit("rode com python -I")
    gravadas = lista_gravada()
    escolhidas = [f for f in falas if (re.search(a.so, f"{f['arquivo']} {f['texto']}") if a.so else not em_dia(f, gravadas))]
    ruins = gravar(falas, a.kokoro, escolhidas)
    if a.ouvir:
        ruins += ouvir(falas if not a.so else escolhidas, a.ouvir)
    return 1 if conferir(falas) or ruins else 0


if __name__ == "__main__":
    sys.exit(main())
