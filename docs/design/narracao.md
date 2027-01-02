# Narração

As falas do rádio da campanha têm voz. As gravações ficam em `assets/sounds/voz`, feitas por `tools/audio/voz.py` a partir
das falas do código (`say`, `then` e `Voice::` em `src/`, menos as cenas de verificação `verify_*.cpp`). Dicas e avisos de
tela não são narrados.

## Como o jogo acha o arquivo

`<voz>_<hash>.ogg`, com voz `lia`, `helena` ou `aurora` e o hash FNV-1a de 64 bits dos bytes UTF-8 da fala exata
(`Line::text`, com as chaves de `{botão}`), em 16 dígitos hexadecimais minúsculos:

```
h = 0xcbf29ce484222325
para cada byte:  h = (h xor byte) * 0x100000001b3     (em 64 bits sem sinal)
```

Mudar uma vírgula da fala muda o arquivo. Fala sem gravação fica só com a legenda, e `voz.py --conferir` acusa o que
falta e o que sobra.

`falas.json` traz, para cada fala: `voz`, `texto` (o da tela), `falado` (o que se ouve), `arquivo` e `segundos`.

## Como ela toca

Uma fala por vez, num canal só dela (`src/audio/narrator.h`). A nova corta a anterior com uma saída curta, e a música
abaixa pela duração da gravação.

- **Rádio:** a fala entra logo depois do toque do comunicador, e a legenda fica o maior entre o tempo de ler e a gravação.
- **Cena:** termina o que o rádio vinha dizendo, e cada fala espera a gravação dela. Pular a cena corta a voz.
- **Pausa, mapa, construção, morte e escolha:** voz e legenda param no mesmo ponto e continuam dali.
- **Opções, aba Áudio:** "Narração" e "Volume da narração". Desligada, a legenda segue pelo tempo de ler.

`tests/test_voz.cpp` cobra tudo isso e reprova fala sem gravação, gravação sobrando e duração diferente da lista.

## Formato

Vorbis mono, 24 kHz, -18 LUFS ± 0,5 com pico até -1,5 dB. O volume é medido como nos outros sons do jogo: mono conta nos
dois lados, que é como ele toca. Um medidor que trate o arquivo como um canal só marca 3 dB a menos.

O rádio já está no arquivo: capacete para Helena, uma cópia quase junta da própria voz para LIA (ela não tem garganta) e
fita antiga para a Aurora. O jogo só precisa tocar.

## Fala nova ou mudada

1. Escreva a fala no código.
2. Se ela tem algarismo, símbolo ou `{botão}`, ponha a versão falada em `FALADO` (`tools/audio/voz_falas.py`). A
   ferramenta para e diz qual falta. Fala da Aurora ganha dono em `AURORA`.
3. `python -I tools/audio/voz.py <pasta do Kokoro> --ouvir <pasta do Whisper>` grava o que falta e transcreve tudo. Abaixo
   de 90% de palavras certas, ajuste a pontuação ou o ritmo daquela fala em `TOMADAS` e refaça com `--so`.
4. `python tools/audio/voz.py --conferir`.

O modelo não mora no repositório: endereço em `voz.py`, licença em `assets/CREDITS.md`.
