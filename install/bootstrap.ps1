# bootstrap.ps1 - C670 (Infrastructure #232): first stage of the Driver 1 Pro tool setup (installer wizard + portable
# launcher). Needs only Windows PowerShell 5.1 (every Windows 10 / 11). Gets the pinned embeddable Python from python.org
# (SHA-256 checked), makes it self-contained inside ROOT\tools\python, then hands over to backend.py ("tools").
#
#   powershell -NoProfile -ExecutionPolicy Bypass -File bootstrap.ps1 -Root DIR [-Downloads DIR] [-PythonOnly]
#
# Output: the backend's "@@STEP / @@PCT / @@INFO / @@DONE / @@FAIL" lines (a UI parses them). Log: ROOT\install_log.txt.
param(
    [Parameter(Mandatory = $true)][string]$Root,
    [string]$Downloads = "",
    [switch]$PythonOnly
)
$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"
$Here = Split-Path -Parent $MyInvocation.MyCommand.Path
# F5 (Infrastructure #331, C813): safe under Constrained Language Mode. Smart App Control / WDAC / AppLocker run unsigned
# scripts in CLM: no .NET method calls / types. The launcher passes an absolute root; resolve it with cmdlets only.
$FullLang = $ExecutionContext.SessionState.LanguageMode -eq "FullLanguage"
if (-not (Test-Path -LiteralPath $Root)) { New-Item -ItemType Directory -Force -Path $Root | Out-Null }
$Root = (Get-Item -LiteralPath $Root).FullName
if (-not $Downloads) { $Downloads = Join-Path $Root "tools\downloads" }
$Log = Join-Path $Root "install_log.txt"
New-Item -ItemType Directory -Force -Path $Root, $Downloads | Out-Null

function Write-Log([string]$m) {
    Add-Content -LiteralPath $Log -Encoding UTF8 -Value ("{0} | {1}" -f (Get-Date -Format "yyyy-MM-dd HH:mm:ss"), $m)
}
# C762 (#293): CHI_C762_FIX=1 reports a full disk as a full disk (HRESULT 0x80070070 / 0x80070027), not as 'internet'
function Test-DiskFull($err) {
    if (-not $env:CHI_C762_FIX -or $env:CHI_C762_FIX -eq "0") { return $false }
    $e = $err.Exception
    while ($e) { if ((($e.HResult -band 0xFFFF) -eq 112) -or (($e.HResult -band 0xFFFF) -eq 39)) { return $true }; $e = $e.InnerException }
    return $false
}
function Say-DiskFull {
    $d = Split-Path -Qualifier $Root                                        # F5: no .NET types (CLM)
    $free = 0; try { $free = [int]((Get-PSDrive -Name $d.TrimEnd(":")).Free / 1e9) } catch {}
    $msg = ("The disk is full: drive {0} has only {1} GB free. Driver 1 Pro needs about 4 GB free while it builds. " -f $d, $free) +
           "Free up some space (for example empty the Recycle Bin), then press 'Try again'. Nothing is broken: finished parts are kept."
    Say "FAIL" $msg
}
function Say([string]$tag, [string]$text) {
    Write-Output ("@@{0} {1}" -f $tag, $text)
    Write-Log ("{0} {1}" -f $tag, $text)
}
# F5: SHA-256 via Get-FileHash, else Windows' certutil (Get-FileHash is a script function that needs .NET types)
function Get-Sha256([string]$path) {
    try { return (Get-FileHash -Algorithm SHA256 -LiteralPath $path).Hash.ToLower() } catch {}
    $out = & (Join-Path $env:SystemRoot "System32\certutil.exe") -hashfile $path SHA256 2>$null
    $h = ($out | Where-Object { $_ -match "^[0-9a-fA-F ]{64,}$" } | Select-Object -First 1)
    if ($h) { return ($h -replace " ", "").ToLower() }
    return ""
}

try {
    Write-Log ("bootstrap: PowerShell {0}, language mode {1}" -f $PSVersionTable.PSVersion, $ExecutionContext.SessionState.LanguageMode)
    $pins = Get-Content -Raw -LiteralPath (Join-Path $Here "pins.json") | ConvertFrom-Json
    $py = $pins.python
    $pyDir = Join-Path $Root "tools\python"
    $pyExe = Join-Path $pyDir "python.exe"
    $marker = Join-Path $pyDir ".driver1pro-python"
    if (-not ((Test-Path -LiteralPath $pyExe) -and (Test-Path -LiteralPath $marker) -and
              ((Get-Content -Raw -LiteralPath $marker).Trim() -eq $py.sha256))) {
        $zip = Join-Path $Downloads ($py.url.Split("/")[-1])
        $ok = (Test-Path -LiteralPath $zip) -and ((Get-Sha256 $zip) -eq $py.sha256)
        if (-not $ok) {
            Say "INFO" ("Downloading {0} ({1} MB) from {2} ..." -f $py.what, [int]($py.size / 1e6), $py.source)   # F5: no [math] (CLM)
            $got = $false
            try {
                if ($env:D1P_TEST_NO_IWR -eq "1") { throw "test: Invoke-WebRequest disabled (D1P_TEST_NO_IWR)" }
                if ($FullLang) { [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12 }
                Invoke-WebRequest -UseBasicParsing -Uri $py.url -OutFile ($zip + ".part") -UserAgent "Driver1Pro-installer"
                $got = $true
            } catch {
                Write-Log ("download error: " + $_)
                if (Test-DiskFull $_) { Say-DiskFull; exit 1 }
            }
            # F5 / C813: second way = Windows' own curl.exe (Schannel TLS, inbox since Windows 10 1803); works where
            # PowerShell's .NET TLS defaults or Constrained Language Mode get in the way
            $curl = Join-Path $env:SystemRoot "System32\curl.exe"
            if (-not $got -and (Test-Path -LiteralPath $curl)) {
                $eap = $ErrorActionPreference; $ErrorActionPreference = "Continue"
                & $curl -L --fail --silent --show-error --retry 2 -A "Driver1Pro-installer" -o ($zip + ".part") $py.url 2>&1 |
                    ForEach-Object { Write-Log ("curl: " + $_) }
                $got = ($LASTEXITCODE -eq 0) -and (Test-Path -LiteralPath ($zip + ".part"))
                $ErrorActionPreference = $eap
                Write-Log ("curl.exe download: exit {0}" -f $LASTEXITCODE)
            }
            if (-not $got) {
                Say "FAIL" ("Could not download Python from python.org. The first setup needs an internet connection " +
                            "(about 260 MB in total). Please check your connection and try again.")
                exit 1
            }
            if ((Get-Sha256 ($zip + ".part")) -ne $py.sha256) {
                Remove-Item -LiteralPath ($zip + ".part") -Force
                Say "FAIL" "The Python download was damaged or changed (checksum mismatch). Please try again later."
                exit 1
            }
            Move-Item -Force -LiteralPath ($zip + ".part") -Destination $zip
        }
        Say "INFO" "Setting up Python ..."
        if (Test-Path -LiteralPath $pyDir) { Remove-Item -Recurse -Force -LiteralPath $pyDir }
        try {
            Expand-Archive -LiteralPath $zip -DestinationPath $pyDir -Force
        } catch {
            # F5: Windows' own tar.exe (inbox since Windows 10 1803) when Expand-Archive is blocked
            Write-Log ("Expand-Archive failed, using tar.exe: " + $_)
            New-Item -ItemType Directory -Force -Path $pyDir | Out-Null
            $eap = $ErrorActionPreference; $ErrorActionPreference = "Continue"
            & (Join-Path $env:SystemRoot "System32\tar.exe") -xf $zip -C $pyDir 2>&1 | ForEach-Object { Write-Log ("tar: " + $_) }
            $ErrorActionPreference = $eap
            if ($LASTEXITCODE -ne 0) { throw ("tar.exe could not unpack Python (exit {0})" -f $LASTEXITCODE) }
        }
        # self-contained: only its own stdlib + site-packages (no PYTHONPATH, no registry, no other Python on the PC);
        # sitecustomize puts a script's own folder first on sys.path (the embeddable ._pth mode does not)
        $pth = Get-ChildItem -LiteralPath $pyDir -Filter "python3*._pth" | Select-Object -First 1
        $zipName = (Get-ChildItem -LiteralPath $pyDir -Filter "python3*.zip" | Select-Object -First 1).Name
        Set-Content -LiteralPath $pth.FullName -Encoding ASCII -Value @($zipName, ".", "Lib\site-packages", "import site")
        $site = Join-Path $pyDir "Lib\site-packages"
        New-Item -ItemType Directory -Force -Path $site | Out-Null
        Set-Content -LiteralPath (Join-Path $site "sitecustomize.py") -Encoding ASCII -Value @(
            "import os, sys",
            "_a = sys.argv[0] if sys.argv else ''",
            "if _a and _a not in ('-c', '-m') and os.path.isfile(_a):",
            "    sys.path.insert(0, os.path.dirname(os.path.abspath(_a)))")
        Set-Content -LiteralPath $marker -Encoding ASCII -Value $py.sha256
    }
    if ($PythonOnly) { Say "DONE" "Python is ready."; exit 0 }
    & $pyExe -u (Join-Path $Here "backend.py") tools --root $Root --downloads $Downloads
    exit $LASTEXITCODE
} catch {
    Write-Log ("bootstrap error: " + ($_ | Out-String))
    if (Test-DiskFull $_) { Say-DiskFull; exit 1 }
    if (-not $FullLang) {   # F5: say what blocked it
        Say "FAIL" ("Windows security (Smart App Control or a company policy) blocked part of the Driver 1 Pro setup. " +
                    "The details are in install_log.txt.")
        exit 1
    }
    Say "FAIL" "An unexpected error happened while setting up the tools. The details are in install_log.txt."
    exit 1
}
