# C647 S0f (Infrastructure #346, 08.12.; = #329 s0e_watch.ps1 unchanged): per-second host watcher for one row (= #220's s0b_watch.ps1 + 'weird laptop state'
# columns), started hidden by s0f_measure.ps1 BEFORE the game (phase 'pre' = the background sample of the idle laptop), then
# the game's PID arrives through -PidFile (phase 'game'); stops when the game exits or after $MaxSec. No installs, no admin.
# Columns: wall time + unix time, phase, user idle s, game window foreground / minimised, display / lid / energy saver
# (power-setting notifications, '#event' lines when they change), power source (1 = charger) + battery %, CPU clock
# (effective MHz = Processor Frequency x % Processor Performance: max over the logical CPUs and the average), whole-PC CPU
# busy %, the game's CPU % of one core, the background load in cores (every other process except this watcher, the
# measuring script and nvidia-smi), the top 3 background processes, the load of OneDrive / Windows Update / Defender /
# search indexing (cores), GPU engine use of the game and of the busiest other process, and this watcher's own CPU %.
# Counters via PDH with ENGLISH counter names (PdhAddEnglishCounter: works on a German / any-language Windows).
param([int]$GamePid = 0, [string]$PidFile = "", [string]$Out, [int]$MaxSec = 600, [int]$ScriptPid = 0)
$ErrorActionPreference = "SilentlyContinue"
Add-Type -ReferencedAssemblies System.Windows.Forms -TypeDefinition @'
using System; using System.Collections.Generic; using System.Runtime.InteropServices; using System.Windows.Forms;
public class S0cPow : NativeWindow {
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
    public S0cPow() {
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
public class S0cPdh {
    [DllImport("pdh.dll", CharSet = CharSet.Unicode)] static extern uint PdhOpenQuery(string src, IntPtr user, out IntPtr q);
    [DllImport("pdh.dll", CharSet = CharSet.Unicode)] static extern uint PdhAddEnglishCounter(IntPtr q, string path, IntPtr user, out IntPtr c);
    [DllImport("pdh.dll")] static extern uint PdhCollectQueryData(IntPtr q);
    [DllImport("pdh.dll", CharSet = CharSet.Unicode)] static extern uint PdhGetFormattedCounterArray(IntPtr c, uint fmt, ref uint size, out uint count, IntPtr buf);
    IntPtr q; Dictionary<string, IntPtr> cs = new Dictionary<string, IntPtr>();
    public S0cPdh() { PdhOpenQuery(null, IntPtr.Zero, out q); }
    public bool Add(string key, string path) { IntPtr c; if (PdhAddEnglishCounter(q, path, IntPtr.Zero, out c) != 0) return false; cs[key] = c; return true; }
    public void Collect() { PdhCollectQueryData(q); }
    // instance name -> value (duplicate names are summed); PDH_FMT_DOUBLE | PDH_FMT_NOCAP100
    public Dictionary<string, double> Get(string key) {
        var d = new Dictionary<string, double>(); IntPtr c; if (!cs.TryGetValue(key, out c)) return d;
        uint size = 0, n = 0; PdhGetFormattedCounterArray(c, 0x8200, ref size, out n, IntPtr.Zero);
        if (size == 0) return d;
        IntPtr buf = Marshal.AllocHGlobal((int)size);
        try {
            if (PdhGetFormattedCounterArray(c, 0x8200, ref size, out n, buf) != 0) return d;
            int item = 24, off = 8;   // {LPWSTR name; {DWORD status; (pad) double}}: 8-byte aligned value on x64 and x86
            for (int i = 0; i < n; i++) {
                IntPtr it = new IntPtr(buf.ToInt64() + (long)i * item);
                string nm = Marshal.PtrToStringUni(Marshal.ReadIntPtr(it));
                uint st = (uint)Marshal.ReadInt32(it, off);
                if (st != 0 && st != 1) continue;                           // PDH_CSTATUS_VALID_DATA / NEW_DATA
                double v = BitConverter.Int64BitsToDouble(Marshal.ReadInt64(it, off + 8));
                double o; d[nm] = d.TryGetValue(nm, out o) ? o + v : v;
            }
        } finally { Marshal.FreeHGlobal(buf); }
        return d;
    }
}
'@
$w = New-Object S0cPow
$pdh = New-Object S0cPdh
$v2 = $pdh.Add("proc", "\Process V2(*)\% Processor Time")               # instances 'name:pid' (Windows 10 2004+ / 11)
if (-not $v2) { $null = $pdh.Add("proc", "\Process(*)\% Processor Time") } # older Windows: names only (powershell excluded by name)
$null = $pdh.Add("perf", "\Processor Information(*)\% Processor Performance")
$null = $pdh.Add("freq", "\Processor Information(*)\Processor Frequency")
$null = $pdh.Add("busy", "\Processor Information(_Total)\% Processor Time")
$null = $pdh.Add("gpu", "\GPU Engine(*)\Utilization Percentage")
$pdh.Collect()
Add-Type -AssemblyName System.Windows.Forms
$groups = [ordered]@{
    onedrive = @("onedrive", "onedrive.sync.service", "onedrivestandaloneupdater", "filecoauth", "filesynchelper")
    winupdate = @("tiworker", "trustedinstaller", "mousocoreworker", "usoclient", "wuauclt", "waasmedicagent", "sihclient", "msiexec", "dismhost", "setuphost", "updateplatform", "musnotification", "musnotifyicon", "compattelrunner")
    defender = @("msmpeng", "mpdefendercoreservice", "nissrv", "mpcmdrun", "securityhealthservice", "smartscreen")
    indexer = @("searchindexer", "searchprotocolhost", "searchfilterhost")
}
# not background: the measurement's own helpers and what the game itself causes (window composition, kernel / interrupts,
# the console showing the progress)
$ign = @("nvidia-smi", "dwm", "system", "secure system", "registry", "memory compression", "conhost", "openconsole", "windowsterminal")
$ncpu = [Environment]::ProcessorCount
"# C647 S0f watcher: game pid $GamePid, script pid $ScriptPid, logical CPUs $ncpu, process counter " + $(if ($v2) { "Process V2" } else { "Process" }) | Out-File -Encoding ascii $Out
"time,t_unix,phase,idle_s,game_fg,game_min,display,lid,energy_saver,ac,batt_pct,cpu_mhz_max,cpu_mhz_avg,sys_cpu_pct,game_cpu_pct,bg_cores,top_bg,onedrive,winupdate,defender,indexer,gpu3d_game,gpucopy_game,gpu3d_other_max,other_pid,self_cpu_pct" | Out-File -Encoding ascii -Append $Out
$t0 = Get-Date; $me = $PID; $g = $null
Start-Sleep -Milliseconds 1000
while (((Get-Date) - $t0).TotalSeconds -lt $MaxSec) {
    [System.Windows.Forms.Application]::DoEvents()
    if ($GamePid -eq 0 -and $PidFile -and (Test-Path $PidFile)) { $GamePid = [int]((Get-Content $PidFile -TotalCount 1) -replace '\D', '') }
    if ($GamePid -ne 0) {
        if (-not $g) { $g = Get-Process -Id $GamePid -ErrorAction SilentlyContinue }
        if (-not $g -or $g.HasExited) { break }
    }
    if ($w.events) { $w.events.TrimEnd("`n").Split("`n") | ForEach-Object { "#event " + $_ } | Out-File -Encoding ascii -Append $Out; $w.events = "" }
    $now = Get-Date
    $pdh.Collect()
    # --- CPU clock + whole-PC busy
    $perf = $pdh.Get("perf"); $freq = $pdh.Get("freq"); $busy = $pdh.Get("busy")
    $mx = 0.0; $avg = ""
    foreach ($kv in $perf.GetEnumerator()) {
        $f = [double]$freq[$kv.Key]
        if ($f -le 0) { continue }
        $mhz = $f * $kv.Value / 100.0
        if ($kv.Key -match '_Total') { if ($kv.Key -eq "_Total") { $avg = [math]::Round($mhz, 0) } } elseif ($mhz -gt $mx) { $mx = $mhz }
    }
    $sysb = ""; foreach ($kv in $busy.GetEnumerator()) { $sysb = [math]::Round($kv.Value, 0) }
    # --- processes: the game, this watcher, the script, background
    $proc = $pdh.Get("proc")
    $gameCpu = 0.0; $selfCpu = 0.0; $bg = 0.0; $by = @{}; $grp = @{}; foreach ($gk in $groups.Keys) { $grp[$gk] = 0.0 }
    foreach ($kv in $proc.GetEnumerator()) {
        $nm = $kv.Key; $pp = -1
        if ($nm -match '^(.*):(\d+)$') { $nm = $Matches[1]; $pp = [int]$Matches[2] }
        $nl = ($nm -replace '#\d+$', '').ToLower()
        if ($nl -eq "_total" -or $nl -eq "idle") { continue }
        $u = [double]$kv.Value
        if ($pp -eq $GamePid -or ($pp -lt 0 -and $nl -eq "driver_recompiled")) { $gameCpu += $u; continue }
        if ($pp -eq $me) { $selfCpu += $u; continue }
        if ($pp -eq $ScriptPid -or ($pp -lt 0 -and $nl -eq "powershell") -or $ign -contains $nl) { continue }
        if ($u -le 0) { continue }
        $bg += $u; $by[$nl] = [double]$by[$nl] + $u
        foreach ($gk in $groups.Keys) { if ($groups[$gk] -contains $nl) { $grp[$gk] += $u } }
    }
    $top = (@($by.GetEnumerator() | Sort-Object Value -Descending | Select-Object -First 3) | ForEach-Object { "{0}:{1:0}" -f ($_.Key -replace '[,;:\s]', '_'), $_.Value }) -join ";"
    # --- GPU engines (instance 'pid_<pid>_luid_..._engtype_<type>')
    $g3 = 0.0; $gc = 0.0; $om = 0.0; $op = ""; $other = @{}
    foreach ($kv in ($pdh.Get("gpu")).GetEnumerator()) {
        if ($kv.Key -notmatch '^pid_(\d+)_.*engtype_(\w+)') { continue }
        $pp = [int]$Matches[1]; $et = $Matches[2]; $u = [double]$kv.Value
        if ($GamePid -ne 0 -and $pp -eq $GamePid) { if ($et -eq "3D") { $g3 += $u } elseif ($et -eq "Copy") { $gc += $u } }
        elseif ($et -eq "3D" -and $u -gt 0) { $other[$pp] = [double]$other[$pp] + $u }
    }
    foreach ($kv in $other.GetEnumerator()) { if ($kv.Value -gt $om) { $om = $kv.Value; $op = $kv.Key } }
    # --- power source / battery, window state
    $ps = [System.Windows.Forms.SystemInformation]::PowerStatus
    $ac = $(if ($ps.PowerLineStatus -eq "Online") { 1 } elseif ($ps.PowerLineStatus -eq "Offline") { 0 } else { "" })
    $bp = $(if ($ps.BatteryChargeStatus -band 128) { "" } else { [int]($ps.BatteryLifePercent * 100) })   # 128 = no battery
    $fg = ""; $mn = ""
    if ($g) { $h = $g.MainWindowHandle; $fg = $(if ([S0cPow]::FgPid() -eq $GamePid) { 1 } else { 0 }); $mn = $(if ($h -ne [IntPtr]::Zero -and [S0cPow]::IsIconic($h)) { 1 } else { 0 }) }
    $tu = [math]::Round(($now.ToUniversalTime() - [datetime]'1970-01-01').TotalSeconds, 1)
    ("{0},{1},{2},{3},{4},{5},{6},{7},{8},{9},{10},{11},{12},{13},{14},{15},{16},{17},{18},{19},{20},{21},{22},{23},{24},{25}" -f $now.ToString("HH:mm:ss.f"), $tu,
        $(if ($GamePid -ne 0) { "game" } else { "pre" }), [S0cPow]::IdleSec(), $fg, $mn, $w.display, $w.lid, $w.saver, $ac, $bp,
        [math]::Round($mx, 0), $avg, $sysb, [math]::Round($gameCpu, 0), [math]::Round($bg / 100.0, 2), $top,
        [math]::Round($grp.onedrive / 100.0, 2), [math]::Round($grp.winupdate / 100.0, 2), [math]::Round($grp.defender / 100.0, 2), [math]::Round($grp.indexer / 100.0, 2),
        [math]::Round($g3, 0), [math]::Round($gc, 0), [math]::Round($om, 0), $op, [math]::Round($selfCpu, 0)) | Out-File -Encoding ascii -Append $Out
    $spent = ((Get-Date) - $now).TotalMilliseconds
    for ($i = 0; $i -lt 12 -and $spent -lt 1000; $i++) { [System.Windows.Forms.Application]::DoEvents(); Start-Sleep -Milliseconds 80; $spent = ((Get-Date) - $now).TotalMilliseconds }
}
if ($w.events) { $w.events.TrimEnd("`n").Split("`n") | ForEach-Object { "#event " + $_ } | Out-File -Encoding ascii -Append $Out }
