param(
    [string]$Port = 'COM6',
    [string]$OutputDirectory = (Join-Path $PSScriptRoot '..\backups')
)

$ErrorActionPreference = 'Stop'

function Get-Crc32Hex {
    param([byte[]]$Data)

    [uint32]$crc = [uint32]::MaxValue
    [uint32]$polynomial = 3988292384

    foreach ($value in $Data) {
        $crc = [uint32]($crc -bxor [uint32]$value)
        for ($bit = 0; $bit -lt 8; $bit++) {
            if (($crc -band [uint32]1) -ne 0) {
                $crc = [uint32](($crc -shr 1) -bxor $polynomial)
            }
            else {
                $crc = [uint32]($crc -shr 1)
            }
        }
    }

    $crc = [uint32]($crc -bxor [uint32]::MaxValue)
    return ('{0:X8}' -f $crc)
}

$serial = New-Object System.IO.Ports.SerialPort(
    $Port,
    115200,
    [System.IO.Ports.Parity]::None,
    8,
    [System.IO.Ports.StopBits]::One
)
$serial.ReadTimeout = 1000
$serial.WriteTimeout = 1000
$serial.NewLine = "`n"
$serial.DtrEnable = $false
$serial.RtsEnable = $false

try {
    $serial.Open()
    $serial.DiscardInBuffer()
    $serial.WriteLine('?')

    $deadline = [DateTime]::UtcNow.AddSeconds(15)
    $ready = $false
    while (-not $ready -and [DateTime]::UtcNow -lt $deadline) {
        try {
            $line = $serial.ReadLine().Trim()
            if ($line -eq 'READY:M24C16_BACKUP_V1') {
                $ready = $true
            }
            elseif ($line.StartsWith('ERROR:')) {
                throw "ESP32 meldet: $line"
            }
        }
        catch [System.TimeoutException] {
        }
    }

    if (-not $ready) {
        throw "Keine READY-Meldung vom ESP32 an $Port empfangen."
    }

    $serial.WriteLine('D')
    $deadline = [DateTime]::UtcNow.AddSeconds(15)
    $dumpStarted = $false
    while (-not $dumpStarted -and [DateTime]::UtcNow -lt $deadline) {
        try {
            $line = $serial.ReadLine().Trim()
            if ($line -eq 'DUMP_BEGIN') {
                $dumpStarted = $true
            }
            elseif ($line.StartsWith('ERROR:')) {
                throw "ESP32 meldet: $line"
            }
        }
        catch [System.TimeoutException] {
        }
    }

    if (-not $dumpStarted) {
        throw 'Der ESP32 hat keinen EEPROM-Dump begonnen.'
    }

    [byte[]]$data = New-Object byte[] 2048
    for ($index = 0; $index -lt $data.Length; $index++) {
        $data[$index] = [byte]$serial.ReadByte()
    }

    $endLine = $serial.ReadLine().Trim()
    if ($endLine -notmatch '^DUMP_END:([0-9A-Fa-f]{8})$') {
        throw "Unerwartetes Ende des Dumps: '$endLine'"
    }

    $reportedCrc = $Matches[1].ToUpperInvariant()
    $calculatedCrc = Get-Crc32Hex -Data $data
    if ($calculatedCrc -ne $reportedCrc) {
        throw "CRC32 stimmt nicht: ESP32=$reportedCrc, lokal=$calculatedCrc. Backup wurde nicht gespeichert."
    }

    $outputPath = [System.IO.Path]::GetFullPath($OutputDirectory)
    [System.IO.Directory]::CreateDirectory($outputPath) | Out-Null
    $timestamp = Get-Date -Format 'yyyyMMdd-HHmmss-fff'
    $backupPath = Join-Path $outputPath "mc-g01-$timestamp.bin"
    [System.IO.File]::WriteAllBytes($backupPath, $data)

    $sha256 = (Get-FileHash -LiteralPath $backupPath -Algorithm SHA256).Hash
    Write-Output "Backup gespeichert: $backupPath"
    Write-Output "Bytes: $($data.Length); CRC32: $calculatedCrc; SHA256: $sha256"
}
finally {
    if ($serial.IsOpen) {
        $serial.Close()
    }
    $serial.Dispose()
}
