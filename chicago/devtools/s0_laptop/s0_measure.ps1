# C201 laptop profile (Infrastructure #22, 04.11.; was the C198 S0 script of #19-#21; fully automatic since #47, 07.11.).
# Run from a probe folder (next to Driver_Recompiled.exe) via "S0 measure.bat", while no other Driver game runs. 6 starts:
# OpenGL 2x, Vulkan (ours) 2x, Vulkan (Beetle) 2x, each with Uncap CPU off and on. Nothing to click: each start skips the
# launcher (--no-launcher), the script walks the menus itself through the game's debug port (Take a Ride -> Miami -> Day
# -> own car; pad input sent by the debug server, so window focus does not matter), waits for the level by reading the
# game's memory, measures 30 s and closes that game.
# Own empty memory-card folder s0_saves, debug port 4371; settings.toml and mods/state.toml are backed up and restored.
# Result: s0_result.json in this folder (per row: CPU cores, emulation %, FPS, the game's own time split of its emulation
# thread = host_prof, the GPU it used, AC / battery, Windows power mode, foreground share, P-core share, log lines).
# Menu steps per row: s0_logs/rowN_menu.txt. -NoPause: no Enter at the end. -AllowOtherGames (desktop tests only): only a
# game started from THIS folder blocks the run (the port must still be free).
# -NoFocus: don't bring the game window to the front (desktop tests). -Rows 1,3: only those rows (tests).
param([int]$Secs = 30, [int]$Port = 4371, [switch]$NoPause, [switch]$AllowOtherGames, [switch]$NoFocus, [int[]]$Rows = @(1, 2, 3, 4, 5, 6, 7, 8))
$ErrorActionPreference = "Stop"
$dir = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $dir
$exe = Join-Path $dir "Driver_Recompiled.exe"
if (-not (Test-Path $exe)) { Write-Host "Driver_Recompiled.exe not found next to this script."; exit 1 }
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
if ($running.Count -gt 0) {
    Write-Host "A Driver game is running. Close it first, then start this again."; exit 1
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
function Read-Word([string]$addr) {
    $r = Send-Cmd ('{"id":1,"cmd":"read_ram","addr":"0x' + $addr + '","len":4}')
    $h = $r.hex
    return [Convert]::ToUInt32($h.Substring(6, 2) + $h.Substring(4, 2) + $h.Substring(2, 2) + $h.Substring(0, 2), 16)
}
function Test-Port {
    try { $c = New-Object System.Net.Sockets.TcpClient; $c.Connect("127.0.0.1", $Port); $c.Close(); return $true } catch { return $false }
}
function Wait-Port {
    for ($i = 0; $i -lt 120; $i++) {
        if ($p.HasExited) { return $false }
        try { $null = Send-Cmd '{"id":1,"cmd":"frame"}'; return $true } catch { Start-Sleep -Milliseconds 500 }
    }
    return $false
}
function Set-Video([string]$text, [string]$renderer, [int]$scale) {
    $t = [regex]::Replace($text, '(?m)^(renderer\s*=\s*).*$', ('${1}"' + $renderer + '"'))
    return [regex]::Replace($t, '(?m)^(supersampling\s*=\s*).*$', ('${1}' + $scale))
}
# mods/state.toml: drop any [[feature]] block of driver.personal / uncap-gpu, append ours (enabled true / false)
function Set-Uncap([string]$text, [bool]$on) {
    $parts = [regex]::Split($text, '(?m)^(?=\[\[feature\]\])')
    $keep = $parts | Where-Object { -not ($_ -match 'package_id\s*=\s*"driver\.personal"' -and $_ -match '(?m)^id\s*=\s*"uncap-gpu"') }
    $t = ($keep -join "").TrimEnd() + "`n`n[[feature]]`npackage_id = `"driver.personal`"`nid = `"uncap-gpu`"`nenabled = " + $(if ($on) { "true" } else { "false" }) + "`n"
    return $t
}

# --- automatic menu (the runner's session.menu / fe_press, Infrastructure #41 C213) -----------------------------------
# Game memory: VSYNC 0x80095250 (vblank count = game time), PHASE 0x800970D8 (game frame counter), POS 0x8009B0BC (player
# x/y/z, all 0 outside a level), SCREEN 0x801CDE5C (FRONTEND screen id, 2 = Take a Ride city list), MENU_CURSOR 0x801CE088
# (city list row, 0 = Miami), C213 plugin: wipe request count 0x800939F0, marker 0x800939F4 = 'C213'. With C213 every menu
# step runs Driver 1's wipe (the pad is not read meanwhile) and Back puts the cursor on the top row; a press is held for
# at least 4 vblanks, then the wipe settles in game time (not wall-clock sleeps: a slow laptop would lose presses).
$BTN = @{ select = 0; start = 3; up = 4; right = 5; down = 6; left = 7; triangle = 12; circle = 13; cross = 14; square = 15 }
function Get-Vs { return [int64](Read-Word '80095250') }
function Wait-Vbl([int]$n, [double]$maxSec = 20) {
    $v0 = Get-Vs; $t0 = Get-Date
    while (((Get-Vs) - $v0) -lt $n -and ((Get-Date) - $t0).TotalSeconds -lt $maxSec) { Start-Sleep -Milliseconds 40 }
}
function Test-InLevel {
    $h = (Send-Cmd '{"id":1,"cmd":"read_ram","addr":"0x8009B0BC","len":12}').hex
    return ($h -and $h -match '[1-9a-fA-F]')
}
function Write-MenuLog([string]$what) {
    $sc = -1; $cu = -1; $vs = -1
    try { $sc = Read-Word '801CDE5C'; $cu = Read-Word '801CE088'; $vs = Get-Vs } catch { }
    Add-Content -Path $script:menuLog -Value ("{0:HH:mm:ss.fff} vs {1} screen {2} cursor {3} : {4}" -f (Get-Date), $vs, $sc, $cu, $what)
}
function Wait-Settle([double]$timeout = 20) {
    if ((Read-Word '800939F4') -ne 0x33313243) { return }    # no C213 marker: older exe, nothing to wait for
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
# returns "" when the level is loading / loaded, else what went wrong
function Start-Ride {
    if (-not (Wait-Until { ((Send-Cmd '{"id":1,"cmd":"frame"}').frame -ge 2300) } 300)) { return "the game did not reach its title screen" }
    Write-MenuLog "boot done"
    Press-Menu "triangle" 120                       # as the runner: leaves any title / sub screen
    foreach ($b in @("right", "right", "right", "right", "right", "cross")) { Press-Menu $b }   # main menu -> Take a Ride
    if (-not (Wait-Until { (Read-Word '801CDE5C') -eq 2 } 30)) { return ("Take a Ride's city list did not open (screen {0})" -f (Read-Word '801CDE5C')) }
    for ($i = 0; $i -lt 10 -and (Read-Word '801CE088') -ne 0; $i++) { Press-Menu "up" 20 }   # Miami = top row
    if ((Read-Word '801CE088') -ne 0) { return "the cursor did not reach Miami" }
    Press-Menu "cross" 60                            # Miami -> Day / Night (cursor on Day)
    Press-Menu "cross" 60                            # Day
    # with car packs Day opens the car select: groups (cursor on the city's own group) -> its list (own car first)
    $packs = @(Get-ChildItem (Join-Path $dir "mods\packages\driver.chicago\*\assets\cars\index.bin") -ErrorAction SilentlyContinue)
    if ($packs.Count -gt 0) { Press-Menu "cross" 60; Press-Menu "cross" 10 }
    if (-not (Wait-Until { Test-InLevel } 300)) { return ("no level after the menu (screen {0})" -f (Read-Word '801CDE5C')) }
    Write-MenuLog "in level"
    return ""
}

# C201: a window in the background gets throttled by Windows, so the game window goes to the front before measuring
# (a tap of Alt first: Windows only lets a program change the front window right after a key event)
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

# the level is running: the game's frame counter (0x800970D8) advances for 4 s in a row, not a replay / attract demo
function Wait-Level {
    $t0 = Get-Date; $run = 0; $last = $null
    while (((Get-Date) - $t0).TotalSeconds -lt 300) {
        Start-Sleep -Milliseconds 1000
        try { $f = Read-Word '800970D8' } catch { return $false }
        $rp = ((Read-Word '80096898') -shr 8) -band 0xFF        # replay / attract demo (C190 flag 0x80096899): not a ride
        if ($last -ne $null -and $f -ne $last -and $rp -eq 0) { $run++ } else { $run = 0 }
        $last = $f
        if ($run -ge 4) { return $true }
    }
    return $false
}

if (Test-Port) { Write-Host "Port $Port is in use (another game or tool). Close it first, then start this again."; exit 1 }
$settings = Join-Path $dir "settings.toml"
$orig = [System.IO.File]::ReadAllText($settings)
Copy-Item $settings (Join-Path $dir "settings.toml.s0bak") -Force
$state = Join-Path $dir "mods\state.toml"
$origState = $null
if (Test-Path $state) { $origState = [System.IO.File]::ReadAllText($state); Copy-Item $state (Join-Path $dir "mods\state.toml.s0bak") -Force }
# C201: the debug port turns the developer recorders on, and their per-frame display / VRAM ring reads the whole VRAM back
# from the GPU every frame (OpenGL / our Vulkan): the old S0 rows paid for it, normal play does not. Keep the server
# (host_prof, frame counters) but switch the recorders off, so the rows measure what playing costs.
$env:PSX_DISPLAY_RING = "0"
$env:PSX_RECORDERS_OFF = "1"
$saves = Join-Path $dir "s0_saves"
New-Item -ItemType Directory -Force $saves | Out-Null
$logs = Join-Path $dir "s0_logs"
New-Item -ItemType Directory -Force $logs | Out-Null
$configs = @(
    @{ r = "opengl"; u = $false }, @{ r = "opengl"; u = $true },
    @{ r = "vulkan"; u = $false }, @{ r = "vulkan"; u = $true },
    @{ r = "vulkan-beetle"; u = $false }, @{ r = "vulkan-beetle"; u = $true },
    @{ r = "vulkan"; u = $false; aa = 1 }, @{ r = "vulkan"; u = $false; aa = 2 }   # C598 (#200): edge smoothing FXAA / supersampling cost
)
Write-Host ("S0 measurement: {0} short runs, fully automatic. The game opens and closes by itself each time." -f $configs.Count)
Write-Host "Please don't use the computer meanwhile (it skews the numbers). Keyboard and mouse are not needed."
$results = @()
$p = $null
try {
    $k = 0
    foreach ($cfg in $configs) {
        $k++
        if ($Rows -notcontains $k) { continue }
        $sr = $cfg.r; if ($sr -eq "vulkan-beetle") { $sr = "vulkan" }   # settings.toml knows no variant; the CLI picks it
        [System.IO.File]::WriteAllText($settings, (Set-Video $orig $sr 2))
        if ($origState -ne $null) { [System.IO.File]::WriteAllText($state, (Set-Uncap $origState $cfg.u)) }
        else { [System.IO.File]::WriteAllText($state, (Set-Uncap "format_version = 2`n" $cfg.u)) }
        $uc = $(if ($cfg.u) { "on" } else { "off" })
        Write-Host ""
        Write-Host ("[{0}/{1}] {2} 2x{4}, Uncap CPU {3}: starting the game..." -f $k, $configs.Count, $cfg.r, $uc, $(if ($cfg.aa -eq 1) { " + smooth edges" } elseif ($cfg.aa -eq 2) { " + supersampling" } else { "" }))
        # every row starts with --renderer (it also switches the Mods option "GPU renderer (enhanced)" off for that run)
        $args0 = @("--no-launcher", "--memcard-dir", "`"$saves`"", "--debug-port", "$Port", "--renderer", $cfg.r)
        $log = Join-Path $logs ("row{0}.txt" -f $k)
        $script:menuLog = Join-Path $logs ("row{0}_menu.txt" -f $k)
        Set-Content -Path $script:menuLog -Value ("row {0}: {1}, Uncap {2}" -f $k, $cfg.r, $uc)
        if ($cfg.aa) { $env:PSX_C598_AA = [string]$cfg.aa } else { Remove-Item Env:PSX_C598_AA -ErrorAction SilentlyContinue }   # C598 rows
        $p = Start-Process -FilePath $exe -ArgumentList $args0 -PassThru -RedirectStandardOutput $log -RedirectStandardError ($log + ".err")
        $row = [ordered]@{ renderer = $cfg.r; scale = 2; uncap = $cfg.u }
        if ($cfg.aa) { $row.edge_smoothing = $(if ($cfg.aa -eq 1) { "fxaa" } else { "supersampling (internal 8x)" }) }
        if (-not (Wait-Port)) {
            $row.error = "game did not answer (did not start or crashed)"
        } else {
            Write-Host "  going to Take a Ride -> Miami -> Day by itself..."
            $err = "menu failed"
            try { $err = Start-Ride } catch { $err = "menu failed: " + $_.Exception.Message }
            if ($err) { $row.error = $err; Write-Host ("  problem: {0}" -f $err) }
            elseif (-not (Wait-Level)) { $row.error = "no level within 5 minutes" }
            else { try {
                $warm = $(if ($cfg.u) { 25 } else { 6 })     # Uncap on: give the speed time to climb (C201 explores +25 % per 5 s)
                Write-Host ("  in Miami; waiting {0} s, then measuring {1} s..." -f $warm, $Secs)
                if (-not $NoFocus -and -not (Show-Game)) {
                    Write-Host "  (Windows did not let the script bring the game window to the front; numbers may come out lower)" }
                Start-Sleep -Seconds $warm
                $p.Refresh()
                $null = Send-Cmd '{"id":4,"cmd":"host_prof","reset":1}'
                $c0 = $p.TotalProcessorTime.TotalSeconds; $t0 = Get-Date
                $f0 = Read-Word '800970D8'; $v0 = Read-Word '80095250'
                Start-Sleep -Seconds $Secs
                $p.Refresh()
                $c1 = $p.TotalProcessorTime.TotalSeconds; $t1 = Get-Date
                $f1 = Read-Word '800970D8'; $v1 = Read-Word '80095250'
                $wall = ($t1 - $t0).TotalSeconds
                $row.cpu_cores = [math]::Round(($c1 - $c0) / $wall, 3)
                $row.emu_pct = [math]::Round((([int64]$v1 - [int64]$v0 + 4294967296) % 4294967296) / $wall / 59.94 * 100, 1)
                $row.fps = [math]::Round((([int64]$f1 - [int64]$f0 + 4294967296) % 4294967296) / $wall, 2)
                $row.city = Read-Word '80096834'; $row.night = Read-Word '80096850'
                try { $row.host_prof = (Send-Cmd '{"id":5,"cmd":"host_prof"}').host_prof } catch { $row.host_prof = "n/a" }
                try {   # Vulkan per-frame counters: averages only (the full ring made the old result 1.5 MB)
                    $vk = (Send-Cmd '{"id":3,"cmd":"vk_perf","count":300}').vk_perf
                    if ($vk -is [array] -and $vk.Count -gt 0) {
                        $avg = [ordered]@{ n = $vk.Count }
                        foreach ($key in @("wait_us", "acquire_us", "present_us", "oneshot", "tex", "submit", "beetle", "bt_us")) {
                            $avg[$key] = [math]::Round(($vk | Measure-Object -Property $key -Average).Average, 1) }
                        $row.vk_perf = $avg
                    }
                } catch { }
                try { $fp = Send-Cmd '{"id":2,"cmd":"frame_perf"}'; if ($fp.all) { $row.gl_frame_perf = $fp.all } } catch { }
                $h = $row.host_prof
                Write-Host ("  CPU {0} cores, emulation {1} %, {2} fps" -f $row.cpu_cores, $row.emu_pct, $row.fps)
                if ($h -is [psobject] -and $h.wall_ms) {
                    Write-Host ("  emulation thread: guest {0} %, GPU commands {1} %, present {2} %, sound {3} %, idle {4} %; window in front {5} %; GPU {6}" -f `
                        [math]::Round(100 * $h.guest_ms / $h.wall_ms), [math]::Round(100 * $h.gpu_cmd_ms / $h.wall_ms), [math]::Round(100 * $h.present_ms / $h.wall_ms),
                        [math]::Round(100 * $h.spu_ms / $h.wall_ms), [math]::Round(100 * $h.pace_ms / $h.wall_ms), $h.fg_pct, $h.gpu)
                }
            } catch { $row.error = "measurement failed: " + $_.Exception.Message } }
        }
        if ($row.error) { Write-Host ("  this run failed: {0}" -f $row.error) }
        Write-Host "  closing the game."
        if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force; Start-Sleep -Seconds 2 }
        try { $row.log = @(Get-Content $log -ErrorAction Stop | Where-Object { $_ -match 'C201|C189|C195|vulkan: device|OpenGL GPU|vulkan-beetle: device|Uncap CPU|CPU ceiling' } | Select-Object -First 40 | ForEach-Object { [string]$_ }) } catch { }
        $oc = Get-OcHostFile $dir $exe   # Uncap CPU speed memory after this row (C189 / C201)
        if (Test-Path $oc) { $row.oc_host = @(Get-Content $oc | ForEach-Object { [string]$_ }) }
        $results += [pscustomobject]$row
        $p = $null
    }
} finally {
    if ($p -and -not $p.HasExited) { Stop-Process -Id $p.Id -Force }   # only the game this script started
    [System.IO.File]::WriteAllText($settings, $orig)
    if ($origState -ne $null) { [System.IO.File]::WriteAllText($state, $origState) } elseif (Test-Path $state) { Remove-Item $state }
    Write-Host ""
    Write-Host "settings.toml and mods/state.toml restored."
}
$ps = Get-CimInstance Win32_Battery -ErrorAction SilentlyContinue | Select-Object -First 1
$info = [ordered]@{ computer = $env:COMPUTERNAME; when = (Get-Date).ToString("s"); secs = $Secs; script = "c201 v2 auto"
    gpu = (Get-CimInstance Win32_VideoController | ForEach-Object { $_.Name + " / " + $_.DriverVersion }) -join "; "
    cpu = (Get-CimInstance Win32_Processor | Select-Object -First 1).Name
    power_plan = ((powercfg /getactivescheme) -join " ")
    battery = $(if ($ps) { "{0} % (status {1})" -f $ps.EstimatedChargeRemaining, $ps.BatteryStatus } else { "none" })
    runs = $results }
$info | ConvertTo-Json -Depth 6 | Out-File -Encoding utf8 (Join-Path $dir "s0_result.json")
$bad = @($results | Where-Object { $_.error }).Count
Write-Host ""
if ($bad -gt 0) { Write-Host ("{0} of {1} runs failed (see s0_result.json)." -f $bad, $results.Count) }
Write-Host "Result: s0_result.json (in this folder)."
Write-Host "Done. You can close this window."
if (-not $NoPause) { Read-Host "Press Enter to close" }
