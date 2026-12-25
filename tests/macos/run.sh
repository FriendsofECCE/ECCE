#!/bin/bash
# First answer to "does ECCE run on macOS?" (#133), for CI: start the
# installed apps on the runner's logged-in desktop, take screenshots, and
# collect logs and crash reports.  The verdict is in the summary; exits 1
# when an app was ended by a signal (rc >= 128).
# Usage: run.sh <stage-dir> <out-dir>
#   <stage-dir>/ecce is ECCE_HOME, <stage-dir>/bin holds the wrappers.
# With ECCE_APP=<ECCE.app> the session is started through the app's own
# launcher, with no Homebrew on PATH (give Contents/Resources as <stage-dir>).
# Runs on a bare Mac as well as on CI: nothing here needs Homebrew, Xcode,
# python3 or lldb, and each is used only when it is present.
STAGE=$(cd "$1" && pwd)
mkdir -p "$2"
OUT=$(cd "$2" && pwd)
mkdir -p "$OUT/shots" "$OUT/logs" "$OUT/crashes"
HERE=$(cd "$(dirname "$0")" && pwd)
SUMMARY=$OUT/summary.txt
: > "$SUMMARY"
say() { echo "$@" | tee -a "$SUMMARY"; }
CRASHED=

export ECCE_HOME=$STAGE/ecce
# A fresh user would be asked where to keep their work (#240); nobody answers here.
export ECCE_NO_FIRST_START=1
BREW=
command -v brew >/dev/null 2>&1 && BREW=$(brew --prefix 2>/dev/null)
if [ -n "$ECCE_APP" ] || [ -z "$BREW" ]; then
  export PATH=$STAGE/bin:/usr/bin:/bin:/usr/sbin:/sbin
else
  export PATH=$STAGE/bin:$BREW/bin:$PATH
fi
export ECCE_REALUSERHOME=$OUT/home
mkdir -p "$ECCE_REALUSERHOME"
export ECCE_SESSION_LIVENESS=lease
export ECCE_DEBUG_GL_VISUAL=1

DIAG=$HOME/Library/Logs/DiagnosticReports
BEFORE=$OUT/.reports-before
ls "$DIAG" 2>/dev/null | sort > "$BEFORE"

{ sw_vers; uname -a; system_profiler SPDisplaysDataType; bash --version | head -1
  ls -l "$STAGE/bin" "$ECCE_HOME/bin"; } > "$OUT/system.txt" 2>&1

# Windows are listed through JavaScript for Automation (no Xcode needed).
windows() { osascript -l JavaScript "$HERE/windows.js" 2>/dev/null; }

screencapture -x "$OUT/shots/00-desktop.png" 2>>"$OUT/logs/screencapture.log" \
  || say "note: screencapture failed (see logs/screencapture.log)"

# No ReportCrash on the runner: rerun a crashed app under lldb for the stack.
backtrace() {
  local bin=$ECCE_HOME/bin/$1
  [ -x "$bin" ] || return
  command -v lldb >/dev/null 2>&1 || { say "   no lldb here, no backtrace"; return; }
  say "   rerunning under lldb for a backtrace"
  perl -e 'alarm 90; exec @ARGV' lldb -b -o run -k "bt 25" -k quit -- "$bin" > "$OUT/crashes/$1.lldb.txt" 2>&1
  grep -A28 -e "stop reason" "$OUT/crashes/$1.lldb.txt" | head -32 | sed 's/^/   | /' | tee -a "$SUMMARY"
}

# Ends everything this run started. Apps started by the gateway run as
# `./organizer` from $ECCE_HOME/bin, which "$ECCE_HOME/bin/" does not match.
kill_ecce() {
  pkill -f "$ECCE_HOME/bin/" 2>/dev/null
  pkill -f "/Contents/Helpers/ECCE .*\.app/Contents/MacOS/" 2>/dev/null
  pkill -f "^\./(organizer|builder|calced|machregister|machbrowser|pertable|launcher|gateway|viewer)( |\$)" 2>/dev/null
  pkill -f "$ECCE_REALUSERHOME" 2>/dev/null
}

# run_app NAME SECONDS CMD...: start, wait for a window (or SECONDS),
# screenshot twice, end it, report how it ended.
run_app() {
  local name=$1 secs=$2 pid i found=0 rc status
  shift 2
  say "== $name: $*"
  "$@" > "$OUT/logs/$name.log" 2>&1 < /dev/null &
  pid=$!
  for i in $(seq 1 "$secs"); do
    kill -0 $pid 2>/dev/null || break
    # Window owners are the app's own name (organizer, builder, ...), so
    # count any owner that is not part of the desktop itself.
    if windows | grep -v -e "Window Server" -e "Control Center" -e "	Dock	" \
         -e "	Finder	" -e "loginwindow" -e "SystemUIServer" -e "Notification" -e "Spotlight" \
         -e "TextInputMenuAgent" -e "WindowManager" | grep -q .; then found=1; break; fi
    sleep 1
  done
  if kill -0 $pid 2>/dev/null; then
    sleep 4
    screencapture -x "$OUT/shots/$name-1.png" 2>>"$OUT/logs/screencapture.log"
    windows > "$OUT/logs/$name.windows.txt"
    sleep 8
    screencapture -x "$OUT/shots/$name-2.png" 2>>"$OUT/logs/screencapture.log"
    if kill -0 $pid 2>/dev/null; then
      status="alive, window=$found"
      kill $pid 2>/dev/null; sleep 2; kill -9 $pid 2>/dev/null
    else
      wait $pid; rc=$?
      status="exited rc=$rc (128+n is signal n), window=$found"
    fi
  else
    wait $pid; rc=$?
    status="exited early rc=$rc (128+n is signal n), window=$found"
    screencapture -x "$OUT/shots/$name-1.png" 2>>"$OUT/logs/screencapture.log"
  fi
  say "   $status"
  if [ -n "$rc" ] && [ "$rc" -ge 128 ]; then CRASHED="$CRASHED $name"; fi
  case "$rc" in 132|133|134|136|138|139) backtrace "${name%-hook}" ;; esac
  tail -n 6 "$OUT/logs/$name.log" | sed 's/^/   | /' | tee -a "$SUMMARY"
  sleep 3   # let ReportCrash write
}

# 1. The real thing: `ecce` starts the gateway and broker; on macOS the
#    data live in a local folder by default (#216), so no data server.
BASH4=/bin/bash
[ -n "$BREW" ] && [ -x "$BREW/bin/bash" ] && BASH4=$BREW/bin/bash
if [ -n "$ECCE_APP" ]; then
  run_app ecce-session 60 "$ECCE_APP/Contents/MacOS/ecce"
else
  run_app ecce-session 60 "$BASH4" "$STAGE/bin/ecce"
fi
{ echo "ecce-localdata: $("$ECCE_HOME/bin/ecce-localdata")"
  find "$ECCE_REALUSERHOME/.ECCE-local" -maxdepth 4 2>&1 | head -40
  ls -la "$ECCE_REALUSERHOME/.ECCE" 2>&1; } > "$OUT/logs/localdata.txt"
say "   data folder: $(head -1 "$OUT/logs/localdata.txt")"
"$STAGE/bin/ecce-gateway-stop" > "$OUT/logs/gateway-stop.log" 2>&1
kill_ecce
sleep 2

# 2. Each app on its own with no broker and no data server, so a window
#    (or a crash at start-up) shows even where the services cannot run.
export ECCE_NO_MESSAGING=1 ECCE_NO_DATASERVER=1 ECCE_TEST_RENDER_CORNER=1
for app in organizer machregister machbrowser builder pertable calced launcher; do
  if [ -x "$STAGE/bin/ecce-$app" ]; then
    run_app "$app" 30 "$STAGE/bin/ecce-$app"
  else
    say "== $app: no wrapper ecce-$app"
  fi
  kill_ecce
done

# The empty Builder's frames are not black (#356): it runs above without a
# structure and logs a corner pixel of each frame.  No frame at all is said,
# not failed on: a hidden window draws none.
BLACK=
frames=$(grep -c '^RENDER_CORNER' "$OUT/logs/builder.log")
if grep -qE '^RENDER_CORNER before 0 0 0 |^RENDER_CORNER .*after 0 0 0 ' "$OUT/logs/builder.log"; then BLACK=1; fi
say "   empty Builder: $frames frames drawn, black: ${BLACK:-none}"

# The Builder opens a molecule (a PDB file, no data store needed) and
# renders it through the scene hook, which writes PPMs and exits.
mkdir -p "$OUT/shots/scene"
printf 'style Ball And Stick\nviewall\nsnap builder-glycine\n' > "$OUT/glycine.scene"
ECCE_VIEWER_SCENE="$OUT/glycine.scene" ECCE_VIEWER_SCENE_OUT="$OUT/shots/scene" \
  run_app builder-scene 60 "$STAGE/bin/ecce-builder" "$HERE/../fragreaders/data/glycine.pdb"
kill_ecce
if command -v python3 >/dev/null 2>&1; then
python3 - "$OUT/shots/scene" <<'PY'
import os, struct, sys, zlib
d = sys.argv[1]
for f in os.listdir(d):
    if not f.endswith(".ppm"): continue
    raw = open(os.path.join(d, f), "rb").read()
    parts, pos = [], 0
    while len(parts) < 4:
        while raw[pos:pos+1].isspace(): pos += 1
        if raw[pos:pos+1] == b"#":
            pos = raw.index(b"\n", pos); continue
        end = pos
        while not raw[end:end+1].isspace(): end += 1
        parts.append(raw[pos:end]); pos = end
    w, h = int(parts[1]), int(parts[2]); pos += 1
    px = raw[pos:pos + 3*w*h]
    rows = b"".join(b"\0" + px[y*3*w:(y+1)*3*w] for y in range(h))
    chunk = lambda t, b: struct.pack(">I", len(b)) + t + b + struct.pack(">I", zlib.crc32(t + b))
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) \
        + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b"")
    open(os.path.join(d, f[:-4] + ".png"), "wb").write(png)
    print("scene:", f[:-4] + ".png", w, "x", h)
PY
fi
[ -f "$OUT/shots/scene/FAILED" ] && say "   scene FAILED: $(cat "$OUT/shots/scene/FAILED")"
ls "$OUT/shots/scene"/*.ppm >/dev/null 2>&1 && say "   scene rendered: $(cd "$OUT/shots/scene" && ls *.png *.ppm 2>/dev/null | tr '\n' ' ')"

# Register Machines driven by its test hook (no clicks).
cat > "$OUT/machreg.script" <<SCRIPT
wait 2000
shot $OUT/shots/machreg-hook.png
quit
SCRIPT
ECCE_MACHREG_SCRIPT="$OUT/machreg.script" run_app machregister-hook 30 "$STAGE/bin/ecce-machregister"

# Help > Report a Problem... through the Organizer's hook (#1100: on an
# Apple-silicon Mac it left an empty ecce-bug-<date> folder and no zip).
# Reported, not failed on, until it has been seen to pass on arm64.
printf 'reportproblem\n' > "$OUT/reportproblem.cmds"
say "== report-problem: ecce-organizer with the reportproblem hook"
ECCE_TEST_ORGANIZER="$OUT/reportproblem.cmds" "$STAGE/bin/ecce-organizer" \
  > "$OUT/logs/report-problem.log" 2>&1 < /dev/null &
rp=$!
for i in $(seq 1 180); do
  grep -q "ECCE_TEST_ORGANIZER: reportproblem:" "$OUT/logs/report-problem.log" && break
  kill -0 $rp 2>/dev/null || break
  sleep 1
done
if kill -0 $rp 2>/dev/null; then rpstate="alive after ${i} s"; else wait $rp; rpstate="exited rc=$?"; fi
say "   organizer $rpstate: $(grep "ECCE_TEST_ORGANIZER: reportproblem:" "$OUT/logs/report-problem.log" || echo 'no reportproblem answer')"
for d in "$HOME" "$ECCE_REALUSERHOME"; do
  for f in "$d"/ecce-bug-*; do
    [ -e "$f" ] || continue
    if [ -d "$f" ]; then
      say "   folder $f: $(ls "$f" | tr '\n' ' ')"
      grep -q "===== End =====" "$f"/ecce-diagnostics-*.txt 2>/dev/null \
        || say "   ecce-diagnose did not reach its end"
    else say "   zip $f: $(unzip -l "$f" 2>/dev/null | awk 'NR>3 && $4 {print $4}' | tr '\n' ' ')"; cp "$f" "$OUT/logs/"; fi
  done
done
kill $rp 2>/dev/null; sleep 2; kill -9 $rp 2>/dev/null
kill_ecce

# Crash reports written during the run.
sleep 5
ls "$DIAG" 2>/dev/null | sort | comm -13 "$BEFORE" - | grep -i -e ecce -e nwchem > "$OUT/.new"
if [ -s "$OUT/.new" ]; then
  say ""
  say "== crash reports"
  while read -r f; do cp "$DIAG/$f" "$OUT/crashes/"; done < "$OUT/.new"
  if command -v python3 >/dev/null 2>&1; then
    python3 "$HERE/crashframes.py" $(sed "s|^|$OUT/crashes/|" "$OUT/.new") | tee -a "$SUMMARY"
  else
    tee -a "$SUMMARY" < "$OUT/.new"
  fi
else
  say ""
  say "== no crash reports for ECCE processes"
fi

cp -R "$ECCE_REALUSERHOME/.ECCE" "$OUT/dot-ECCE" 2>/dev/null
find "$OUT/dot-ECCE" -name 'authcache*' -delete 2>/dev/null
rm -f "$BEFORE" "$OUT/.new"
if [ -n "$BLACK" ]; then say "FAILED: the Builder without a structure drew a black frame"; fi
if [ -n "$CRASHED" ]; then
  say ""
  say "FAILED: ended by a signal:$CRASHED"
  exit 1
fi
exit ${BLACK:-0}
