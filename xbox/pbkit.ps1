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
# A chip error stopped the whole console, its network too, with nothing
# logged. Record it and go on without that draw, as Linux's driver does.
Edit-PbSource 'static DWORD pb_gr_handler(void)' "#include `"fault.inl`"`nstatic DWORD pb_gr_handler(void)"
Edit-PbSource @'
                            pb_show_debug_screen();

                            debugPrint("\n");
'@ @'
                            if (ghx_fault(status, nsource, trapped_address, DataLow)) goto went_on;
                            pb_show_debug_screen();

                            debugPrint("\n");
'@
Edit-PbSource @'
            if (status&NV_PGRAPH_INTR_BUFFER_NOTIFY_PENDING)
            {
                while (VIDEOREG(NV_PGRAPH_STATUS)) {};
'@ @'
went_on:
            if (status&NV_PGRAPH_INTR_BUFFER_NOTIFY_PENDING)
            {
                while (VIDEOREG(NV_PGRAPH_STATUS)) {};
'@
Edit-PbSource 'for(i=0;i<5;i++) pb_BackBufferbReady[i]=0;' 'memset(pb_BackBufferbReady,0,sizeof(pb_BackBufferbReady));'
Edit-PbSource 'static void pb_vbl_handler(void)' "#include `"scanout.inl`"`nstatic void pb_vbl_handler(void)"
Edit-PbSource 'pb_BackBufferIndex[next]=paramA;' "ghx_complete(paramA);`n            pb_BackBufferIndex[next]=paramA;"
Edit-PbSource 'if (pb_BackBufferbReady[next]==1)' 'if (ghx_observe(next))'
Edit-PbSource @'
if (pb_debug_screen_active==0)
        if (pb_BackBufferbReady[pb_BackBufferNxtVBL]==1) VIDEOREG(PCRTC_START)=pb_FBAddr[pb_BackBufferIndex[pb_BackBufferNxtVBL]]&0x03FFFFFF;
'@ 'ghx_select();'
# The command ring: room for a full legal pb_begin/pb_end packet and the jump
# word, never over anything the chip has still to read, however long it takes.
Edit-PbSource "uint32_t *pb_begin(void)`n{" @'
void (*ghx_stuck)(void);
static uint32_t *ghx_free, *ghx_told; // room known to be free; how far the chip has been told to read
static int ghx_lazy;
static uint32_t *ghx_reading(DWORD since)
{
    for (;;) {
        if (ghx_stuck && KeTickCount - since > 5000) ghx_stuck();
        uint32_t *at = (uint32_t *)(*(volatile DWORD *)(pb_DmaUserAddr + 0x44 / 4) | 0x80000000);
        if (at >= pb_Head && at <= pb_Tail) return at;
        // Otherwise it is in a list kept elsewhere, and soon back.
    }
}
static void ghx_tell(void)
{
    if (ghx_told != pb_Put) { pb_start(); ghx_told = pb_Put; }
}
uint32_t *ghx_reserve(unsigned words) // of the ring, all in one piece
{
    if (pb_Put && pb_Tail && pb_Put + words > ghx_free) {
        const DWORD since = KeTickCount;
        uint32_t *at;
        if (pb_Tail - pb_Put <= words) {
            ghx_tell();
            while ((at = ghx_reading(since)) > pb_Put || at == pb_Head) {}
            *pb_Put = 1 + ((DWORD)pb_Head & 0x0fffffff);
            pb_Put = pb_Head;
            ghx_tell();
            ++ghx_wraps;
        }
        while ((at = ghx_reading(since)) > pb_Put && at - pb_Put <= words + 8) {}
        ghx_free = at > pb_Put ? at - 8 : pb_Tail;
    }
    return pb_Put;
}
uint32_t *pb_begin(void)
{
    ghx_reserve(136);
'@
# Waking the chip costs several slow register accesses: do it every 4 KB, and
# whenever something waits for it.
Edit-PbSource "    pb_Put=pEnd;`n`n    pb_start(); //start (or continue) reading and sending data to GPU" @'
    pb_Put=pEnd;
    if (!ghx_lazy || pb_Put < ghx_told || pb_Put - ghx_told >= 1024) ghx_tell();
'@
Edit-PbSource "int pb_busy(void)`n{" "static void ghx_tell(void);`nint pb_busy(void)`n{`n    ghx_tell();"
# What the queue's reader objected to, for the log.
Edit-PbSource "    if (status&NV_PFIFO_INTR_0_DMA_PUSHER_PENDING)`n    {`n" @'
    if (status&NV_PFIFO_INTR_0_DMA_PUSHER_PENDING)
    {
        if (!ghx_reader[0]++) {
            ghx_reader[1] = VIDEOREG(NV_PFIFO_CACHE1_DMA_STATE);
            ghx_reader[2] = VIDEOREG(NV_PFIFO_CACHE1_DMA_GET);
            ghx_reader[3] = VIDEOREG(NV_PFIFO_CACHE1_DMA_SUBROUTINE);
        }
'@
$process = [System.Diagnostics.ProcessStartInfo]::new()
$process.WorkingDirectory = $root
$process.FileName = Join-Path $Msys 'usr\bin\bash.exe'
$process.UseShellExecute = $false
$process.CreateNoWindow = $true
$process.RedirectStandardInput = $true
$process.Environment['NXDK_DIR'] = $prefix
$process.Environment['PATH'] = "$Msys\clang64\bin;$Msys\usr\bin;$sdk\bin;$env:PATH"
foreach ($key in 'HOME','USERPROFILE','TEMP','TMP','TMPDIR','XDG_CACHE_HOME') { $process.Environment[$key] = $scratch }
$flags = @('--noprofile','--norc',"$prefix/bin/nxdk-cc",'-O2','-DXBOX','-Ixbox',
           "-I$prefix/lib/pbkit",'-fms-compatibility-version=19.29','-x','c')
if ($Emit) { $flags += @('-c','-o','build/xbox/ghx_pbkit.obj') }
else { $flags += '-fsyntax-only' }
# None of these arguments contain spaces or quotes.
$process.Arguments = ($flags + '-') -join ' '
$compiler = [System.Diagnostics.Process]::Start($process)
try {
    $bytes = [Text.UTF8Encoding]::new($false).GetBytes($source)
    $compiler.StandardInput.BaseStream.Write($bytes, 0, $bytes.Length)
    $compiler.StandardInput.Close()
    $compiler.WaitForExit()
    if ($compiler.ExitCode) { throw "Xbox pbkit compilation failed ($($compiler.ExitCode))." }
} finally {
    $compiler.Dispose()
}
