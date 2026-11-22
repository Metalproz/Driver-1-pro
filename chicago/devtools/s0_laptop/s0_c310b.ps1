# C310 laptop measurement 2 (Infrastructure #124, 12.11.; = #104's s0_c310.ps1 with new rows). Run 1 (12.11., battery)
# showed: the Uncap CPU ceiling rule (C189 / C209) cut 200 -> 100 % on the short laptop host, then 30-87 % of the frames
# needed 3 vblanks = the game at 66-77 % speed for up to a minute. Rows now: old ceiling rule vs CHI_C310_OC=1 (no cut while
# the frames are on time, climb on late frames), Chicago + Miami, + developer recorders off, + a repeat of row 1 (drift).
# Every row starts from the SAME Uncap memory (this folder's oc_host_<PC>.txt is restored before each row = where your
# play starts), 10 s warm-up, then $Secs s measured. Results per run: s0_c310b_<battery|ac>_<HHmm>.json + s0_logs/<same>/.
# Run it once as you play (on battery) and, if asked, once plugged in: each run keeps its own files.
# C310 laptop pacing measurement (Infrastructure #104, 10.11.; built on the C201 S0 script s0_measure.ps1).
# User (probe 46): "the FPS stays consistent, but the game sometimes speeds up or slows down (the frames look like they try
# to catch up)". Each row starts the game from this folder with YOUR settings.toml / Mods state (as you play), goes to Take a
# Ride -> city -> Day by itself through the game's debug port (pad input from the debug server, so focus does not matter),
# drives for $Secs seconds (throttle, holds a heading, reverses when stuck, Invincibility on) and closes the game. The game
# writes one CSV row per frame-pacer call (PSX_C310_LOG): wall time, vblank, game frame, pacer debt / wait, Uncap CPU %,
# emulation-thread busy time, loading / spool words. Rows: old pacer vs the new smooth catch-up (PSX_C310_PACE), Chicago and
# Miami, plus two rows that show what the developer recorders and Extra draw cost on this PC.
# Fully automatic and silent: no console window (the .bat starts this hidden), game audio goes to SDL's 'dummy' driver; only
# the game window shows (in front, as when you play: Windows slows background windows). Nothing to click.
# Progress: 'S0 status.txt' in this folder; at the end 'S0 done.txt' + s0_c310_result.json + s0_logs\c310_row*.csv.
# Own memory-card folder s0_saves, debug port 4371; settings.toml and mods/state.toml are backed up and restored.
# -Rows 1,3: only those rows (tests). -NoFocus: don't bring the window to the front (desktop tests). -AllowOtherGames: only
# a game started from THIS folder blocks the run (desktop tests). -Headless: no window at all, paced like a window
# (PSX_C310_HEADLESS_PACE=1; desktop tests of the script itself, measures no renderer / present cost).
param([int]$Secs = 75, [int]$Port = 4371, [switch]$NoFocus, [switch]$AllowOtherGames, [switch]$Headless, [int[]]$Rows = @(1, 2, 3, 4, 5, 6))
$ErrorActionPreference = "Stop"
$dir = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $dir
$statusFile = Join-Path $dir "S0 status.txt"
$doneFile = Join-Path $dir "S0 done.txt"
function Status([string]$t) { Set-Content -Path $statusFile -Value ("{0:HH:mm:ss} {1}" -f (Get-Date), $t) -Encoding utf8 }
Remove-Item $doneFile -ErrorAction SilentlyContinue
$exe = Join-Path $dir "Driver_Recompiled.exe"
if (-not (Test-Path $exe)) { Status "Driver_Recompiled.exe not found next to this script."; exit 1 }
# C632 (Infrastructure #203): the Uncap memory file the game uses. An exe with C632 (and CHI_C632 not 0) names it
# oc_host_<8 hex>.txt = FNV-1a 32-bit of the sanitised PC name (driver_gameplay.c c632_path) and renames the old
# PC-named file once; an older exe (or CHI_C632=0) uses oc_host_<the PC name>.txt. This does the same rename.
function Get-OcHostFile([string]$folder, [string]$exePath) {
    $m = $env:CHI_C189_HOST; if (-not $m) { $m = $env:COMPUTERNAME }; if (-not $m) { $m = $env:HOSTNAME }; if (-not $m) { $m = "host" }
    $sb = New-Object System.Text.StringBuilder
    foreach ($b in [System.Text.Encoding]::Default.GetBytes($m)) {
        if ($sb.Length -ge 47) { break }
        if (($b -ge 65 -and $b -le 90) -or ($b -ge 97 -and $b -le 122) -or ($b -ge 48 -and $b -le 57) -or $b -eq 45) { [void]$sb.Append([char]$b) } else { [void]$sb.Append('_') }
    }
    $nm = $sb.ToString(); if (-not $nm) { $nm = "host" }
    $old = Join-Path $folder ("oc_host_" + $nm + ".txt")
    $c632 = $env:CHI_C632 -ne "0"
    if ($c632) { try { $c632 = [System.Text.Encoding]::ASCII.GetString([System.IO.File]::ReadAllBytes($exePath)).Contains("oc_host_%08x.txt") } catch { $c632 = $false } }
    if (-not $c632) { return $old }
    [long]$h = 2166136261
    foreach ($b in [System.Text.Encoding]::ASCII.GetBytes($nm)) { $h = (($h -bxor $b) * 16777619) % 4294967296 }
    $new = Join-Path $folder ("oc_host_" + $h.ToString("x8") + ".txt")
    if (-not (Test-Path $new) -and -not (Test-Path ($new + ".tmp"))) {
        if (Test-Path $old) { Move-Item $old $new -ErrorAction SilentlyContinue }
        if (-not (Test-Path $old) -and (Test-Path ($old + ".tmp"))) { Move-Item ($old + ".tmp") ($new + ".tmp") -ErrorAction SilentlyContinue }
    }
    return $new
}
$running = @(Get-Process -Name Driver_Recompiled -ErrorAction SilentlyContinue)
if ($AllowOtherGames) { $running = @($running | Where-Object { $_.Path -and ($_.Path -ieq $exe) }) }
if ($running.Count -gt 0) { Status "NOT RUN: a Driver game is running. Close it, then start 'S0 measure.bat' again."; exit 1 }

function Send-Cmd([string]$json) {
    $c = New-Object System.Net.Sockets.TcpClient
    $c.ReceiveTimeout = 20000
    $c.Connect("127.0.0.1", $Port)
    $s = $c.GetStream()
    $b = [System.Text.Encoding]::UTF8.GetBytes($json + "`n")
    $s.Write($b, 0, $b.Length)
    $ms = New-Object System.IO.MemoryStream
    $buf = New-Object byte[] 65536
    do {
        $n = $s.Read($buf, 0, $buf.Length)
        if ($n -gt 0) { $ms.Write($buf, 0, $n) }
        $t = [System.Text.Encoding]::UTF8.GetString($ms.ToArray())
    } while ($n -gt 0 -and -not $t.EndsWith("`n"))
    $c.Close()
    return ($t.Split("`n")[0] | ConvertFrom-Json)
}
function Read-Bytes([string]$addr, [int]$len) {
    $h = (Send-Cmd ('{"id":1,"cmd":"read_ram","addr":"0x' + $addr + '","len":' + $len + '}')).hex
    $b = New-Object byte[] ($h.Length / 2)
    for ($i = 0; $i -lt $b.Length; $i++) { $b[$i] = [Convert]::ToByte($h.Substring(2 * $i, 2), 16) }
    return $b
}
function Read-Word([string]$addr) { return [BitConverter]::ToUInt32((Read-Bytes $addr 4), 0) }
function Write-Word([string]$addr, [uint32]$v) {      # write_ram = one byte per call ('val')
    $a = [Convert]::ToUInt32($addr, 16); $b = [BitConverter]::GetBytes($v)
    for ($i = 0; $i -lt 4; $i++) { $null = Send-Cmd ('{"id":1,"cmd":"write_ram","addr":"0x' + ($a + $i).ToString("X8") + '","val":' + $b[$i] + '}') }
}
function Test-Port {
    try { $c = New-Object System.Net.Sockets.TcpClient; $c.Connect("127.0.0.1", $Port); $c.Close(); return $true } catch { return $false }
}
function Wait-Port {
    for ($i = 0; $i -lt 180; $i++) {
        if ($p.HasExited) { return $false }
        try { $null = Send-Cmd '{"id":1,"cmd":"frame"}'; return $true } catch { Start-Sleep -Milliseconds 500 }
    }
    return $false
}
function Set-Feature([string]$text, [string]$id, [bool]$on) {
    $parts = [regex]::Split($text, '(?m)^(?=\[\[feature\]\])')
    $keep = $parts | Where-Object { -not ($_ -match 'package_id\s*=\s*"driver\.personal"' -and $_ -match ('(?m)^id\s*=\s*"' + $id + '"')) }
    return ($keep -join "").TrimEnd() + "`n`n[[feature]]`npackage_id = `"driver.personal`"`nid = `"$id`"`nenabled = " + $(if ($on) { "true" } else { "false" }) + "`n"
}

# --- automatic menu (runner session.menu: main_to / cursor_to / fe_press; C213 wipes settle in game time) -------------
# VSYNC 0x80095250, frame counter 0x800970D8, player position 0x8009B0BC, frontend screen 0x801CDE5C (2 = city list),
# main-menu cursor 0x801CDE60 (5 = Take a Ride), city-list cursor 0x801CE088, page title pointer 0x9F0821D8 (plugin),
# C213 wipe count 0x800939F0 / marker 0x800939F4, Invincibility 0x8009681C.
$BTN = @{ select = 0; start = 3; up = 4; right = 5; down = 6; left = 7; triangle = 12; circle = 13; cross = 14; square = 15 }
function Get-Vs { return [int64](Read-Word '80095250') }
function Wait-Vbl([int]$n, [double]$maxSec = 20) {
    $v0 = Get-Vs; $t0 = Get-Date
    while (((Get-Vs) - $v0) -lt $n -and ((Get-Date) - $t0).TotalSeconds -lt $maxSec) { Start-Sleep -Milliseconds 40 }
}
function Test-InLevel { $b = Read-Bytes '8009B0BC' 12; return (($b | Where-Object { $_ -ne 0 }).Count -gt 0) }
function Write-MenuLog([string]$what) {
    $sc = -1; $cu = -1; $vs = -1
    try { $sc = Read-Word '801CDE5C'; $cu = Read-Word '801CE088'; $vs = Get-Vs } catch { }
    Add-Content -Path $script:menuLog -Value ("{0:HH:mm:ss.fff} vs {1} screen {2} cursor {3} : {4}" -f (Get-Date), $vs, $sc, $cu, $what)
}
function Wait-Settle([double]$timeout = 20) {
    if ((Read-Word '800939F4') -ne 0x33313243) { return }
    $v0 = Get-Vs; $t0 = Get-Date
    while (((Get-Date) - $t0).TotalSeconds -lt $timeout -and ((Read-Word '800939F0') -ne 0 -or ((Get-Vs) - $v0) -lt 8)) { Start-Sleep -Milliseconds 30 }
    $v1 = Get-Vs
    while (((Get-Date) - $t0).TotalSeconds -lt $timeout -and ((Get-Vs) - $v1) -lt 24) { Start-Sleep -Milliseconds 30 }
}
function Press-Menu([string]$b, [int]$afterVbl = 30) {
    $mask = 0xFFFF -band (-bnot (1 -shl $BTN[$b]))
    $v0 = Get-Vs; $t0 = Get-Date
    $null = Send-Cmd ('{"id":1,"cmd":"set_input","buttons":"0x' + $mask.ToString("X4") + '"}')
    while ((((Get-Date) - $t0).TotalSeconds -lt 0.12 -or ((Get-Vs) - $v0) -lt 4) -and ((Get-Date) - $t0).TotalSeconds -lt 10) { Start-Sleep -Milliseconds 10 }
    $null = Send-Cmd '{"id":1,"cmd":"clear_input"}'
    Wait-Settle
    Wait-Vbl $afterVbl
    Write-MenuLog $b
}
function Wait-Until([scriptblock]$cond, [double]$timeout) {
    $t0 = Get-Date
    while (((Get-Date) - $t0).TotalSeconds -lt $timeout) {
        if ($p.HasExited) { return $false }
        try { if (& $cond) { return $true } } catch { }
        Start-Sleep -Milliseconds 250
    }
    return $false
}
function Cursor-To([int]$row, [double]$timeout = 60) {      # city list: DOWN until the cursor word says $row
    $t0 = Get-Date; $n = 0
    while (((Get-Date) - $t0).TotalSeconds -lt $timeout -and $n -lt 40) {
        if ((Read-Word '801CE088') -eq $row) { return $true }
        Press-Menu "down" 15; $n++
    }
    return ((Read-Word '801CE088') -eq $row)
}
# returns "" when the level is loading / loaded, else what went wrong
function Start-Ride([string]$city) {
    if (-not (Wait-Until { ((Send-Cmd '{"id":1,"cmd":"frame"}').frame -ge 2300) } 300)) { return "the game did not reach its title screen" }
    Write-MenuLog "boot done"
    Press-Menu "triangle" 120
    for ($i = 0; $i -lt 24 -and (Read-Word '801CDE60') -ne 5; $i++) { Press-Menu "right" }
    if ((Read-Word '801CDE60') -ne 5) { return "Take a Ride not reached on the main menu" }
    Press-Menu "cross"
    if (-not (Wait-Until { (Read-Word '801CDE5C') -eq 2 } 30)) { return ("Take a Ride's city list did not open (screen {0})" -f (Read-Word '801CDE5C')) }
    if ($city -eq "chicago") {
        if (-not (Cursor-To 7)) { return "the cursor did not reach 'Driver 2 cities'" }
        $title = Read-Word '9F0821D8'
        Press-Menu "cross" 60
        $null = Wait-Until { (Read-Word '9F0821D8') -ne $title } 15
        if (-not (Cursor-To 0)) { return "the cursor did not reach Chicago" }
    } else {
        if (-not (Cursor-To 0)) { return "the cursor did not reach Miami" }
    }
    Press-Menu "cross" 60                            # city -> Day / Night (cursor on Day)
    Press-Menu "cross" 60                            # Day
    $packs = @(Get-ChildItem (Join-Path $dir "mods\packages\driver.chicago\*\assets\cars\index.bin") -ErrorAction SilentlyContinue)
    if ($packs.Count -gt 0) { Press-Menu "cross" 60; Press-Menu "cross" 10 }   # car groups -> first car of the list
    if (-not (Wait-Until { Test-InLevel } 300)) { return ("no level after the menu (screen {0})" -f (Read-Word '801CDE5C')) }
    Write-MenuLog "in level"
    return ""
}
function Wait-Level {
    $t0 = Get-Date; $run = 0; $last = $null
    while (((Get-Date) - $t0).TotalSeconds -lt 300) {
        Start-Sleep -Milliseconds 1000
        try { $f = Read-Word '800970D8' } catch { return $false }
        $rp = ((Read-Word '80096898') -shr 8) -band 0xFF
        if ($last -ne $null -and $f -ne $last -and $rp -eq 0) { $run++ } else { $run = 0 }
        $last = $f
        if ($run -ge 4) { return $true }
    }
    return $false
}
# drive like the runner's session.drive: throttle, hold the first heading, reverse when stuck
function Get-Pos { $b = Read-Bytes '8009B0BC' 12; return @([BitConverter]::ToInt32($b, 0), [BitConverter]::ToInt32($b, 8)) }
function Drive([double]$secs) {
    $t0 = Get-Date; $last = Get-Pos; $stuck = 0; $rev = 0; $want = $null; $start = $last
    while (((Get-Date) - $t0).TotalSeconds -lt $secs) {
        if ($p.HasExited) { return }
        $pos = Get-Pos; $mx = $pos[0] - $last[0]; $mz = $pos[1] - $last[1]; $spd = [math]::Sqrt($mx * $mx + $mz * $mz); $last = $pos
        if ($want -eq $null -and ((Get-Date) - $t0).TotalSeconds -gt 2.5) {
            $dx = $pos[0] - $start[0]; $dz = $pos[1] - $start[1]
            if ([math]::Sqrt($dx * $dx + $dz * $dz) -gt 200) { $want = [math]::Atan2($dx, $dz) }
        }
        $stuck = $(if ($spd -lt 30) { $stuck + 1 } else { 0 })
        $m = 0xFFFF -band (-bnot (1 -shl $BTN.cross))
        if ($rev -gt 0) { $m = 0xFFFF -band (-bnot (1 -shl $BTN.square)); $rev-- }
        elseif ($stuck -gt 8) { $rev = 6; $stuck = 0 }
        elseif ($want -ne $null -and $spd -gt 40) {
            $err = (([math]::Atan2($mx, $mz) - $want + 3 * [math]::PI) % (2 * [math]::PI)) - [math]::PI
            if ([math]::Abs($err) -gt 0.14) { $m = $m -band (-bnot (1 -shl $(if ($err -gt 0) { $BTN.left } else { $BTN.right }))) }
        }
        $null = Send-Cmd ('{"id":1,"cmd":"set_input","buttons":"0x' + $m.ToString("X4") + '"}')
        Start-Sleep -Milliseconds 250
    }
    $null = Send-Cmd '{"id":1,"cmd":"clear_input"}'
}

Add-Type -Namespace S0 -Name Win -MemberDefinition @'
[DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
[DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int cmd);
[DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
[DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);
'@
function Show-Game {
    for ($i = 0; $i -lt 3; $i++) {
        $p.Refresh(); $h = $p.MainWindowHandle
        if ($h -eq [IntPtr]::Zero) { Start-Sleep -Milliseconds 500; continue }
        if ([S0.Win]::GetForegroundWindow() -eq $h) { return $true }
        [S0.Win]::keybd_event(0x12, 0, 0, [UIntPtr]::Zero); [S0.Win]::keybd_event(0x12, 0, 2, [UIntPtr]::Zero)
        $null = [S0.Win]::ShowWindow($h, 9); $null = [S0.Win]::SetForegroundWindow($h)
        Start-Sleep -Milliseconds 300
        if ([S0.Win]::GetForegroundWindow() -eq $h) { return $true }
    }
    return $false
}

if (Test-Port) { Status "NOT RUN: port $Port is in use (another game or tool). Close it, then start 'S0 measure.bat' again."; exit 1 }
$settings = Join-Path $dir "settings.toml"
$orig = [System.IO.File]::ReadAllText($settings)
Copy-Item $settings (Join-Path $dir "settings.toml.s0bak") -Force
$state = Join-Path $dir "mods\state.toml"
$origState = [System.IO.File]::ReadAllText($state)
Copy-Item $state (Join-Path $dir "mods\state.toml.s0bak") -Force
$saves = Join-Path $dir "s0_saves"; New-Item -ItemType Directory -Force $saves | Out-Null
$bat0 = Get-CimInstance Win32_Battery -ErrorAction SilentlyContinue | Select-Object -First 1
$src = $(if ($bat0 -and $bat0.BatteryStatus -ne 2 -and $bat0.BatteryStatus -ne 6) { "battery" } else { "ac" })   # 2 = on AC (6-9 charging)
$tag = "{0}_{1:HHmm}" -f $src, (Get-Date)
$logs = Join-Path (Join-Path $dir "s0_logs") $tag; New-Item -ItemType Directory -Force $logs | Out-Null
$ocFile = Get-OcHostFile $dir $exe   # the Uncap memory: the same start for every row
$ocOrig = $(if (Test-Path $ocFile) { [System.IO.File]::ReadAllText($ocFile) } else { $null })
# what the probe's 'Play probe.bat' sets (runtime switches of probe 46), silent audio, no Tab fast-forward
$env:CHI_U2 = "1"; $env:CHI_U2_BRIDGES = "1"; $env:CHI_U2_CUTPLAY = "1"   # probe 48 run_env (#124)
$env:SDL_AUDIODRIVER = "dummy"; $env:SDL_AUDIO_DRIVER = "dummy"
if (Test-Path (Join-Path $dir "fixpaths.ps1")) { & (Join-Path $dir "fixpaths.ps1") | Out-Null }
$orig = [System.IO.File]::ReadAllText($settings)
$configs = @(
    @{ city = "chicago"; oc = ""; what = "Chicago, as you play, old Uncap ceiling rule" },
    @{ city = "chicago"; oc = "1"; what = "Chicago, as you play, new Uncap ceiling rule (C310)" },
    @{ city = "miami"; oc = ""; what = "Miami, as you play, old Uncap ceiling rule" },
    @{ city = "miami"; oc = "1"; what = "Miami, as you play, new Uncap ceiling rule (C310)" },
    @{ city = "chicago"; oc = "1"; norec = $true; what = "Chicago, new rule, developer recorders off (a normal player)" },
    @{ city = "chicago"; oc = ""; what = "Chicago, as you play, old rule (repeat of row 1)" }
)
$results = @()
$p = $null
try {
    $k = 0
    foreach ($cfg in $configs) {
        $k++
        if ($Rows -notcontains $k) { continue }
        Status ("row {0}/{1}: {2} - starting the game" -f $k, $configs.Count, $cfg.what)
        $st = $origState
        if ($cfg.noxd) { $st = Set-Feature $st "extra-draw" $false }
        [System.IO.File]::WriteAllText($state, $st)
        $csv = Join-Path $logs ("c310_row{0}.csv" -f $k)
        Remove-Item $csv -ErrorAction SilentlyContinue
        $env:PSX_C310_LOG = $csv
        Remove-Item Env:PSX_C310_PACE -ErrorAction SilentlyContinue
        if ($cfg.oc) { $env:CHI_C310_OC = $cfg.oc } else { Remove-Item Env:CHI_C310_OC -ErrorAction SilentlyContinue }
        if ($ocOrig -ne $null) { [System.IO.File]::WriteAllText($ocFile, $ocOrig) } else { Remove-Item $ocFile -ErrorAction SilentlyContinue }
        if ($cfg.norec) { $env:PSX_RECORDERS_OFF = "1"; $env:PSX_DISPLAY_RING = "0" }
        else { Remove-Item Env:PSX_RECORDERS_OFF -ErrorAction SilentlyContinue; Remove-Item Env:PSX_DISPLAY_RING -ErrorAction SilentlyContinue }
        $log = Join-Path $logs ("row{0}.txt" -f $k)
        $script:menuLog = Join-Path $logs ("row{0}_menu.txt" -f $k)
        Set-Content -Path $script:menuLog -Value ("row {0}: {1}" -f $k, $cfg.what)
        $args0 = @("--no-launcher", "--memcard-dir", "`"$saves`"", "--debug-port", "$Port")
        if ($Headless) { $args0 = @("--headless") + $args0; $env:PSX_C310_HEADLESS_PACE = "1"; $NoFocus = $true }
        $rowStart = Get-Date
        $p = Start-Process -FilePath $exe -ArgumentList $args0 -PassThru -RedirectStandardOutput $log -RedirectStandardError ($log + ".err")
        $row = [ordered]@{ row = $k; what = $cfg.what; city = $cfg.city; c310_oc = $cfg.oc; power = $src; recorders_off = [bool]$cfg.norec; extra_draw_off = [bool]$cfg.noxd }
        if (-not (Wait-Port)) {
            $row.error = "game did not answer (did not start or crashed)"
        } else {
            $err = "menu failed"
            try { $err = Start-Ride $cfg.city } catch { $err = "menu failed: " + $_.Exception.Message }
            if ($err) { $row.error = $err }
            elseif (-not (Wait-Level)) { $row.error = "no level within 5 minutes" }
            else { try {
                Status ("row {0}/{1}: {2} - driving" -f $k, $configs.Count, $cfg.what)
                try { Write-Word '8009681C' 1 } catch { }          # Invincibility: no wreck / game over while driving
                if (-not $NoFocus) { $row.front = Show-Game }
                Drive 10                                         # warm-up 10 s: the ceiling rule's start is part of the measurement
                if (-not $NoFocus) { $null = Show-Game }
                $null = Send-Cmd '{"id":4,"cmd":"host_prof","reset":1}'
                $p.Refresh(); $c0 = $p.TotalProcessorTime.TotalSeconds; $t0 = Get-Date
                $f0 = Read-Word '800970D8'; $v0 = Read-Word '80095250'
                $row.csv_t0 = (Get-Date).ToString("HH:mm:ss.fff")
                Drive $Secs
                $p.Refresh(); $c1 = $p.TotalProcessorTime.TotalSeconds; $t1 = Get-Date
                $f1 = Read-Word '800970D8'; $v1 = Read-Word '80095250'
                $wall = ($t1 - $t0).TotalSeconds
                $row.secs = [math]::Round($wall, 1)
                $row.cpu_cores = [math]::Round(($c1 - $c0) / $wall, 3)
                $row.emu_pct = [math]::Round((([int64]$v1 - [int64]$v0 + 4294967296) % 4294967296) / $wall / 59.94 * 100, 1)
                $row.fps = [math]::Round((([int64]$f1 - [int64]$f0 + 4294967296) % 4294967296) / $wall, 2)
                try { $row.host_prof = (Send-Cmd '{"id":5,"cmd":"host_prof"}').host_prof } catch { $row.host_prof = "n/a" }
                Start-Sleep -Milliseconds 1500                    # the game flushes its pace log about once a second
            } catch { $row.error = "measurement failed: " + $_.Exception.Message } }
        }
        if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force; Start-Sleep -Seconds 2 }   # only the game this script started
        $glog = $log                                       # dev mode sends the game's output to dev\logs\driver-*.log
        $dl = Get-ChildItem (Join-Path $dir "dev\logs\*.log") -ErrorAction SilentlyContinue | Where-Object { $_.LastWriteTime -gt $rowStart } | Sort-Object LastWriteTime | Select-Object -Last 1
        if ($dl) { $glog = $dl.FullName }
        try { $row.log = @(Get-Content $glog -ErrorAction Stop | Where-Object { $_ -match 'C201|C189|C195|C202|C310|cadence|refresh|vulkan: device|OpenGL GPU|Uncap CPU|CPU ceiling|hitch|MISS|climb' } | Select-Object -First 60 | ForEach-Object { [string]$_ }) } catch { }
        $oc = Get-OcHostFile $dir $exe
        if (Test-Path $oc) { $row.oc_host = @(Get-Content $oc | ForEach-Object { [string]$_ }) }
        $results += [pscustomobject]$row
        $p = $null
    }
} finally {
    if ($p -and -not $p.HasExited) { Stop-Process -Id $p.Id -Force }
    [System.IO.File]::WriteAllText($settings, $orig)
    [System.IO.File]::WriteAllText($state, $origState)
    if ($ocOrig -ne $null) { [System.IO.File]::WriteAllText($ocFile, $ocOrig) }
}
$ps = Get-CimInstance Win32_Battery -ErrorAction SilentlyContinue | Select-Object -First 1
$info = [ordered]@{ computer = $env:COMPUTERNAME; when = (Get-Date).ToString("s"); secs = $Secs; script = "c310b v1 (#124)"; power = $src
    gpu = (Get-CimInstance Win32_VideoController | ForEach-Object { $_.Name + " / " + $_.DriverVersion }) -join "; "
    cpu = (Get-CimInstance Win32_Processor | Select-Object -First 1).Name
    power_plan = ((powercfg /getactivescheme) -join " ")
    battery = $(if ($ps) { "{0} % (status {1})" -f $ps.EstimatedChargeRemaining, $ps.BatteryStatus } else { "none" })
    settings = ($orig -split "`n" | Where-Object { $_ -match '^(renderer|supersampling|rewind|vsync|frame_interpolation|fullscreen)\s*=' } | ForEach-Object { $_.Trim() })
    runs = $results }
$info | ConvertTo-Json -Depth 6 | Out-File -Encoding utf8 (Join-Path $dir ("s0_c310b_{0}.json" -f $tag))
$bad = @($results | Where-Object { $_.error }).Count
$msg = "S0 pacing measurement 2 finished {0:yyyy-MM-dd HH:mm} ({3}): {1} of {2} rows ok. Results: s0_c310b_{4}.json + s0_logs\{4} (OneDrive syncs them back)." -f (Get-Date), ($results.Count - $bad), $results.Count, $src, $tag
Set-Content -Path $doneFile -Value $msg -Encoding utf8
Status "done"
