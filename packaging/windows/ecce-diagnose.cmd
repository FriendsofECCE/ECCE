@echo off
rem One text file for a problem report; works when ECCE does not start (#143).
set "ECCE_HOME=%~dp0."
"%~dp0python\python3.exe" "%~dp0bin\ecce_report.py" %*
if "%~1"=="" pause
