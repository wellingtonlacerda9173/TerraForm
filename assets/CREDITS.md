# Creditos dos assets de cenario

Gerado por `tools/assets/build_environment.py`. Arquivos processados (cor, escala, LOD, atlas).

| Arquivo final | Nome original | Autor | URL | Licenca |
|---|---|---|---|---|
| textures/terrain/regolith_albedo.jpg, _nrh.png | red_laterite_soil_stones | Amal Kumar | https://polyhaven.com/a/red_laterite_soil_stones | CC0 1.0 |
| textures/terrain/sand_albedo.jpg, _nrh.png | aerial_beach_01 | Rob Tuytel | https://polyhaven.com/a/aerial_beach_01 | CC0 1.0 |
| textures/terrain/dirt_albedo.jpg, _nrh.png | red_dirt_mud_01 | Rob Tuytel | https://polyhaven.com/a/red_dirt_mud_01 | CC0 1.0 |
| textures/terrain/rock_albedo.jpg, _nrh.png | rock_face_03 | Dario Barresi, Rico Cilliers | https://polyhaven.com/a/rock_face_03 | CC0 1.0 |
| textures/terrain/gravel_albedo.jpg, _nrh.png | gray_rocks | Dimitrios Savva | https://polyhaven.com/a/gray_rocks | CC0 1.0 |
| textures/terrain/basalt_albedo.jpg, _nrh.png | gerado por codigo (synth.py) | projeto TerraForm | - | CC0 1.0 |
| textures/terrain/snow_albedo.jpg, _nrh.png | gerado por codigo (synth.py) | projeto TerraForm | - | CC0 1.0 |
| textures/terrain/ice_albedo.jpg, _nrh.png | gerado por codigo (synth.py) | projeto TerraForm | - | CC0 1.0 |
| textures/terrain/grass_albedo.jpg, _nrh.png | Ground037 | ambientCG (Lennart Demes) | https://ambientcg.com/view?id=Ground037 | CC0 1.0 |
| textures/terrain/mud_albedo.jpg, _nrh.png | brown_mud_02 | Rob Tuytel | https://polyhaven.com/a/brown_mud_02 | CC0 1.0 |
| textures/build/panel_white_albedo.jpg, _nrh.png | gerado por codigo (synth.py) | projeto TerraForm | - | CC0 1.0 |
| textures/build/panel_dark_albedo.jpg, _nrh.png | metal_plate_02 | Rob Tuytel | https://polyhaven.com/a/metal_plate_02 | CC0 1.0 |
| textures/build/concrete_albedo.jpg, _nrh.png | brushed_concrete | Dario Barresi, Dimitrios Savva | https://polyhaven.com/a/brushed_concrete | CC0 1.0 |
| models/props/boulder_01.glb | namaqualand_boulder_03 | Jenelle van Heerden, Dario Barresi | https://polyhaven.com/a/namaqualand_boulder_03 | CC0 1.0 |
| models/props/boulder_02.glb | namaqualand_boulder_04 | Jenelle van Heerden | https://polyhaven.com/a/namaqualand_boulder_04 | CC0 1.0 |
| models/props/boulder_03.glb | boulder_01 | Rico Cilliers | https://polyhaven.com/a/boulder_01 | CC0 1.0 |
| models/props/boulder_04.glb | moon_rock_04 | Greg Zaal, Rico Cilliers, Jenelle van Heerden | https://polyhaven.com/a/moon_rock_04 | CC0 1.0 |
| models/props/boulder_05.glb | namaqualand_boulder_05 | Jenelle van Heerden, Dario Barresi | https://polyhaven.com/a/namaqualand_boulder_05 | CC0 1.0 |
| models/props/boulder_06.glb | namaqualand_boulder_06 | Greg Zaal, Jenelle van Heerden | https://polyhaven.com/a/namaqualand_boulder_06 | CC0 1.0 |
| models/props/stone_01.glb | moon_rock_01 | Greg Zaal, Rico Cilliers, Jenelle van Heerden, Dario Barresi | https://polyhaven.com/a/moon_rock_01 | CC0 1.0 |
| models/props/stone_02.glb | moon_rock_03 | Greg Zaal, Rico Cilliers, Jenelle van Heerden | https://polyhaven.com/a/moon_rock_03 | CC0 1.0 |
| models/props/stone_03.glb | moon_rock_06 | Greg Zaal, Jenelle van Heerden, Rico Cilliers | https://polyhaven.com/a/moon_rock_06 | CC0 1.0 |
| models/props/stone_04.glb | rock_07 | Jenelle van Heerden | https://polyhaven.com/a/rock_07 | CC0 1.0 |
| models/props/stone_05.glb | rock_09 | Jenelle van Heerden | https://polyhaven.com/a/rock_09 | CC0 1.0 |
| models/props/stone_06.glb | stone_01 | Dario Barresi, Rico Cilliers | https://polyhaven.com/a/stone_01 | CC0 1.0 |
| models/plants/*.glb, textures/plants/leaves.png | gerado por codigo (tools/plantas) | projeto TerraForm | - | CC0 1.0 |

## Bibliotecas

### Jolt Physics 5.7.0

https://github.com/jrouwe/JoltPhysics, licenca MIT. Compilada junto do jogo (src/physics/).

    Copyright 2021 Jorrit Rouwe
    
    Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:
    
    The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
    
    THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

## Vozes

As falas do radio da campanha (`sounds/voz/*.ogg`) sao sinteticas. Ninguem as gravou, e nenhuma imita uma pessoa de
proposito: o timbre de cada personagem e' uma mistura das vozes que vem com o modelo. Geradas sem rede por
`tools/audio/voz.py`; o modelo nao faz parte do jogo nem deste repositorio.

| O que | Autor | URL | Licenca |
|---|---|---|---|
| Modelo de voz Kokoro-82M v1.0 | hexgrad | https://huggingface.co/hexgrad/Kokoro-82M | Apache 2.0 |
| O mesmo modelo em ONNX, usado na geracao | onnx-community | https://huggingface.co/onnx-community/Kokoro-82M-v1.0-ONNX | Apache 2.0 |

O treino do Kokoro inclui audio CC BY de Koniwa (https://github.com/koniwa/koniwa, 3.0) e SIWIS
(https://datashare.ed.ac.uk/handle/10283/2353, 4.0).
