# Static checks for the retail-format XBE emitted by NXDK cxbe.
param([Parameter(Mandatory)][byte[]]$Bytes)
$ErrorActionPreference = 'Stop'
function Read-XbeWord([int]$offset) { [BitConverter]::ToUInt32($Bytes, $offset) }
if ($Bytes.Length -lt 376 -or [Text.Encoding]::ASCII.GetString($Bytes, 0, 4) -ne 'XBEH') {
    throw 'Invalid Xbox executable header.'
}
$base = Read-XbeWord 0x104
$headers = Read-XbeWord 0x108
$size = Read-XbeWord 0x10c
$count = Read-XbeWord 0x11c
$table = (Read-XbeWord 0x120) - $base
if ($base -ne 0x10000 -or $headers -gt $Bytes.Length -or $headers -ge $size -or
    $size -gt 64MB -or !$count -or $table -lt 376 -or $table + 56L * $count -gt $headers) {
    throw 'Invalid Xbox image or section table bounds.'
}
if (Read-XbeWord 0x15c) { throw 'Unexpected non-kernel imports.' }
$entry = (Read-XbeWord 0x128) -bxor 0xA8FC57ABu
$kernel = (Read-XbeWord 0x158) -bxor 0x5B6D40B6u
$code = $false
$imports = 0
$previous = $base + $headers
for ($i = 0; $i -lt $count; ++$i) {
    $s = $table + 56 * $i
    $flags = Read-XbeWord $s
    $address = Read-XbeWord ($s + 4)
    $extent = Read-XbeWord ($s + 8)
    $offset = Read-XbeWord ($s + 12)
    $length = Read-XbeWord ($s + 16)
    $end = [long]$offset + $length
    if ($address -lt $previous -or [long]$address + $extent -gt $base + $size -or
        $length -gt $extent -or ($length -and $offset -lt $headers) -or $end -gt $Bytes.Length) {
        throw "Invalid bounds for Xbox section $i."
    }
    $previous = $address + $extent
    if ($entry -ge $address -and $entry -lt $address + $length -and ($flags -band 4)) {
        $code = $true
    }
    if ($kernel -lt $address -or $kernel -ge $address + $length) { continue }
    $cursor = $offset + ($kernel - $address)
    while ($true) {
        if ($cursor + 4 -gt $end) { throw 'Unterminated kernel import table.' }
        $ordinal = Read-XbeWord $cursor
        if (!$ordinal) { break }
        if ($ordinal -le 0x80000000u -or $ordinal -gt 0x8000ffffu) { throw 'Invalid kernel ordinal.' }
        $cursor += 4
        ++$imports
    }
}
if (!$code -or !$imports) { throw 'Missing executable entry point or kernel imports.' }
Write-Output "XBE verified ($count sections, $imports kernel imports, $size mapped bytes)"
