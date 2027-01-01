# Windows peak RSS wrapper for scripts/release/peak-rss.sh (Wave 2.2):
# Runs <command> [args...] in <dir>, measures max(PeakWorkingSetSize, PeakPagefileUsage / PrivateUsage) via Win32
# GetProcessMemoryInfo (keeping the process handle open across exit so short-lived processes still report a peak),
# writes `<exit> <peak KB>` to <result>, and exits with the child's exit code.
if ($args.Count -lt 3) {
    [Console]::Error.WriteLine("usage: peak-rss.ps1 <result> <dir> <command> [args...]")
    exit 2
}
$ResultPath = [string]$args[0]
$WorkDir = [string]$args[1]
$Command = [string]$args[2]
[string[]]$Rest = if ($args.Count -gt 3) { @($args[3..($args.Count - 1)] | ForEach-Object { [string]$_ }) } else { @() }

$ErrorActionPreference = 'Stop'

Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;

public static class BynPeakRss {
    [StructLayout(LayoutKind.Sequential)]
    public struct PROCESS_MEMORY_COUNTERS_EX {
        public uint cb;
        public uint PageFaultCount;
        public UIntPtr PeakWorkingSetSize;
        public UIntPtr WorkingSetSize;
        public UIntPtr QuotaPeakPagedPoolUsage;
        public UIntPtr QuotaPagedPoolUsage;
        public UIntPtr QuotaPeakNonPagedPoolUsage;
        public UIntPtr QuotaNonPagedPoolUsage;
        public UIntPtr PagefileUsage;
        public UIntPtr PeakPagefileUsage;
        public UIntPtr PrivateUsage;
    }

    [DllImport("psapi.dll", SetLastError = true)]
    public static extern bool GetProcessMemoryInfo(IntPtr hProcess, out PROCESS_MEMORY_COUNTERS_EX counters, uint size);

    public static long ReadPeakKb(IntPtr handle) {
        PROCESS_MEMORY_COUNTERS_EX c = new PROCESS_MEMORY_COUNTERS_EX();
        c.cb = (uint)Marshal.SizeOf(typeof(PROCESS_MEMORY_COUNTERS_EX));
        if (!GetProcessMemoryInfo(handle, out c, c.cb)) return 0;
        ulong ws = c.PeakWorkingSetSize.ToUInt64();
        ulong priv = c.PeakPagefileUsage.ToUInt64();
        ulong curPriv = c.PrivateUsage.ToUInt64();
        ulong maxBytes = ws;
        if (priv > maxBytes) maxBytes = priv;
        if (curPriv > maxBytes) maxBytes = curPriv;
        return (long)(maxBytes / 1024UL);
    }
}
"@

function Quote-Arg([string]$a) {
    if ($null -eq $a -or $a.Length -eq 0) { return '""' }
    if ($a -notmatch '[\s"]') { return $a }
    $sb = New-Object System.Text.StringBuilder
    [void]$sb.Append('"')
    $slashes = 0
    for ($i = 0; $i -lt $a.Length; $i++) {
        $ch = $a[$i]
        if ($ch -eq '\') {
            $slashes++
        } elseif ($ch -eq '"') {
            [void]$sb.Append('\', $slashes * 2 + 1)
            [void]$sb.Append('"')
            $slashes = 0
        } else {
            if ($slashes -gt 0) {
                [void]$sb.Append('\', $slashes)
                $slashes = 0
            }
            [void]$sb.Append($ch)
        }
    }
    if ($slashes -gt 0) { [void]$sb.Append('\', $slashes * 2) }
    [void]$sb.Append('"')
    return $sb.ToString()
}

$resolvedCommand = $Command
if (-not (Test-Path -LiteralPath $resolvedCommand -PathType Leaf)) {
    if (Test-Path -LiteralPath "$resolvedCommand.exe" -PathType Leaf) {
        $resolvedCommand = "$resolvedCommand.exe"
    } else {
        $gc = Get-Command -Name $Command -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
        if (-not $gc) {
            $gc = Get-Command -Name $Command -ErrorAction SilentlyContinue | Select-Object -First 1
        }
        if ($gc) {
            if ($gc.Source) { $resolvedCommand = $gc.Source }
            elseif ($gc.Path) { $resolvedCommand = $gc.Path }
        }
    }
}

$psi = New-Object System.Diagnostics.ProcessStartInfo
$psi.FileName = $resolvedCommand
$psi.WorkingDirectory = $WorkDir
$psi.UseShellExecute = $false
if ($Rest -and $Rest.Count -gt 0) {
    $psi.Arguments = ($Rest | ForEach-Object { Quote-Arg $_ }) -join ' '
}

$proc = New-Object System.Diagnostics.Process
$proc.StartInfo = $psi
if (-not $proc.Start()) {
    [System.IO.File]::WriteAllText($ResultPath, "127 0`n")
    exit 127
}

[long]$peakKb = 0
while (-not $proc.WaitForExit(10)) {
    $k = [BynPeakRss]::ReadPeakKb($proc.Handle)
    if ($k -gt $peakKb) { $peakKb = $k }
}
$finalKb = [BynPeakRss]::ReadPeakKb($proc.Handle)
if ($finalKb -gt $peakKb) { $peakKb = $finalKb }
$code = $proc.ExitCode
$proc.Dispose()

[System.IO.File]::WriteAllText($ResultPath, "$code $peakKb`n")
exit $code
