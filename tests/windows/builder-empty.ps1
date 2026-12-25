# The Builder opened without a structure shows the viewer's background, not a
# black area (#356): builder.exe alone, no input sent, the screen's own pixels
# about 1, 5 and (with -Long) 20 s after its window appears.  The screen and not
# the frame buffer: a frame that never reaches the window is black there only.
# Exit 1 if a picture is dark, could not be measured, or the window did not come.
#   builder-empty.ps1 -Ecce <install root with bin\builder.exe> -Out <dir> [-Long]
#     [-Background '#000000']   # a black background: the check must then fail
param([string]$Ecce, [string]$Out, [switch]$Long, [string]$Background = "")
$ErrorActionPreference = "Continue"
$Ecce = (Resolve-Path $Ecce).Path
Remove-Item -Recurse -Force "$Out\home", "$Out\local" -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force "$Out\home\.ECCE", "$Out\local" | Out-Null
$Out = (Resolve-Path $Out).Path
$summary = "$Out\summary.txt"
$fail = 0
function Say($t) { Write-Host $t; Add-Content $summary $t }
function Check($ok, $what) { Say ("{0}: {1}" -f $(if ($ok) { "ok  " } else { "FAIL" }), $what); if (-not $ok) { $script:fail = 1 } }

$env:Path = "$Ecce\bin;$Ecce\usr\bin;$Ecce\python;$env:SystemRoot\System32;$env:SystemRoot"
$env:ECCE_HOME = $Ecce -replace "\\", "/"
$env:ECCE_REALUSER = $env:USERNAME
$env:ECCE_REALUSERHOME = "$Out\home" -replace "\\", "/"
$env:ECCE_LOCAL_DATA = "$Out\local" -replace "\\", "/"
$env:ECCE_NO_DATASERVER = "1"
$env:ECCE_NO_MESSAGING = "1"
$env:ECCE_SESSION_LIVENESS = "lease"
foreach ($v in "ECCE_TEST_ORGANIZER", "ECCE_SESSION_ID", "ECCE_LOCAL_BROKER") { Remove-Item "Env:$v" -ErrorAction SilentlyContinue }
if ($Background) { Set-Content "$Out\home\.ECCE\wxbuilder.ini" "Background=$Background" }

Add-Type -AssemblyName System.Drawing
# No System.Drawing in the C#: PowerShell 5.1 and 7 keep it in different assemblies.
Add-Type @"
using System; using System.Runtime.InteropServices;
public static class V {
  [DllImport("user32")] public static extern bool SetProcessDPIAware();
  [DllImport("user32")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  public struct RECT { public int L, T, R, B; }
}
"@
if ("V" -as [type]) { [V]::SetProcessDPIAware() | Out-Null }

# The window as the screen shows it, saved; the dark share (%) of the middle
# of its left half, which is the viewer.  Throws if it cannot be measured.
function Dark($h, $png) {
  $ErrorActionPreference = "Stop"
  if (-not ("V" -as [type])) { throw "the C# helper did not compile" }
  $r = New-Object V+RECT
  if (-not [V]::GetWindowRect($h, [ref]$r)) { throw "the window has no rectangle" }
  $b = New-Object System.Drawing.Bitmap ($r.R - $r.L), ($r.B - $r.T)
  $g = [System.Drawing.Graphics]::FromImage($b)
  try {
    $g.CopyFromScreen($r.L, $r.T, 0, 0, $b.Size)
    $b.Save($png)
    $n = 0; $dark = 0
    for ($x = [int]($b.Width / 10); $x -lt $b.Width / 2; $x += 8) {
      for ($y = [int]($b.Height / 4); $y -lt $b.Height * 3 / 4; $y += 8) {
        $c = $b.GetPixel($x, $y)
        $n++
        if ($c.R -lt 60 -and $c.G -lt 60 -and $c.B -lt 60) { $dark++ }
      }
    }
  } finally { $g.Dispose(); $b.Dispose() }
  if ($n -eq 0) { throw "the window is empty" }
  100.0 * $dark / $n
}

$p = Start-Process "$Ecce\bin\builder.exe" -PassThru -WorkingDirectory $Out -RedirectStandardError "$Out\builder.err.txt" -RedirectStandardOutput "$Out\builder.out.txt"
for ($i = 0; $i -lt 600 -and -not $p.HasExited -and $p.MainWindowHandle -eq 0; $i++) { Start-Sleep -Milliseconds 100; $p.Refresh() }
Check ((-not $p.HasExited) -and $p.MainWindowHandle -ne 0) "the Builder opens without a structure"
if (-not $fail) {
  $clock = [System.Diagnostics.Stopwatch]::StartNew()
  $times = @(1, 5)
  if ($Long) { $times += 20 }
  foreach ($s in $times) {
    $left = $s * 1000 - $clock.ElapsedMilliseconds
    if ($left -gt 0) { Start-Sleep -Milliseconds $left }
    $p.Refresh()
    try {
      $d = Dark $p.MainWindowHandle "$Out\builder-empty-${s}s.png"
      Check ($d -lt 5) ("the empty 3-D view is not black after $s s ({0:N1} % dark)" -f $d)
    } catch { Check $false "the empty 3-D view after $s s: not measured ($_)" }
  }
}
if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
exit $fail
