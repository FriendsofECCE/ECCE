# The Builder opened without a structure shows the viewer's background, not a
# black area (#356): builder.exe alone, no input sent, the screen's own pixels
# about 1, 5 and (with -Long) 20 s after its window appears.  The screen and not
# the frame buffer: a frame that never reaches the window is black there only.
# Exit 1 if a picture is dark or the window did not come.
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
Add-Type -ReferencedAssemblies System.Drawing @"
using System; using System.Drawing; using System.Runtime.InteropServices;
public static class V {
  [DllImport("user32")] public static extern bool SetProcessDPIAware();
  [DllImport("user32")] static extern bool GetWindowRect(IntPtr h, out RECT r);
  struct RECT { public int L, T, R, B; }
  // The window as the screen shows it, saved; the dark share (%) of the
  // middle of its left half, which is the viewer.
  public static double Dark(IntPtr h, string png) {
    RECT r; GetWindowRect(h, out r);
    using (var b = new Bitmap(r.R - r.L, r.B - r.T)) {
      using (var g = Graphics.FromImage(b)) g.CopyFromScreen(r.L, r.T, 0, 0, b.Size);
      b.Save(png);
      int n = 0, dark = 0;
      for (int x = b.Width / 10; x < b.Width / 2; x += 4)
        for (int y = b.Height / 4; y < b.Height * 3 / 4; y += 4) {
          Color c = b.GetPixel(x, y);
          n++;
          if (c.R < 60 && c.G < 60 && c.B < 60) dark++;
        }
      return n == 0 ? 100 : 100.0 * dark / n;
    }
  }
}
"@
[V]::SetProcessDPIAware() | Out-Null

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
    try { $d = [V]::Dark($p.MainWindowHandle, "$Out\builder-empty-${s}s.png") } catch { $d = 100; Say "  $_" }
    Check ($d -lt 5) ("the empty 3-D view is not black after $s s ({0:N1} % dark)" -f $d)
  }
}
if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
exit $fail
