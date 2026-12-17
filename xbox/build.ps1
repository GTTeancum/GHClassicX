# Original Xbox only. Use the installed NXDK archives without rebuilding the SDK.
param([string]$Nxdk = 'C:\nxdk', [string]$Msys = 'C:\msys64')
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
if ((Get-Location).Path -ne $root) { throw 'Run from the GHClassicX root.' }
$sdk = (Resolve-Path -LiteralPath $Nxdk).Path
$prefix = '/' + $sdk.Substring(0, 1).ToLowerInvariant() + $sdk.Substring(2).Replace('\', '/')
$out = Join-Path $root 'build/xbox'
[void][IO.Directory]::CreateDirectory($out)
$bash = Join-Path $Msys 'usr/bin/bash.exe'

function Invoke-XboxTool([string]$program, [string[]]$parameters) {
    $info = [Diagnostics.ProcessStartInfo]::new()
    $info.WorkingDirectory = $root
    $info.FileName = $program
    $info.UseShellExecute = $false
    $info.CreateNoWindow = $true
    foreach ($key in 'HOME','USERPROFILE','TEMP','TMP','TMPDIR','XDG_CACHE_HOME') {
        $info.Environment[$key] = $out
    }
    $info.Environment['NXDK_DIR'] = $prefix
    $info.Environment['PATH'] = "$Msys\clang64\bin;$Msys\usr\bin;$sdk\bin;$env:PATH"
    # cxbe depends on the MinGW GCC runtime. Keep clang first for NXDK.
    if ([IO.Path]::GetFileName($program) -eq 'cxbe.exe') {
        $info.Environment['PATH'] = "$Msys\mingw64\bin;" + $info.Environment['PATH']
    }
    foreach ($arg in $parameters) { $info.ArgumentList.Add($arg) }
    $job = [Diagnostics.Process]::Start($info)
    try {
        $job.WaitForExit()
        if ($job.ExitCode) { throw "$program failed ($($job.ExitCode))." }
    } finally {
        $job.Dispose()
    }
}

$inputs = Get-ChildItem -LiteralPath $PSScriptRoot -File | Sort-Object Name
$digest = [Security.Cryptography.IncrementalHash]::CreateHash([Security.Cryptography.HashAlgorithmName]::SHA256)
try {
    foreach ($inputFile in $inputs) {
        $digest.AppendData([Text.Encoding]::UTF8.GetBytes($inputFile.Name))
        $digest.AppendData([Text.Encoding]::ASCII.GetBytes((Get-FileHash -LiteralPath $inputFile.FullName -Algorithm SHA256).Hash))
    }
    $build = [Convert]::ToHexString($digest.GetHashAndReset()).Substring(0, 16)
} finally {
    $digest.Dispose()
}
& (Join-Path $PSScriptRoot 'shaders.ps1') -Nxdk $sdk -Emit
& (Join-Path $PSScriptRoot 'pbkit.ps1') -Nxdk $sdk -Msys $Msys -Emit

$objects = @('build/xbox/ghx_pbkit.obj')
$flags = @('--noprofile','--norc',"$prefix/bin/nxdk-cxx",'-DXBOX','-std=c++17','-O2',
           '-Wall','-Wextra','-Werror','-fms-compatibility-version=19.29','-Ixbox','-Ibuild/xbox',
           '-isystem',"$prefix/lib/sdl/SDL2/include",('-DGHX_BUILD="' + $build + '"'))
foreach ($source in $inputs) {
    if ($source.Extension -ne '.cpp') { continue }
    $object = "build/xbox/$($source.BaseName).obj"
    Invoke-XboxTool $bash ($flags + @('-c', "xbox/$($source.Name)", '-o', $object))
    $objects += $object
}
$libraries = @('xboxkrnl/libxboxkrnl','libpdclib','winmm','libwinapi','libnxdk_hal','libnxdk',
               'libnxdk_automount_d','libpbkit','nxdk_usb','libxboxrt','libc++','libSDL2','libzlib','libpng')
$link = @('--noprofile','--norc',"$prefix/bin/nxdk-link",'-opt:ref','-include:_automount_d_drive',
          '-map:build/xbox/GHClassicX.map','-out:build/xbox/GHClassicX.exe') + $objects
foreach ($library in $libraries) { $link += "$prefix/lib/$library.lib" }
Invoke-XboxTool $bash $link
$candidate = Join-Path $out ("ghx-" + [guid]::NewGuid().ToString('N') + ".xbe")
try {
    Invoke-XboxTool (Join-Path $sdk 'tools/cxbe/cxbe.exe') @("-OUT:$candidate",
        '-TITLE:GHClassicX', 'build/xbox/GHClassicX.exe')
    & (Join-Path $PSScriptRoot 'verify-xbe.ps1') -Bytes ([IO.File]::ReadAllBytes($candidate))
    $image = Join-Path $out 'default.xbe'
    [IO.File]::Move($candidate, $image, $true)
} finally {
    if (Test-Path -LiteralPath $candidate) { Remove-Item -LiteralPath $candidate }
}
Write-Output "Xbox build $build"
Get-FileHash -LiteralPath $image -Algorithm SHA256
