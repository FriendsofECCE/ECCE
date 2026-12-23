# Adds an embeddable Python with wxPython to an ECCE install tree, so gensub, the importers and the
# code-registration dialogs run without anything installed on the machine.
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
  # pythonhosted.org file path of wxpython-4.3.1-cp313-cp313-win_amd64.whl
  wxpython   = @{ url = "";
                  sha256 = "0ae85e266dbb99fe46bc26920aa87b22fa3f83dc51b321bcd9afa51fa68340e7" }
  # numpy for the QSAR PCA/PLS (ecce-qsar)
  numpy      = @{ url = "https://files.pythonhosted.org/packages/cp313/n/numpy/numpy-2.2.6-cp313-cp313-win_amd64.whl";
                  sha256 = "b0544343a702fa80c95ad5d3d608ea3599dd54d4632df855e4c8d24eb6ecfa1c" }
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

# --- Python: python.org's embeddable zip, plus the wxPython wheel unpacked
# into its site-packages (the embeddable build has no pip).
$py = Join-Path $Install "python"
Unzip (Fetch "python" $pins.python.url $pins.python.sha256 "python-embed.zip") $py
$whl = Join-Path $Cache "wxpython-4.3.1-cp313-cp313-win_amd64.whl"
if (-not (Test-Path $whl)) {
  # The wheel's pythonhosted URL has a content hash in it; ask PyPI.
  $meta = Invoke-RestMethod "https://pypi.org/pypi/wxPython/4.3.1/json"
  $u = ($meta.urls | Where-Object { $_.filename -eq "wxpython-4.3.1-cp313-cp313-win_amd64.whl" }).url
  $pins.wxpython.url = $u
}
$whl = Fetch "wxpython" $pins.wxpython.url $pins.wxpython.sha256 "wxpython-4.3.1-cp313-cp313-win_amd64.whl"
$site = "$py\Lib\site-packages"
New-Item -ItemType Directory -Force $site | Out-Null
Add-Type -AssemblyName System.IO.Compression.FileSystem
[System.IO.Compression.ZipFile]::ExtractToDirectory($whl, $site)
$npwhl = Fetch "numpy" $pins.numpy.url $pins.numpy.sha256 "numpy-2.2.6-cp313-cp313-win_amd64.whl"
[System.IO.Compression.ZipFile]::ExtractToDirectory($npwhl, $site)
Get-ChildItem $site -Recurse -Include *.pyi -File | Remove-Item -Force
# site-packages on sys.path, and `import site` on (the embeddable default is off).
$pth = Get-ChildItem $py -Filter "python*._pth" | Select-Object -First 1
# ..\scripts\codereg, ..\scripts\parsers, ..\scripts: a ._pth file replaces
# the usual "script's own directory first" (and PYTHONPATH), so the
# codereg dialogs (templates.py), the Python parsers and basis exporters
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
& "$py\python.exe" -c "import numpy; print('numpy', numpy.__version__)"
if ($LASTEXITCODE -ne 0) { throw "bundled python cannot import numpy" }
"python bundled: $(Size $py)"
