# C310 laptop measurement 3 (Infrastructure #148, 15.11.; = #124's s0_c310b.ps1 + the #147 lessons). Run 2 (14.11.) lost 3 of 6
# rows: the game blocked 4-31 s on the FIRST open of cold files in this OneDrive folder (Files On-Demand download / virus
# scan) and the pre-C412 exe's watchdog then closed it (C391). Run 3:
#  - before row 1 this folder and the probes' _disc are kept on this PC (attrib +P, 'Always keep on this device'), the disc
#    images are read through once, the folder is copied to %LOCALAPPDATA%\Driver S0 pacing 3 and every file there read once;
#    the rows run from that local copy; logs / results are copied back here after every row (OneDrive brings them home);
#  - the exe is a C412 one (probe 52's, which has CHI_C310_OC + PSX_C412_HOSTGAP: a residual host stall is logged as
#    'C412 main thread away', not a closed game);
#  - every A/B row starts from the Uncap memory seeded at CPU 200 % (run 1's cuts all started from 200; from 100 there is
#    nothing to cut), row 5 starts at 100 % (the climb of the new rule);
#  - a failed row is retried once automatically.
# Rows: Chicago old / new rule, Miami old / new (seed 200), Chicago new rule from 100, Chicago old rule repeat (seed 200).
# Each row: 10 s warm-up + $Secs s measured, game window in front as when you play, silent (SDL dummy audio), nothing to click.
# Progress: 'S0 status.txt' here; at the end 'S0 done.txt' + s0_c310c_<battery|ac>_<HHmm>.json + s0_logs\<same>\.
# Desktop tests: -Hidden (window never shown) or -Headless, -AllowOtherGames, -Port, -Rows 1,5, -Secs 20, -LocalRoot DIR,
# -DiscRoot DIR (the folder holding _disc), -TestFailRow N (row N's first attempt is made to fail: tests the retry).
param([int]$Secs = 75, [int]$Port = 4371, [switch]$NoFocus, [switch]$AllowOtherGames, [switch]$Headless, [switch]$Hidden,
      [int[]]$Rows = @(1, 2, 3, 4, 5, 6), [string]$LocalRoot = "", [string]$DiscRoot = "", [int]$TestFailRow = 0)
$ErrorActionPreference = "Stop"
$home0 = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $home0
$statusFile = Join-Path $home0 "S0 status.txt"
$doneFile = Join-Path $home0 "S0 done.txt"
function Status([string]$t) { Set-Content -Path $statusFile -Value ("{0:HH:mm:ss} {1}" -f (Get-Date), $t) -Encoding utf8 }
Remove-Item $doneFile -ErrorAction SilentlyContinue
if (-not (Test-Path (Join-Path $home0 "Driver_Recompiled.exe"))) { Status "Driver_Recompiled.exe not found next to this script."; exit 1 }
$running = @(Get-Process -Name Driver_Recompiled -ErrorAction SilentlyContinue)
if ($AllowOtherGames) { $running = @($running | Where-Object { $_.Path -and ($_.Path -like ($home0 + "*") -or ($LocalRoot -and $_.Path -like ($LocalRoot + "*")) -or $_.Path -like "*Driver S0 pacing 3*") }) }
if ($running.Count -gt 0) { Status "NOT RUN: a Driver game is running. Close it, then start 'S0 measure.bat' again."; exit 1 }

# --- preparation (#147): keep the files on this PC, read the discs once, run from a local copy -------------------------
if (-not $LocalRoot) { $LocalRoot = Join-Path $env:LOCALAPPDATA "Driver S0 pacing 3" }
if (-not $DiscRoot) { $DiscRoot = Join-Path (Split-Path -Parent $home0) "Driver Probe Tests" }
$discDir = Join-Path $DiscRoot "_disc"
$prep = [ordered]@{ local = $LocalRoot; disc_dir = $discDir }
function Read-Through([string]$path) {        # read a file once (OneDrive download + virus scan + file cache); bytes read
    $n = [int64]0; $buf = New-Object byte[] 4194304
    try { $s = [IO.File]::OpenRead($path); while (($k = $s.Read($buf, 0, $buf.Length)) -gt 0) { $n += $k }; $s.Close() } catch { }
    return $n
}
$need = 0x400000 -bor 0x40000 -bor 0x1000          # online-only placeholder attributes (recall on access / open, offline)
Status "preparing: keeping the files on this PC (OneDrive), reading the disc images once"
$t0 = Get-Date
foreach ($d in @($home0, $discDir)) {
    if (Test-Path $d) { & attrib.exe +P -U "$d" 2>&1 | Out-Null; & attrib.exe +P -U /S /D "$d\*" 2>&1 | Out-Null }
}
$cold = @(Get-ChildItem -LiteralPath $home0, $discDir -Recurse -File -Force -ErrorAction SilentlyContinue | Where-Object { ([int64]$_.Attributes -band $need) -ne 0 })
$prep.cold_files_before = $cold.Count
$prep.cold_mb_before = [math]::Round((($cold | Measure-Object Length -Sum).Sum) / 1MB, 1)
$discBytes = [int64]0
foreach ($f in @(Get-ChildItem -LiteralPath $discDir -File -Force -ErrorAction SilentlyContinue)) { $discBytes += Read-Through $f.FullName }
$prep.disc_read_mb = [math]::Round($discBytes / 1MB, 1)
$prep.disc_read_s = [math]::Round(((Get-Date) - $t0).TotalSeconds, 1)
Status "preparing: copying this folder to $LocalRoot"
$t1 = Get-Date
New-Item -ItemType Directory -Force $LocalRoot | Out-Null
& robocopy.exe "$home0" "$LocalRoot" /MIR /R:2 /W:2 /NJH /NJS /NFL /NDL /NP /XD s0_logs dev s0_saves /XF "S0 status.txt" "S0 done.txt" "s0_c310c_*.json" "*.s0bak" | Out-Null
$localBytes = [int64]0
foreach ($f in @(Get-ChildItem -LiteralPath $LocalRoot -Recurse -File -Force -ErrorAction SilentlyContinue)) { $localBytes += Read-Through $f.FullName }
$prep.local_copy_mb = [math]::Round($localBytes / 1MB, 1)
$prep.copy_s = [math]::Round(((Get-Date) - $t1).TotalSeconds, 1)
$dir = $LocalRoot
$env:S0_DISC_ROOT = $DiscRoot                         # fixpaths.ps1 of the local copy points the discs here
$exe = Join-Path $dir "Driver_Recompiled.exe"
if (-not (Test-Path $exe)) { Status "NOT RUN: the local copy has no Driver_Recompiled.exe ($dir)."; exit 1 }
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
function Copy-Back {                                  # results / logs -> this OneDrive folder
    & robocopy.exe (Join-Path $dir "s0_logs") (Join-Path $home0 "s0_logs") /E /R:2 /W:2 /NJH /NJS /NFL /NDL /NP | Out-Null
}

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
$state = Join-Path $dir "mods\state.toml"
$origState = [System.IO.File]::ReadAllText($state)
$saves = Join-Path $dir "s0_saves"; New-Item -ItemType Directory -Force $saves | Out-Null
$bat0 = Get-CimInstance Win32_Battery -ErrorAction SilentlyContinue | Select-Object -First 1
$src = $(if ($bat0 -and $bat0.BatteryStatus -ne 2 -and $bat0.BatteryStatus -ne 6) { "battery" } else { "ac" })   # 2 = on AC (6-9 charging)
$tag = "{0}_{1:HHmm}" -f $src, (Get-Date)
$logs = Join-Path (Join-Path $dir "s0_logs") $tag; New-Item -ItemType Directory -Force $logs | Out-Null
function Seed-Oc([int]$pct) {
    # every setup line of this PC starts at $pct (no failing speed); a 'v1' line gives a setup the file does not know yet
    # (e.g. a new power mode) the same start (driver_gameplay.c C201: new setup -> 'exploring from the v1 speed')
    $lines = @()
    if ($ocOrig) { $lines = @($ocOrig -split "`r?`n" | Where-Object { $_ -ne "" -and $_ -notmatch '^ok=' }) }
    if ($lines.Count -eq 0) { $lines = @("c201 v2") }
    $lines = @($lines | ForEach-Object { if ($_ -match '^hw=') { ($_ -replace 'ok=\d+', "ok=$pct") -replace 'fail=\d+', 'fail=0' } else { $_ } })
    $lines += "ok=$pct fail=0 wait=60 explore=1"
    [System.IO.File]::WriteAllText($ocFile, (($lines -join "`n") + "`n"))
}
# the probe's run_env (its 'Play probe.bat' set lines), silent audio, no Tab fast-forward
foreach ($l in @(Get-Content (Join-Path $dir "s0_env.txt") -ErrorAction SilentlyContinue)) {
    if ($l -match '^\s*([A-Z0-9_]+)=(.*)$') { Set-Item -Path ("Env:" + $Matches[1]) -Value $Matches[2] }
}
$env:SDL_AUDIODRIVER = "dummy"; $env:SDL_AUDIO_DRIVER = "dummy"
if ($Hidden) {                                        # desktop tests: a real window that is never shown, never activated
    $env:PSX_HIDDEN_WINDOW = "1"; $env:SDL_WINDOW_ACTIVATE_WHEN_SHOWN = "0"; $env:SDL_WINDOW_NO_ACTIVATION_WHEN_SHOWN = "1"; $NoFocus = $true
}
if (Test-Path (Join-Path $dir "fixpaths.ps1")) { & (Join-Path $dir "fixpaths.ps1") | Out-Null }
$ocFile = Get-OcHostFile $dir $exe   # the Uncap memory: seeded before every row (after the run_env: CHI_C632)
$ocOrig = $(if (Test-Path $ocFile) { [System.IO.File]::ReadAllText($ocFile) } else { $null })
$orig = [System.IO.File]::ReadAllText($settings)
$configs = @(
    @{ city = "chicago"; oc = ""; seed = 200; what = "Chicago, old Uncap ceiling rule, start at CPU 200 %" },
    @{ city = "chicago"; oc = "1"; seed = 200; what = "Chicago, new Uncap ceiling rule (C310), start at CPU 200 %" },
    @{ city = "miami"; oc = ""; seed = 200; what = "Miami, old Uncap ceiling rule, start at CPU 200 %" },
    @{ city = "miami"; oc = "1"; seed = 200; what = "Miami, new Uncap ceiling rule (C310), start at CPU 200 %" },
    @{ city = "chicago"; oc = "1"; seed = 100; what = "Chicago, new rule, start at CPU 100 % (the climb)" },
    @{ city = "chicago"; oc = ""; seed = 200; what = "Chicago, old rule, start at CPU 200 % (repeat of row 1)" }
)
$results = @()
$p = $null
function Run-Row([int]$k, $cfg, [int]$attempt) {
    $rt = $(if ($attempt -gt 1) { " (retry)" } else { "" })
    Status ("row {0}/{1}{2}: {3} - starting the game" -f $k, $configs.Count, $rt, $cfg.what)
    [System.IO.File]::WriteAllText($state, $origState)
    $sfx = $(if ($attempt -gt 1) { "_retry" } else { "" })
    $csv = Join-Path $logs ("c310_row{0}{1}.csv" -f $k, $sfx)
    Remove-Item $csv -ErrorAction SilentlyContinue
    $env:PSX_C310_LOG = $csv
    Remove-Item Env:PSX_C310_PACE -ErrorAction SilentlyContinue
    if ($cfg.oc) { $env:CHI_C310_OC = $cfg.oc } else { Remove-Item Env:CHI_C310_OC -ErrorAction SilentlyContinue }
    Seed-Oc $cfg.seed
    $log = Join-Path $logs ("row{0}{1}.txt" -f $k, $sfx)
    $script:menuLog = Join-Path $logs ("row{0}{1}_menu.txt" -f $k, $sfx)
    Set-Content -Path $script:menuLog -Value ("row {0} attempt {1}: {2}" -f $k, $attempt, $cfg.what)
    $args0 = @("--no-launcher", "--memcard-dir", "`"$saves`"", "--debug-port", "$Port")
    if ($Headless) { $args0 = @("--headless") + $args0; $env:PSX_C310_HEADLESS_PACE = "1"; $script:NoFocus = $true }
    $rowStart = Get-Date
    $sp = @{ FilePath = $exe; ArgumentList = $args0; PassThru = $true; RedirectStandardOutput = $log; RedirectStandardError = ($log + ".err"); WorkingDirectory = $dir }
    if ($Hidden) { $sp.WindowStyle = "Hidden" }
    $script:p = Start-Process @sp
    $row = [ordered]@{ row = $k; attempt = $attempt; what = $cfg.what; city = $cfg.city; c310_oc = $cfg.oc; oc_seed = $cfg.seed; power = $src }
    if (-not (Wait-Port)) {
        $row.error = "game did not answer (did not start or crashed)"
    } else {
        $err = "menu failed"
        try { $err = Start-Ride $cfg.city } catch { $err = "menu failed: " + $_.Exception.Message }
        if (-not $err -and $TestFailRow -eq $k -and $attempt -eq 1) { $err = "test aid -TestFailRow: this attempt is made to fail" }
        if ($err) { $row.error = $err }
        elseif (-not (Wait-Level)) { $row.error = "no level within 5 minutes" }
        else { try {
            Status ("row {0}/{1}{2}: {3} - driving" -f $k, $configs.Count, $rt, $cfg.what)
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
    if ($p -and -not $p.HasExited) { Stop-Process -Id $p.Id -Force; Start-Sleep -Seconds 2 }   # only the game this script started
    $glog = $log                                       # dev mode sends the game's output to dev\logs\driver-*.log
    $dl = Get-ChildItem (Join-Path $dir "dev\logs\*.log") -ErrorAction SilentlyContinue | Where-Object { $_.LastWriteTime -gt $rowStart } | Sort-Object LastWriteTime | Select-Object -Last 1
    if ($dl) { $glog = $dl.FullName; Copy-Item $dl.FullName (Join-Path $logs ("row{0}{1}_game.log" -f $k, $sfx)) -ErrorAction SilentlyContinue }
    try { $row.log = @(Get-Content $glog -ErrorAction Stop | Where-Object { $_ -match 'C201|C189|C195|C202|C310|C391|C412|starvation|cadence|refresh|vulkan: device|OpenGL GPU|Uncap CPU|CPU ceiling|hitch|MISS|climb' } | Select-Object -First 80 | ForEach-Object { [string]$_ }) } catch { }
    $dumps = @(Get-ChildItem (Join-Path $dir "dev\dumps") -Directory -ErrorAction SilentlyContinue | Where-Object { $_.CreationTime -gt $rowStart } | ForEach-Object { $_.Name })
    if ($dumps.Count -gt 0) { $row.snapshots = $dumps }
    if (Test-Path $ocFile) { $row.oc_host_after = @(Get-Content $ocFile | ForEach-Object { [string]$_ }) }
    $script:p = $null
    Copy-Back
    return [pscustomobject]$row
}
try {
    $k = 0
    foreach ($cfg in $configs) {
        $k++
        if ($Rows -notcontains $k) { continue }
        $r = Run-Row $k $cfg 1
        $results += $r
        if ($r.error) { $results += (Run-Row $k $cfg 2) }        # one automatic retry per failed row
    }
} finally {
    if ($p -and -not $p.HasExited) { Stop-Process -Id $p.Id -Force }
    [System.IO.File]::WriteAllText($settings, $orig)
    [System.IO.File]::WriteAllText($state, $origState)
    if ($ocOrig -ne $null) { [System.IO.File]::WriteAllText($ocFile, $ocOrig) } else { Remove-Item $ocFile -ErrorAction SilentlyContinue }
}
$ps = Get-CimInstance Win32_Battery -ErrorAction SilentlyContinue | Select-Object -First 1
$info = [ordered]@{ computer = $env:COMPUTERNAME; when = (Get-Date).ToString("s"); secs = $Secs; script = "c310c v3 (#148)"; power = $src
    exe_md5 = (Get-FileHash $exe -Algorithm MD5).Hash.ToLower()
    gpu = (Get-CimInstance Win32_VideoController | ForEach-Object { $_.Name + " / " + $_.DriverVersion }) -join "; "
    cpu = (Get-CimInstance Win32_Processor | Select-Object -First 1).Name
    power_plan = ((powercfg /getactivescheme) -join " ")
    battery = $(if ($ps) { "{0} % (status {1})" -f $ps.EstimatedChargeRemaining, $ps.BatteryStatus } else { "none" })
    settings = ($orig -split "`n" | Where-Object { $_ -match '^(renderer|supersampling|rewind|vsync|frame_interpolation|fullscreen)\s*=' } | ForEach-Object { $_.Trim() })
    prep = $prep
    runs = $results }
$res = Join-Path $home0 ("s0_c310c_{0}.json" -f $tag)
$info | ConvertTo-Json -Depth 6 | Out-File -Encoding utf8 $res
Copy-Back
$rowsAsked = @($Rows | Where-Object { $_ -ge 1 -and $_ -le $configs.Count }).Count
$okRows = @($results | Where-Object { -not $_.error } | ForEach-Object { $_.row } | Select-Object -Unique).Count
$retries = @($results | Where-Object { $_.attempt -gt 1 }).Count
$msg = "S0 pacing measurement 3 finished {0:yyyy-MM-dd HH:mm} ({3}): {1} of {2} rows ok ({5} retried). Results: s0_c310c_{4}.json + s0_logs\{4} (OneDrive syncs them back)." -f (Get-Date), $okRows, $rowsAsked, $src, $tag, $retries
Set-Content -Path $doneFile -Value $msg -Encoding utf8
Status "done"
