# C647 S0b (Infrastructure #220): per-second host watcher for one row, started hidden by s0b_c647.ps1 next to the game.
# Writes a CSV: wall time, user idle s, game window foreground / minimised, display state + lid (Windows power-setting
# notifications, '#event' lines when they change), GPU engine utilisation (WMI GPUEngine, not localised): our 3D / copy and
# the busiest other process on the 3D engine, our process CPU % of one core. Stops when the game exits or after $MaxSec. No installs.
param([int]$GamePid, [string]$Out, [int]$MaxSec = 420)
$ErrorActionPreference = "SilentlyContinue"
Add-Type -ReferencedAssemblies System.Windows.Forms -TypeDefinition @'
using System; using System.Runtime.InteropServices; using System.Windows.Forms;
public class S0bPow : NativeWindow {
    [DllImport("user32.dll")] static extern IntPtr RegisterPowerSettingNotification(IntPtr h, ref Guid g, int flags);
    [StructLayout(LayoutKind.Sequential)] struct LII { public uint cb; public uint t; }
    [DllImport("user32.dll")] static extern bool GetLastInputInfo(ref LII p);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] public static extern bool IsIconic(IntPtr h);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    public static Guid Display = new Guid("6FE69556-704A-47A0-8F24-C28D936FDA47");   // GUID_CONSOLE_DISPLAY_STATE 0 off 1 on 2 dimmed
    public static Guid Lid = new Guid("BA3E0F4D-B817-4094-A2D1-D56379E6A0F3");       // GUID_LIDSWITCH_STATE_CHANGE 0 closed 1 open
    public static Guid Saver = new Guid("E00958C0-C213-4ACE-AC77-FECCED2EEEA5");     // GUID_POWER_SAVING_STATUS (energy saver)
    public int display = -1, lid = -1, saver = -1; public string events = "";
    public S0bPow() {
        CreateHandle(new CreateParams());
        RegisterPowerSettingNotification(Handle, ref Display, 0);
        RegisterPowerSettingNotification(Handle, ref Lid, 0);
        RegisterPowerSettingNotification(Handle, ref Saver, 0);
    }
    protected override void WndProc(ref Message m) {
        if (m.Msg == 0x218 && m.WParam.ToInt64() == 0x8013) {             // WM_POWERBROADCAST / PBT_POWERSETTINGCHANGE
            byte[] g = new byte[16]; Marshal.Copy(m.LParam, g, 0, 16); Guid id = new Guid(g);
            int v = Marshal.ReadInt32(m.LParam, 20);
            string n = id == Display ? "display" : id == Lid ? "lid" : id == Saver ? "energy_saver" : id.ToString();
            if (id == Display) display = v; else if (id == Lid) lid = v; else if (id == Saver) saver = v;
            events += DateTime.Now.ToString("HH:mm:ss.fff") + " " + n + "=" + v + "\n";
        }
        base.WndProc(ref m);
    }
    public static uint IdleSec() { LII l = new LII(); l.cb = 8; GetLastInputInfo(ref l); return ((uint)Environment.TickCount - l.t) / 1000; }
    public static int FgPid() { uint p; GetWindowThreadProcessId(GetForegroundWindow(), out p); return (int)p; }
}
'@
$w = New-Object S0bPow
"# C647 S0b watcher: game pid $GamePid" | Out-File -Encoding ascii $Out
"time,idle_s,game_fg,game_min,display,lid,energy_saver,gpu3d_game,gpucopy_game,gpu3d_other_max,other_pid,game_cpu_pct" | Out-File -Encoding ascii -Append $Out
$t0 = Get-Date; $lastCpu = $null; $lastT = $null
while (((Get-Date) - $t0).TotalSeconds -lt $MaxSec) {
    [System.Windows.Forms.Application]::DoEvents()
    $g = Get-Process -Id $GamePid -ErrorAction SilentlyContinue
    if (-not $g) { break }
    if ($w.events) { $w.events.TrimEnd("`n").Split("`n") | ForEach-Object { "#event " + $_ } | Out-File -Encoding ascii -Append $Out; $w.events = "" }
    $now = Get-Date
    $cpu = $g.TotalProcessorTime.TotalSeconds
    $cpuPct = $(if ($lastCpu -ne $null) { [math]::Round(100 * ($cpu - $lastCpu) / [math]::Max(0.01, ($now - $lastT).TotalSeconds), 0) } else { "" })
    $lastCpu = $cpu; $lastT = $now
    $g3 = 0; $gc = 0; $om = 0; $op = ""
    $eng = @(Get-CimInstance Win32_PerfFormattedData_GPUPerformanceCounters_GPUEngine -ErrorAction SilentlyContinue)
    $other = @{}
    foreach ($e in $eng) {
        if ($e.Name -notmatch '^pid_(\d+)_.*engtype_(\w+)') { continue }
        $pp = [int]$Matches[1]; $et = $Matches[2]; $u = [double]$e.UtilizationPercentage
        if ($pp -eq $GamePid) { if ($et -eq "3D") { $g3 += $u } elseif ($et -eq "Copy") { $gc += $u } }
        elseif ($et -eq "3D" -and $u -gt 0) { $other[$pp] = [double]$other[$pp] + $u }
    }
    foreach ($kv in $other.GetEnumerator()) { if ($kv.Value -gt $om) { $om = $kv.Value; $op = $kv.Key } }
    $h = $g.MainWindowHandle
    $fg = $(if ([S0bPow]::FgPid() -eq $GamePid) { 1 } else { 0 })
    $mn = $(if ($h -ne [IntPtr]::Zero -and [S0bPow]::IsIconic($h)) { 1 } else { 0 })
    ("{0},{1},{2},{3},{4},{5},{6},{7},{8},{9},{10},{11}" -f $now.ToString("HH:mm:ss.f"), [S0bPow]::IdleSec(), $fg, $mn, $w.display, $w.lid, $w.saver,
        [math]::Round($g3, 0), [math]::Round($gc, 0), [math]::Round($om, 0), $op, $cpuPct) | Out-File -Encoding ascii -Append $Out
    $spent = ((Get-Date) - $now).TotalMilliseconds
    for ($i = 0; $i -lt 10 -and $spent -lt 1000; $i++) { [System.Windows.Forms.Application]::DoEvents(); Start-Sleep -Milliseconds 90; $spent = ((Get-Date) - $now).TotalMilliseconds }
}
if ($w.events) { $w.events.TrimEnd("`n").Split("`n") | ForEach-Object { "#event " + $_ } | Out-File -Encoding ascii -Append $Out }
