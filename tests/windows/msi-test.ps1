# Installs the MSI per user, runs the local-job and start tests from the
# installed location, uninstalls, checks the files are gone and user data stays.
#   msi-test.ps1 -Msi dist\x.msi -Launchjob build\launchjob.exe -Out msi-run
param([string]$Msi, [string]$Launchjob, [string]$Out)
$ErrorActionPreference = "Continue"
$Msi = (Resolve-Path $Msi).Path
New-Item -ItemType Directory -Force $Out | Out-Null
$Out = (Resolve-Path $Out).Path
$summary = "$Out\summary.txt"
$fail = 0
function Say($t) { Write-Host $t; Add-Content $summary $t }
function Check($ok, $what) { Say ("{0}: {1}" -f $(if ($ok) { "ok  " } else { "FAIL" }), $what); if (-not $ok) { $script:fail = 1 } }

$inst = "$env:LOCALAPPDATA\Programs\ECCE"
$lnk = "$([Environment]::GetFolderPath('Programs'))\ECCE\ECCE.lnk"
# User data that uninstall must not touch.
New-Item -ItemType Directory -Force "$env:USERPROFILE\ecce-local", "$env:USERPROFILE\.ECCE" | Out-Null
"keep" | Set-Content "$env:USERPROFILE\ecce-local\keep.txt"
"keep" | Set-Content "$env:USERPROFILE\.ECCE\keep.txt"

$t0 = Get-Date
$p = Start-Process msiexec -ArgumentList "/i `"$Msi`" /qn /l*v `"$Out\install.log`"" -Wait -PassThru
Say ("install took {0:N0} s" -f ((Get-Date) - $t0).TotalSeconds)
Check ($p.ExitCode -eq 0) "msiexec /i exit $($p.ExitCode)"
Check (Test-Path "$inst\bin\organizer.exe") "organizer.exe under $inst"
Check (Test-Path $lnk) "Start-menu shortcut"
foreach ($h in "HKCU", "HKLM") { foreach ($k in "Software\Microsoft\Windows\CurrentVersion\Uninstall", "Software\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall") {
  Get-ItemProperty "${h}:\$k\*" -ErrorAction SilentlyContinue | Where-Object { $_.DisplayName -like "ECCE*" } | ForEach-Object { Say "uninstall entry: ${h}:\$k\$($_.PSChildName) $($_.DisplayName)" } } }
# Elevated (as on the runner) Windows Installer files a per-user package's entry under HKLM; unelevated it is HKCU.
$arp = (Get-ItemProperty "HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\*", "HKLM:\Software\Microsoft\Windows\CurrentVersion\Uninstall\*" -ErrorAction SilentlyContinue | Where-Object { $_.DisplayName -eq "ECCE" })
Check ($null -ne $arp) "Apps & Features entry present"
Say ("installed: {0:N0} MB, {1} files" -f ((Get-ChildItem $inst -Recurse -File | Measure-Object Length -Sum).Sum / 1MB), (Get-ChildItem $inst -Recurse -File).Count)
$t = New-Object -ComObject WScript.Shell
Say ("shortcut: " + $t.CreateShortcut($lnk).TargetPath + " " + $t.CreateShortcut($lnk).Arguments)

# The tests expect <stage>\ecce\bin: a junction gives them that without admin.
$stage = "$env:RUNNER_TEMP\msistage"
Remove-Item -Recurse -Force $stage -ErrorAction SilentlyContinue
New-Item -ItemType Directory $stage | Out-Null
cmd /c mklink /J "$stage\ecce" "$inst" | Out-Null
Copy-Item $Launchjob "$inst\bin\launchjob.exe"

$r = "$stage\ecce"
$sys = "$env:SystemRoot\System32;$env:SystemRoot"
$env:Path = $sys
$env:WINTEST_HOME = $r
$env:WINTEST_BASE_PATH = "$r\bin;$r\usr\bin;$r\python;$sys"
foreach ($c in "complete", "cancel") {
  & "$r\python\python3.exe" tests/windows/launch_local.py $c --build "$r\bin" --state "$Out\state-$c" 2>&1 | Tee-Object "$Out\$c.log"
  Check ($LASTEXITCODE -eq 0) "local job $c from the installed copy"
}
# A user folder with a space and letters outside A-Z (#922); [char] codes
# keep this file ASCII for Windows PowerShell 5.
foreach ($odd in @(("$Out\" + [char]0xC5 + "sa " + [char]0xD6 + "berg"), ("$Out\" + [char]0x141 + "ukasz"))) {
  & "$r\python\python3.exe" tests/windows/launch_local.py complete --build "$r\bin" --state "$odd" 2>&1 | Tee-Object "$odd.log"
  Check ($LASTEXITCODE -eq 0) "local job complete with the user folder $(Split-Path -Leaf $odd)"
}
# ECCE itself under a folder with letters outside A-Z (#958): a per-user
# install lives under the profile, so a profile path such as C:\Kayttajat-
# with-umlauts\<user> puts them in ECCE_ROOT, PATH and every job script path.
$fi = "$env:RUNNER_TEMP\K" + [char]0xE4 + "ytt" + [char]0xE4 + "j" + [char]0xE4 + "t " + [char]0xC5 + [char]0xD6
New-Item -ItemType Directory -Force $fi | Out-Null
Copy-Item -Recurse $inst "$fi\ecce"
$rf = "$fi\ecce"
$env:WINTEST_HOME = $rf
$env:WINTEST_BASE_PATH = "$rf\bin;$rf\usr\bin;$rf\python;$sys"
& "$rf\python\python3.exe" tests/windows/launch_local.py complete --build "$rf\bin" --state "$fi\state" 2>&1 | Tee-Object "$Out\nonascii-root.log"
Check ($LASTEXITCODE -eq 0) "local job complete with ECCE under $(Split-Path -Leaf $fi)"
$saveProfile = $env:USERPROFILE
$env:USERPROFILE = "$fi\home"
New-Item -ItemType Directory -Force $env:USERPROFILE | Out-Null
& tests\windows\organizer-probe.ps1 -Ecce $rf -Out "$Out\probe-nonascii"
Check ($LASTEXITCODE -eq 0) "organizer probe with ECCE and the profile under $(Split-Path -Leaf $fi)"
$env:USERPROFILE = $saveProfile
Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.Path -like "$rf\*" } | Stop-Process -Force -ErrorAction SilentlyContinue
$env:WINTEST_HOME = $r
$env:WINTEST_BASE_PATH = "$r\bin;$r\usr\bin;$r\python;$sys"
$env:Path = $sys
tests\windows\ci-run.ps1 -Stage $stage -Out "$Out\apps"
Get-Content "$Out\apps\summary.txt" | ForEach-Object { Say "apps: $_" }
# Case counts: the card's log says "(the start failed)" when it is taken away as it should.
Check (-not (Select-String -Path "$Out\apps\summary.txt" -Pattern "exited rc=-?[1-9]|^ +missing$|scene FAILED|NO IMAGE|^FAIL" -CaseSensitive -Quiet)) "start test summary has no app exited, missing or failed"

& tests\windows\organizer-probe.ps1 -Ecce $inst -Out "$Out\probe"
Check ($LASTEXITCODE -eq 0) "organizer probe from the installed copy"
$env:Path = $sys

# The shortcut's own path: wscript + ecce.vbs + ecce.cmd, no console window.
Start-Process "$env:SystemRoot\System32\wscript.exe" -ArgumentList "//B //Nologo `"$inst\ecce.vbs`""
$o = $null
for ($i = 0; $i -lt 60 -and -not ($o -and $o[0].MainWindowHandle -ne 0); $i++) {
  Start-Sleep 1
  $o = @(Get-Process organizer -ErrorAction SilentlyContinue)
}
Check ([bool]$o) "organizer running after the shortcut's command"
Say "  after $i s"
Get-Content "$env:USERPROFILE\.ECCE\start.log" -Tail 12 -ErrorAction SilentlyContinue | ForEach-Object { Say "  | $_" }
if ($o) { Check ($o[0].MainWindowHandle -ne 0) "organizer has a window"; $o | Stop-Process -Force }
Check (-not (Get-Process cmd -ErrorAction SilentlyContinue | Where-Object { $_.MainWindowHandle -ne 0 })) "no console window left"
# With the last window gone, ecce.cmd's watcher stops the session broker.
# (An editor the probe above opened may still be up: close every window.)
Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.Path -like "$inst\bin\*" -and $_.ProcessName -notin @("mosquitto", "eccejobmaster", "eccejobstore") } | Stop-Process -Force
$left = $null
for ($i = 0; $i -lt 30; $i++) {
  Start-Sleep 1
  # ecce-prewarm lets the virus scanner see the programs, once per installation;
  # it ends by itself and is no part of the session.
  $warm = @(Get-CimInstance Win32_Process -Filter "Name='python3w.exe'" -ErrorAction SilentlyContinue |
            Where-Object { $_.CommandLine -like "*ecce-prewarm*" } | ForEach-Object { $_.ProcessId })
  $left = @(Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.Path -like "$inst\*" -and $_.Id -notin $warm })
  if ($left.Count -eq 0) { break }
}
Check ($left.Count -eq 0) "the session broker stopped with the last window ($($left.ProcessName -join ' '))"
# A name such as python3w does not say which helper stayed.
$left | ForEach-Object {
  $p = Get-CimInstance Win32_Process -Filter "ProcessId=$($_.Id)" -ErrorAction SilentlyContinue
  if ($p) { Say "  still running: started $($p.CreationDate), parent $($p.ParentProcessId): $($p.CommandLine)" }
}
$left | Stop-Process -Force -ErrorAction SilentlyContinue
if ($warm) { $warm | ForEach-Object { Stop-Process -Id $_ -Force -ErrorAction SilentlyContinue } }
Start-Sleep 3

# Uninstall.  The test driver is not ours; other files the run wrote are removed by the MSI.
Remove-Item "$inst\bin\launchjob.exe" -Force -ErrorAction SilentlyContinue
cmd /c rmdir "$stage\ecce"
# A picture helper left behind must not hold the uninstall up (#815).
$count = @(Get-ChildItem $inst -Recurse -File -Force).Count
$helper = Start-Process "$inst\bin\vizthumbnail.exe" -WindowStyle Hidden -PassThru
Start-Sleep 5
Say "picture helper running before the uninstall: $(-not $helper.HasExited)"
$clock = [Diagnostics.Stopwatch]::StartNew()
$p = Start-Process msiexec -ArgumentList "/x `"$Msi`" /qn /l*v `"$Out\uninstall.log`"" -Wait -PassThru
$secs = [math]::Round($clock.Elapsed.TotalSeconds, 1)
Check ($p.ExitCode -eq 0) "msiexec /x exit $($p.ExitCode)"
$removals = @(Select-String -Path "$Out\uninstall.log" -Pattern "Executing op: FileRemove").Count
Say "uninstall: $secs s, $count files, $removals file removals"
# Runners differ by a factor of two, so the count catches what the time may not.
Check ($secs -le 60) "uninstall within 60 s"
Check ($removals -gt 0 -and $removals -le 1.2 * $count) "each file is removed once"
# Windows Installer spends 15-25 ms on each file it still finds at RemoveFiles
# (it opens it first, "Verifying accessibility"); the folder must be empty by then (#815).
$verified = (Select-String -Path "$Out\uninstall.log" -Encoding Unicode -Pattern "Verifying accessibility of file" -SimpleMatch).Count
Check ($verified -lt 100) "uninstall found $verified files still there at RemoveFiles (fewer than 100)"
Check (-not (Test-Path $inst)) "install folder gone"
if (Test-Path $inst) { Get-ChildItem $inst -Recurse | Select-Object -First 20 | ForEach-Object { Say "  left: $($_.FullName)" } }
Check (-not (Test-Path $lnk)) "shortcut gone"
Check (Test-Path "$env:USERPROFILE\ecce-local\keep.txt") "ecce-local kept"
Check (Test-Path "$env:USERPROFILE\.ECCE\keep.txt") "~/.ECCE kept"
exit $fail
