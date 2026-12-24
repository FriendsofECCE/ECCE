# Adds an embeddable Python to an ECCE install tree, so gensub, the importers and the parsers
# run without anything installed on the machine.
#
#   bundle-tools.ps1 -Install <install-dir> [-Cache <download-dir>]
#
# Result: <install>\python (python.exe and python3.exe: the scripts call python3).  The pins below are the source
# of truth; tests/windows/README.md lists them.
param([Parameter(Mandatory)][string]$Install, [string]$Cache = "$env:TEMP\ecce-dl")
$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"
$pins = @{
  python     = @{ url = "https://www.python.org/ftp/python/3.13.5/python-3.13.5-embed-amd64.zip";
                  sha256 = "7d2650fd9d1b9d002d4a315d5f354247fd6a44f30517c7ef577b08f57a0fb6d9" }
}

function Fetch($name, $url, $sha, $file) {
  New-Item -ItemType Directory -Force $Cache | Out-Null
  $f = Join-Path $Cache $file
  if (-not (Test-Path $f)) { Invoke-WebRequest $url -OutFile $f }
  $h = (Get-FileHash $f -Algorithm SHA256).Hash.ToLower()
  if ($h -ne $sha) { Remove-Item $f; throw "$name`: sha256 $h, expected $sha" }
  return $f
}
function Unzip($zip, $to) {
  if (Test-Path $to) { Remove-Item -Recurse -Force $to }
  New-Item -ItemType Directory -Force $to | Out-Null
  Add-Type -AssemblyName System.IO.Compression.FileSystem
  [System.IO.Compression.ZipFile]::ExtractToDirectory($zip, $to)
}
function Size($d) { "{0:N0} MB" -f ((Get-ChildItem $d -Recurse -File | Measure-Object Length -Sum).Sum / 1MB) }

$Install = (Resolve-Path $Install).Path

# --- Python: python.org's embeddable zip and nothing else.  No wxPython and
# no numpy: their files are unsigned, and ECCE needs neither (#1157, #1167).
$py = Join-Path $Install "python"
Unzip (Fetch "python" $pins.python.url $pins.python.sha256 "python-embed.zip") $py
$site = "$py\Lib\site-packages"
New-Item -ItemType Directory -Force $site | Out-Null
# site-packages on sys.path, and `import site` on (the embeddable default is off).
$pth = Get-ChildItem $py -Filter "python*._pth" | Select-Object -First 1
# ..\scripts\codereg, ..\scripts\parsers, ..\scripts: a ._pth file replaces
# the usual "script's own directory first" (and PYTHONPATH), so the
# modules of scripts\codereg, the Python parsers and basis exporters
# (rdStandardGBS.py, #868) and the scripts' own modules are found only
# because they are listed here.
Set-Content -Encoding ascii $pth.FullName @("python313.zip", ".", "Lib\site-packages", "..\scripts\codereg", "..\scripts\parsers", "..\scripts", "import site")
# The folders of code packs (#475) are known only at run time, and PYTHONPATH
# is ignored here: without this a pack's script cannot import its own modules
# (qe.energy: qe_parse.py). No ecce_codefiles in a build without packs.
Set-Content -Encoding ascii "$site\sitecustomize.py" @"
try:
    from ecce_codefiles import extend_sys_path
    extend_sys_path('codereg', 'parsers')
except Exception:
    pass
"@
Copy-Item "$py\python.exe" "$py\python3.exe"
Copy-Item "$py\pythonw.exe" "$py\python3w.exe"
& "$py\python.exe" -c "import sys; print('bundled', sys.version)"
if ($LASTEXITCODE -ne 0) { throw "the bundled python does not start" }
"python bundled: $(Size $py)"
