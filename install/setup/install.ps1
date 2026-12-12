# install.ps1 - C670 (Infrastructure #232): the graphical setup of Driver 1 Pro, started by 'Install Driver 1 Pro.bat'.
# Windows PowerShell 5.1 + WinForms only (every Windows 10 / 11); per user, no admin, nothing outside the install folder
# except two shortcuts and one HKCU 'Apps' entry. No disc question: the launcher's first-run guide does the discs.
# Pages: Welcome -> Folder -> Progress (copy, optional tool download via bootstrap.ps1, shortcuts) -> Finish.
# Update = run it again on the same folder: saves, settings, discs and built files stay.
param([string]$Folder = "", [switch]$Quiet, [switch]$TestShortcuts, [string]$ShotDir = "")
# -ShotDir D (tests): every wizard page drawn off-screen into D\setup_page<N>.png, nothing installed, no window.
# -Quiet -Folder X: no window (tests), exit code 0 = installed. -TestShortcuts (tests): the shortcuts go to
# X\_test_shell\{Desktop,Programs} and the Apps entry to HKCU:\Software\Driver1ProTest (nothing on the real desktop).
$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
[System.Windows.Forms.Application]::EnableVisualStyles()

$Here = Split-Path -Parent $MyInvocation.MyCommand.Path
$Payload = Join-Path $Here "app"
$AppName = "Driver 1 Pro"
$RegKey = "HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\Driver1Pro"
if ($TestShortcuts) { $RegKey = "HKCU:\Software\Driver1ProTest\Uninstall\Driver1Pro" }
function Get-ShellDir([string]$kind) {
    if ($TestShortcuts) { $d = Join-Path $state.Root "_test_shell\$kind"; New-Item -ItemType Directory -Force -Path $d | Out-Null; return $d }
    return [Environment]::GetFolderPath($kind)
}
$Version = "unknown"
$vf = Join-Path $Payload "VERSION.txt"
if (Test-Path -LiteralPath $vf) { $Version = (Get-Content -Raw -LiteralPath $vf).Trim() }

function Get-Existing {
    try { return (Get-ItemProperty -Path $RegKey -ErrorAction Stop).InstallLocation } catch { return $null }
}
$existing = Get-Existing
$defaultFolder = if ($existing) { $existing } else { Join-Path $env:LOCALAPPDATA "Programs\$AppName" }
if ($Folder) { $defaultFolder = $Folder }

# ---------------------------------------------------------------------------------------------------- the steps
$state = @{ Root = $defaultFolder; Tools = $true; Step = 0; Proc = $null; Out = $null; Pos = 0; Fail = $null;
            Status = ""; Pct = 0; Log = $null; Done = $false }

function Write-InstallLog([string]$m) {
    if (-not $state.Log) { return }
    try { Add-Content -LiteralPath $state.Log -Encoding UTF8 -Value ("{0} | setup | {1}" -f (Get-Date -Format "yyyy-MM-dd HH:mm:ss"), $m) } catch { }
}

function Start-Hidden([string]$exe, [string]$arguments, [string]$outFile) {
    $psi = New-Object System.Diagnostics.ProcessStartInfo
    $psi.FileName = $exe
    $psi.Arguments = $arguments
    $psi.UseShellExecute = $false
    $psi.CreateNoWindow = $true
    $psi.RedirectStandardOutput = $false
    if ($outFile) {
        # output goes to a file the timer reads (no cross-thread events in PowerShell)
        $psi.FileName = "$env:SystemRoot\System32\cmd.exe"
        $psi.Arguments = "/d /c `"`"$exe`" $arguments > `"$outFile`" 2>&1`""
    }
    return [System.Diagnostics.Process]::Start($psi)
}

function Copy-Payload {
    $root = $state.Root
    New-Item -ItemType Directory -Force -Path $root | Out-Null
    # our code is replaced as a whole; the player's files (saves, settings, game.toml discs, tools, builds) stay
    $dp = Join-Path $root "driver_personal"
    if (Test-Path -LiteralPath $dp) { Remove-Item -Recurse -Force -LiteralPath $dp }
    $xf = "`"$(Join-Path $Payload 'game.toml')`" `"$(Join-Path $Payload 'bios.cfg')`""
    # /IS /IT (C814, #337): copy files robocopy calls "same" too - every release zip dates its entries 2026-01-01, so a
    # changed file of the same size would otherwise be skipped and the old one kept
    $rcArgs = "`"$Payload`" `"$root`" /E /IS /IT /NFL /NDL /NJH /NJS /NP /R:2 /W:1 /XF $xf"
    $state.Proc = Start-Hidden "$env:SystemRoot\System32\robocopy.exe" $rcArgs $null
    foreach ($f in @("game.toml", "bios.cfg")) {      # only on a new install (the launcher keeps the player's choices there)
        $dst = Join-Path $root $f
        if (-not (Test-Path -LiteralPath $dst)) { Copy-Item -LiteralPath (Join-Path $Payload $f) -Destination $dst }
    }
    Copy-Item -Force -LiteralPath (Join-Path $Here "uninstall.ps1") -Destination (Join-Path $root "uninstall.ps1")
    Copy-Item -Force -LiteralPath (Join-Path $Here "Uninstall Driver 1 Pro.bat") -Destination (Join-Path $root "Uninstall Driver 1 Pro.bat")
}

function Clear-DownloadMark {
    # v0.1.1 (#248): a downloaded zip carries Windows' 'downloaded from the internet' mark (Zone.Identifier), Explorer passes
    # it on to every extracted file and robocopy keeps it: SmartScreen would ask again for the installed launcher. Cleared
    # for the files in the install folder only (never anywhere else).
    $root = $state.Root
    if (-not $root -or -not (Test-Path -LiteralPath $root)) { return }
    Get-ChildItem -LiteralPath $root -Recurse -File -Force -ErrorAction SilentlyContinue |
        Unblock-File -ErrorAction SilentlyContinue
}

function Start-Tools {
    $root = $state.Root
    $state.Out = Join-Path $env:TEMP ("driver1pro_setup_{0}.txt" -f [guid]::NewGuid().ToString("N"))
    $state.Pos = 0
    $ps = "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe"
    $bs = Join-Path $root "driver_personal\install\bootstrap.ps1"
    $state.Proc = Start-Hidden $ps "-NoProfile -NonInteractive -ExecutionPolicy Bypass -File `"$bs`" -Root `"$root`"" $state.Out
}

function Read-ToolLines {
    if (-not $state.Out -or -not (Test-Path -LiteralPath $state.Out)) { return }
    try {
        $fs = [System.IO.File]::Open($state.Out, 'Open', 'Read', 'ReadWrite')
        $fs.Seek($state.Pos, 'Begin') | Out-Null
        $sr = New-Object System.IO.StreamReader($fs)
        $text = $sr.ReadToEnd()
        $state.Pos = $fs.Position
        $sr.Close()
    } catch { return }
    foreach ($line in ($text -split "`r?`n")) {
        if ($line -match '^@@STEP (\d+)/(\d+) (.*)$') {
            $state.Status = $Matches[3]; $state.Pct = [int](100 * ([int]$Matches[1] - 1) / [int]$Matches[2])
            $state.ToolStep = [int]$Matches[1]; $state.ToolN = [int]$Matches[2]
        } elseif ($line -match '^@@INFO (.*)$') { $state.Status = $Matches[1] }
        elseif ($line -match '^@@PCT (\d+)$' -and $state.ToolN) {
            $span = 100 / $state.ToolN
            $state.Pct = [int](($state.ToolStep - 1) * $span + [int]$Matches[1] * $span / 100 * 0.95)
        } elseif ($line -match '^@@FAIL (.*)$') { $state.Fail = $Matches[1] }
    }
}

function New-Shortcut([string]$path, [string]$target, [string]$dir) {
    $ws = New-Object -ComObject WScript.Shell
    $s = $ws.CreateShortcut($path)
    $s.TargetPath = $target
    $s.WorkingDirectory = $dir
    $s.IconLocation = "$target,0"
    $s.Description = "Driver 1 Pro: Driver with the Driver 2 cities, built from your own discs"
    $s.Save()
}

function Finish-Install {
    $root = $state.Root
    Clear-DownloadMark
    $exe = Join-Path $root "$AppName.exe"
    $desk = Get-ShellDir "Desktop"
    $menu = Join-Path (Get-ShellDir "Programs") $AppName
    New-Item -ItemType Directory -Force -Path $menu | Out-Null
    New-Shortcut (Join-Path $desk "$AppName.lnk") $exe $root
    New-Shortcut (Join-Path $menu "$AppName.lnk") $exe $root
    $ws = New-Object -ComObject WScript.Shell
    $u = $ws.CreateShortcut((Join-Path $menu "Uninstall $AppName.lnk"))
    $u.TargetPath = Join-Path $root "Uninstall Driver 1 Pro.bat"
    $u.WorkingDirectory = $root
    $u.Save()
    New-Item -Path $RegKey -Force | Out-Null
    $un = "`"$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe`" -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File `"$(Join-Path $root 'uninstall.ps1')`""
    if ($TestShortcuts) { $un += " -TestShortcuts" }
    $props = @{ DisplayName = $AppName; DisplayVersion = $Version; Publisher = "Driver 1 Pro (unofficial fan project)";
                InstallLocation = $root; UninstallString = $un; QuietUninstallString = "$un -Quiet"; DisplayIcon = "$exe,0";
                URLInfoAbout = "https://github.com/Metalproz/Driver-1-pro"; NoModify = 1; NoRepair = 1 }
    foreach ($k in $props.Keys) {
        $t = if ($props[$k] -is [int]) { "DWord" } else { "String" }
        New-ItemProperty -Path $RegKey -Name $k -Value $props[$k] -PropertyType $t -Force | Out-Null
    }
    try {
        $kb = [int]((Get-ChildItem -LiteralPath $root -Recurse -File -ErrorAction SilentlyContinue | Measure-Object -Sum Length).Sum / 1KB)
        New-ItemProperty -Path $RegKey -Name EstimatedSize -Value $kb -PropertyType DWord -Force | Out-Null
    } catch { }
    Write-InstallLog "installed $Version into $root (shortcuts + Apps entry)"
}

# ---------------------------------------------------------------------------------------------------- quiet mode (tests)
if ($Quiet) {
    $state.Root = [System.IO.Path]::GetFullPath($defaultFolder)
    $state.Log = Join-Path $state.Root "install_log.txt"
    Copy-Payload
    $state.Proc.WaitForExit()
    if ($state.Proc.ExitCode -ge 8) { exit 2 }
    Start-Tools
    $state.Proc.WaitForExit()
    Read-ToolLines
    if ($state.Proc.ExitCode -ne 0) { Write-Output ("tools failed: " + $state.Fail); exit 3 }
    Finish-Install
    exit 0
}

# ---------------------------------------------------------------------------------------------------- the window
$yellow = [System.Drawing.Color]::FromArgb(242, 194, 0)
$dark = [System.Drawing.Color]::FromArgb(18, 18, 18)
$form = New-Object System.Windows.Forms.Form
$form.Text = "$AppName Setup"
$form.ClientSize = New-Object System.Drawing.Size(640, 430)
$form.FormBorderStyle = "FixedDialog"
$form.MaximizeBox = $false
$form.StartPosition = "CenterScreen"
$form.BackColor = [System.Drawing.Color]::White
$font = New-Object System.Drawing.Font("Segoe UI", 10)
$form.Font = $font

$banner = New-Object System.Windows.Forms.Panel
$banner.Dock = "Top"; $banner.Height = 70; $banner.BackColor = $dark
$title = New-Object System.Windows.Forms.Label
$title.Text = "DRIVER  1 PRO"; $title.ForeColor = $yellow
$titleStyle = [System.Drawing.FontStyle]([int][System.Drawing.FontStyle]::Bold -bor [int][System.Drawing.FontStyle]::Italic)
$title.Font = New-Object System.Drawing.Font("Segoe UI", 22, $titleStyle)
$title.AutoSize = $true; $title.Location = New-Object System.Drawing.Point(20, 12)
$banner.Controls.Add($title)
$form.Controls.Add($banner)

$head = New-Object System.Windows.Forms.Label
$head.Font = New-Object System.Drawing.Font("Segoe UI", 14, [System.Drawing.FontStyle]::Bold)
$head.Location = New-Object System.Drawing.Point(24, 86); $head.Size = New-Object System.Drawing.Size(590, 30)
$form.Controls.Add($head)
$body = New-Object System.Windows.Forms.Label
$body.Location = New-Object System.Drawing.Point(24, 122); $body.Size = New-Object System.Drawing.Size(590, 160)
$form.Controls.Add($body)

$folderBox = New-Object System.Windows.Forms.TextBox
$folderBox.Location = New-Object System.Drawing.Point(24, 250); $folderBox.Size = New-Object System.Drawing.Size(480, 26)
$folderBox.Text = $defaultFolder
$browse = New-Object System.Windows.Forms.Button
$browse.Text = "Browse..."; $browse.Location = New-Object System.Drawing.Point(512, 248); $browse.Size = New-Object System.Drawing.Size(100, 30)
$toolsBox = New-Object System.Windows.Forms.CheckBox
$toolsBox.Text = "Also download the tools now (recommended; about 290 MB from python.org and GitHub)"
$toolsBox.Location = New-Object System.Drawing.Point(24, 290); $toolsBox.Size = New-Object System.Drawing.Size(590, 26); $toolsBox.Checked = $true
$space = New-Object System.Windows.Forms.Label
$space.Location = New-Object System.Drawing.Point(24, 320); $space.Size = New-Object System.Drawing.Size(590, 24)
$space.ForeColor = [System.Drawing.Color]::DimGray
$bar = New-Object System.Windows.Forms.ProgressBar
$bar.Location = New-Object System.Drawing.Point(24, 250); $bar.Size = New-Object System.Drawing.Size(588, 24); $bar.Maximum = 100
$detail = New-Object System.Windows.Forms.Label
$detail.Location = New-Object System.Drawing.Point(24, 282); $detail.Size = New-Object System.Drawing.Size(588, 44)
$detail.ForeColor = [System.Drawing.Color]::DimGray
$startBox = New-Object System.Windows.Forms.CheckBox
$startBox.Text = "Start $AppName now"; $startBox.Checked = $true
$startBox.Location = New-Object System.Drawing.Point(24, 250); $startBox.Size = New-Object System.Drawing.Size(400, 26)
foreach ($c in @($folderBox, $browse, $toolsBox, $space, $bar, $detail, $startBox)) { $c.Visible = $false; $form.Controls.Add($c) }

$back = New-Object System.Windows.Forms.Button
$back.Text = "< Back"; $back.Location = New-Object System.Drawing.Point(316, 380); $back.Size = New-Object System.Drawing.Size(100, 32)
$next = New-Object System.Windows.Forms.Button
$next.Location = New-Object System.Drawing.Point(422, 380); $next.Size = New-Object System.Drawing.Size(100, 32)
$cancel = New-Object System.Windows.Forms.Button
$cancel.Text = "Cancel"; $cancel.Location = New-Object System.Drawing.Point(528, 380); $cancel.Size = New-Object System.Drawing.Size(90, 32)
$form.Controls.AddRange(@($back, $next, $cancel))
$form.AcceptButton = $next

function Show-Page([int]$p) {
    $state.Page = $p
    foreach ($c in @($folderBox, $browse, $toolsBox, $space, $bar, $detail, $startBox)) { $c.Visible = $false }
    $back.Visible = $p -eq 1
    $cancel.Visible = $p -lt 3
    $next.Enabled = $true
    switch ($p) {
        0 {
            $head.Text = "Welcome to $AppName"
            $upd = if ($existing) { "`r`n`r`n$AppName is already installed. Setup updates it; your saves, settings and discs stay." } else { "" }
            $body.Text = "$AppName is Driver (1999) plus the Driver 2 cities, built on your PC from your own discs.`r`n`r`n" +
                         "Setup copies $AppName to a folder of your choice and gets the free tools it needs (Python, Driver Recompiled and its " +
                         "build tools: about 290 MB, from their official websites). You need about 3 GB of free disk space and an internet " +
                         "connection for this first setup.`r`n`r`nNo discs are needed now. When you start $AppName, its setup guide asks for your " +
                         "disc images and builds the game once.$upd"
            $next.Text = "Next >"
        }
        1 {
            $head.Text = "Where should $AppName go?"
            $body.Text = "Everything stays in this folder (to remove $AppName later, use 'Uninstall' or delete the folder). No administrator rights are needed."
            $folderBox.Visible = $true; $browse.Visible = $true; $toolsBox.Visible = $true; $space.Visible = $true
            Update-Space
            $next.Text = if ($existing) { "Update" } else { "Install" }
        }
        2 {
            $head.Text = "Installing $AppName"
            $body.Text = "Please wait. You can keep using your PC."
            $bar.Visible = $true; $detail.Visible = $true
            $next.Enabled = $false; $next.Text = "Next >"
        }
        3 {
            $head.Text = "$AppName is ready"
            $body.Text = "Shortcuts are on your desktop and in the Start menu.`r`n`r`nOn the first start the setup guide asks for your Driver disc " +
                         "image (and, for the four Driver 2 cities, both Driver 2 disc images), then builds the game once."
            $startBox.Visible = $true
            $next.Text = "Finish"
        }
    }
}

function Update-Space {
    try {
        $q = [System.IO.Path]::GetPathRoot([System.IO.Path]::GetFullPath($folderBox.Text))
        $free = (New-Object System.IO.DriveInfo($q)).AvailableFreeSpace / 1GB
        $space.Text = "Free space on {0}  {1:N1} GB (about 3 GB needed)" -f $q, $free
        $space.ForeColor = if ($free -lt 3) { [System.Drawing.Color]::Firebrick } else { [System.Drawing.Color]::DimGray }
    } catch { $space.Text = "" }
}
$folderBox.Add_TextChanged({ Update-Space })
$browse.Add_Click({
    $d = New-Object System.Windows.Forms.FolderBrowserDialog
    $d.Description = "Choose the folder for $AppName (a new folder named '$AppName' is created inside it)"
    if ($d.ShowDialog() -eq "OK") { $folderBox.Text = Join-Path $d.SelectedPath $AppName }
})

$timer = New-Object System.Windows.Forms.Timer
$timer.Interval = 150
$timer.Add_Tick({
    try {
        if ($state.Step -eq 1) {                      # copying
            $detail.Text = "Copying the $AppName files..."
            if ($state.Proc.HasExited) {
                if ($state.Proc.ExitCode -ge 8) { throw "The files could not be copied to $($state.Root) (robocopy $($state.Proc.ExitCode))." }
                $bar.Value = 8
                if ($state.Tools) { $state.Step = 2; Start-Tools } else { $state.Step = 3 }
            }
        } elseif ($state.Step -eq 2) {                # tools
            Read-ToolLines
            $bar.Value = [Math]::Min(98, 8 + [int]($state.Pct * 0.9))
            if ($state.Status) { $detail.Text = $state.Status }
            if ($state.Proc.HasExited) {
                Read-ToolLines
                if ($state.Proc.ExitCode -ne 0) {
                    $msg = if ($state.Fail) { $state.Fail } else { "The tools could not be set up." }
                    $r = [System.Windows.Forms.MessageBox]::Show(
                        "$msg`r`n`r`nTry again now? (No = finish setup without the tools: $AppName will offer to get them on its first start.)",
                        "$AppName Setup", "YesNo", "Warning")
                    if ($r -eq "Yes") { $state.Fail = $null; Start-Tools; return }
                    Write-InstallLog "tools skipped by the player: $msg"
                }
                $state.Step = 3
            }
        } elseif ($state.Step -eq 3) {
            $detail.Text = "Creating the shortcuts..."
            Finish-Install
            $bar.Value = 100
            $state.Step = 4
            $timer.Stop()
            Show-Page 3
        }
    } catch {
        $timer.Stop()
        Write-InstallLog ("error: " + $_)
        [System.Windows.Forms.MessageBox]::Show("Setup could not finish: $($_.Exception.Message)`r`n`r`nThe details are in install_log.txt in the install folder.",
            "$AppName Setup", "OK", "Error") | Out-Null
        $form.Close()
    }
})

$next.Add_Click({
    switch ($state.Page) {
        0 { Show-Page 1 }
        1 {
            try { $root = [System.IO.Path]::GetFullPath($folderBox.Text.Trim()) } catch { $root = "" }
            if (-not $root) { [System.Windows.Forms.MessageBox]::Show("Please choose a folder.", "$AppName Setup") | Out-Null; return }
            if ($root -match '^[A-Za-z]:\\?$') { [System.Windows.Forms.MessageBox]::Show("Please choose a folder, not a whole drive.", "$AppName Setup") | Out-Null; return }
            # C820 B6 (#337): a folder that already holds other files (e.g. D:\Games) and is not a Driver 1 Pro install gets
            # its own 'Driver 1 Pro' subfolder - the uninstaller removes the install folder, so it must hold only our files
            if ((Test-Path -LiteralPath $root -PathType Container) -and -not (Test-Path -LiteralPath (Join-Path $root "driver1pro_install.txt")) -and
                    @(Get-ChildItem -LiteralPath $root -Force -ErrorAction SilentlyContinue).Count -gt 0) {
                $sub = Join-Path $root $AppName
                if ((Test-Path -LiteralPath $sub -PathType Container) -and -not (Test-Path -LiteralPath (Join-Path $sub "driver1pro_install.txt")) -and
                        @(Get-ChildItem -LiteralPath $sub -Force -ErrorAction SilentlyContinue).Count -gt 0) {
                    [System.Windows.Forms.MessageBox]::Show("The folder already holds other files:`r`n$root`r`n`r`nPlease choose an empty folder or a new one.",
                                                            "$AppName Setup", "OK", "Warning") | Out-Null
                    return
                }
                [System.Windows.Forms.MessageBox]::Show("The folder you chose already holds other files, so $AppName goes into its own folder:`r`n$sub",
                                                        "$AppName Setup", "OK", "Information") | Out-Null
                $root = $sub; $folderBox.Text = $sub
            }
            $running = Get-CimInstance Win32_Process -Filter "Name='Driver 1 Pro.exe' OR Name='Driver_Recompiled.exe'" |
                Where-Object { $_.ExecutablePath -and $_.ExecutablePath.StartsWith($root, [StringComparison]::OrdinalIgnoreCase) }
            if ($running) {
                [System.Windows.Forms.MessageBox]::Show("$AppName is running from this folder. Please close it first, then press $($next.Text) again.",
                                                        "$AppName Setup", "OK", "Warning") | Out-Null
                return
            }
            $state.Root = $root; $state.Tools = $toolsBox.Checked
            New-Item -ItemType Directory -Force -Path $root | Out-Null
            $state.Log = Join-Path $root "install_log.txt"
            Write-InstallLog "setup $Version started (tools now: $($state.Tools))"
            Show-Page 2
            $state.Step = 1
            Copy-Payload
            $timer.Start()
        }
        3 {
            if ($startBox.Checked) {
                Start-Process -FilePath (Join-Path $state.Root "$AppName.exe") -WorkingDirectory $state.Root
            }
            $form.Close()
        }
    }
})
$back.Add_Click({ if ($state.Page -eq 1) { Show-Page 0 } })
$cancel.Add_Click({
    if ($state.Page -eq 2) {
        $r = [System.Windows.Forms.MessageBox]::Show("Stop the setup? You can run it again later; it continues where it stopped.",
                                                     "$AppName Setup", "YesNo", "Question")
        if ($r -ne "Yes") { return }
        $timer.Stop()
        if ($state.Proc -and -not $state.Proc.HasExited) { try { & taskkill.exe /PID $state.Proc.Id /T /F | Out-Null } catch { } }
    }
    $form.Close()
})

if ($ShotDir) {   # tests: every page drawn off-screen into PNGs, no window is ever shown
    New-Item -ItemType Directory -Force -Path $ShotDir | Out-Null
    $form.StartPosition = "Manual"; $form.Location = New-Object System.Drawing.Point(-32000, -32000)
    $form.ShowInTaskbar = $false; $form.Opacity = 0
    $form.Show()   # off-screen and fully transparent: child controls only paint once their window exists
    foreach ($p in 0..3) {
        Show-Page $p
        [System.Windows.Forms.Application]::DoEvents()
        if ($p -eq 2) { $bar.Value = 46; $detail.Text = "Downloading build tools cmake-clang-v1 1.0.14 (209 MB) from github.com ..." }
        $bmp = New-Object System.Drawing.Bitmap($form.Width, $form.Height)
        $form.DrawToBitmap($bmp, (New-Object System.Drawing.Rectangle(0, 0, $form.Width, $form.Height)))
        $bmp.Save((Join-Path $ShotDir "setup_page$p.png"), [System.Drawing.Imaging.ImageFormat]::Png)
        $bmp.Dispose()
    }
    exit 0
}
Show-Page 0
[void]$form.ShowDialog()
