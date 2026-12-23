#!/bin/bash
# portal_env.sh REPO: when ecce_portal_env sets the empty GTK_THEME that keeps
# wxWidgets from waiting for a desktop portal (#372), and when it leaves the
# environment alone.  systemctl is a stand-in; no display is needed.
repo=${1:?usage: portal_env.sh REPO}
lib=$repo/packaging/gateway/ecce-session-lib.sh
dir=$(mktemp -d) || exit 1
trap 'rm -rf "$dir"' EXIT
cat > "$dir/systemctl" <<'S'
#!/bin/bash
[ "$FAKE_STATE" != none ] || exit 1
case "$*" in
  *show-environment*) echo "XDG_RUNTIME_DIR=/run/user/1"; [ -z "$FAKE_ENV" ] || echo "$FAKE_ENV" ;;
  *) echo "ActiveState=$FAKE_STATE" ;;
esac
S
chmod +x "$dir/systemctl"

failed=0
# check WANT NAME VAR=VALUE...: WANT is what GTK_THEME ends as, "-" for unset.
check() {
  local want=$1 name=$2 got; shift 2
  got=$(env -u GTK_THEME -u XDG_CURRENT_DESKTOP -u WAYLAND_DISPLAY \
            -u XDG_SESSION_TYPE PATH="$dir:$PATH" DBUS_SESSION_BUS_ADDRESS=bus \
            "$@" bash -c '. "$1" || exit 1
              if [ -n "$FAKE_OS" ]; then OSTYPE=$FAKE_OS; fi
              ecce_portal_env || echo "status $?"
              [ "$DBUS_SESSION_BUS_ADDRESS" = bus ] || echo "bus changed"
              env | grep "^GTK_THEME=" || echo -' _ "$lib")
  [ "$want" = - ] || want="GTK_THEME=$want"
  if [ "$got" = "$want" ]; then echo "ok   $name"
  else echo "FAIL $name: got '$got', want '$want'"; failed=1; fi
}

check ""   "ssh, portal failed"          XDG_SESSION_TYPE=tty FAKE_STATE=failed
check ""   "ssh, portal never started"   XDG_SESSION_TYPE=tty FAKE_STATE=inactive
check ""   "ssh, portal being started"   XDG_SESSION_TYPE=tty FAKE_STATE=activating
check ""   "no session type"             FAKE_STATE=inactive
check -    "ssh, desktop logged in"      XDG_SESSION_TYPE=tty FAKE_STATE=active
check -    "startx, portal not started"  XDG_SESSION_TYPE=tty FAKE_STATE=inactive FAKE_ENV=DISPLAY=:0
check -    "no systemd user session"     XDG_SESSION_TYPE=tty FAKE_STATE=none
check Dark "the user's own GTK_THEME"    XDG_SESSION_TYPE=tty FAKE_STATE=failed GTK_THEME=Dark
for desktop in GNOME KDE XFCE; do
  for type in x11 wayland; do
    check - "$desktop on $type" XDG_CURRENT_DESKTOP=$desktop XDG_SESSION_TYPE=$type FAKE_STATE=failed
  done
done
check -    "x11 session, no desktop name" XDG_SESSION_TYPE=x11 FAKE_STATE=failed
check -    "xrdp-like, desktop name only" XDG_CURRENT_DESKTOP=XFCE FAKE_STATE=failed
check -    "macOS"                       FAKE_OS=darwin23 FAKE_STATE=failed

# Every start of a window goes through it: `ecce` before its first window, the
# ecce-<app> wrappers and ecce-viewer.
awk '/^ecce_portal_env$/ {p=NR} /bin\/ecce-first-start"$/ && !f {f=NR}
     END {exit !(p && f && p < f)}' "$repo/packaging/ecce.in" ||
  { echo "FAIL ecce.in does not call ecce_portal_env before the start window"; failed=1; }
n=$(grep -c '^ecce_portal_env$' "$repo/CMakeLists.txt")
[ "$n" -eq 2 ] || { echo "FAIL $n wrappers in CMakeLists.txt call ecce_portal_env, want 2"; failed=1; }
exit $failed
