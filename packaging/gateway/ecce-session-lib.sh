# ecce-session-lib.sh: the session id and the names derived from it (#233).
#
# Sourced (bash) by `ecce`, the ecce-<app> wrappers and ecce-gateway-
# {start,stop,status,reap}. A session is identified by ECCE_SESSION_ID,
# 16 lower-case hex characters made by `ecce` and inherited by every
# process of the session; DISPLAY is only what X needs. The key in file
# names and broker topics is <host>_<id>, so this host's files share a
# prefix the reaper can sweep. Ecce::sessionKey() (src/util/genutil/
# Ecce.C) is the C++ copy of ecce_session_key; tests/session checks that
# the two agree byte for byte.
#
# Callers set STATEDIR ($ECCE_REALUSERHOME/.ECCE) before using the file
# names.

# ecce_ssh_timing STEP: with ECCE_SSH_TIMING set, a line of the timing log on
# the clock of ecceSshTiming (DirectTransport.C). EPOCHREALTIME has the
# locale's decimal sign, and macOS's bash 3.2 lacks it (whole seconds there).
ecce_ssh_timing() {
  [ -n "${ECCE_SSH_TIMING:-}" ] || return 0
  local now=${EPOCHREALTIME:-$(date +%s)000000}
  now=${now//[!0-9]/}
  [ -n "${ECCE_SSH_TIMING_START:-}" ] || export ECCE_SSH_TIMING_START=$now
  printf 'ecce-ssh-timing %7d ms [%d] %s\n' \
    $(((now - ECCE_SSH_TIMING_START) / 1000)) $$ "$1" >&2
}

# ecce_portal_env: at start wxWidgets asks the session bus for the desktop
# portal's colour scheme and blocks 25 s when the bus tries to start a portal
# that cannot run, as over `ssh -X` without a desktop session (#372).  wx skips
# only that question when GTK_THEME exists; GTK itself ignores an empty one, so
# the theme stays what it was.  Nothing is set where a portal runs or could.
ecce_portal_env() {
  case "$OSTYPE" in linux*) ;; *) return 0 ;; esac
  [ -z "${GTK_THEME+x}" ] || return 0
  [ -z "${XDG_CURRENT_DESKTOP:-}${WAYLAND_DISPLAY:-}" ] || return 0
  case "${XDG_SESSION_TYPE:-}" in ""|tty|unspecified) ;; *) return 0 ;; esac
  local state
  # Without a systemd user session the bus starts the portal itself, with the
  # display of whoever started the bus: not known here, so left alone.
  state=$(timeout 3 systemctl --user show -p ActiveState \
            xdg-desktop-portal.service 2>/dev/null) || return 0
  case "$state" in
    ActiveState=active) return 0 ;;
    ActiveState=failed) ;;
    # Not started yet: it can start if the session told systemd its display
    # (startx sets no XDG_* variables, but does this).
    *) if timeout 3 systemctl --user show-environment 2>/dev/null \
            | grep -Eq '^(WAYLAND_)?DISPLAY=.'; then return 0; fi ;;
  esac
  export GTK_THEME=
}

ecce_new_session_id() {
  LC_ALL=C od -An -N8 -tx1 /dev/urandom | LC_ALL=C tr -d ' \n'
}

ecce_session_id_valid() {
  case "$1" in
    *[!0-9a-f]* | "") return 1 ;;
  esac
  [ "${#1}" -eq 16 ]
}

ecce_session_host() {
  if [ -n "${ECCE_HOST:-}" ]; then printf '%s' "$ECCE_HOST"
  elif [ -n "${HOST:-}" ]; then printf '%s' "$HOST"
  elif [ "${OS:-}" = Windows_NT ] && [ -n "${COMPUTERNAME:-}" ]; then
    printf '%s' "$COMPUTERNAME"     # as Ecce::sessionHost on Windows
  else hostname
  fi
}

# Anything that is not plainly file name material becomes '_', which also
# keeps the key a valid MQTT topic level (no / + #, never starting with $).
ecce_session_sanitize() {
  LC_ALL=C tr -c 'A-Za-z0-9._-' '_'
}

# <host>_<id> for the given id (default: this process's); fails without a
# well-formed one, as the C++ side does.
ecce_session_key() {
  local id="${1-${ECCE_SESSION_ID:-}}"
  ecce_session_id_valid "$id" || return 1
  printf '%s_%s' "$(ecce_session_host)" "$id" | ecce_session_sanitize
}

# What every key of this host starts with: <host>_
ecce_session_prefix() {
  printf '%s_' "$(ecce_session_host)" | ecce_session_sanitize
}

ecce_broker_file() {
  local key
  key="$(ecce_session_key "$@")" || return 1
  printf '%s/broker_%s' "$STATEDIR" "$key"
}

# ecce_reap_broker_state LIVE...: remove this host's broker_<key> files and
# broker_<key>.d folders (ecce-broker-win's mosquitto) whose session the
# command LIVE, given the broker file's path, does not call live. File and
# folder are one unit: live together, and kept while anything in either is
# under a minute old (a session about to start, or a broker still coming up).
ecce_reap_broker_state() {
  local f base
  for f in "$STATEDIR/broker_$(ecce_session_prefix)"*; do
    [ -e "$f" ] || [ -L "$f" ] || continue
    base="${f%.d}"
    "$@" "$base" && continue
    [ -z "$(find "$base" "$base.d" ! -mmin +1 2>/dev/null | head -n1)" ] || continue
    rm -rf "$f"
  done
}

ecce_auth_file() {
  local key
  key="$(ecce_session_key "$@")" || return 1
  printf '%s/authcache_%s' "$STATEDIR" "$key"
}

# ~/.ECCE/session_<host>: one line, the id of the newest session started
# on this host by this account (ecce-gateway-start writes it under
# .gateway.lock), which an app started without an id joins while it lives.
ecce_session_pointer() {
  printf '%s/session_%s' "$STATEDIR" "$(ecce_session_host | ecce_session_sanitize)"
}

# The directories that hold the ssh control sockets (#487), one per line,
# best first: local tmpfs (works when home is NFS/AFS), else under the state
# directory. The directory itself is <root>/<8 hex>, see below: a unix
# socket path holds 104 bytes on macOS.
ecce_ssh_control_roots() {
  local t
  if [ -n "${XDG_RUNTIME_DIR:-}" ]; then echo "${XDG_RUNTIME_DIR%/}/ecce-ssh"; fi
  t="${TMPDIR:-}"
  if [ "$(uname -s)" = Darwin ] && [ -n "$t" ]; then echo "${t%/}/ecce-ssh"; fi
  echo "${ECCE_REALUSERHOME:-$HOME}/.ECCE/cm"
}

# The control directory belongs to the state directory, not to a session
# (#631): a job store keeps running after its session ends, and a store of
# every session must find the one master and its login lock. Keyed on uid,
# ECCE_REALUSERHOME and ECCE_HOME, so two people on one Unix account with
# different homes do not share masters.
ecce_ssh_control_key() {
  printf '%s\n%s\n%s\n' "$(id -u)" "${ECCE_REALUSERHOME:-$HOME}" "${ECCE_HOME:-}" |
    cksum | awk '{ printf "%08x", $1 }'
}

# Make the state directory's control directory (0700, ours) and export
# ECCE_SSH_CONTROL_DIR; none when no root is short enough, in which case
# ssh is used as before.
ecce_ssh_control_setup() {
  local root dir key
  unset ECCE_SSH_CONTROL_DIR
  case "$(uname -s)" in MINGW*|MSYS*|CYGWIN*) return 0 ;; esac
  key="$(ecce_ssh_control_key)"
  while read -r root; do
    dir="$root/$key"
    [ "${#dir}" -le 66 ] || continue
    ( umask 077; mkdir -p "$root" && mkdir -p "$dir" ) 2>/dev/null || continue
    [ -d "$dir" ] && [ ! -L "$dir" ] && [ -O "$dir" ] || continue
    chmod 700 "$root" "$dir" 2>/dev/null || continue
    # Written once, never touched: the reaper's age of this directory (its
    # own mtime moves with every socket).
    [ -e "$dir/.born" ] || : > "$dir/.born"
    # Renewed by every start: the directory outlives sessions, so .born
    # alone let the previous session's reaper remove it as this one began.
    : > "$dir/.claim"
    # The root is shared by every install (a build tree, a test's isolated
    # home); a reaper sees only its own install's programs, so it may only
    # judge the directories that install made. .state marks the new naming
    # (the old <session id> directories have none).
    [ -e "$dir/.home" ] || printf '%s\n' "${ECCE_HOME:-}" > "$dir/.home"
    [ -e "$dir/.state" ] || printf '%s\n' "${ECCE_REALUSERHOME:-$HOME}" > "$dir/.state"
    ECCE_SSH_CONTROL_DIR="$dir"
    export ECCE_SSH_CONTROL_DIR
    return 0
  done < <(ecce_ssh_control_roots)
  return 0
}

# Keep an inherited id (an app the gateway or `ecce` started); else join
# the newest live session of this account on this host; else make one: an
# app started on its own with no session alive is a session of its own.
ecce_session_ensure() {
  local id
  if ! ecce_session_id_valid "${ECCE_SESSION_ID:-}"; then
    : "${STATEDIR:=${ECCE_REALUSERHOME:-$HOME}/.ECCE}"
    id="$(head -n1 "$(ecce_session_pointer)" 2>/dev/null)"
    if ecce_session_id_valid "$id" && ecce_session_alive "$id"; then
      ECCE_SESSION_ID="$id"
    else
      ECCE_SESSION_ID="$(ecce_new_session_id)"
    fi
  fi
  export ECCE_SESSION_ID
}

# The ECCE_SESSION_ID in a process's environment (Linux /proc), or nothing.
ecce_session_of_pid() {
  tr '\0' '\n' <"/proc/$1/environ" 2>/dev/null |
    sed -n 's/^ECCE_SESSION_ID=//p' | head -n1
}

# ecce_realpath PATH: PATH with symlinks resolved, like GNU `readlink -f`
# (absent on macOS before 12.3). Prints nothing and fails if PATH does not
# exist. Plain POSIX: cd -P for the directory, readlink (no -f) per link.
ecce_realpath() {
  local p="$1" dir base n=0 link
  [ -e "$p" ] || return 1
  while :; do
    if [ -d "$p" ]; then
      (cd -P "$p" 2>/dev/null && pwd -P) || return 1
      return 0
    fi
    dir="$(dirname "$p")"
    base="$(basename "$p")"
    dir="$(cd -P "$dir" 2>/dev/null && pwd -P)" || return 1
    if [ -L "$dir/$base" ] && [ "$n" -lt 40 ]; then
      link="$(readlink "$dir/$base")" || return 1
      case "$link" in /*) p="$link" ;; *) p="$dir/$link" ;; esac
      n=$((n + 1))
    else
      printf '%s\n' "$dir/$base"
      return 0
    fi
  done
}

# Is this resolved executable one of $ECCE_HOME/bin's? Also true when
# bin/<name> is a symlink to it, as in an overlay pointing into a build
# tree -- the rule GatewayApp::otherSessionApps applies too.
ecce_is_ecce_exe() {
  local exe="${1% (deleted)}" name
  : "${_ECCE_BINDIR:=$(ecce_realpath "$ECCE_HOME/bin" 2>/dev/null || echo "$ECCE_HOME/bin")}"
  case "$exe" in "$_ECCE_BINDIR"/*) return 0 ;; esac
  name="${exe##*/}"
  [ -e "$ECCE_HOME/bin/$name" ] || return 1
  [ "$(ecce_realpath "$ECCE_HOME/bin/$name" 2>/dev/null)" = "$exe" ]
}

# Which evidence says an ECCE program is alive: its session lease
# (SessionLease.H) and, where there is a /proc, the process table.
# ECCE_SESSION_LIVENESS=lease or =proc uses one only.
ecce_use_lease() { [ "${ECCE_SESSION_LIVENESS:-}" != proc ]; }
ecce_use_proc() {
  [ "${ECCE_SESSION_LIVENESS:-}" != lease ] && [ -r /proc/self/environ ]
}

# ecce_try_lock FILE COMMAND...: runs COMMAND holding an exclusive lock on
# FILE, without waiting; status 99 when someone else holds it.
ecce_try_lock() { ecce_flock -n -E 99 "$@"; }

# The processes that have the lock file open, one line each: pid, state and
# command line. Linux only (/proc); nothing elsewhere.
ecce_lock_openers() {
  local file="$1" fd pid st cmd seen=" $$ ${BASHPID:-} "
  [ -d /proc/self/fd ] || return 0
  #  One find over all descriptors: a readlink per descriptor took longer
  #  than the wait itself on a busy desktop.
  while read -r fd; do
    pid="${fd#/proc/}"; pid="${pid%%/*}"
    case "$seen" in *" $pid "*) continue ;; esac
    seen="$seen$pid "
    st="$(sed -n 's/^State:[[:space:]]*\([A-Za-z]\).*/\1/p' "/proc/$pid/status" 2>/dev/null)"
    cmd="$(tr '\0' ' ' < "/proc/$pid/cmdline" 2>/dev/null | cut -c1-120)"
    echo "$pid ${st:-?} ${cmd% }"
  done < <(find /proc/[0-9]*/fd -maxdepth 1 -lname "$file" 2>/dev/null)
}

# flock -w 90 on descriptor 9 (always 9 in our scripts), but after 5 s say
# who has the lock file open: a stopped process (Ctrl+Z) holds it forever
# and the start used to wait in silence (#666).
ecce_lock_wait() {
  local file="$1" who="$2" pid st cmd any=0
  ecce_flock -w 5 9 && return 0
  while read -r pid st cmd; do
    [ -n "$pid" ] || continue
    any=1
    case "$st" in
      T|t) echo "$who: $file is held by pid $pid ($cmd), stopped (Ctrl+Z?): run kill -CONT $pid or kill $pid" >&2 ;;
      *) echo "$who: waiting for $file, open in pid $pid ($cmd), state $st" >&2 ;;
    esac
  done < <(ecce_lock_openers "$file" 9>&-)
  [ "$any" = 1 ] || echo "$who: waiting for $file (another ECCE start or stop holds it)" >&2
  ecce_flock -w 85 9
}

# flock(1), or ECCE's own subset of it where util-linux is absent (macOS).
_ECCE_LIBDIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" 2>/dev/null && pwd)"
ecce_flock() {
  if command -v flock >/dev/null 2>&1; then
    flock "$@"
  elif [ -x "$_ECCE_LIBDIR/ecce-flock" ]; then
    "$_ECCE_LIBDIR/ecce-flock" "$@"
  else
    "$ECCE_HOME/bin/ecce-flock" "$@"
  fi
}

# The live leases of this host's sessions in $STATEDIR: lines
# "<pid> <name> <session id>". A lease whose lock can be taken is stale
# (its program has ended) and is removed.
ecce_session_leases() {
  local prefix d f base sid
  prefix="$(ecce_session_prefix)"
  for d in "$STATEDIR/leases/$prefix"*/; do
    [ -d "$d" ] || continue
    sid="$(basename "$d")"
    sid="${sid#"$prefix"}"
    ecce_session_id_valid "$sid" || continue
    for f in "$d"*.*; do
      [ -e "$f" ] || continue
      ecce_try_lock "$f" rm -f "$f"
      if [ $? -eq 99 ]; then
        base="${f##*/}"
        echo "${base##*.} ${base%.*} $sid"
      fi
    done
    rmdir "$d" 2>/dev/null
  done
}

# This user's running ECCE programs: lines "<pid> <name> <session id>"
# (the id empty for a program without one), each pid once.
# "<pid> <exe>" for each of this user's processes. One find for all of
# them where it has -printf: a readlink per process cost about 2 s per
# scan with a thousand processes, and the reaper scans several times in
# every wrapper's exit (#1468).
ecce_own_exes() {
  local pid exe
  if find /proc/self -maxdepth 0 -printf '' >/dev/null 2>&1; then
    find /proc -mindepth 2 -maxdepth 2 -path '/proc/[0-9]*/exe' \
         -user "$(id -u)" -printf '%h %l\n' 2>/dev/null |
      sed 's|^/proc/||'
    return 0
  fi
  for pid in $(ls /proc 2>/dev/null | grep -E '^[0-9]+$'); do
    [ -O "/proc/$pid" ] || continue
    exe="$(readlink "/proc/$pid/exe" 2>/dev/null)" || continue
    echo "$pid $exe"
  done
}

ecce_session_procs() {
  local pid exe
  {
    if ecce_use_proc; then
      while read -r pid exe; do
        [ -n "$exe" ] || continue
        ecce_is_ecce_exe "$exe" || continue
        [ -r "/proc/$pid/environ" ] || continue
        exe="${exe% (deleted)}"
        echo "$pid ${exe##*/} $(ecce_session_of_pid "$pid")"
      done < <(ecce_own_exes)
    fi
    if ecce_use_lease; then ecce_session_leases; fi
  } | awk '!seen[$1]++'
}

# The running ECCE programs that still use this state directory's data
# server and broker apart from the given session (default: this
# process's): every program of another session (or of none), and a job
# store or job master of any session, since a job reports through both.
# Lines "<pid> <name> <session id>". SessionLease::othersUsingServices()
# is the C++ copy, which the Quit dialogs use to decide whether to offer
# Quit and Stop Server.
ecce_others_using_services() {
  local own="${1-${ECCE_SESSION_ID:-}}" pid name sid home
  while read -r pid name sid; do
    case "$name" in
      eccejobstore | eccejobmaster | eccejobcontrol) ;;
      *) [ -n "$own" ] && [ "$sid" = "$own" ] && continue ;;
    esac
    # A /proc entry may be another state directory's (lease entries are
    # this one's, and their programs carry the same environment).
    if [ -r "/proc/$pid/environ" ]; then
      home="$(tr '\0' '\n' <"/proc/$pid/environ" 2>/dev/null |
              sed -n 's/^ECCE_REALUSERHOME=//p' | head -n1)"
      [ "${home:-$HOME}" = "${ECCE_REALUSERHOME:-$HOME}" ] || continue
    fi
    echo "$pid $name $sid"
  done < <(ecce_session_procs)
}

# Is an ECCE program of this session running?
ecce_session_alive() {
  local pid name sid
  while read -r pid name sid; do
    [ "$sid" = "$1" ] && return 0
  done < <(ecce_session_procs)
  return 1
}

# A user's own choice of a server (ecce-first-start, #240) is the folder
# ~/.ECCE/RemoteServer, laid out like siteconfig/RemoteServer. It makes a
# plain `ecce` a -remote session, unless the session was told otherwise
# (ECCE_LOCAL_DATA set, --local) or the installation has a server
# configured of its own, which then wins.
ecce_user_server_mode() {
  local site="${ECCE_HOME:-/opt/ecce}/siteconfig/RemoteServer"
  local mine="${ECCE_REALUSERHOME:-$HOME}/.ECCE/RemoteServer"
  [ -r "$mine/DataServers" ] || return 0
  [ -r "$site/DataServers" ] && return 0
  if [ -z "${ECCE_REMOTE_SERVER:-}" ]; then
    [ -z "${ECCE_LOCAL_DATA+x}" ] && [ -z "${ECCE_LOCAL:-}" ] || return 0
    export ECCE_REMOTE_SERVER=1
  fi
  export ECCE_REMOTE_DIR="$mine"
}
