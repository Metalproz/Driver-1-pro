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
$Root = [System.IO.Path]::GetFullPath($Root)
if (-not $Downloads) { $Downloads = Join-Path $Root "tools\downloads" }
$Log = Join-Path $Root "install_log.txt"
New-Item -ItemType Directory -Force -Path $Root, $Downloads | Out-Null

function Write-Log([string]$m) {
    Add-Content -LiteralPath $Log -Encoding UTF8 -Value ("{0} | {1}" -f (Get-Date -Format "yyyy-MM-dd HH:mm:ss"), $m)
}
function Say([string]$tag, [string]$text) {
    Write-Output ("@@{0} {1}" -f $tag, $text)
    Write-Log ("{0} {1}" -f $tag, $text)
}

try {
    $pins = Get-Content -Raw -LiteralPath (Join-Path $Here "pins.json") | ConvertFrom-Json
    $py = $pins.python
    $pyDir = Join-Path $Root "tools\python"
    $pyExe = Join-Path $pyDir "python.exe"
    $marker = Join-Path $pyDir ".driver1pro-python"
    if (-not ((Test-Path -LiteralPath $pyExe) -and (Test-Path -LiteralPath $marker) -and
              ((Get-Content -Raw -LiteralPath $marker).Trim() -eq $py.sha256))) {
        $zip = Join-Path $Downloads ($py.url.Split("/")[-1])
        $ok = (Test-Path -LiteralPath $zip) -and ((Get-FileHash -Algorithm SHA256 -LiteralPath $zip).Hash.ToLower() -eq $py.sha256)
        if (-not $ok) {
            Say "INFO" ("Downloading {0} ({1} MB) from {2} ..." -f $py.what, [math]::Round($py.size / 1e6), $py.source)
            [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
            try {
                Invoke-WebRequest -UseBasicParsing -Uri $py.url -OutFile ($zip + ".part") -UserAgent "Driver1Pro-installer"
            } catch {
                Write-Log ("download error: " + $_)
                Say "FAIL" ("Could not download Python from python.org. The first setup needs an internet connection " +
                            "(about 260 MB in total). Please check your connection and try again.")
                exit 1
            }
            if ((Get-FileHash -Algorithm SHA256 -LiteralPath ($zip + ".part")).Hash.ToLower() -ne $py.sha256) {
                Remove-Item -LiteralPath ($zip + ".part") -Force
                Say "FAIL" "The Python download was damaged or changed (checksum mismatch). Please try again later."
                exit 1
            }
            Move-Item -Force -LiteralPath ($zip + ".part") -Destination $zip
        }
        Say "INFO" "Setting up Python ..."
        if (Test-Path -LiteralPath $pyDir) { Remove-Item -Recurse -Force -LiteralPath $pyDir }
        Expand-Archive -LiteralPath $zip -DestinationPath $pyDir -Force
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
    Say "FAIL" "An unexpected error happened while setting up the tools. The details are in install_log.txt."
    exit 1
}
