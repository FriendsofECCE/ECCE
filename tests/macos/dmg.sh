#!/bin/bash
# The setup commands of the CI steps that try the packaged app (#1336).  Each
# says what it does and fails with a line of its own: under "bash -e" an
# uncaught hdiutil ends a step with a number and no word, which reads like a
# failure of the app.
#
#   appdir=$(tests/macos/dmg.sh copy dist)   ECCE.app from the one dmg in dist,
#                                            in a new folder, printed on stdout
#   tests/macos/dmg.sh hide build stage      move those folders out of the way
#
# Messages go to stderr.  DMG_RETRY_WAIT: seconds between detach tries (3).

say() { echo "setup: $*" >&2; }
fail() { echo "::error::setup failed: $*" >&2; exit 1; }

# mount lists the volume under the path it was attached at; $mnt is resolved
# (pwd -P) so /var/folders matches /private/var/folders there.
mounted() { mount | grep -qF " on $1 ("; }

detach() {
  local mnt=$1 i rc
  # A fresh volume can still be in use (Spotlight): hdiutil exits 16, and
  # may unmount it a moment later, after which a retry exits 1.  The volume
  # being gone is what counts, not the exit status.
  for i in 1 2 3 4 5; do
    mounted "$mnt" || { say "$mnt is not mounted any more"; return 0; }
    say "hdiutil detach $mnt (try $i)"
    hdiutil detach "$mnt" -quiet >&2 && return 0
    rc=$?
    say "hdiutil detach exited $rc"
    sleep "${DMG_RETRY_WAIT:-3}"
  done
  mounted "$mnt" || { say "$mnt is not mounted any more"; return 0; }
  say "the volume is still busy: hdiutil detach -force $mnt"
  hdiutil detach "$mnt" -force -quiet >&2 || ! mounted "$mnt"
}

copy() {
  local dist=$1 mnt appdir rc
  set -- "$dist"/ECCE-*.dmg
  [ $# = 1 ] && [ -f "$1" ] || fail "expected one ECCE-*.dmg in $dist, found: $(ls "$dist" 2>&1 | tr '\n' ' ')"
  mnt=$(cd "$(mktemp -d)" && pwd -P) && appdir=$(mktemp -d) || fail "mktemp exited $?"
  say "hdiutil attach $1 at $mnt"
  hdiutil attach "$1" -mountpoint "$mnt" -nobrowse -quiet >&2 || fail "hdiutil attach $1 exited $?"
  mounted "$mnt" || fail "mount does not list $mnt after the attach"
  say "cp -R $mnt/ECCE.app $appdir/"
  cp -R "$mnt/ECCE.app" "$appdir/" >&2
  rc=$?
  detach "$mnt" || fail "hdiutil detach -force $mnt exited $?"
  [ $rc = 0 ] || fail "copying ECCE.app out of $1 exited $rc"
  say "ECCE.app is in $appdir"
  echo "$appdir"
}

hide() {
  local d
  for d in "$@"; do
    say "mv $d $d.gone"
    mv "$d" "$d.gone" || fail "mv $d $d.gone exited $?"
  done
}

case ${1:-} in
  copy) [ $# = 2 ] || fail "usage: dmg.sh copy DIST"; copy "$2" ;;
  hide) shift; hide "$@" ;;
  *) fail "usage: dmg.sh copy DIST | hide DIR..." ;;
esac
