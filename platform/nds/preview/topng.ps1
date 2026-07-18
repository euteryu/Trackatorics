Add-Type -AssemblyName System.Drawing
$dir = Split-Path -Parent $MyInvocation.MyCommand.Path
foreach ($n in @('bottom_zoom', 'bottom_over', 'top_hud', 'top_menu', 'bottom_grab', 'roll', 'lens', 'menu', 'menu_economy', 'pause', 'gameover')) {
    $bmp = Join-Path $dir "$n.bmp"
    $png = Join-Path $dir "$n.png"
    if (Test-Path $bmp) {
        $i = [System.Drawing.Image]::FromFile($bmp)
        # 2x upscale for easier viewing (nearest neighbour)
        $b = New-Object System.Drawing.Bitmap(($i.Width * 2), ($i.Height * 2))
        $g = [System.Drawing.Graphics]::FromImage($b)
        $g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::NearestNeighbor
        $g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::Half
        $g.DrawImage($i, 0, 0, $b.Width, $b.Height)
        $b.Save($png, [System.Drawing.Imaging.ImageFormat]::Png)
        $i.Dispose(); $b.Dispose()
        Write-Output "converted $n"
    }
}
