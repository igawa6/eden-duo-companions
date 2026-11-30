# Rebuild the companion's title-menu background on Windows (PowerShell + System.Drawing).
param(
    [string]$OutputPath = (Join-Path $PSScriptRoot '../../packages/MetroidPrimeRemastered/dualscreen/menu/background.png')
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

$background = [System.Drawing.Bitmap]::new(620, 540)
$graphics = [System.Drawing.Graphics]::FromImage($background)
try {
    $graphics.Clear([System.Drawing.Color]::FromArgb(12, 6, 6))
    $random = [Random]::new(49213)
    for ($i = 0; $i -lt 34; $i++) {
        $width = $random.Next(120, 415)
        $height = $random.Next(60, 235)
        $shape = [System.Drawing.Drawing2D.GraphicsPath]::new()
        try {
            $shape.AddEllipse($random.Next(-195, 530), $random.Next(-100, 500), $width, $height)
            $cloud = [System.Drawing.Drawing2D.PathGradientBrush]::new($shape)
            try {
                $cloud.CenterColor = [System.Drawing.Color]::FromArgb(
                    $random.Next(24, 100), $random.Next(80, 142),
                    $random.Next(12, 43), $random.Next(8, 22))
                $cloud.SurroundColors = [System.Drawing.Color[]]@([System.Drawing.Color]::Transparent)
                $graphics.FillPath($cloud, $shape)
            } finally {
                $cloud.Dispose()
            }
        } finally {
            $shape.Dispose()
        }
    }
    $background.Save(
        $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputPath),
        [System.Drawing.Imaging.ImageFormat]::Png)
} finally {
    $graphics.Dispose()
    $background.Dispose()
}
