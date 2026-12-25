<#  Rendert Roboto (Apache-Lizenz 2.0) zu geglaetteten Bitmap-Schriften in schrift_daten.c.
    Nur noetig, wenn sich Groessen oder Zeichenvorrat aendern. #>
param([Parameter(Mandatory)][string]$Ordner)      # enthaelt Roboto-Regular.ttf und Roboto-Medium.ttf
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$text = @(0x20..0x7e) + @(0xa0..0x17f) + @(0x386..0x3ce) + @(0x400..0x45f) +
    @(0x2013, 0x2014, 0x2018, 0x2019, 0x201a, 0x201c, 0x201d, 0x201e, 0x2022, 0x2026, 0x20ac) | Sort-Object
$uhr = @(0x20) + @(0x2d) + @(0x30..0x3a)
$schriften = @(
    @{ n = 'klein'; d = 'Roboto-Regular.ttf'; g = 17; z = $text }
    @{ n = 'menue'; d = 'Roboto-Medium.ttf'; g = 19; z = $text }
    @{ n = 'titel'; d = 'Roboto-Medium.ttf'; g = 28; z = $text }
    @{ n = 'uhr'; d = 'Roboto-Medium.ttf'; g = 92; z = $uhr }
)
$sb = [Text.StringBuilder]::new()
[void]$sb.Append("/* Erzeugt von schrift-erzeugen.ps1 aus Roboto, (c) Google, Apache-Lizenz 2.0. Nicht von Hand aendern. */`n#include `"schrift.h`"`n")
$fmt = [Drawing.StringFormat]::new([Drawing.StringFormat]::GenericTypographic)
$fmt.FormatFlags = $fmt.FormatFlags -bor [Drawing.StringFormatFlags]::MeasureTrailingSpaces
foreach ($s in $schriften) {
    $pfc = [Drawing.Text.PrivateFontCollection]::new()
    $pfc.AddFontFile((Resolve-Path (Join-Path $Ordner $s.d)))
    $fam = $pfc.Families[0]
    $stil = @('Regular', 'Bold') | Where-Object { $fam.IsStyleAvailable($_) } | Select-Object -First 1
    $font = [Drawing.Font]::new($fam, $s.g, [Drawing.FontStyle]$stil, [Drawing.GraphicsUnit]::Pixel)
    $em = $fam.GetEmHeight($stil)
    $auf = [int][Math]::Round($s.g * $fam.GetCellAscent($stil) / $em)
    $hoehe = [int][Math]::Ceiling($s.g * ($fam.GetCellAscent($stil) + $fam.GetCellDescent($stil)) / $em)
    $w = $s.g * 2 + 8; $h = $hoehe + 8
    $bmp = [Drawing.Bitmap]::new($w, $h)
    $gr = [Drawing.Graphics]::FromImage($bmp)
    $gr.TextRenderingHint = 'AntiAlias'
    $punkte = [Collections.Generic.List[byte]]::new(); $tab = [Collections.Generic.List[string]]::new()
    $puf = [byte[]]::new($w * 4 * $h)
    foreach ($c in $s.z) {
        $t = [string][char]$c
        $vor = [int][Math]::Round($gr.MeasureString($t, $font, [Drawing.PointF]::Empty, $fmt).Width)
        $gr.Clear([Drawing.Color]::Black)
        $gr.DrawString($t, $font, [Drawing.Brushes]::White, 4, 0, $fmt)
        $l = $bmp.LockBits([Drawing.Rectangle]::new(0, 0, $w, $h), 'ReadOnly', 'Format32bppArgb')
        [Runtime.InteropServices.Marshal]::Copy($l.Scan0, $puf, 0, $puf.Length); $bmp.UnlockBits($l)
        $x0 = $w; $x1 = -1; $y0 = $h; $y1 = -1
        for ($y = 0; $y -lt $h; $y++) { for ($x = 0; $x -lt $w; $x++) { if ($puf[($y * $w + $x) * 4] -ge 8) {
            if ($x -lt $x0) { $x0 = $x }; if ($x -gt $x1) { $x1 = $x }; if ($y -lt $y0) { $y0 = $y }; $y1 = $y } } }
        $b = 0; $hh = 0; $pos = $punkte.Count
        if ($x1 -ge 0) {
            $b = $x1 - $x0 + 1; $hh = $y1 - $y0 + 1
            for ($y = $y0; $y -le $y1; $y++) { for ($x = $x0; $x -le $x1; $x += 2) {
                $a = $puf[($y * $w + $x) * 4] -shr 4
                $e = if ($x + 1 -le $x1) { $puf[($y * $w + $x + 1) * 4] -shr 4 } else { 0 }
                $punkte.Add([byte]($a * 16 + $e)) } }
        } else { $x0 = 4; $y0 = 0 }
        $tab.Add("{$c,$($x0 - 4),$y0,$b,$hh,$vor,$pos}")
    }
    $n = $s.n
    [void]$sb.Append("static const uint8_t ${n}_punkte[] = {`n")
    for ($i = 0; $i -lt $punkte.Count; $i += 32) { [void]$sb.Append(($punkte.GetRange($i, [Math]::Min(32, $punkte.Count - $i)) -join ',') + ",`n") }
    [void]$sb.Append("};`nstatic const struct zeichen ${n}_zeichen[] = {`n")
    for ($i = 0; $i -lt $tab.Count; $i += 8) { [void]$sb.Append(($tab.GetRange($i, [Math]::Min(8, $tab.Count - $i)) -join ',') + ",`n") }
    [void]$sb.Append("};`nconst struct schrift schrift_$n = {$auf, $hoehe, $($tab.Count), ${n}_zeichen, ${n}_punkte};`n")
    Write-Host "$n $($s.g)px: $($tab.Count) Zeichen, $($punkte.Count) Byte"
}
[IO.File]::WriteAllText((Join-Path $PSScriptRoot 'schrift_daten.c'), $sb.ToString())
