# Syntax only. Run from the GHClassicX repository root with PowerShell 7.
param(
    [string]$Nxdk = 'C:\nxdk',
    [string]$Msys = 'C:\msys64'
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
if ((Get-Location).Path -ne $root) { throw 'Run from the GHClassicX root.' }
$source = Get-ChildItem -LiteralPath $PSScriptRoot -Filter '*.cpp' -File |
    ForEach-Object { 'xbox/' + $_.Name }
if (!$source) { throw 'No Xbox translation units found.' }

# Keep changes local to the compiler process. MSYS bash needs a POSIX
# path for the NXDK wrapper and a Windows PATH for the compiler binaries.
$process = [System.Diagnostics.ProcessStartInfo]::new()
$process.WorkingDirectory = $root
$process.FileName = Join-Path $Msys 'usr\bin\bash.exe'
$process.UseShellExecute = $false
$process.CreateNoWindow = $true
$sdk = (Resolve-Path -LiteralPath $Nxdk).Path
$prefix = '/' + $sdk.Substring(0, 1).ToLowerInvariant() + $sdk.Substring(2).Replace('\', '/')
$process.Environment['NXDK_DIR'] = $prefix
$process.Environment['PATH'] = "$Msys\clang64\bin;$Msys\usr\bin;$sdk\bin;$env:PATH"
$scratch = Join-Path $root 'build/xbox'
if (!(Test-Path -LiteralPath $scratch -PathType Container)) {
    $scratch = (New-Item -ItemType Directory -Path $scratch -Force).FullName
}
foreach ($key in 'HOME','USERPROFILE','TEMP','TMP','TMPDIR','XDG_CACHE_HOME') { $process.Environment[$key] = $scratch }
$flags = @('--noprofile', '--norc', "$prefix/bin/nxdk-cxx", '-DXBOX', '-DGHX_SYNTAX_ONLY',
           '-fms-compatibility-version=19.29', '-std=c++17', '-O2',
           '-Wall', '-Wextra', '-Werror', '-fsyntax-only', '-isystem',
           "$prefix/lib/sdl/SDL2/include")
foreach ($argument in ($flags + $source)) { $process.ArgumentList.Add($argument) }
$compiler = [System.Diagnostics.Process]::Start($process)
try {
    $compiler.WaitForExit()
    if ($compiler.ExitCode -ne 0) { throw "NXDK syntax check failed ($($compiler.ExitCode))." }
} finally {
    $compiler.Dispose()
}
