param(
    [string]$Port = 'COM6',
    [string]$ImagePath = (Join-Path $PSScriptRoot '..\reset_image\clean_mc-g01.bin'),
    [Parameter(Mandatory = $true)]
    [string]$CurrentBackupPath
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

function Read-SerialResponse {
    param(
        [System.IO.Ports.SerialPort]$Serial,
        [int]$TimeoutSeconds = 15
    )

    $deadline = [DateTime]::UtcNow.AddSeconds($TimeoutSeconds)
    while ([DateTime]::UtcNow -lt $deadline) {
        try {
            $line = $Serial.ReadLine().Trim()
            if ($line.StartsWith('ERROR:')) {
                throw "ESP32 meldet: $line"
            }
            return $line
        }
        catch [System.TimeoutException] {
        }
    }

    throw "Zeitüberschreitung beim Warten auf ESP32-Antwort an $Port."
}

if (-not (Test-Path -LiteralPath $ImagePath -PathType Leaf)) {
    throw "Zielabbild nicht gefunden: $ImagePath"
}
if (-not (Test-Path -LiteralPath $CurrentBackupPath -PathType Leaf)) {
    throw "Vorheriges Backup nicht gefunden: $CurrentBackupPath"
}

[byte[]]$image = [System.IO.File]::ReadAllBytes($ImagePath)
[byte[]]$backup = [System.IO.File]::ReadAllBytes($CurrentBackupPath)
if ($image.Length -ne 2048) {
    throw "Zielabbild muss genau 2048 Bytes haben; gefunden: $($image.Length)"
}
if ($backup.Length -ne 2048) {
    throw "Backup muss genau 2048 Bytes haben; gefunden: $($backup.Length)"
}

$imageCrc = Get-Crc32Hex -Data $image
$backupCrc = Get-Crc32Hex -Data $backup
Write-Output "Zielabbild: $ImagePath (CRC32 $imageCrc)"
Write-Output "Schutz-Backup: $CurrentBackupPath (CRC32 $backupCrc)"
Write-Output 'Der ESP32 schreibt nur, wenn der aktuelle Chip exakt zum Backup passt.'
$confirmation = Read-Host 'Zum Überschreiben des IC exakt FLASH eingeben'
if ($confirmation -cne 'FLASH') {
    throw 'Abgebrochen; der IC wurde nicht beschrieben.'
}

$serial = New-Object System.IO.Ports.SerialPort(
    $Port,
    115200,
    [System.IO.Ports.Parity]::None,
    8,
    [System.IO.Ports.StopBits]::One
)
$serial.ReadTimeout = 1000
$serial.WriteTimeout = 5000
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
            if ($line -eq 'READY:M24C16_WRITER_V1') {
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
        throw "Keine Writer-Bereitschaft an $Port empfangen."
    }

    [byte[]]$header = New-Object byte[] 9
    $header[0] = [byte][char]'W'
    [Array]::Copy([BitConverter]::GetBytes([Convert]::ToUInt32($backupCrc, 16)), 0, $header, 1, 4)
    [Array]::Copy([BitConverter]::GetBytes([Convert]::ToUInt32($imageCrc, 16)), 0, $header, 5, 4)
    $serial.Write($header, 0, $header.Length)

    $precheck = Read-SerialResponse -Serial $serial
    if ($precheck -ne "PRECHECK_OK:$backupCrc") {
        throw "Unerwartete Vorabprüfung: '$precheck'. Es wurde noch nichts geschrieben."
    }

    $chunkSize = 32
    for ($offset = 0; $offset -lt $image.Length; $offset += $chunkSize) {
        $count = [Math]::Min($chunkSize, $image.Length - $offset)
        $serial.Write($image, $offset, $count)
        $expectedAck = 'CHUNK_OK:{0:X4}' -f ($offset + $count)
        $ack = Read-SerialResponse -Serial $serial
        if ($ack -ne $expectedAck) {
            throw "Unerwartete Blockbestätigung '$ack' statt '$expectedAck'. Es wurde noch nichts geschrieben."
        }
    }

    $imageAck = Read-SerialResponse -Serial $serial
    if ($imageAck -ne "IMAGE_OK:$imageCrc") {
        throw "Zielabbild auf ESP32 stimmt nicht mit der Datei überein: '$imageAck'. Es wurde noch nichts geschrieben."
    }

    $deadline = [DateTime]::UtcNow.AddSeconds(60)
    while ([DateTime]::UtcNow -lt $deadline) {
        $line = Read-SerialResponse -Serial $serial -TimeoutSeconds 60
        if ($line -eq 'WRITE_STARTED') {
            Write-Output 'EEPROM-Schreiben gestartet; Verifikation läuft.'
        }
        elseif ($line -eq "WRITE_OK:$imageCrc") {
            Write-Output "Erfolg: EEPROM vollständig zurückgelesen und verifiziert (CRC32 $imageCrc)."
            return
        }
    }

    throw 'Zeitüberschreitung beim Schreiben/Verifizieren. IC nicht vom Strom trennen; Status prüfen.'
}
finally {
    if ($serial.IsOpen) {
        $serial.Close()
    }
    $serial.Dispose()
}
