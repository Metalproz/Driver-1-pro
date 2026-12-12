# uninstall.ps1 - C670 (Infrastructure #232): removes Driver 1 Pro (the install folder, its two shortcuts and its HKCU
# 'Apps' entry). Started from Windows 'Apps', the Start-menu entry or 'Uninstall Driver 1 Pro.bat' in the install folder.
# Offers to keep the memory cards (copied to Documents\Driver 1 Pro saves). Nothing else on the PC is touched.
param([switch]$Quiet, [switch]$KeepSaves, [string]$Root = "", [switch]$FromTemp, [switch]$TestShortcuts)
$ErrorActionPreference = "Stop"
$AppName = "Driver 1 Pro"
$RegKey = "HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\Driver1Pro"
if ($TestShortcuts) { $RegKey = "HKCU:\Software\Driver1ProTest\Uninstall\Driver1Pro" }
if (-not $Root) { $Root = Split-Path -Parent $MyInvocation.MyCommand.Path }
$Root = [System.IO.Path]::GetFullPath($Root)

# the folder can only be deleted from outside: run a copy of this script from %TEMP%
if (-not $FromTemp) {
    $tmp = Join-Path $env:TEMP ("driver1pro_uninstall_{0}.ps1" -f [guid]::NewGuid().ToString("N"))
    Copy-Item -LiteralPath $MyInvocation.MyCommand.Path -Destination $tmp
    $a = @("-NoProfile", "-ExecutionPolicy", "Bypass", "-WindowStyle", "Hidden", "-File", "`"$tmp`"", "-FromTemp", "-Root", "`"$Root`"")
    if ($Quiet) { $a += "-Quiet" }
    if ($KeepSaves) { $a += "-KeepSaves" }
    if ($TestShortcuts) { $a += "-TestShortcuts" }
    $p = Start-Process -FilePath "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe" -ArgumentList $a -WindowStyle Hidden -PassThru
    if ($Quiet) { $p.WaitForExit(); exit $p.ExitCode }
    exit 0
}

if (-not (Test-Path -LiteralPath (Join-Path $Root "driver1pro_install.txt"))) {
    if (-not $Quiet) {
        Add-Type -AssemblyName System.Windows.Forms
        [System.Windows.Forms.MessageBox]::Show("This folder does not look like a $AppName install:`r`n$Root", "Uninstall $AppName", "OK", "Error") | Out-Null
    }
    exit 2
}

$keep = [bool]$KeepSaves
if (-not $Quiet) {
    Add-Type -AssemblyName System.Windows.Forms
    $running = Get-CimInstance Win32_Process -Filter "Name='Driver 1 Pro.exe' OR Name='Driver_Recompiled.exe'" |
        Where-Object { $_.ExecutablePath -and $_.ExecutablePath.StartsWith($Root, [StringComparison]::OrdinalIgnoreCase) }
    if ($running) {
        [System.Windows.Forms.MessageBox]::Show("$AppName is still running. Please close it, then start the uninstall again.",
                                                "Uninstall $AppName", "OK", "Warning") | Out-Null
        exit 3
    }
    $r = [System.Windows.Forms.MessageBox]::Show(
        "Remove $AppName from this PC?`r`n`r`nFolder: $Root`r`n`r`nKeep your memory cards (saves)? Yes = they are copied to " +
        "Documents\$AppName saves first. No = everything is removed.", "Uninstall $AppName", "YesNoCancel", "Question")
    if ($r -eq "Cancel") { exit 1 }
    $keep = $r -eq "Yes"
}

try {
    if ($keep) {
        $dst = Join-Path ([Environment]::GetFolderPath("MyDocuments")) "$AppName saves"
        New-Item -ItemType Directory -Force -Path $dst | Out-Null
        Get-ChildItem -LiteralPath $Root -Recurse -Filter "*.mcd" -ErrorAction SilentlyContinue |
            Where-Object { $_.FullName -notmatch '\\tools\\' } |
            ForEach-Object { Copy-Item -LiteralPath $_.FullName -Destination (Join-Path $dst ($_.Directory.Name + "_" + $_.Name)) -Force }
    }
    $deskDir = if ($TestShortcuts) { Join-Path $Root "_test_shell\Desktop" } else { [Environment]::GetFolderPath("Desktop") }
    $desk = Join-Path $deskDir "$AppName.lnk"
    if (Test-Path -LiteralPath $desk) { Remove-Item -Force -LiteralPath $desk }
    $progDir = if ($TestShortcuts) { Join-Path $Root "_test_shell\Programs" } else { [Environment]::GetFolderPath("Programs") }
    $menu = Join-Path $progDir $AppName
    if (Test-Path -LiteralPath $menu) { Remove-Item -Recurse -Force -LiteralPath $menu }
    $reg = $null
    try { $reg = (Get-ItemProperty -Path $RegKey -ErrorAction Stop).InstallLocation } catch { }
    if ($reg -and ([System.IO.Path]::GetFullPath($reg) -eq $Root)) { Remove-Item -Path $RegKey -Recurse -Force }
    # C820 B6 (#337): remove the whole folder only when it holds nothing but Driver 1 Pro's own entries (an older setup
    # accepted any typed folder, e.g. D:\Games); otherwise remove just our entries and keep the folder with the rest
    $known = @("CMakeLists.txt", "LICENSE", "LICENSE.txt", "LICENSE-psxrecomp.txt", "NOTICE.txt", "README-SETUP.txt", "README.md",
               "README.txt", "VERSION", "VERSION.txt", "assets", "catalog_identity.json", "codegen_setup.c", "codegen_setup.h", "docs",
               "framework_pins.txt", "game.toml", "game_options.toml", "mods", "project-manifest.toml", "psx_game_version.txt",
               "psx_symbols.h", "psxrecomp", "recomp-ui", "seeds", "Driver_Recompiled.exe", "$AppName.exe", "$AppName files",
               "bios.cfg", "driver1pro_install.txt", "driver1pro_release.txt", "driver1pro_files.txt", "driver1pro_defaults.env",
               "driver_personal", "tools", "game", "disc", "generated", "saves", "setup_cache", "build-shell", "install_log.txt",
               "settings.toml", "input.ini", "keybinds.ini", "imgui.ini", "version.txt", "installed-build.txt", ".quiver-version",
               "selected_executable.txt", "lastplayed.txt", "uninstall.ps1", "Uninstall $AppName.bat", "_test_shell")
    $other = @(Get-ChildItem -LiteralPath $Root -Force | Where-Object {
        ($known -notcontains $_.Name) -and ($_.Name -notlike "psx_*.json") -and ($_.Name -notlike "psx_*.jsonl") -and ($_.Name -notlike "*.mcd") })
    if ($other.Count -eq 0) {
        Remove-Item -Recurse -Force -LiteralPath $Root
    } else {
        Get-ChildItem -LiteralPath $Root -Force | Where-Object { $other.Name -notcontains $_.Name } |
            ForEach-Object { Remove-Item -Recurse -Force -LiteralPath $_.FullName }
        if (-not $Quiet) {
            [System.Windows.Forms.MessageBox]::Show("$AppName was removed. The folder also held other files; they were kept:`r`n$Root`r`n`r`n" +
                ((($other | Select-Object -First 8).Name) -join "`r`n"), "Uninstall $AppName", "OK", "Information") | Out-Null
        }
        Remove-Item -Force -LiteralPath $MyInvocation.MyCommand.Path -ErrorAction SilentlyContinue
        exit 0
    }
} catch {
    if (-not $Quiet) {
        [System.Windows.Forms.MessageBox]::Show("Some files could not be removed: $($_.Exception.Message)`r`nClose $AppName and try again, " +
                                                "or delete the folder by hand:`r`n$Root", "Uninstall $AppName", "OK", "Warning") | Out-Null
    }
    exit 4
}
if (-not $Quiet) {
    $msg = "$AppName was removed."
    if ($keep) { $msg += "`r`nYour memory cards are in Documents\$AppName saves." }
    [System.Windows.Forms.MessageBox]::Show($msg, "Uninstall $AppName", "OK", "Information") | Out-Null
}
Remove-Item -Force -LiteralPath $MyInvocation.MyCommand.Path -ErrorAction SilentlyContinue
exit 0
