# Compile only Xbox vertex program code. Without -Emit, validate and
# discard the intermediate assembly. Run from the GHClassicX root.
param([string]$Nxdk = 'C:\nxdk', [switch]$Emit)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
if ((Get-Location).Path -ne $root) { throw 'Run from the GHClassicX root.' }
$scratch = Join-Path $root 'build/xbox'
[void][IO.Directory]::CreateDirectory($scratch)
$assembly = Join-Path $scratch ("mesh-" + [guid]::NewGuid().ToString('N') + ".vp")
$saved = @{}
foreach ($key in 'HOME','USERPROFILE','TMP','TEMP','TMPDIR','XDG_CACHE_HOME') {
    $saved[$key] = [Environment]::GetEnvironmentVariable($key)
    [Environment]::SetEnvironmentVariable($key, $scratch)
}
try {
    $code = @('#pragma once', '#include "program.h"', 'namespace ghx {')
    $rigid = 0
    $skin = 0
    foreach ($variant in 0..29) {
        $bones = $variant % 5
        $point = [int](($variant % 10) -ge 5)
        $texgen = [math]::Floor($variant / 10)
        & (Join-Path $Nxdk 'tools/cg/win/cgc.exe') -profile vp20 "-DBONES=$bones" "-DPOINT_LIGHT=$point" "-DTEXGEN=$texgen" -o $assembly xbox/mesh.vs.cg
        if ($LASTEXITCODE) { throw "Cg failed for $bones bones" }
        $constants = @(Get-Content -LiteralPath $assembly | Where-Object { $_ -match '^#const ' })
        if ($constants.Count -ne 1 -or $constants[0].Trim() -ne '#const c[36] = 0 1') {
            throw "Unexpected compiler constants for $bones bones"
        }
        # Keep Cg's debug metadata out of the assembler's 4 KiB input buffer.
        $source = @(Get-Content -LiteralPath $assembly | Where-Object { $_ -notmatch '^#' -and $_.Trim() })
        if ($source[-1] -ne 'END') { throw 'Missing vp20 program terminator' }
        [IO.File]::WriteAllLines($assembly, $source, [Text.Encoding]::ASCII)
        if ((Get-Item -LiteralPath $assembly).Length -ge 4096) { throw 'vp20 assembly too long' }
        $words = @(& (Join-Path $Nxdk 'tools/vp20compiler/vp20compiler.exe') $assembly |
            Where-Object { $_.Trim() -and $_ -notmatch '^\s*//' })
        if ($LASTEXITCODE -or !$words.Count -or $words.Count -gt 136) {
            throw "NV2A assembly failed for $bones bones"
        }
        foreach ($line in $words) {
            if ($line -notmatch '^(0x[0-9a-f]{8},\s*){4}$') { throw "Invalid microcode line $line" }
        }
        $code += "inline constexpr uint32_t mesh$variant[] = {"
        $code += $words
        $code += '};'
        if ($bones) { $skin = [Math]::Max($skin, $words.Count) }
        else { $rigid = [Math]::Max($rigid, $words.Count) }
        Write-Output "$bones bones, point=$point, texgen=$texgen, $($words.Count) NV2A instructions"
    }
    $code += 'inline constexpr Program meshPrograms[5] = {'
    foreach ($bones in 0..4) {
        $entries = foreach ($kind in 0..5) {
            $index = $bones + 5 * $kind
            "{mesh$index, sizeof(mesh$index) / 16}"
        }
        $code += '{{' + ($entries -join ', ') + '}},'
    }
    Write-Output "Largest rigid and skinned programs use $rigid and $skin instructions"
    $code += '};', '}'
    if ($Emit) {
        [IO.File]::WriteAllLines((Join-Path $scratch 'mesh_programs.h'), $code, [Text.Encoding]::ASCII)
    }
} finally {
    foreach ($key in $saved.Keys) { [Environment]::SetEnvironmentVariable($key, $saved[$key]) }
    if (Test-Path -LiteralPath $assembly) { Remove-Item -LiteralPath $assembly }
}
