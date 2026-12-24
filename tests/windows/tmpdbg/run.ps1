# temporary: one probe with a debugger attached to organizer.exe
param([string]$Ecce, [string]$Out, [string]$Py, [string]$Probe)
New-Item -ItemType Directory -Force $Out | Out-Null
$Out = (Resolve-Path $Out).Path
$w = Start-Job -ArgumentList $Py, "$PSScriptRoot\dbg.py", "$Out\dbg.log" -ScriptBlock { param($py, $s, $log)
  for ($i = 0; $i -lt 600; $i++) { $p = Get-Process organizer -ErrorAction SilentlyContinue; if ($p) { break }; Start-Sleep -Milliseconds 200 }
  Start-Sleep 4
  & $py $s $p.Id $log }
& $Probe -Ecce $Ecce -Out "$Out\probe"
Wait-Job $w -Timeout 20 | Out-Null; Receive-Job $w; Remove-Job $w -Force
Get-Content "$Out\dbg.log" -Tail 400
