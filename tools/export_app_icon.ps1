<#
.SYNOPSIS
    Exports the approved artwork as a multi-size ICO and embedded window PNG.
.DESCRIPTION
    Image-format conversion only; no generation, build, test, game or packaging.
    Requires Windows System.Drawing. Existing output files are never overwritten.
#>
[CmdletBinding()]
param()

Set-StrictMode -Version 3.0
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

$iconDirectory = Join-Path $PSScriptRoot '..\resources\app_icon'
$sourcePath = Join-Path $iconDirectory 'approved_icon_source.png'
$expectedSourceHash = '30709FB5B90F916386BB5FFB793F2F449E4E141330E3D392F6E83362FD1AF6C4'
$icoPath = Join-Path $iconDirectory 'neon_siege.ico'
$windowPath = Join-Path $iconDirectory 'window_icon.png'
$previewPath = Join-Path $iconDirectory 'icon-sizes-preview.png'
$sizes = @(16, 24, 32, 48, 64, 128, 256)

if ((Get-FileHash -LiteralPath $sourcePath -Algorithm SHA256).Hash -ne $expectedSourceHash) {
    throw 'The source image does not match the artwork approved by the owner.'
}
foreach ($outputPath in @($icoPath, $windowPath, $previewPath)) {
    if (Test-Path -LiteralPath $outputPath) {
        throw "Refusing to overwrite an existing icon output: $outputPath"
    }
}

function Save-NewPng([System.Drawing.Image]$Image, [string]$Path) {
    $stream = [System.IO.File]::Open($Path, [System.IO.FileMode]::CreateNew)
    try {
        $Image.Save($stream, [System.Drawing.Imaging.ImageFormat]::Png)
    } finally {
        $stream.Dispose()
    }
}

$source = [System.Drawing.Image]::FromFile($sourcePath)
try {
    if ($source.Width -ne $source.Height) { throw 'The approved source must be square.' }
    $frames = @()
    foreach ($size in $sizes) {
        $bitmap = [System.Drawing.Bitmap]::new(
            $size, $size, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
        try {
            $graphics = [System.Drawing.Graphics]::FromImage($bitmap)
            $attributes = [System.Drawing.Imaging.ImageAttributes]::new()
            try {
                $graphics.CompositingMode = [System.Drawing.Drawing2D.CompositingMode]::SourceCopy
                $graphics.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
                $graphics.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
                $attributes.SetWrapMode([System.Drawing.Drawing2D.WrapMode]::TileFlipXY)
                $rectangle = [System.Drawing.Rectangle]::new(0, 0, $size, $size)
                $graphics.DrawImage($source, $rectangle, 0, 0, $source.Width, $source.Height,
                    [System.Drawing.GraphicsUnit]::Pixel, $attributes)
            } finally {
                $attributes.Dispose()
                $graphics.Dispose()
            }
            $memory = [System.IO.MemoryStream]::new()
            try {
                $bitmap.Save($memory, [System.Drawing.Imaging.ImageFormat]::Png)
                $frames += [pscustomobject]@{ Size = $size; Data = $memory.ToArray() }
            } finally {
                $memory.Dispose()
            }
            if ($size -eq 256) { Save-NewPng $bitmap $windowPath }
        } finally {
            $bitmap.Dispose()
        }
    }

    # Standard ICO directory with PNG-compressed entries (Windows Vista+).
    $icoStream = [System.IO.File]::Open($icoPath, [System.IO.FileMode]::CreateNew)
    $writer = [System.IO.BinaryWriter]::new($icoStream)
    try {
        $writer.Write([uint16]0)
        $writer.Write([uint16]1)
        $writer.Write([uint16]$frames.Count)
        $offset = [uint32](6 + 16 * $frames.Count)
        foreach ($frame in $frames) {
            $dimension = if ($frame.Size -eq 256) { [byte]0 } else { [byte]$frame.Size }
            $writer.Write($dimension)
            $writer.Write($dimension)
            $writer.Write([byte]0)
            $writer.Write([byte]0)
            $writer.Write([uint16]1)
            $writer.Write([uint16]32)
            $writer.Write([uint32]$frame.Data.Length)
            $writer.Write($offset)
            $offset += [uint32]$frame.Data.Length
        }
        foreach ($frame in $frames) { $writer.Write([byte[]]$frame.Data) }
    } finally {
        $writer.Dispose()
        $icoStream.Dispose()
    }

    # Native-size contact sheet for visual inspection, not a game screenshot.
    $sheet = [System.Drawing.Bitmap]::new(760, 320)
    $graphics = [System.Drawing.Graphics]::FromImage($sheet)
    $font = [System.Drawing.Font]::new('Segoe UI', 10)
    $brush = [System.Drawing.SolidBrush]::new([System.Drawing.Color]::White)
    try {
        $graphics.Clear([System.Drawing.Color]::FromArgb(255, 18, 22, 32))
        $x = 16
        foreach ($frame in $frames) {
            $memory = [System.IO.MemoryStream]::new([byte[]]$frame.Data)
            $image = $null
            try {
                $image = [System.Drawing.Image]::FromStream($memory)
                $graphics.DrawString("$($frame.Size)x$($frame.Size)", $font, $brush,
                    [single]$x, [single]8)
                $graphics.DrawImageUnscaled($image, $x, 36)
            } finally {
                if ($null -ne $image) { $image.Dispose() }
                $memory.Dispose()
            }
            $x += $frame.Size + 24
        }
        Save-NewPng $sheet $previewPath
    } finally {
        $brush.Dispose()
        $font.Dispose()
        $graphics.Dispose()
        $sheet.Dispose()
    }
} finally {
    $source.Dispose()
}

Get-FileHash -Algorithm SHA256 -LiteralPath $sourcePath, $icoPath, $windowPath, $previewPath |
    Format-List Path, Hash
