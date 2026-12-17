# Compile the installed pbkit core through stdin. No writes to the SDK.
# Link this object ahead of libpbkit so only the auxiliary modules are
# pulled from the archive.
param([string]$Nxdk = 'C:\nxdk', [string]$Msys = 'C:\msys64', [switch]$Emit)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
if ((Get-Location).Path -ne $root) { throw 'Run from the GHClassicX root.' }
$sdk = (Resolve-Path -LiteralPath $Nxdk).Path
$prefix = '/' + $sdk.Substring(0, 1).ToLowerInvariant() + $sdk.Substring(2).Replace('\', '/')
$scratch = Join-Path $root 'build/xbox'
[void][IO.Directory]::CreateDirectory($scratch)
$source = [IO.File]::ReadAllText((Join-Path $sdk 'lib/pbkit/pbkit.c')).Replace("`r`n", "`n")
function Edit-PbSource([string]$needle, [string]$change) {
    $needle = $needle.Replace("`r`n", "`n")
    $change = $change.Replace("`r`n", "`n")
    $at = $script:source.IndexOf($needle, [StringComparison]::Ordinal)
    if ($at -lt 0 -or $at -ne $script:source.LastIndexOf($needle, [StringComparison]::Ordinal)) {
        throw "Installed pbkit differs at $needle"
    }
    $script:source = $script:source.Replace($needle, $change)
}
Edit-PbSource 'for(i=0;i<5;i++) pb_BackBufferbReady[i]=0;' 'memset(pb_BackBufferbReady,0,sizeof(pb_BackBufferbReady));'
Edit-PbSource 'static void pb_vbl_handler(void)' "#include `"scanout.inl`"`nstatic void pb_vbl_handler(void)"
Edit-PbSource 'pb_BackBufferIndex[next]=paramA;' "ghx_complete(paramA);`n            pb_BackBufferIndex[next]=paramA;"
Edit-PbSource 'if (pb_BackBufferbReady[next]==1)' 'if (ghx_observe(next))'
Edit-PbSource @'
if (pb_debug_screen_active==0)
        if (pb_BackBufferbReady[pb_BackBufferNxtVBL]==1) VIDEOREG(PCRTC_START)=pb_FBAddr[pb_BackBufferIndex[pb_BackBufferNxtVBL]]&0x03FFFFFF;
'@ 'ghx_select();'
# Keep room for a full legal pb_begin/pb_end packet and the jump word.
Edit-PbSource "uint32_t *pb_begin(void)`n{" @'
uint32_t *pb_begin(void)
{
    if (pb_Put && pb_Tail && pb_Tail - pb_Put <= 128) {
        pb_jump_to_head();
        ++ghx_wraps;
    }
'@
$process = [System.Diagnostics.ProcessStartInfo]::new()
$process.WorkingDirectory = $root
$process.FileName = Join-Path $Msys 'usr\bin\bash.exe'
$process.UseShellExecute = $false
$process.CreateNoWindow = $true
$process.RedirectStandardInput = $true
$process.StandardInputEncoding = [Text.UTF8Encoding]::new($false)
$process.Environment['NXDK_DIR'] = $prefix
$process.Environment['PATH'] = "$Msys\clang64\bin;$Msys\usr\bin;$sdk\bin;$env:PATH"
foreach ($key in 'HOME','USERPROFILE','TEMP','TMP','TMPDIR','XDG_CACHE_HOME') { $process.Environment[$key] = $scratch }
$flags = @('--noprofile','--norc',"$prefix/bin/nxdk-cc",'-O2','-DXBOX','-Ixbox',
           "-I$prefix/lib/pbkit",'-fms-compatibility-version=19.29','-x','c')
if ($Emit) { $flags += @('-c','-o','build/xbox/ghx_pbkit.obj') }
else { $flags += '-fsyntax-only' }
foreach ($arg in ($flags + '-')) { $process.ArgumentList.Add($arg) }
$compiler = [System.Diagnostics.Process]::Start($process)
try {
    $compiler.StandardInput.Write($source)
    $compiler.StandardInput.Close()
    $compiler.WaitForExit()
    if ($compiler.ExitCode) { throw "Xbox pbkit compilation failed ($($compiler.ExitCode))." }
} finally {
    $compiler.Dispose()
}
