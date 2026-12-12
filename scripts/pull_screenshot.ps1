# Pull the panel framebuffer over USB serial and write a portrait BMP.
# Opening the port resets the reader. The script waits for the boot version
# line, then for the first paint, then sends CMD:SCREENSHOT.
param(
  [string]$Port = 'COM3',
  [int]$PaintWaitSec = 12,
  [string]$OutBmp = (Join-Path $PSScriptRoot '..\docs\images\live-screenshot.bmp')
)

$ErrorActionPreference = 'Stop'
$serial = [System.IO.Ports.SerialPort]::new($Port, 115200)
$serial.DtrEnable = $false
$serial.RtsEnable = $false
$serial.ReadTimeout = 200
$serial.WriteTimeout = 2000
$serial.Open()
$serial.DtrEnable = $false
$serial.RtsEnable = $false

$acc = New-Object System.Collections.Generic.List[byte]
$tmp = New-Object byte[] 16384

function Read-Available {
  $available = $serial.BytesToRead
  if ($available -le 0) { return }
  $n = [Math]::Min($tmp.Length, $available)
  $read = $serial.Read($tmp, 0, $n)
  for ($i = 0; $i -lt $read; $i++) { [void]$acc.Add($tmp[$i]) }
}

function Find-Ascii([string]$needle, [int]$from) {
  $bytes = [Text.Encoding]::ASCII.GetBytes($needle)
  for ($i = $from; $i -le $acc.Count - $bytes.Length; $i++) {
    $ok = $true
    for ($j = 0; $j -lt $bytes.Length; $j++) {
      if ($acc[$i + $j] -ne $bytes[$j]) { $ok = $false; break }
    }
    if ($ok) { return $i }
  }
  return -1
}

# The port open often misses the boot banner, because that line already
# printed. Drain briefly, then ask for the frame that is on the glass.
$drainUntil = [DateTime]::UtcNow.AddSeconds($PaintWaitSec)
while ([DateTime]::UtcNow -lt $drainUntil) {
  Read-Available
  Start-Sleep -Milliseconds 40
}
$versionAt = 0

$cmd = [Text.Encoding]::ASCII.GetBytes("CMD:SCREENSHOT`n")
$serial.Write($cmd, 0, $cmd.Length)

$startKey = [Text.Encoding]::ASCII.GetBytes('SCREENSHOT_START:')
$headerAt = -1
$deadline = [DateTime]::UtcNow.AddSeconds(20)
while ([DateTime]::UtcNow -lt $deadline -and $headerAt -lt 0) {
  Read-Available
  $headerAt = Find-Ascii 'SCREENSHOT_START:' $versionAt
  if ($headerAt -lt 0) { Start-Sleep -Milliseconds 20 }
}
if ($headerAt -lt 0) {
  $serial.Close()
  Write-Output 'NO_START'
  exit 3
}

$lineEnd = -1
while ([DateTime]::UtcNow -lt $deadline -and $lineEnd -lt 0) {
  Read-Available
  for ($i = $headerAt; $i -lt $acc.Count; $i++) {
    if ($acc[$i] -eq 10) { $lineEnd = $i; break }
  }
  if ($lineEnd -lt 0) { Start-Sleep -Milliseconds 20 }
}
$header = [Text.Encoding]::ASCII.GetString($acc.ToArray(), $headerAt, $lineEnd - $headerAt).Trim()
$size = [int]($header.Substring('SCREENSHOT_START:'.Length))
$dataAt = $lineEnd + 1
Write-Output $header

$payloadDeadline = [DateTime]::UtcNow.AddSeconds(30)
while (($acc.Count - $dataAt) -lt $size -and [DateTime]::UtcNow -lt $payloadDeadline) {
  Read-Available
  if ($serial.BytesToRead -eq 0) { Start-Sleep -Milliseconds 5 }
}
$serial.Close()

$have = $acc.Count - $dataAt
Write-Output ("have=" + $have)
if ($have -lt $size) {
  Write-Output 'SHORT'
  exit 4
}

$tailLen = [Math]::Min(80, $acc.Count - ($dataAt + $size))
$tail = ''
if ($tailLen -gt 0) {
  $tail = [Text.Encoding]::ASCII.GetString($acc.ToArray(), $dataAt + $size, $tailLen)
}
Write-Output ("tail=" + ($tail -replace '[^\x20-\x7E]', '.'))

$fb = New-Object byte[] $size
for ($i = 0; $i -lt $size; $i++) { $fb[$i] = $acc[$dataAt + $i] }
[IO.File]::WriteAllBytes((Join-Path $env:TEMP 'aurelius-fb.bin'), $fb)

$width = 800
$height = 480
if ($size -ne ($width / 8 * $height)) {
  Write-Output 'UNEXPECTED_SIZE'
  exit 5
}
$phyW = $height
$phyH = $width
$rowSize = [int](($phyW + 31) / 32 * 4)
$imageSize = $rowSize * $phyH
$headerSize = 62
$fileSize = $headerSize + $imageSize
$bmp = New-Object byte[] $fileSize

function Set-U16([int]$o, [int]$v) {
  $script:bmp[$o] = $v -band 0xFF
  $script:bmp[$o + 1] = ($v -shr 8) -band 0xFF
}
function Set-U32([int]$o, [int]$v) {
  $script:bmp[$o] = $v -band 0xFF
  $script:bmp[$o + 1] = ($v -shr 8) -band 0xFF
  $script:bmp[$o + 2] = ($v -shr 16) -band 0xFF
  $script:bmp[$o + 3] = ($v -shr 24) -band 0xFF
}

$bmp[0] = 0x42; $bmp[1] = 0x4D
Set-U32 2 $fileSize
Set-U32 10 $headerSize
Set-U32 14 40
Set-U32 18 $phyW
Set-U32 22 $phyH
Set-U16 26 1
Set-U16 28 1
Set-U32 34 $imageSize
Set-U32 38 2835
Set-U32 42 2835
Set-U32 46 2
Set-U32 50 2
$bmp[58] = 255; $bmp[59] = 255; $bmp[60] = 255

$stride = 100
for ($outY = 0; $outY -lt $phyH; $outY++) {
  $rowOff = $headerSize + ($outY * $rowSize)
  for ($outX = 0; $outX -lt $phyW; $outX++) {
    $srcX = $width - 1 - $outY
    $srcY = $phyW - 1 - $outX
    $fbIndex = $srcY * $stride + [int]($srcX / 8)
    $pixel = ($fb[$fbIndex] -shr (7 - ($srcX % 8))) -band 1
    if ($pixel -ne 0) {
      $byte = $rowOff + ($outX -shr 3)
      $bmp[$byte] = $bmp[$byte] -bor (1 -shl (7 - ($outX % 8)))
    }
  }
}

$dir = Split-Path $OutBmp -Parent
if (-not (Test-Path $dir)) { New-Item -ItemType Directory -Path $dir | Out-Null }
[IO.File]::WriteAllBytes($OutBmp, $bmp)
Write-Output ("wrote=" + $OutBmp)
if ($tail -notmatch 'SCREENSHOT_END:48000') {
  Write-Output 'END_MISMATCH'
  exit 6
}
Write-Output 'OK'
