# Gera assets/icon.ico - o "planeta partido" de TERRAFORMA.
#
# O icone conta o arco do jogo num simbolo so': o mesmo mundo, arido e vermelho de um lado,
# ja vivo e azul-esverdeado do outro, com o terminador no meio. Foi escolhido por sobreviver a
# 16x16 - naquele tamanho sobra uma forma (disco) e duas cores, que e' exatamente o minimo que
# um icone precisa para ser reconhecido numa barra de tarefas.
#
# Desenhado por pixel a 4x e reduzido com interpolacao de alta qualidade: e' o jeito mais simples
# de conseguir borda suave sem depender de biblioteca de desenho vetorial.
#
# Rodar: powershell -ExecutionPolicy Bypass -File tools\make_icon.ps1

Add-Type -AssemblyName System.Drawing

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$outDir = Join-Path $root "assets"
if (-not (Test-Path $outDir)) { New-Item -ItemType Directory -Force -Path $outDir | Out-Null }

function New-PlanetBitmap([int]$size) {
    $ss = 4                      # supersampling
    $n = $size * $ss
    $bmp = New-Object System.Drawing.Bitmap $n, $n, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)

    $cx = ($n - 1) / 2.0
    $cy = ($n - 1) / 2.0
    $r  = $n * 0.46              # deixa uma margem: icone colado na borda fica apertado na barra

    # Bloqueio de bits para nao pagar SetPixel n^2 vezes
    $rect = New-Object System.Drawing.Rectangle 0, 0, $n, $n
    $data = $bmp.LockBits($rect, [System.Drawing.Imaging.ImageLockMode]::WriteOnly, $bmp.PixelFormat)
    $stride = $data.Stride
    $buf = New-Object byte[] ($stride * $n)

    for ($y = 0; $y -lt $n; $y++) {
        for ($x = 0; $x -lt $n; $x++) {
            $dx = $x - $cx
            $dy = $y - $cy
            $d = [Math]::Sqrt($dx * $dx + $dy * $dy)

            $o = $y * $stride + $x * 4
            if ($d -gt $r) { continue }   # fora do disco: transparente (buffer ja e' zero)

            # Normalizado -1..1 no eixo horizontal do disco
            $u = $dx / $r
            $v = $dy / $r

            # Terminador ESTREITO, quase um corte limpo. Duas tentativas antes desta erraram e vale
            # registrar por que: uma banda de mistura larga passa por um meio-termo oliva entre o
            # vermelho e o verde, e esse meio-termo le como uma RACHADURA no disco, nao como uma
            # transicao. E "mosqueado" por somas de seno, que eu tentei para dar textura de planeta,
            # produziu uma trama diagonal regular com cara de tecido - pior que o gradiente limpo.
            # O conceito escolhido e' "planeta partido": dois hemisferios do MESMO mundo encostando.
            # Um corte limpo diz isso; um degrade diz "gradiente".
            $t = [Math]::Max(0.0, [Math]::Min(1.0, ($u + 0.035) / 0.07))
            $t = $t * $t * (3.0 - 2.0 * $t)      # smoothstep, so' para nao serrilhar

            # Lado arido (vermelho marciano) e lado vivo (verde-azulado).
            $ar = 201.0; $ag = 86.0;  $ab = 44.0
            $br = 42.0;  $bg = 176.0; $bb = 130.0

            $cr = $ar + ($br - $ar) * $t
            $cg = $ag + ($bg - $ag) * $t
            $cb = $ab + ($bb - $ab) * $t

            # Sombreado esferico: luz vindo de cima-esquerda. Sem isto o disco le como um circulo
            # chapado, nao como um planeta.
            $lx = -0.45; $ly = -0.55
            $lz = [Math]::Sqrt([Math]::Max(0.0, 1.0 - $lx * $lx - $ly * $ly))
            $nz = [Math]::Sqrt([Math]::Max(0.0, 1.0 - $u * $u - $v * $v))
            $lambert = [Math]::Max(0.0, $u * $lx + $v * $ly + $nz * $lz)
            $shade = 0.42 + 0.72 * $lambert

            $cr = $cr * $shade
            $cg = $cg * $shade
            $cb = $cb * $shade

            # Aro de atmosfera: so' no lado ja terraformado, e so' na borda.
            $edge = [Math]::Max(0.0, ($d / $r - 0.80) / 0.20)
            if ($t -gt 0.45) {
                $glow = $edge * $edge * 150.0 * $t
                $cr += $glow * 0.45
                $cg += $glow * 0.95
                $cb += $glow * 0.90
            }

            $buf[$o + 0] = [byte][Math]::Min(255.0, [Math]::Max(0.0, $cb))   # B
            $buf[$o + 1] = [byte][Math]::Min(255.0, [Math]::Max(0.0, $cg))   # G
            $buf[$o + 2] = [byte][Math]::Min(255.0, [Math]::Max(0.0, $cr))   # R
            $buf[$o + 3] = 255                                               # A
        }
    }

    [System.Runtime.InteropServices.Marshal]::Copy($buf, 0, $data.Scan0, $buf.Length)
    $bmp.UnlockBits($data)

    # Reducao com AA
    $out = New-Object System.Drawing.Bitmap $size, $size, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($out)
    $g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
    $g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
    $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::HighQuality
    $g.Clear([System.Drawing.Color]::Transparent)
    $g.DrawImage($bmp, (New-Object System.Drawing.Rectangle 0, 0, $size, $size))
    $g.Dispose()
    $bmp.Dispose()
    return $out
}

# Tamanhos que o Windows realmente usa: 16 (lista/barra), 32 (atalho), 48 (icones medios),
# 256 (visualizacao grande e a Steam). Mais que isso so' engorda o exe.
$sizes = @(16, 32, 48, 256)
$pngs = @()
foreach ($s in $sizes) {
    $bmp = New-PlanetBitmap $s
    $ms = New-Object System.IO.MemoryStream
    $bmp.Save($ms, [System.Drawing.Imaging.ImageFormat]::Png)
    $pngs += ,@($s, $ms.ToArray())
    # PNG solto tambem, util para a pagina da Steam e para conferir o desenho
    $bmp.Save((Join-Path $outDir ("icon_{0}.png" -f $s)), [System.Drawing.Imaging.ImageFormat]::Png)
    $ms.Dispose(); $bmp.Dispose()
}

# ---- Monta o .ico ----
# Formato: ICONDIR (6 bytes) + N x ICONDIRENTRY (16 bytes) + os dados de cada imagem.
# As imagens vao como PNG, aceito pelo Windows desde o Vista - evita ter de montar DIB de cabeca
# para baixo com mascara AND, que e' onde este tipo de script costuma errar.
$out = New-Object System.IO.MemoryStream
$bw = New-Object System.IO.BinaryWriter $out
$bw.Write([UInt16]0)                 # reservado
$bw.Write([UInt16]1)                 # tipo 1 = icone
$bw.Write([UInt16]$pngs.Count)

$offset = 6 + 16 * $pngs.Count
foreach ($p in $pngs) {
    $s = $p[0]; $bytes = $p[1]
    $bw.Write([byte]($(if ($s -ge 256) { 0 } else { $s })))   # 0 significa 256
    $bw.Write([byte]($(if ($s -ge 256) { 0 } else { $s })))
    $bw.Write([byte]0)               # cores da paleta (0 = truecolor)
    $bw.Write([byte]0)               # reservado
    $bw.Write([UInt16]1)             # planos
    $bw.Write([UInt16]32)            # bits por pixel
    $bw.Write([UInt32]$bytes.Length)
    $bw.Write([UInt32]$offset)
    $offset += $bytes.Length
}
foreach ($p in $pngs) { $bw.Write($p[1]) }
$bw.Flush()

$icoPath = Join-Path $outDir "icon.ico"
[System.IO.File]::WriteAllBytes($icoPath, $out.ToArray())
$bw.Dispose(); $out.Dispose()

$len = (Get-Item $icoPath).Length
Write-Output ("icon.ico gerado: {0} bytes, {1} tamanhos ({2})" -f $len, $pngs.Count, ($sizes -join ", "))
