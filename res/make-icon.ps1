# Draws the app icon (two outline figures, arrow from left to right, on a light rounded tile)
# at each size and packs them into one .ico (PNG entries). Usage: make-icon.ps1 <outDir>
param([string]$outDir)
Add-Type -AssemblyName System.Drawing

function RoundRect([float]$x, [float]$y, [float]$w, [float]$h, [float]$r) {
	$p = New-Object System.Drawing.Drawing2D.GraphicsPath
	$d = 2 * $r
	$p.AddArc($x, $y, $d, $d, 180, 90)
	$p.AddArc($x + $w - $d, $y, $d, $d, 270, 90)
	$p.AddArc($x + $w - $d, $y + $h - $d, $d, $d, 0, 90)
	$p.AddArc($x, $y + $h - $d, $d, $d, 90, 90)
	$p.CloseFigure()
	return $p
}

# One figure in a 0..100 design box: head circle and a body (shoulders rounded, flat bottom).
function Figure($g, $pen, [float]$cx, [float]$s, [float]$ox, [float]$oy) {
	$headR = 10
	$g.DrawEllipse($pen, $ox + ($cx - $headR) * $s, $oy + 16 * $s, 2 * $headR * $s, 2 * $headR * $s)
	$bw = 26; $top = 42; $bottom = 82; $r = 9
	$body = New-Object System.Drawing.Drawing2D.GraphicsPath
	$x = $cx - $bw / 2
	$body.AddLine($ox + $x * $s, $oy + $bottom * $s, $ox + $x * $s, $oy + ($top + $r) * $s)
	$body.AddArc($ox + $x * $s, $oy + $top * $s, 2 * $r * $s, 2 * $r * $s, 180, 90)
	$body.AddArc($ox + ($x + $bw - 2 * $r) * $s, $oy + $top * $s, 2 * $r * $s, 2 * $r * $s, 270, 90)
	$body.AddLine($ox + ($x + $bw) * $s, $oy + ($top + $r) * $s, $ox + ($x + $bw) * $s, $oy + $bottom * $s)
	$g.DrawPath($pen, $body)
}

function Draw([int]$size) {
	$bmp = New-Object System.Drawing.Bitmap($size, $size, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
	$g = [System.Drawing.Graphics]::FromImage($bmp)
	$g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
	$g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
	$g.Clear([System.Drawing.Color]::Transparent)

	# Tile
	$m = [Math]::Max(0.5, $size * 0.02)
	$tile = RoundRect $m $m ($size - 2 * $m) ($size - 2 * $m) ($size * 0.18)
	$g.FillPath((New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(255, 236, 236, 236))), $tile)
	$g.DrawPath((New-Object System.Drawing.Pen([System.Drawing.Color]::FromArgb(255, 150, 150, 150), [Math]::Max(1, $size / 64))), $tile)

	# Figures and arrow in a 100-unit design box inside the tile
	$s = $size / 100.0
	$w = [Math]::Max(1.5, 5.5 * $s)
	if ($size -le 16) { $w = 1.5 }
	$pen = New-Object System.Drawing.Pen([System.Drawing.Color]::FromArgb(255, 30, 30, 30), $w)
	$pen.LineJoin = [System.Drawing.Drawing2D.LineJoin]::Round
	$pen.StartCap = [System.Drawing.Drawing2D.LineCap]::Round
	$pen.EndCap = [System.Drawing.Drawing2D.LineCap]::Round
	Figure $g $pen 25 $s 0 0
	Figure $g $pen 75 $s 0 0

	# Arrow at chest height, left figure's middle to the right figure
	$ay = 62 * $s
	$g.DrawLine($pen, 42 * $s, $ay, 58 * $s, $ay)
	$g.DrawLine($pen, 52 * $s, $ay - 6 * $s, 58 * $s, $ay)
	$g.DrawLine($pen, 52 * $s, $ay + 6 * $s, 58 * $s, $ay)

	$g.Dispose()
	return $bmp
}

$sizes = 16, 20, 24, 32, 40, 48, 64, 128, 256
$pngs = @()
foreach ($sz in $sizes) {
	$bmp = Draw $sz
	$file = Join-Path $outDir "icon-$sz.png"
	$bmp.Save($file, [System.Drawing.Imaging.ImageFormat]::Png)
	$bmp.Dispose()
	$pngs += ,([System.IO.File]::ReadAllBytes($file))
}

# .ico: header, one 16-byte entry per size, then the PNG data
$ms = New-Object System.IO.MemoryStream
$bw = New-Object System.IO.BinaryWriter($ms)
$bw.Write([UInt16]0); $bw.Write([UInt16]1); $bw.Write([UInt16]$sizes.Count)
$offset = 6 + 16 * $sizes.Count
for ($i = 0; $i -lt $sizes.Count; $i++) {
	$sz = $sizes[$i]
	$b = if ($sz -ge 256) { 0 } else { $sz }
	$bw.Write([byte]$b); $bw.Write([byte]$b); $bw.Write([byte]0); $bw.Write([byte]0)
	$bw.Write([UInt16]1); $bw.Write([UInt16]32)
	$bw.Write([UInt32]$pngs[$i].Length); $bw.Write([UInt32]$offset)
	$offset += $pngs[$i].Length
}
foreach ($p in $pngs) { $bw.Write($p) }
$bw.Flush()
[System.IO.File]::WriteAllBytes((Join-Path $outDir "app.ico"), $ms.ToArray())

# Preview sheet: every size side by side, on light and on dark
$sheetW = 0; foreach ($sz in $sizes) { $sheetW += $sz + 12 }
[int]$sheetWidth = $sheetW + 12
[int]$sheetHeight = 560
$sheet = New-Object System.Drawing.Bitmap -ArgumentList $sheetWidth, $sheetHeight
$g = [System.Drawing.Graphics]::FromImage($sheet)
$g.FillRectangle([System.Drawing.Brushes]::White, 0, 0, $sheet.Width, 280)
$g.FillRectangle((New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(255, 32, 32, 32))), 0, 280, $sheet.Width, 280)
foreach ($row in 0, 1) {
	$x = 12
	foreach ($sz in $sizes) {
		$img = [System.Drawing.Image]::FromFile((Join-Path $outDir "icon-$sz.png"))
		$g.DrawImage($img, $x, $row * 280 + 12, $sz, $sz)
		$img.Dispose()
		$x += $sz + 12
	}
}
$g.Dispose()
$sheet.Save((Join-Path $outDir "preview.png"), [System.Drawing.Imaging.ImageFormat]::Png)
"done"
