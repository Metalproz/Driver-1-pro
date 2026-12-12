# C647 S0d laptop performance measurement (Infrastructure #324, 05.12.; = #258's s0c_c647.ps1 harness: pin + disc pre-read +
# local copy in %LOCALAPPDATA%, automatic menus over the debug port, one retry per failed or SUSPECT row, per-second watcher
# s0d_watch.ps1 (= s0c_watch.ps1), charger prompt, powercfg cap restored after the row / at the end / on an error / at the
# next start, results copied back). User 05.12.: 'with the newest probe 74 ... the game client was really laggy on laptop'.
# Probe 74 exe (md5 checked) from the laptop's own 'Driver Probe Tests/d2 cities 74', the probe's run_env (s0_env.txt) and
# the user's settings + Mods as he played them on the laptop (probe-73 folder: Vulkan 4x, FXAA, nearest, 1280 window, Uncap,
# Extra draw, Max Quality). Rows 1-5 = the user's settings in Chicago day, the Havana police chase (Nightmare), Miami day,
# Rio day, Las Vegas day; the HEAVIEST of them (lowest emulation %, then highest game ms per vblank) carries the A/B rows
# 6-17: as played again, C781 off / C781 CPU hooks off, C802 off, smooth edges off / FXAA only 1x / 2x + FXAA, OpenGL,
# Extra draw off, Uncap off, as played (drift check), '2015 laptop'. Per row: FPS, emulation %, guest ms per vblank,
# host vblank time p50 / p99, the C310 pace log summary (game frame time p50 / p99, slow / fast (= catch-up) frames,
# unpaced vblanks, pacer debt), CPU clock / background / power per second. Silent (SDL dummy audio), nothing to click.
param([int]$Secs = 60, [int]$Port = 4372, [switch]$NoPin, [switch]$NoFocus, [switch]$AllowOtherGames, [switch]$Headless, [switch]$Hidden,
      [int[]]$Rows = @(1..17), [string]$LocalRoot = "", [string]$DiscRoot = "", [int]$TestFailRow = 0, [int]$RowTimeout = 480,
      [int]$AcWaitSec = 180, [int]$PreSec = 8, [switch]$NoSuspectRetry, [int]$TestSuspectRow = 0, [string]$HeavyCity = "", [int]$Warm = 10)
$ErrorActionPreference = "Stop"
$home0 = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $home0
$statusFile = Join-Path $home0 "S0 status.txt"
$doneFile = Join-Path $home0 "S0 done.txt"
# #214 (user 24.11.: the window must stay open and show what happens): every Status line also goes to this console
# (plain line with an overall bar + Write-Progress); 'S0 status.txt' / 'S0 done.txt' unchanged.
$script:S0T0 = Get-Date; $script:RowsDone = 0
$script:RowTotal = [math]::Max(1, @($Rows | Where-Object { $_ -ge 1 -and $_ -le 17 }).Count)
function Fmt-Time([double]$s) { $s = [math]::Max(0, $s); return ("{0:00}:{1:00}" -f [math]::Floor($s / 60), [math]::Floor($s % 60)) }
function Status([string]$t) {
    Set-Content -Path $statusFile -Value ("{0:HH:mm:ss} {1}" -f (Get-Date), $t) -Encoding utf8
    $n = $script:RowTotal; $d = [math]::Min($script:RowsDone, $n)
    $el = ((Get-Date) - $script:S0T0).TotalSeconds
    $bar = "[" + ("#" * $d) + ("-" * ($n - $d)) + "]"
    try { Write-Host ("{0:HH:mm:ss}  {1} {2}/{3} rows done   {4}" -f (Get-Date), $bar, $d, $n, $t) } catch { }
    try { Write-Progress -Activity "Driver S0d measurement - please don't close this window" -Status ("{0} {1} of {2} rows done" -f $bar, $d, $n) -CurrentOperation $t -PercentComplete ([int](100 * $d / $n)) } catch { }
}
function Finish-Fail([string]$why) {                  # plain-language error + where to look; the bat then pauses
    Status ("NOT FINISHED: " + $why)
    try { Write-Progress -Activity "Driver S0d measurement" -Completed } catch { }
    Write-Host ""
    Write-Host ("ERROR: " + $why) -ForegroundColor Red
    Write-Host ("Logs: " + (Join-Path $home0 "s0_logs") + "   Status file: " + $statusFile)
    Write-Host "Please tell Claude / the PC side; the logs come back through OneDrive."
    Write-Host "You can close this window, fix the problem and double-click 'START HERE - S0d measure.bat' again."
}
$scriptLogDir = Join-Path $home0 "s0_logs"; New-Item -ItemType Directory -Force $scriptLogDir | Out-Null
$scriptLog = Join-Path $scriptLogDir ("script_{0:yyyyMMdd_HHmmss}.log" -f (Get-Date))
try { Start-Transcript -Path $scriptLog -Force | Out-Null } catch { }
trap {
    Finish-Fail ("unexpected error: " + $_.Exception.Message + " (script line " + $_.InvocationInfo.ScriptLineNumber + ")")
    try { if ($script:p -and -not $script:p.HasExited) { Stop-Process -Id $script:p.Id -Force } } catch { }
    try { Stop-Monitors $script:mon } catch { }
    try { Restore-ProcMax } catch { }
    try { if ($dir) { Copy-Back } } catch { }
    try { Stop-Transcript | Out-Null } catch { }
    exit 2
}
Write-Host "=================================================================================="
Write-Host " Driver S0d measurement (probe 74) - fully automatic"
$script:RowStartSec = 85                               # game start + menus + level load per row (desktop dry run: 05.12.)
Write-Host (" Total length: {0} rows x {1} s measuring (+ {2} s driving first + about {3} s game start per row)" -f $script:RowTotal, $Secs, $Warm, $script:RowStartSec)
Write-Host ("        = about {0:0} minutes; a disturbed row is run once more." -f ($script:RowTotal * ($Secs + $Warm + $PreSec + 2 + $script:RowStartSec) / 60.0))
Write-Host " The game opens and closes by itself and drives on its own (no sound). Your settings as you play."
Write-Host " Row 17 limits the game to 2 cores and the processor to 50 % (restored right after that row)."
Write-Host " Please plug in the charger, DON'T close this window and don't use the laptop meanwhile."
Write-Host " Progress: below and in 'S0 status.txt'. At the end this window says DONE."
Write-Host "=================================================================================="
Remove-Item $doneFile -ErrorAction SilentlyContinue
if (-not (Test-Path (Join-Path $home0 "s0d_probe.txt"))) { Finish-Fail "s0d_probe.txt not found next to this script."; exit 1 }   # #258: the exe comes from the probe folder (md5 checked)
$running = @(Get-Process -Name Driver_Recompiled -ErrorAction SilentlyContinue)
if ($AllowOtherGames) { $running = @($running | Where-Object { $_.Path -and ($_.Path -like ($home0 + "*") -or ($LocalRoot -and $_.Path -like ($LocalRoot + "*")) -or $_.Path -like "*Driver S0d (probe 74)*") }) }
if ($running.Count -gt 0) { Finish-Fail "a Driver game is running. Close it, then start 'START HERE - S0d measure.bat' again."; exit 1 }

# --- #258: power source first. On battery the laptop caps the CPU (S0b: 2200 MHz in every row): ask for the charger, wait
# up to $AcWaitSec s, then go on anyway (recorded). The only console message of this kind; nothing to click.
Add-Type -AssemblyName System.Windows.Forms
function Get-Ac {                                      # 1 charger, 0 battery, -1 unknown (a desktop without battery = 1)
    try { $ps = [System.Windows.Forms.SystemInformation]::PowerStatus } catch { return -1 }
    if ($ps.PowerLineStatus -eq "Online") { return 1 } elseif ($ps.PowerLineStatus -eq "Offline") { return 0 } else { return -1 }
}
$MODES = @{ "961cc777-2547-4f9d-8174-7d86181b8a7a" = "best power efficiency"; "00000000-0000-0000-0000-000000000000" = "balanced";
            "3af9b8d9-7c97-431d-ad78-34a8bfea439f" = "better performance"; "ded574b5-45a0-4f42-8737-46345c09c238" = "best performance" }
function Get-PowerInfo {                               # power source, battery %, plan, power mode (overlay), energy saver
    $o = [ordered]@{ ac = (Get-Ac) }
    try { $ps = [System.Windows.Forms.SystemInformation]::PowerStatus; if (-not ($ps.BatteryChargeStatus -band 128)) { $o.battery_pct = [int]($ps.BatteryLifePercent * 100) } } catch { }
    try { $o.plan = ((powercfg /getactivescheme 2>$null) -join " ") -replace '^.*?:\s*', '' } catch { }
    try {
        $rk = Get-ItemProperty "HKLM:\SYSTEM\CurrentControlSet\Control\Power\User\PowerSchemes" -ErrorAction Stop
        $ov = $(if ($o.ac -eq 0) { $rk.ActiveOverlayDcPowerScheme } else { $rk.ActiveOverlayAcPowerScheme })
        if ($ov) { $o.mode = $(if ($MODES.ContainsKey($ov.ToLower())) { $MODES[$ov.ToLower()] } else { $ov }) } else { $o.mode = "balanced (default)" }
    } catch { }
    try { $es = (Get-ItemProperty "HKCU:\Software\Microsoft\Windows\CurrentVersion\Power" -ErrorAction Stop).EnergySaverState; if ($es -ne $null) { $o.energy_saver_reg = $es } } catch { }
    return $o
}
$acWait = [ordered]@{ at_start = (Get-Ac); waited_s = 0 }
if ($acWait.at_start -eq 0 -and $AcWaitSec -gt 0) {
    Write-Host ""
    Write-Host " Please plug in the charger for a fair measurement." -ForegroundColor Yellow
    Write-Host (" (The laptop runs slower on battery. The measurement waits up to {0} minutes for the charger, then starts anyway.)" -f [math]::Round($AcWaitSec / 60.0, 1))
    $tw = Get-Date
    while ((Get-Ac) -eq 0 -and ((Get-Date) - $tw).TotalSeconds -lt $AcWaitSec) {
        Status ("waiting for the charger ({0:0} s)" -f ((Get-Date) - $tw).TotalSeconds)
        Start-Sleep -Seconds 5
    }
    $acWait.waited_s = [math]::Round(((Get-Date) - $tw).TotalSeconds, 0)
    if ((Get-Ac) -eq 1) { Write-Host " Charger detected - thank you." -ForegroundColor Green; Start-Sleep -Seconds 15 }   # the power plan switches to AC
    else { Write-Host " No charger detected - the measurement runs on battery (this is recorded)." -ForegroundColor Yellow }
}
$acWait.after = (Get-Ac)
$script:acStart = $acWait.after

# --- preparation (#147): keep the files on this PC, read the discs once, run from a local copy -------------------------
if (-not $LocalRoot) { $LocalRoot = Join-Path $env:LOCALAPPDATA "Driver S0d (probe 74)" }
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
foreach ($d in @($home0, $discDir)) { if ($NoPin) { break }   # -NoPin: desktop test (OneDrive pins untouched)
    if (Test-Path $d) { & attrib.exe +P -U "$d" 2>&1 | Out-Null; & attrib.exe +P -U /S /D "$d\*" 2>&1 | Out-Null }   # (this folder + the discs, as S0)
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
$pinfo = @(Get-Content (Join-Path $home0 "s0d_probe.txt") -ErrorAction SilentlyContinue)   # line 1 probe folder name, line 2 its exe md5
$probeDir = Join-Path $DiscRoot $pinfo[0]
$prep.probe = $probeDir
if (-not $pinfo[0] -or -not (Test-Path (Join-Path $probeDir "Driver_Recompiled.exe"))) { Finish-Fail ("the probe folder '" + $probeDir + "' is missing: this test uses its files (OneDrive: let 'Driver Probe Tests' sync, then start 'START HERE - S0d measure.bat' again)."); exit 1 }
$pmd5 = (Get-FileHash (Join-Path $probeDir "Driver_Recompiled.exe") -Algorithm MD5).Hash.ToLower()
if ($pmd5 -ne $pinfo[1]) { Finish-Fail ("the probe folder '" + $probeDir + "' is not the expected version (exe " + $pmd5 + "): let OneDrive finish syncing, then start 'START HERE - S0d measure.bat' again."); exit 1 }
& robocopy.exe "$probeDir" "$LocalRoot" /MIR /R:2 /W:2 /NJH /NJS /NFL /NDL /NP /XD saves dev s0_saves s0_logs /XF "*.bat" | Out-Null      # read only: the probe folder is never written
& robocopy.exe "$home0" "$LocalRoot" /E /R:2 /W:2 /NJH /NJS /NFL /NDL /NP /XD s0_logs dev s0_saves /XF "S0 status.txt" "S0 done.txt" "s0d_*.json" "*.s0bak" "*.bat" | Out-Null
$localBytes = [int64]0
foreach ($f in @(Get-ChildItem -LiteralPath $LocalRoot -Recurse -File -Force -ErrorAction SilentlyContinue)) { $localBytes += Read-Through $f.FullName }
$prep.local_copy_mb = [math]::Round($localBytes / 1MB, 1)
$prep.copy_s = [math]::Round(((Get-Date) - $t1).TotalSeconds, 1)
$dir = $LocalRoot
$env:S0_DISC_ROOT = $DiscRoot                         # fixpaths.ps1 of the local copy points the discs here
$exe = Join-Path $dir "Driver_Recompiled.exe"
if (-not (Test-Path $exe)) { Finish-Fail "the local copy has no Driver_Recompiled.exe ($dir)."; exit 1 }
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

$script:rowDeadline = $null
function Send-Cmd([string]$json) {
    if ($script:rowDeadline -and (Get-Date) -gt $script:rowDeadline) { throw ("row timeout: more than {0} s" -f $RowTimeout) }
    $c = New-Object System.Net.Sockets.TcpClient
    $c.ReceiveTimeout = 20000
    $ar = $c.BeginConnect("127.0.0.1", $Port, $null, $null)
    if (-not $ar.AsyncWaitHandle.WaitOne(3000)) { $c.Close(); throw "debug port: no connection" }
    $c.EndConnect($ar)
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
        if ($script:rowDeadline -and (Get-Date) -gt $script:rowDeadline) { return $false }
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
function Get-Vs { return [int64]((Send-Cmd '{"id":1,"cmd":"frame"}').frame) }   # #214: emulator frames (the game's vblank word 0x80095250 stands still on the title screen)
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
        if ($script:rowDeadline -and (Get-Date) -gt $script:rowDeadline) { return $false }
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
    $tEnd = (Get-Date).AddSeconds(240)                 # #214: by time (the intro / title ignores the pad for a while), not 24 presses
    while ((Read-Word '801CDE60') -ne 5 -and (Get-Date) -lt $tEnd) { Press-Menu "right"; Start-Sleep -Milliseconds 400 }
    if ((Read-Word '801CDE60') -ne 5) { return "Take a Ride not reached on the main menu" }
    Press-Menu "cross"
    if (-not (Wait-Until { (Read-Word '801CDE5C') -eq 2 } 30)) { return ("Take a Ride's city list did not open (screen {0})" -f (Read-Word '801CDE5C')) }
    $d2rows = @{ chicago = 0; havana = 1; vegas = 2; rio = 3 }
    if ($d2rows.ContainsKey($city)) {
        if (-not (Cursor-To 7)) { return "the cursor did not reach 'Driver 2 cities'" }
        $title = Read-Word '9F0821D8'
        Press-Menu "cross" 60
        $null = Wait-Until { (Read-Word '9F0821D8') -ne $title } 15
        if (-not (Cursor-To $d2rows[$city])) { return ("the cursor did not reach {0}" -f $city) }
    } else {
        if (-not (Cursor-To 0)) { return "the cursor did not reach Miami" }
    }
    Press-Menu "cross" 60                            # city -> Day / Night (cursor on Day)
    Press-Menu "cross" 60                            # Day
    $packs = @(Get-ChildItem (Join-Path $dir "mods\packages\driver.chicago\*\assets\cars\index.bin") -ErrorAction SilentlyContinue)
    if ($packs.Count -gt 0) { Press-Menu "cross" 60; Press-Menu "cross" 10 }   # car groups -> first car of the list
    if ($env:CHI_C562 -eq "1") { Start-Sleep -Milliseconds 1500; Press-Menu "cross" 30 }   # #214: C562 start-point screen (row 1 = Default Spawn), as the runner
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
# #324: + water: Driver 1's drowning (countdown 0x80097004 = 25, then timer 0x800970DC = 100 -> Game Over = the game pauses;
# the dry run's Rio row drove into the sea and paused for its last 8 s) -> both words reset (runner session.unsink), reverse,
# turn left and pick a new heading. The game-frame counter is watched: seconds without a new frame = $script:frozenS.
$script:frozenS = 0.0; $script:waterHits = 0
function Drive([double]$secs) {
    $t0 = Get-Date; $last = Get-Pos; $stuck = 0; $rev = 0; $turn = 0; $want = $null; $start = $last; $tw = $t0
    $gfLast = Read-Word '800970D8'; $gfT = Get-Date
    while (((Get-Date) - $t0).TotalSeconds -lt $secs) {
        if ($p.HasExited) { return }
        $pos = Get-Pos; $mx = $pos[0] - $last[0]; $mz = $pos[1] - $last[1]; $spd = [math]::Sqrt($mx * $mx + $mz * $mz); $last = $pos
        $wb = Read-Bytes '80097004' 220                  # one read: drowning countdown +0, game frame 0x800970D8 +0xD4, drowning timer +0xD8
        $gf = [BitConverter]::ToUInt32($wb, 0xD4); $wcd = [BitConverter]::ToUInt32($wb, 0); $wtm = [BitConverter]::ToUInt32($wb, 0xD8)
        if ($gf -ne $gfLast) { $gfLast = $gf; $gfT = Get-Date } elseif (((Get-Date) - $gfT).TotalSeconds -gt 1.0) { $script:frozenS += 0.25 }
        if ($script:waterOk -eq $null) { $script:waterOk = ($wcd -eq 25 -and $wtm -eq 100); $script:waterInit = "{0}/{1}" -f $wcd, $wtm }   # dry car = 25 / 100, else off
        if ($script:waterOk -and ($wcd -ne 25 -or $wtm -ne 100)) {      # in the water: no Game Over, back out, turn away
            Write-Word '80097004' 25; Write-Word '800970DC' 100
            if ($rev -eq 0 -and $turn -eq 0) { $rev = 8; $turn = 8; $want = $null; $start = $pos; $tw = (Get-Date).AddSeconds(4); $script:waterHits++ }
        }
        if ($want -eq $null -and $rev -eq 0 -and $turn -eq 0 -and (Get-Date) -gt $tw.AddSeconds(2.5)) {
            $dx = $pos[0] - $start[0]; $dz = $pos[1] - $start[1]
            if ([math]::Sqrt($dx * $dx + $dz * $dz) -gt 200) { $want = [math]::Atan2($dx, $dz) }
        }
        $stuck = $(if ($spd -lt 30) { $stuck + 1 } else { 0 })
        $m = 0xFFFF -band (-bnot (1 -shl $BTN.cross))
        if ($rev -gt 0) { $m = 0xFFFF -band (-bnot (1 -shl $BTN.square)); $rev-- }
        elseif ($turn -gt 0) { $m = $m -band (-bnot (1 -shl $BTN.left)); $turn-- }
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
[DllImport("user32.dll")] public static extern IntPtr SendMessageTimeout(IntPtr h, uint msg, IntPtr w, IntPtr l, uint flags, uint ms, out IntPtr res);
[DllImport("user32.dll")] public static extern void mouse_event(uint flags, int dx, int dy, uint data, UIntPtr extra);
'@
# --- C645 (#210 add-on): Driver 1's pause map (pause cursor 0x80096F08, row 9 = Show Map; map flag 0x800967E8) ----------
function Press-Pad([string]$b, [double]$hold = 0.25, [double]$gap = 0.4) {
    $mask = 0xFFFF -band (-bnot (1 -shl $BTN[$b]))
    $v0 = Get-Vs; $t0 = Get-Date
    $null = Send-Cmd ('{"id":1,"cmd":"set_input","buttons":"0x' + $mask.ToString("X4") + '"}')
    while ((((Get-Date) - $t0).TotalSeconds -lt $hold -or ((Get-Vs) - $v0) -lt 4) -and ((Get-Date) - $t0).TotalSeconds -lt 10) { Start-Sleep -Milliseconds 10 }
    $null = Send-Cmd '{"id":1,"cmd":"clear_input"}'
    Start-Sleep -Milliseconds ([int]($gap * 1000))
}
function Open-Map {
    Start-Sleep -Seconds 5                           # the level settles (area streaming) before the pause
    Press-Pad "start" 0.25 1.2
    for ($i = 0; $i -lt 16; $i++) {
        $cur = [int](Read-Word '80096F08')
        if ($cur -eq 9) { break }
        if ($cur -lt 0 -or $cur -gt 15) { return ("pause cursor unexpected ({0})" -f $cur) }
        Press-Pad $(if ($cur -lt 9) { "down" } else { "up" }) 0.25 0.4
    }
    if ([int](Read-Word '80096F08') -ne 9) { return "the pause cursor did not reach Show Map" }
    Press-Pad "cross" 0.25 0.3
    if (-not (Wait-Until { (Read-Word '800967E8') -ne 0 } 8)) { return "the pause map did not open" }
    Start-Sleep -Seconds 3                           # warm-up on the open map
    return ""
}
function Pan-Map([double]$secs) {                    # d-pad held 1.5 s each, up / right / down / left, for secs
    $t0 = Get-Date; $k = 0; $dirs = @("up", "right", "down", "left")
    while (((Get-Date) - $t0).TotalSeconds -lt $secs) {
        if ($p.HasExited) { return }
        $mask = 0xFFFF -band (-bnot (1 -shl $BTN[$dirs[$k % 4]]))
        $null = Send-Cmd ('{"id":1,"cmd":"set_input","buttons":"0x' + $mask.ToString("X4") + '"}')
        Start-Sleep -Milliseconds 1500
        $k++
    }
    $null = Send-Cmd '{"id":1,"cmd":"clear_input"}'
}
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

if (Test-Port) { Finish-Fail "port $Port is in use (another game or tool). Close it, then start 'START HERE - S0d measure.bat' again."; exit 1 }
$settings = Join-Path $dir "settings.toml"
$state = Join-Path $dir "mods\state.toml"
$origState = [System.IO.File]::ReadAllText($state)
$saves = Join-Path $dir "s0_saves"; New-Item -ItemType Directory -Force $saves | Out-Null
$src = $(if ((Get-Ac) -eq 0) { "battery" } else { "ac" })   # #258: the power line status (Win32_Battery's status was ambiguous)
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
$script:envC645 = $env:PSX_C645_HIRES
$env:SDL_AUDIODRIVER = "dummy"; $env:SDL_AUDIO_DRIVER = "dummy"
if ($Hidden) {                                        # desktop tests: a real window that is never shown, never activated
    $env:PSX_HIDDEN_WINDOW = "1"; $env:SDL_WINDOW_ACTIVATE_WHEN_SHOWN = "0"; $env:SDL_WINDOW_NO_ACTIVATION_WHEN_SHOWN = "1"; $NoFocus = $true
}
if (Test-Path (Join-Path $dir "fixpaths.ps1")) { & (Join-Path $dir "fixpaths.ps1") | Out-Null }
# --- #214 preflight: every file / path / device the rows need, with a plain-language fix -------------------------------
Status "preflight: checking files, discs, BIOS, graphics"
$pf = @()
foreach ($f in @("Driver_Recompiled.exe", "game.toml", "settings.toml", "mods\state.toml", "bios\SCPH1001.BIN", "s0_env.txt",
                 "mods\packages\driver.chicago\0.1.0\manifest.toml", "mods\packages\driver.personal\1.0.0\manifest.toml")) {
    if (-not (Test-Path (Join-Path $dir $f))) { $pf += "missing file '$f' in the local copy ($dir): delete that folder and start 'START HERE - S0d measure.bat' again" }
}
foreach ($f in @("Driver - You Are the Wheelman (USA) (v1.1).cue", "Driver - You Are the Wheelman (USA) (v1.1).bin",
                 "Driver 2 (USA) (Disc 1) (v1.1).cue", "Driver 2 (USA) (Disc 2) (v1.1).cue")) {
    $fp = Join-Path $discDir $f
    if (-not (Test-Path $fp)) { $pf += "disc image '$f' not found in $discDir (it comes with the probes in 'Driver Probe Tests\_disc')" }
    elseif ((Get-Item $fp).Length -eq 0) { $pf += "disc image '$f' in $discDir is empty (OneDrive: right-click the _disc folder -> 'Always keep on this device')" }
}
foreach ($l in @(Get-Content (Join-Path $dir "settings.toml") -ErrorAction SilentlyContinue)) {
    if ($l -match '^\s*path\s*=\s*"(.+\.(BIN|bin))"') { if (-not (Test-Path $Matches[1])) { $pf += "settings.toml names a file that does not exist: $($Matches[1])" } }
}
foreach ($cf in @("bios.cfg", "disc.cfg")) {
    $v = (Get-Content (Join-Path $dir $cf) -ErrorAction SilentlyContinue | Select-Object -First 1)
    if ($v -and -not (Test-Path $v.Trim())) { $pf += "$cf names a file that does not exist: $v" }
}
$gpus = @(Get-CimInstance Win32_VideoController -ErrorAction SilentlyContinue | ForEach-Object { $_.Name })
$prep.gpus = $gpus
if ($gpus.Count -eq 0) { $pf += "no graphics adapter found (Windows reports none)" }
if (-not (Test-Path (Join-Path $env:WINDIR "System32\vulkan-1.dll"))) { $pf += "Vulkan is not installed (System32\vulkan-1.dll missing): update the graphics driver" }
$free = (Get-PSDrive -Name ($dir.Substring(0, 1)) -ErrorAction SilentlyContinue).Free
if ($free -ne $null -and $free -lt 1GB) { $pf += ("only {0:N1} GB free on drive {1}: free at least 1 GB" -f ($free / 1GB), $dir.Substring(0, 2)) }
$prep.preflight = $(if ($pf.Count) { $pf } else { "ok" })
if ($pf.Count -gt 0) {
    foreach ($x in $pf) { Write-Host ("  - " + $x) -ForegroundColor Red }
    Finish-Fail ("preflight found {0} problem(s), listed above. Nothing was started." -f $pf.Count)
    Add-Content -Path $statusFile -Value ($pf | ForEach-Object { "  - " + $_ }) -Encoding utf8 -ErrorAction SilentlyContinue
    try { Stop-Transcript | Out-Null } catch { }; exit 1
}
Write-Host ("  preflight ok: files, discs, BIOS, Vulkan; graphics = " + ($gpus -join ", "))
$ocFile = Get-OcHostFile $dir $exe   # the Uncap memory: seeded before every row (after the run_env: CHI_C632)
$ocOrig = $(if (Test-Path $ocFile) { [System.IO.File]::ReadAllText($ocFile) } else { $null })
$orig = [System.IO.File]::ReadAllText($settings)
# #324: the rows start from the USER'S settings as played on the laptop (the package's settings.toml = the probe-73 folder's:
# Vulkan, supersampling 4, FXAA, nearest, 1280 window); a row changes only what its A/B asks for (local copy only).
function Get-SetVal([string]$txt, [string]$key) { $m = [regex]::Match($txt, '(?m)^' + $key + '\s*=\s*"?([^"\r\n]*)"?'); if ($m.Success) { return $m.Groups[1].Value.Trim() } else { return $null } }
function Set-SetVal([string]$txt, [string]$key, [string]$val) {     # val already quoted for strings
    if ($txt -match ('(?m)^' + $key + '\s*=')) { return [regex]::Replace($txt, ('(?m)^(' + $key + '\s*=\s*)[^\r\n]*'), ('${1}' + $val)) }
    return [regex]::Replace($txt, '(?m)^\[video\]\s*$', ("[video]`n" + $key + " = " + $val), 1)
}
function Row-Settings($cfg) {
    $s = $orig
    if ($cfg.renderer) { $s = Set-SetVal $s "renderer" ('"' + $cfg.renderer + '"') }
    if ($cfg.ssx) { $s = Set-SetVal $s "supersampling" ([string]$cfg.ssx) }
    if ($cfg.aa -ne $null) { $s = Set-SetVal $s "antialiasing" $(if ($cfg.aa) { "true" } else { "false" }) }
    return $s
}
$userSet = [ordered]@{ renderer = (Get-SetVal $orig "renderer"); supersampling = (Get-SetVal $orig "supersampling"); antialiasing = (Get-SetVal $orig "antialiasing")
    texture_filtering = (Get-SetVal $orig "texture_filtering"); window_width = (Get-SetVal $orig "window_width"); geometry_correction = (Get-SetVal $orig "geometry_correction")
    rewind = (Get-SetVal $orig "rewind"); frame_interpolation = (Get-SetVal $orig "frame_interpolation") }
function Get-FeatOn([string]$txt, [string]$id) {
    foreach ($part in [regex]::Split($txt, '(?m)^(?=\[\[feature\]\])')) { if ($part -match ('(?m)^id\s*=\s*"' + $id + '"')) { return ($part -match '(?m)^enabled\s*=\s*true') } }
    return $false
}
$userMods = [ordered]@{}
foreach ($fid in @("uncap-gpu", "extra-draw", "hires-tex", "smooth-edges", "supersample-edges", "skip-intro")) { $userMods[$fid] = Get-FeatOn $origState $fid }
# rows 1-5: the user's settings per city; rows 6-17 run in the HEAVIEST of them (picked after row 5, see Pick-Heavy)
$configs = @(
    @{ city = "chicago"; seed = 200; env = @{}; what = "Chicago day, as played" },
    @{ city = "havana"; seed = 200; env = @{}; nm = $true; what = "Havana police chase (Nightmare), as played" },
    @{ city = "miami"; seed = 200; env = @{}; what = "Miami day (Driver 1 city), as played" },
    @{ city = "rio"; seed = 200; env = @{}; what = "Rio day, as played" },
    @{ city = "vegas"; seed = 200; env = @{}; what = "Las Vegas day, as played" },
    @{ heavy = $true; seed = 200; env = @{}; what = "as played (A/B baseline)" },
    @{ heavy = $true; seed = 200; env = @{ PSX_C781 = "0" }; what = "C781 road-line fix off (PSX_C781=0)" },
    @{ heavy = $true; seed = 200; env = @{ PSX_C781_CPU = "0" }; what = "C781 CPU hooks off, renderer part on (PSX_C781_CPU=0)" },
    @{ heavy = $true; seed = 200; env = @{ PSX_C802 = "0" }; what = "C802 wall fix off (PSX_C802=0)" },
    @{ heavy = $true; seed = 200; env = @{}; ssx = 1; aa = $false; what = "smooth edges off (1x, no FXAA)" },
    @{ heavy = $true; seed = 200; env = @{}; ssx = 1; aa = $true; what = "FXAA only (1x + FXAA)" },
    @{ heavy = $true; seed = 200; env = @{}; ssx = 2; aa = $true; what = "supersampling 2x + FXAA" },
    @{ heavy = $true; seed = 200; env = @{}; renderer = "opengl"; what = "OpenGL (your other settings)" },
    @{ heavy = $true; seed = 200; env = @{}; xdraw = $false; what = "Extra draw distance off" },
    @{ heavy = $true; seed = 200; env = @{}; uncap = $false; what = "Steady frame rate (Uncap CPU) off" },
    @{ heavy = $true; seed = 200; env = @{}; what = "as played again (drift / heat check)" },
    @{ heavy = $true; seed = 200; env = @{ PSX_VK_GPU = "Intel" }; ssx = 1; aa = $true; aff = 2; cap = 50; what = "'2015 laptop': 2 cores + processor max 50 % + Intel graphics, 1x + FXAA" }
)
# every env key a row may change: restored to the probe run_env's value (or removed) before each row
$script:rowEnvKeys = @("PSX_C781", "PSX_C781_CPU", "PSX_C802", "PSX_VK_GPU", "PSX_C647_NOBLOCK")
$script:baseEnv = @{}
foreach ($ek in $script:rowEnvKeys) { $script:baseEnv[$ek] = [Environment]::GetEnvironmentVariable($ek, "Process") }
$script:heavy = $null
function Pick-Heavy($res) {      # the heaviest of rows 1-5: lowest emulation % (clean rows first), then highest game ms per vblank
    if ($HeavyCity) { $h = @($configs[0..4] | Where-Object { $_.city -eq $HeavyCity }); if ($h.Count) { return @{ city = $h[0].city; nm = [bool]$h[0].nm; base = $h[0].what; why = "-HeavyCity" } } }
    $ok = @($res | Where-Object { $_.row -le 5 -and -not $_.error -and $_.emu_pct -ne $null })
    $clean = @($ok | Where-Object { -not $_.suspect })
    $pool = $(if ($clean.Count) { $clean } else { $ok })
    if ($pool.Count -eq 0) { return @{ city = "havana"; nm = $true; base = $configs[1].what; why = "no clean row 1-5: S0b's heaviest (Havana police chase)" } }
    $best = @($pool | Sort-Object @{ Expression = { [math]::Round([double]$_.emu_pct, 0) } }, @{ Expression = { -[double]$_.guest_ms_vb } })[0]
    $c = $configs[$best.row - 1]
    return @{ city = $c.city; nm = [bool]$c.nm; base = $c.what; why = ("row {0}: emulation {1} %, game {2} ms per vblank, {3} FPS" -f $best.row, $best.emu_pct, $best.guest_ms_vb, $best.fps) }
}
# --- round 2: CPU limit (max processor state of the active plan, AC + DC) + core affinity, always restored ---------------
$capFile = Join-Path $dir "s0d_cpu_restore.txt"         # the original values while a cap is on (a crash: restored at the next start)
function Get-ProcMax {
    $o = @(powercfg /q SCHEME_CURRENT SUB_PROCESSOR PROCTHROTTLEMAX 2>$null | ForEach-Object { [string]$_ })
    $hx = @($o | ForEach-Object { if ($_ -match '(0x[0-9a-fA-F]{8})\s*$') { [Convert]::ToInt32($Matches[1], 16) } })
    if ($hx.Count -ge 2) { return @($hx[$hx.Count - 2], $hx[$hx.Count - 1]) }   # the last two = current AC, DC
    return $null
}
function Set-ProcMax([int]$ac, [int]$dc) {
    & powercfg /setacvalueindex SCHEME_CURRENT SUB_PROCESSOR PROCTHROTTLEMAX $ac 2>&1 | Out-Null; $ok = ($LASTEXITCODE -eq 0)
    & powercfg /setdcvalueindex SCHEME_CURRENT SUB_PROCESSOR PROCTHROTTLEMAX $dc 2>&1 | Out-Null; $ok = $ok -and ($LASTEXITCODE -eq 0)
    & powercfg /setactive SCHEME_CURRENT 2>&1 | Out-Null
    return $ok
}
function Restore-ProcMax {
    if (-not (Test-Path $capFile)) { return }
    $v = @((Get-Content $capFile -ErrorAction SilentlyContinue) -split '\s+' | Where-Object { $_ -match '^\d+$' } | ForEach-Object { [int]$_ })
    if ($v.Count -ge 2 -and (Set-ProcMax $v[0] $v[1])) { Remove-Item $capFile -ErrorAction SilentlyContinue }
}
function Set-Cap([int]$pct) {
    Restore-ProcMax
    $cur = Get-ProcMax
    if (-not $cur) { return "not applied (powercfg value not readable)" }
    Set-Content -Path $capFile -Value ("{0} {1}" -f $cur[0], $cur[1]) -Encoding ascii
    if (Set-ProcMax $pct $pct) { return ("max processor state {0} % (was AC {1} / DC {2})" -f $pct, $cur[0], $cur[1]) }
    Restore-ProcMax; return "not applied (powercfg refused)"
}
function Set-Aff([int]$n) {                             # n logical CPUs on different physical cores: 0, 2, 4, ... (P-cores first)
    $lc = [Environment]::ProcessorCount; $m = 0; $step = $(if ($lc -ge 2 * $n) { 2 } else { 1 })
    for ($i = 0; $i -lt $n; $i++) { $m = $m -bor (1 -shl ($i * $step)) }
    try { $script:p.ProcessorAffinity = [IntPtr]$m; return ("affinity mask 0x{0:X}" -f $m) } catch { return ("affinity not applied: " + $_.Exception.Message) }
}
Restore-ProcMax                                          # a previous run that died with a cap on
# --- #220 monitors: nvidia-smi (ships with the NVIDIA driver) + s0d_watch.ps1 (#258), both hidden, stopped by PID ----------------
$smi = Join-Path $env:WINDIR "System32\nvidia-smi.exe"
$smiFields = $null
foreach ($fs in @("timestamp,pstate,clocks.gr,clocks.mem,clocks.max.gr,power.draw,temperature.gpu,utilization.gpu,utilization.memory,clocks_event_reasons.active,display_active,fan.speed",
                  "timestamp,pstate,clocks.gr,clocks.mem,power.draw,temperature.gpu,utilization.gpu,clocks_throttle_reasons.active",
                  "timestamp,pstate,clocks.gr,clocks.mem,temperature.gpu,utilization.gpu")) {
    if (-not (Test-Path $smi)) { break }
    try { $null = & $smi ("--query-gpu=" + $fs) "--format=csv,noheader" 2>&1 } catch { }
    if ($LASTEXITCODE -eq 0) { $smiFields = $fs; break }
}
# #258: the watcher starts BEFORE the game (phase 'pre' = $PreSec s of the idle laptop), the game's PID follows through a
# file; nvidia-smi starts with the game. Both hidden, stopped by PID.
function Start-Watch([int]$k, [string]$sfx) {
    $m = @{ csv = (Join-Path $logs ("watch_row{0}{1}.csv" -f $k, $sfx)); pidfile = (Join-Path $logs ("watch_row{0}{1}.pid" -f $k, $sfx)) }
    Remove-Item $m.pidfile, $m.csv -ErrorAction SilentlyContinue
    try { $m.watch = Start-Process -FilePath "powershell.exe" -ArgumentList @("-NoProfile", "-ExecutionPolicy", "Bypass", "-WindowStyle", "Hidden", "-File", ("`"" + (Join-Path $dir "s0d_watch.ps1") + "`""), "-PidFile", ("`"" + $m.pidfile + "`""), "-Out", ("`"" + $m.csv + "`""), "-MaxSec", ($RowTimeout + $PreSec + 90), "-ScriptPid", $PID) -WindowStyle Hidden -PassThru } catch { }
    return $m
}
function Start-Smi($m, [int]$k, [string]$sfx) {
    if ($m -and $script:p) {
        try { Set-Content -Path $m.pidfile -Value $script:p.Id -Encoding ascii } catch { }
        if ($smiFields) {
            try { $m.smi = Start-Process -FilePath $smi -ArgumentList @("--query-gpu=$smiFields", "--format=csv", "-lms", "1000", "-f", ("`"" + (Join-Path $logs ("gpu_row{0}{1}.csv" -f $k, $sfx)) + "`"")) -WindowStyle Hidden -PassThru } catch { }
        }
    }
}
function Stop-Monitors($m) {
    if (-not $m) { return }
    Start-Sleep -Milliseconds 1500                         # the watcher sees the game gone and writes its last events
    foreach ($q in @($m.smi, $m.watch)) { if ($q -and -not $q.HasExited) { try { Stop-Process -Id $q.Id -Force } catch { } } }   # only the PIDs this script started
}
function Read-Watch([string]$csv) {                       # the watcher CSV as objects (skips '#' lines)
    if (-not (Test-Path $csv)) { return @() }
    $ls = @(Get-Content $csv -ErrorAction SilentlyContinue | Where-Object { $_ -and -not $_.StartsWith("#") })
    if ($ls.Count -lt 2) { return @() }
    return @($ls | ConvertFrom-Csv)
}
function Get-Med([double[]]$v) { if (-not $v -or $v.Count -eq 0) { return $null }; $s = @($v | Sort-Object); return $s[[int][math]::Floor(($s.Count - 1) / 2)] }
function Get-Pct([double[]]$v, [double]$q) { if (-not $v -or $v.Count -eq 0) { return $null }; $s = @($v | Sort-Object); return $s[[int][math]::Floor(($s.Count - 1) * $q)] }
function Get-Num($rows, [string]$col) { return [double[]]@($rows | ForEach-Object { $_.$col } | Where-Object { $_ -ne $null -and $_ -ne "" } | ForEach-Object { [double]$_ }) }
function Sum-Window($rows) {                              # summary of watcher samples: clock, background, power, screen, input
    $o = [ordered]@{ n = @($rows).Count }
    if ($o.n -eq 0) { return $o }
    $mx = Get-Num $rows "cpu_mhz_max"; $av = Get-Num $rows "cpu_mhz_avg"; $bg = Get-Num $rows "bg_cores"; $sc = Get-Num $rows "sys_cpu_pct"
    $o.cpu_mhz_max_med = Get-Med $mx; $o.cpu_mhz_max_p10 = Get-Pct $mx 0.1; $o.cpu_mhz_max_min = $(if ($mx.Count) { ($mx | Measure-Object -Minimum).Minimum } else { $null })
    $o.cpu_mhz_avg_med = Get-Med $av
    $o.sys_cpu_pct_mean = $(if ($sc.Count) { [math]::Round(($sc | Measure-Object -Average).Average, 1) } else { $null })
    $o.bg_cores_mean = $(if ($bg.Count) { [math]::Round(($bg | Measure-Object -Average).Average, 2) } else { $null })
    $o.bg_cores_p90 = Get-Pct $bg 0.9
    foreach ($gk in @("onedrive", "winupdate", "defender", "indexer")) { $gv = Get-Num $rows $gk; $o[$gk + "_cores"] = $(if ($gv.Count) { [math]::Round(($gv | Measure-Object -Average).Average, 2) } else { $null }) }
    $agg = @{}
    foreach ($r in $rows) { foreach ($it in ([string]$r.top_bg -split ';')) { if ($it -match '^(.+):([\d.]+)$') { $agg[$Matches[1]] = [double]$agg[$Matches[1]] + [double]$Matches[2] } } }
    $o.top_bg = @($agg.GetEnumerator() | Sort-Object Value -Descending | Select-Object -First 5 | ForEach-Object { "{0} {1:0.00} cores" -f $_.Key, ($_.Value / 100.0 / $o.n) })
    $acs = @($rows | ForEach-Object { [string]$_.ac } | Where-Object { $_ -ne "" } | Select-Object -Unique)
    $o.ac = ($acs -join "/")
    $bp = Get-Num $rows "batt_pct"; if ($bp.Count) { $o.battery_pct = "{0}->{1}" -f $bp[0], $bp[$bp.Count - 1] }
    $o.energy_saver_on = @($rows | Where-Object { $_.energy_saver -eq "1" }).Count
    $o.display_off = @($rows | Where-Object { $_.display -eq "0" }).Count
    $o.lid_closed = @($rows | Where-Object { $_.lid -eq "0" }).Count
    $id = Get-Num $rows "idle_s"; $inp = 0; for ($i = 1; $i -lt $id.Count; $i++) { if ($id[$i] + 1 -lt $id[$i - 1]) { $inp++ } }
    $o.input_events = $inp
    $fgv = @($rows | Where-Object { $_.game_fg -ne "" -and $_.game_fg -ne $null }); if ($fgv.Count) { $o.game_fg_pct = [math]::Round(100.0 * @($fgv | Where-Object { $_.game_fg -eq "1" }).Count / $fgv.Count, 0) }
    $sf = Get-Num $rows "self_cpu_pct"; if ($sf.Count) { $o.watcher_cpu_pct = [math]::Round(($sf | Measure-Object -Average).Average, 1) }
    return $o
}
# SUSPECT rules (#258): background > 0.5 cores on average or > 1.0 cores in 10 % of the seconds; busiest-core clock below
# 80 % of the best row so far (rows without the 50 % cap), or its 10 % low below 60 % of its own median (a clock drop), or
# on the charger below 90 % of the base clock; power source changed or energy saver on; screen off / lid closed; input
# from a person; the game window not in front for more than 10 % of the time (when the script keeps it in front).
$script:bestClock = 0
function Get-Suspect($row, $cfg, $s, $pre) {
    $why = @()
    if ($s.n -lt 10) { return @("too few watcher samples ({0})" -f $s.n) }
    if ($row.frozen_s -gt 2) { $why += ("the game stood still for {0} s (paused / game over?)" -f $row.frozen_s) }
    if ($s.bg_cores_mean -gt 0.5 -or $s.bg_cores_p90 -gt 1.0) { $why += ("background load {0} cores (p90 {1}; top: {2})" -f $s.bg_cores_mean, $s.bg_cores_p90, (@($s.top_bg | Select-Object -First 3) -join ", ")) }
    if (-not $cfg.cap -and $s.cpu_mhz_max_med) {
        if ($script:bestClock -gt 0 -and $s.cpu_mhz_max_med -lt 0.8 * $script:bestClock) { $why += ("CPU clock {0} MHz < 80 % of the best row ({1} MHz)" -f $s.cpu_mhz_max_med, $script:bestClock) }
        if ($s.cpu_mhz_max_p10 -lt 0.6 * $s.cpu_mhz_max_med) { $why += ("CPU clock dropped during the row (10 % low {0} MHz, median {1})" -f $s.cpu_mhz_max_p10, $s.cpu_mhz_max_med) }
        if ($s.ac -eq "1" -and $sysinfo.cpu_base_mhz -and $s.cpu_mhz_max_med -lt 0.9 * $sysinfo.cpu_base_mhz) { $why += ("CPU clock {0} MHz below the base clock {1} MHz on the charger" -f $s.cpu_mhz_max_med, $sysinfo.cpu_base_mhz) }
    }
    if ($s.ac -match '/') { $why += "power source changed during the row" }
    elseif ($script:acStart -eq 1 -and $s.ac -eq "0") { $why += "on battery (charger unplugged since the start)" }
    if ($s.energy_saver_on -gt 0) { $why += "energy saver on" }
    if ($pre -and $pre.mode -and $row.power_after -and $row.power_after.mode -and $pre.mode -ne $row.power_after.mode) { $why += ("power mode changed ({0} -> {1})" -f $pre.mode, $row.power_after.mode) }
    if ($s.display_off -gt 0 -or $s.lid_closed -gt 0) { $why += "screen off or lid closed" }
    if ($s.input_events -gt 0) { $why += ("someone used the laptop ({0} inputs)" -f $s.input_events) }
    if (-not $NoFocus -and $s.game_fg_pct -ne $null -and $s.game_fg_pct -lt 90) { $why += ("game window in front only {0} % of the time" -f $s.game_fg_pct) }
    return $why
}
# #324: C310 pace-log summary of the measuring window (game frames gf0..gf1), = devtools/c310_pace.py's main numbers:
# game frame time p50 / p99 / max (wall between game-frame changes, ideal 33.37 ms), slow frames > 1.25 x (stalls), fast
# frames < 0.8 x (= pacer catch-up), late guest frames (>= 3 vblanks), host vblank time p50 / p99, unpaced vblanks (debt > 0),
# pacer debt p95 / max, forgiven debt (flag 1), emulation-thread busy %, Uncap CPU % range
function Sum-Pace([string]$csv, [int64]$g0, [int64]$g1) {
    if (-not $csv -or -not (Test-Path $csv) -or $g1 -le $g0) { return $null }
    $T = New-Object System.Collections.Generic.List[double]; $VB = New-Object System.Collections.Generic.List[int64]; $GF = New-Object System.Collections.Generic.List[int64]
    $DE = New-Object System.Collections.Generic.List[double]; $BU = New-Object System.Collections.Generic.List[double]; $OC = New-Object System.Collections.Generic.List[int]; $FL = New-Object System.Collections.Generic.List[int]
    $hdr = $null
    foreach ($ln in [System.IO.File]::ReadLines($csv)) {
        if ($ln.StartsWith("#")) { continue }
        $c = $ln.Split(",")
        if (-not $hdr) { $hdr = @{}; for ($i = 0; $i -lt $c.Count; $i++) { $hdr[$c[$i]] = $i }; continue }
        if ($c.Count -ne $hdr.Count) { continue }
        try { $g = [int64]$c[$hdr.gf] } catch { continue }
        if ($g -lt $g0 -or $g -gt $g1) { continue }
        $T.Add([double]$c[$hdr.t_us]); $VB.Add([int64]$c[$hdr.vb]); $GF.Add($g); $DE.Add([double]$c[$hdr.debt_us])
        $BU.Add([double]$c[$hdr.busy_us]); $OC.Add([int]$c[$hdr.oc_pct]); $FL.Add([int]$c[$hdr.flags])
    }
    $n = $T.Count
    if ($n -lt 120) { return [ordered]@{ error = "too few pace rows ($n)" } }
    $PGF = 2000.0 / 59.94; $PVB = 1000.0 / 59.94
    $ft = @(); $fv = @(); $lastG = $null
    for ($i = 0; $i -lt $n; $i++) { if ($lastG -ne $null -and $GF[$i] -ne $lastG) { $ft += $T[$i]; $fv += $VB[$i] }; $lastG = $GF[$i] }
    $dts = New-Object System.Collections.Generic.List[double]; $late = 0
    for ($i = 1; $i -lt $ft.Count; $i++) { $dts.Add(($ft[$i] - $ft[$i - 1]) / 1000.0); if (($fv[$i] - $fv[$i - 1]) -ge 3) { $late++ } }
    $vint = New-Object System.Collections.Generic.List[double]
    for ($i = 1; $i -lt $n; $i++) { $vint.Add(($T[$i] - $T[$i - 1]) / 1000.0) }
    $wall = ($T[$n - 1] - $T[0]) / 1e6
    $dm = @($DE | ForEach-Object { [math]::Max(0, $_) / 1000.0 })
    $o = [ordered]@{ rows = $n; wall_s = [math]::Round($wall, 1) }
    $o.frame_ms_p50 = [math]::Round((Get-Pct $dts 0.5), 1); $o.frame_ms_p99 = [math]::Round((Get-Pct $dts 0.99), 1)
    $o.frame_ms_max = [math]::Round((($dts | Measure-Object -Maximum).Maximum), 1)
    $o.slow_frames = @($dts | Where-Object { $_ -gt 1.25 * $PGF }).Count
    $o.fast_frames_catchup = @($dts | Where-Object { $_ -lt 0.8 * $PGF }).Count
    $o.game_frames = $dts.Count
    $o.late_frames_3vb = $late
    $o.vblank_ms_p50 = [math]::Round((Get-Pct $vint 0.5), 1); $o.vblank_ms_p99 = [math]::Round((Get-Pct $vint 0.99), 1)
    $o.stalls_gt_2vb = @($vint | Where-Object { $_ -gt 2 * $PVB }).Count
    $o.unpaced_vb_pct = [math]::Round(100.0 * @($DE | Where-Object { $_ -gt 0 }).Count / $n, 1)
    $o.debt_ms_p95 = [math]::Round((Get-Pct $dm 0.95), 1); $o.debt_ms_max = [math]::Round((($dm | Measure-Object -Maximum).Maximum), 1)
    $o.forgiven = @($FL | Where-Object { $_ -band 1 }).Count
    $o.busy_pct = [math]::Round(100.0 * (($BU | Measure-Object -Sum).Sum) / 1e6 / [math]::Max(0.1, $wall), 1)
    $o.oc_pct = "{0}..{1} (avg {2:0})" -f ($OC | Measure-Object -Minimum).Minimum, ($OC | Measure-Object -Maximum).Maximum, ($OC | Measure-Object -Average).Average
    return $o
}
function Get-SysEvents([datetime]$from, [datetime]$to) {   # System + thermal + application errors: time, log, source, id, first line
    $ev = @()
    foreach ($lg in @("System", "Microsoft-Windows-Kernel-Power/Thermal-Operational", "Application")) {
        try {
            $ev += @(Get-WinEvent -FilterHashtable @{ LogName = $lg; StartTime = $from; EndTime = $to } -MaxEvents 400 -ErrorAction Stop |
                Where-Object { $lg -ne "Application" -or $_.Level -le 2 } |
                ForEach-Object { $m1 = ((([string]$_.Message) -split "`r?`n")[0] -replace '\s+', ' '); "{0:HH:mm:ss} {1} {2} {3}: {4}" -f $_.TimeCreated, $lg.Split('/')[0], $_.ProviderName, $_.Id, $m1.Substring(0, [math]::Min(160, $m1.Length)) })
        } catch { }
    }
    return @($ev | Sort-Object)
}
Status "collecting: power and graphics settings, background services"
$sysinfo = [ordered]@{}
$sysinfo.power_start = Get-PowerInfo
$sysinfo.ac_wait = $acWait
$sysinfo.services = @(Get-Service -Name wuauserv, UsoSvc, WSearch, WinDefend, BITS, DoSvc -ErrorAction SilentlyContinue | ForEach-Object { "{0}={1}" -f $_.Name, $_.Status })
try { $mp = Get-MpComputerStatus -ErrorAction Stop; $sysinfo.defender = [ordered]@{ realtime = $mp.RealTimeProtectionEnabled; quick_scan_age_d = $mp.QuickScanAge; full_scan_age_d = $mp.FullScanAge; sig_age_d = $mp.AntivirusSignatureAge } } catch { $sysinfo.defender = "n/a" }
$sysinfo.onedrive_running = @(Get-Process -Name OneDrive -ErrorAction SilentlyContinue).Count -gt 0
$sysinfo.logical_cpus = [Environment]::ProcessorCount
try { $cp = Get-CimInstance Win32_Processor | Select-Object -First 1; $sysinfo.cpu_base_mhz = $cp.MaxClockSpeed; $sysinfo.cpu_cores = $cp.NumberOfCores } catch { }
$sysinfo.uptime_h = [math]::Round(((Get-Date) - (Get-CimInstance Win32_OperatingSystem).LastBootUpTime).TotalHours, 1)
$sysinfo.display_off_ac = @(powercfg /q SCHEME_CURRENT SUB_VIDEO VIDEOIDLE 2>&1 | Select-Object -Last 3 | ForEach-Object { ([string]$_).Trim() })
$sysinfo.lid_action = @(powercfg /q SCHEME_CURRENT SUB_BUTTONS LIDACTION 2>&1 | Select-Object -Last 3 | ForEach-Object { ([string]$_).Trim() })
$sysinfo.adapters = @(Get-CimInstance Win32_VideoController | ForEach-Object { "{0} | driver {1} ({2:yyyy-MM-dd}) | {3}x{4} @ {5} Hz | status {6}" -f $_.Name, $_.DriverVersion, $_.DriverDate, $_.CurrentHorizontalResolution, $_.CurrentVerticalResolution, $_.CurrentRefreshRate, $_.Status })
$sysinfo.hags = (Get-ItemProperty "HKLM:\SYSTEM\CurrentControlSet\Control\GraphicsDrivers" -Name HwSchMode -ErrorAction SilentlyContinue).HwSchMode
$sysinfo.dx_user = @(Get-ItemProperty "HKCU:\Software\Microsoft\DirectX\UserGpuPreferences" -ErrorAction SilentlyContinue | ForEach-Object { $_.PSObject.Properties } | Where-Object { $_.Name -match 'Driver|DirectXUserGlobalSettings' } | ForEach-Object { $_.Name + " = " + $_.Value })
$sysinfo.smi_fields = $smiFields
if ($smiFields) { $sysinfo.smi_q = @(& $smi -q -d PERFORMANCE,CLOCK,POWER 2>&1 | Select-Object -First 80 | ForEach-Object { ([string]$_).TrimEnd() }) }
$runT0 = Get-Date
$results = @()
$p = $null
function Run-Row([int]$k, $cfg, [int]$attempt) {
    $rt = $(if ($attempt -gt 1) { " (retry)" } else { "" })
    Status ("row {0}/{1}{2}: {3} - starting the game" -f $k, $configs.Count, $rt, $cfg.what)
    $sfx = $(if ($attempt -gt 1) { "_retry" } else { "" })
    $csv = Join-Path $logs ("c310_row{0}{1}.csv" -f $k, $sfx)
    Remove-Item $csv -ErrorAction SilentlyContinue
    $env:PSX_C310_LOG = $csv
    Remove-Item Env:PSX_C310_PACE -ErrorAction SilentlyContinue
    # #324: the probe run_env stays as it is (S0c removed CHI_C647_UA / PSX_C648* for every row); only the keys a row may
    # change go back to the run_env's value (or away) first, then the row's own values
    foreach ($ek in $script:rowEnvKeys) { if ($script:baseEnv[$ek] -ne $null) { Set-Item -Path ("Env:" + $ek) -Value $script:baseEnv[$ek] } else { Remove-Item ("Env:" + $ek) -ErrorAction SilentlyContinue } }
    foreach ($ek in $cfg.env.Keys) { Set-Item -Path ("Env:" + $ek) -Value $cfg.env[$ek] }
    $env:PSX_C647_VKLOG = "1"                                    # #220: slow Vulkan calls -> 'C647 vk:' lines in the game log
    [System.IO.File]::WriteAllText($settings, (Row-Settings $cfg))   # the user's settings + this row's renderer / supersampling / FXAA
    $st1 = Set-Feature $origState "skip-intro" $true            # #214: no intro FMV before every row (restored at the end)
    if ($cfg.uncap -ne $null) { $st1 = Set-Feature $st1 "uncap-gpu" ([bool]$cfg.uncap) }
    if ($cfg.xdraw -ne $null) { $st1 = Set-Feature $st1 "extra-draw" ([bool]$cfg.xdraw) }
    [System.IO.File]::WriteAllText($state, $st1)
    Seed-Oc $cfg.seed
    $log = Join-Path $logs ("row{0}{1}.txt" -f $k, $sfx)
    $script:menuLog = Join-Path $logs ("row{0}{1}_menu.txt" -f $k, $sfx)
    Set-Content -Path $script:menuLog -Value ("row {0} attempt {1}: {2}" -f $k, $attempt, $cfg.what)
    $args0 = @("--no-launcher", "--memcard-dir", "`"$saves`"", "--debug-port", "$Port")
    if ($Headless) { $args0 = @("--headless") + $args0; $env:PSX_C310_HEADLESS_PACE = "1"; $script:NoFocus = $true }
    $rowStart = Get-Date
    $sp = @{ FilePath = $exe; ArgumentList = $args0; PassThru = $true; RedirectStandardOutput = $log; RedirectStandardError = ($log + ".err"); WorkingDirectory = $dir }
    if ($Hidden) { $sp.WindowStyle = "Hidden" }
    # #258: background sample of the idle laptop ($PreSec s, watcher phase 'pre'), power state before the row
    $pwBefore = Get-PowerInfo
    if ($pwBefore.ac -eq 0) { Write-Host " Please plug in the charger for a fair measurement." -ForegroundColor Yellow }
    $script:mon = Start-Watch $k $sfx
    Status ("row {0}/{1}{2}: {3} - checking the background ({4} s)" -f $k, $configs.Count, $rt, $cfg.what, $PreSec)
    Start-Sleep -Seconds ($PreSec + 2)                 # (+2: the watcher's start)
    $script:rowDeadline = (Get-Date).AddSeconds($RowTimeout)
    $script:p = $null; $row0err = ""
    try { $script:p = Start-Process @sp } catch { $row0err = "could not start the game: " + $_.Exception.Message }
    Start-Smi $script:mon $k $sfx
    $capInfo = $null; $affInfo = $null
    if ($cfg.aff -and $script:p) { $affInfo = Set-Aff $cfg.aff }
    if ($cfg.cap) { $capInfo = Set-Cap $cfg.cap }
    $row = [ordered]@{ row = $k; attempt = $attempt; what = $cfg.what; city = $cfg.city; env = (($cfg.env.Keys | ForEach-Object { $_ + "=" + $cfg.env[$_] }) -join ",")
        renderer = $(if ($cfg.renderer) { $cfg.renderer } else { $userSet.renderer }); supersampling = $(if ($cfg.ssx) { $cfg.ssx } else { $userSet.supersampling })
        fxaa = $(if ($cfg.aa -ne $null) { [bool]$cfg.aa } else { $userSet.antialiasing }); uncap = $(if ($cfg.uncap -ne $null) { [bool]$cfg.uncap } else { $userMods["uncap-gpu"] })
        extra_draw = $(if ($cfg.xdraw -ne $null) { [bool]$cfg.xdraw } else { $userMods["extra-draw"] }); oc_seed = $cfg.seed; power = $src }
    if ($cfg.heavy) { $row.heavy_pick = $script:heavy.why }
    if ($affInfo) { $row.affinity = $affInfo }; if ($capInfo) { $row.cpu_cap = $capInfo }
    $row.power_before = $pwBefore
    if (-not $script:p) {
        $row.error = $row0err
    } elseif (-not (Wait-Port)) {
        $row.error = $(if ($p.HasExited) { "the game closed by itself during the start" } elseif ((Get-Date) -gt $script:rowDeadline) { "row timeout: no answer within $RowTimeout s" } else { "the game started but did not answer (a message box or a hang?)" })
    } else {
        $err = "menu failed"
        try { $err = Start-Ride $cfg.city } catch { $err = "menu failed: " + $_.Exception.Message }
        if (-not $err -and $TestFailRow -eq $k -and $attempt -eq 1) { $err = "test aid -TestFailRow: this attempt is made to fail" }
        if ($err) { $row.error = $err }
        elseif (-not (Wait-Level)) { $row.error = "no level within 5 minutes" }
        else { try {
            Status ("row {0}/{1}{2}: {3} - driving" -f $k, $configs.Count, $rt, $cfg.what)
            try { Write-Word '8009681C' 1 } catch { }          # Invincibility: no wreck / game over while driving
            $script:waterOk = $null; $script:waterInit = $null; $script:frozenS = 0.0; $script:waterHits = 0
            if ($cfg.nm) { try { Write-Word '800933C8' 1; $row.nightmare = $true } catch { } }   # Nightmare: the police chase (runner i211_perf NM)
            if (-not $NoFocus) { $row.front = Show-Game }
            if ($cfg.map) { $merr = Open-Map; if ($merr) { throw $merr } } else {
            Drive $Warm }                                    # warm-up ($Warm s): the ceiling rule's start is part of the measurement
            if (-not $NoFocus) { $null = Show-Game }
            $null = Send-Cmd '{"id":4,"cmd":"host_prof","reset":1}'
            $d0 = $null; try { $d0 = Send-Cmd '{"id":7,"cmd":"dirty_ram_stats"}' } catch { }
            $p.Refresh(); $c0 = $p.TotalProcessorTime.TotalSeconds; $t0 = Get-Date
            $f0 = Read-Word '800970D8'; $v0 = Read-Word '80095250'; $row.gf0 = $f0
            Status ("row {0}/{1}{2}: {3} - measuring ({4} s)" -f $k, $configs.Count, $rt, $cfg.what, $Secs)
            $row.csv_t0 = (Get-Date).ToString("HH:mm:ss.fff")
            $row.water_warmup = $script:waterHits; $script:frozenS = 0.0; $script:waterHits = 0
            $row.t0_unix = [math]::Round(((Get-Date).ToUniversalTime() - [datetime]'1970-01-01').TotalSeconds, 1)
            if ($cfg.map) { Pan-Map $Secs; $row.map_open = ((Read-Word '800967E8') -ne 0) } else { Drive $Secs }
            $p.Refresh(); $c1 = $p.TotalProcessorTime.TotalSeconds; $t1 = Get-Date
            $row.t1_unix = [math]::Round(($t1.ToUniversalTime() - [datetime]'1970-01-01').TotalSeconds, 1)
            $f1 = Read-Word '800970D8'; $v1 = Read-Word '80095250'; $row.gf1 = $f1
            $wall = ($t1 - $t0).TotalSeconds
            $row.secs = [math]::Round($wall, 1)
            $row.frozen_s = $script:frozenS; $row.water = $script:waterHits; $row.water_words = $script:waterInit
            $row.cpu_cores = [math]::Round(($c1 - $c0) / $wall, 3)
            $row.emu_pct = [math]::Round((([int64]$v1 - [int64]$v0 + 4294967296) % 4294967296) / $wall / 59.94 * 100, 1)
            $row.fps = [math]::Round((([int64]$f1 - [int64]$f0 + 4294967296) % 4294967296) / $wall, 2)
            try { $row.host_prof = (Send-Cmd '{"id":5,"cmd":"host_prof"}').host_prof } catch { $row.host_prof = "n/a" }
            try { $row.guest_ms_vb = [math]::Round($row.host_prof.guest_ms / [math]::Max(1, $row.host_prof.vblanks), 2); $row.vb_p99_ms = [math]::Round($row.host_prof.c225.vb_ms_p99, 1); $row.vb_p50_ms = [math]::Round($row.host_prof.c225.vb_ms_p50, 1) } catch { }
            try { $d1 = Send-Cmd '{"id":6,"cmd":"dirty_ram_stats"}'; $row.dirty = @{ insns_pf = [math]::Round(($d1.insns_run - $d0.insns_run) / [math]::Max(1, (([int64]$f1 - [int64]$f0 + 4294967296) % 4294967296))); blocks_pf = [math]::Round(($d1.blocks_run - $d0.blocks_run) / [math]::Max(1, (([int64]$f1 - [int64]$f0 + 4294967296) % 4294967296))) } } catch { }
            Start-Sleep -Milliseconds 1500                    # the game flushes its pace log about once a second
        } catch { $row.error = "measurement failed: " + $_.Exception.Message } }
    }
    $script:rowDeadline = $null
    Status ("row {0}/{1}{2}: {3} - closing the game" -f $k, $configs.Count, $rt, $cfg.what)
    $selfExit = $p -and $p.HasExited
    if ($selfExit) { try { $row.exit_code = $p.ExitCode } catch { } }
    if ($p -and -not $p.HasExited) { Stop-Process -Id $p.Id -Force; Start-Sleep -Seconds 2 }   # only the game this script started
    Stop-Monitors $script:mon
    if ($row.gf1) { try { $row.pace = Sum-Pace $csv ([int64]$row.gf0) ([int64]$row.gf1) } catch { $row.pace = [ordered]@{ error = $_.Exception.Message } } }
    if ($cfg.cap) { Restore-ProcMax; $row.cpu_cap_restored = -not (Test-Path $capFile) }
    # #258: background / clock / power during the measurement, the idle sample before it, SUSPECT rules
    $row.power_after = Get-PowerInfo
    $wr = @(Read-Watch $script:mon.csv)
    $row.pre_sample = Sum-Window @($wr | Where-Object { $_.phase -eq "pre" })
    if ($row.t0_unix) {
        $row.during = Sum-Window @($wr | Where-Object { $_.phase -eq "game" -and [double]$_.t_unix -ge $row.t0_unix -and [double]$_.t_unix -le $row.t1_unix })
        if (-not $row.error) {
            $why = @(Get-Suspect $row $cfg $row.during $pwBefore)
            if ($TestSuspectRow -eq $k -and $attempt -eq 1) { $why += "test aid -TestSuspectRow" }
            if ($why.Count -gt 0) { $row.suspect = $why }
            elseif (-not $cfg.cap -and $row.during.cpu_mhz_max_med -gt $script:bestClock) { $script:bestClock = $row.during.cpu_mhz_max_med }
        }
    }
    $glog = $log                                       # dev mode sends the game's output to dev\logs\driver-*.log
    $dl = Get-ChildItem (Join-Path $dir "dev\logs\*.log") -ErrorAction SilentlyContinue | Where-Object { $_.LastWriteTime -gt $rowStart } | Sort-Object LastWriteTime | Select-Object -Last 1
    if ($dl) { $glog = $dl.FullName; Copy-Item $dl.FullName (Join-Path $logs ("row{0}{1}_game.log" -f $k, $sfx)) -ErrorAction SilentlyContinue }
    try { $row.log = @(Get-Content $glog -ErrorAction Stop | Where-Object { $_ -match 'C201|C189|C195|C202|C310|C391|C412|C473|C598|C647|internal scale|starvation|cadence|refresh|vulkan: device|OpenGL GPU|Uncap CPU|CPU ceiling|hitch|MISS|climb' } | Select-Object -First 160 | ForEach-Object { [string]$_ }) } catch { }
    $dumps = @(Get-ChildItem (Join-Path $dir "dev\dumps") -Directory -ErrorAction SilentlyContinue | Where-Object { $_.CreationTime -gt $rowStart } | ForEach-Object { $_.Name })
    if ($dumps.Count -gt 0) { $row.snapshots = $dumps }
    if ($row.error) {                                   # #214: the game's last 30 lines (+ stderr) into the status file / console / json
        $tail = @()
        foreach ($lf in @($glog, ($log + ".err"))) { if ($lf -and (Test-Path $lf)) { $tail += @(Get-Content $lf -Tail 30 -ErrorAction SilentlyContinue | ForEach-Object { [string]$_ }) } }
        $row.tail = $tail
        $hdr = "row {0} failed: {1}{2}" -f $k, $row.error, $(if ($selfExit) { " (game exit code {0})" -f $row.exit_code } else { "" })
        Add-Content -Path $statusFile -Value (@($hdr) + @($tail | Select-Object -Last 30 | ForEach-Object { "  | " + $_ })) -Encoding utf8 -ErrorAction SilentlyContinue
        Write-Host ("    " + $hdr) -ForegroundColor Yellow
        $tail | Select-Object -Last 8 | ForEach-Object { Write-Host ("      | " + $_) }
    }
    if (Test-Path $ocFile) { $row.oc_host_after = @(Get-Content $ocFile | ForEach-Object { [string]$_ }) }
    $script:p = $null
    Status ("row {0}/{1}{2}: {3} - copying the results back" -f $k, $configs.Count, $rt, $cfg.what)
    Copy-Back
    if ($row.error) { Write-Host ("    row {0}: FAILED - {1}{2}" -f $k, $row.error, $(if ($attempt -lt 2) { " (it is tried once more)" } else { "" })) -ForegroundColor Yellow }
    elseif ($row.suspect) { Write-Host ("    row {0}: SUSPECT ({1} FPS, emulation {2} %) - {3}{4}" -f $k, $row.fps, $row.emu_pct, ($row.suspect -join "; "), $(if ($attempt -lt 2 -and -not $NoSuspectRetry) { " (it is run once more)" } else { "" })) -ForegroundColor Yellow }
    else { Write-Host ("    row {0}: OK ({1} FPS, emulation {2} %)" -f $k, $row.fps, $row.emu_pct) -ForegroundColor Green }
    return [pscustomobject]$row
}
$res = Join-Path $home0 ("s0d_{0}.json" -f $tag)
$resTxt = Join-Path $home0 ("S0d results {0}.txt" -f $tag)
function Fmt-Row($r) {
    $note = $(if ($r.error) { "failed: " + $r.error } elseif ($r.suspect) { "SUSPECT: " + (@($r.suspect) -join "; ") } else { "" })
    $pc = $r.pace
    $pf = $(if ($pc -and $pc.frame_ms_p50) { "{0,5} {1,6} {2,5} {3,5} {4,6}" -f $pc.frame_ms_p50, $pc.frame_ms_p99, $pc.slow_frames, $pc.fast_frames_catchup, $pc.unpaced_vb_pct } else { "{0,5} {1,6} {2,5} {3,5} {4,6}" -f "-", "-", "-", "-", "-" })
    return ("{0,3}{1} {2,6} {3,6} {4,6} {5,6} {6,6}  {7}  {8}  {9}" -f $r.row, $(if ($r.attempt -gt 1) { "r" } else { " " }), $r.fps, $r.emu_pct, $r.guest_ms_vb, $r.vb_p50_ms, $r.vb_p99_ms, $pf, $r.what, $note)
}
$TABHDR = "row    FPS  emu %  guest  vb p50 vb p99  fr50  fr99  slow  fast unpaced%  what (guest = game ms per vblank, vb = host ms per vblank, fr = game frame ms, fast = catch-up frames)"
function Save-Results([bool]$final) {      # after every row (a run that stops early keeps its rows) and at the end
    $info = [ordered]@{ computer_hash = $(if ($ocFile) { Split-Path -Leaf $ocFile } else { "" }); when = (Get-Date).ToString("s"); final = $final; secs = $Secs; warm = $Warm
        script = "c647 S0d (#324)"; power = $src; probe = "$($pinfo[0])"   # (a plain string: Get-Content strings carry PSDrive / PSProvider notes = 47 MB of JSON)
        exe_md5 = (Get-FileHash $exe -Algorithm MD5).Hash.ToLower()
        gpu = (Get-CimInstance Win32_VideoController | ForEach-Object { $_.Name + " / " + $_.DriverVersion }) -join "; "
        cpu = (Get-CimInstance Win32_Processor | Select-Object -First 1).Name
        power_plan = ((powercfg /getactivescheme) -join " ")
        user_settings = $userSet; user_mods = $userMods
        heavy = $script:heavy
        prep = $prep
        sys = $sysinfo
        runs = $results }
    $info | ConvertTo-Json -Depth 6 | Out-File -Encoding utf8 $res
    $lines = @(("Driver S0d measurement (probe 74), {0:yyyy-MM-dd HH:mm}, {1}, {2}" -f (Get-Date), $src, $(if ($final) { "finished" } else { "running / stopped early" })),
               ("Your settings: {0} {1}x, FXAA {2}, Uncap {3}, Extra draw {4}, Max Quality {5}" -f $userSet.renderer, $userSet.supersampling, $userSet.antialiasing, $userMods["uncap-gpu"], $userMods["extra-draw"], $userMods["hires-tex"]))
    if ($script:heavy) { $lines += ("Rows 6-17 ran in: {0} ({1})" -f $script:heavy.base, $script:heavy.why) }
    $lines += ""; $lines += $TABHDR
    foreach ($r in $results) { $lines += (Fmt-Row $r) }
    Set-Content -Path $resTxt -Value $lines -Encoding utf8
}
try {
    $k = 0
    foreach ($cfg0 in $configs) {
        $k++
        if ($Rows -notcontains $k) { continue }
        $cfg = $cfg0
        if ($cfg0.heavy) {                                   # #324: rows 6-17 in the heaviest city of rows 1-5
            if (-not $script:heavy) {
                $script:heavy = Pick-Heavy $results
                Write-Host (" Heaviest of rows 1-5: {0} ({1}) - rows 6-17 run there." -f $script:heavy.base, $script:heavy.why) -ForegroundColor Cyan
            }
            $cfg = $cfg0.Clone(); $cfg.city = $script:heavy.city; $cfg.nm = $script:heavy.nm
            $cfg.what = ($script:heavy.base -replace ', as played$', '') + ": " + $cfg0.what
        }
        $r = Run-Row $k $cfg 1
        $results += $r
        if ($r.error) { $results += (Run-Row $k $cfg 2) }        # one automatic retry per failed row
        elseif ($r.suspect -and -not $NoSuspectRetry) { $results += (Run-Row $k $cfg 2) }   # #258: ... and per SUSPECT row
        $script:RowsDone++
        try { Save-Results $false } catch { }
    }
} finally {
    if ($script:p -and -not $script:p.HasExited) { Stop-Process -Id $script:p.Id -Force }
    try { Restore-ProcMax } catch { }
    [System.IO.File]::WriteAllText($settings, $orig)
    [System.IO.File]::WriteAllText($state, $origState)
    if ($ocOrig -ne $null) { [System.IO.File]::WriteAllText($ocFile, $ocOrig) } else { Remove-Item $ocFile -ErrorAction SilentlyContinue }
}
$sysinfo.power_end = Get-PowerInfo
$sysinfo.events_this_run = Get-SysEvents $runT0 (Get-Date)
Save-Results $true
Copy-Back
$rowsAsked = @($Rows | Where-Object { $_ -ge 1 -and $_ -le $configs.Count }).Count
$okRows = @($results | Where-Object { -not $_.error } | ForEach-Object { $_.row } | Select-Object -Unique).Count
$retries = @($results | Where-Object { $_.attempt -gt 1 }).Count
$clean = @($results | Where-Object { -not $_.error -and -not $_.suspect } | ForEach-Object { $_.row } | Select-Object -Unique).Count
$msg = "S0d measurement (probe 74) finished {0:yyyy-MM-dd HH:mm} ({3}): {1} of {2} rows ok, {6} clean ({5} retried). Results: 'S0d results {4}.txt' + s0d_{4}.json + s0_logs\{4} in this folder (OneDrive syncs them back; leave them here)." -f (Get-Date), $okRows, $rowsAsked, $src, $tag, $retries, $clean
Set-Content -Path $doneFile -Value $msg -Encoding utf8
Status "done"
try { Write-Progress -Activity "Driver S0d measurement" -Completed } catch { }
Write-Host ""
Write-Host ("DONE - results saved, you can close this window and leave the folder as it is. ({0} of {1} rows ok)" -f $okRows, $rowsAsked) -ForegroundColor Green
Write-Host ""
Write-Host $TABHDR
foreach ($r in $results) { Write-Host (Fmt-Row $r) }
Write-Host ("Results: " + $resTxt + "  (OneDrive brings them to the PC)")
try { Stop-Transcript | Out-Null } catch { }
