#!/bin/bash
# The shared login of the built-in ssh client (#546, eccesshmaster) against
# two throwaway sshds with an invented account and a password made up for the
# run: one asks for the password, one for the password and a one-time code.
#   12 sessions cost 2 logins and disturb nothing; the login ends with ECCE
#   unless a job is watched; a cancelled login is not asked for again by
#   itself; a lost network costs one question; the password and the codes are
#   in no file, log, environment or command line.
#   shared_login_test.sh BINDIR [limit|faults]    (both without the second)
#     BINDIR holds eccesshmaster and testSharedLogin
#   faults: a changed password is sent wrong once and never again by itself; a
#   job store asks nothing and sends no password; one unanswered request
#   costs no watched job its login; a program that left holds no login open.
# Needs podman and bwrap.  The Windows client takes the same path; its pipe is testWinPipe.C's.
set -u
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
bin=$(cd "$1" && pwd) part=${2:-all}
pport=${ECCE_SHLOGIN_PW_PORT:-2251} cport=${ECCE_SHLOGIN_CODE_PORT:-2252}
T=$(mktemp -d "${XDG_RUNTIME_DIR:-/tmp}/ecce-shlogin.XXXXXX")
mkdir -p "$T"/{home/.ssh,home/.ECCE,run,tmp,eccehome/bin,secret,ctx}; chmod 700 "$T" "$T/run"
fail=0
say() { if [ "$1" = 0 ]; then echo "ok: $2"; else echo "FAILED: $2"; fail=1; fi; }
is() { [ "$1" = "$2" ]; say $? "$3 ($1, expected $2)"; }
masters() { pgrep -u "$(id -u)" -f "^$T/eccehome/bin/eccesshmaster " | wc -l; }
win= holder= sid=$(printf %016x $$)
cleanup() {
  for p in $win $holder $(cat "$T/hanging" 2>/dev/null) $(pgrep -u "$(id -u)" -f "^$T/eccehome/bin/eccesshmaster "); do
    kill "$p" 2>/dev/null; done
  podman unpause ecce-shl-code >/dev/null 2>&1
  podman rm -f -t 0 ecce-shl-pw ecce-shl-code >/dev/null 2>&1
  rm -rf "$T"; }
trap cleanup EXIT

podman image exists localhost/ecce-shlogin-sshd || {
  cp "$here/pam_testcode.c" "$T/ctx/"
  cat > "$T/ctx/Containerfile" <<'C'
FROM docker.io/library/debian:trixie
COPY pam_testcode.c /tmp/
RUN apt-get -qq update && DEBIAN_FRONTEND=noninteractive apt-get -qq -y install \
      openssh-server gcc libc6-dev libpam0g-dev >/dev/null \
 && gcc -shared -fPIC -o "$(dirname "$(find /usr/lib -name pam_unix.so)")/pam_testcode.so" /tmp/pam_testcode.c -lpam \
 && useradd -m -s /bin/bash nobodyreal && mkdir -p /run/sshd \
 && printf 'KbdInteractiveAuthentication yes\nPasswordAuthentication no\nUsePAM yes\n' > /etc/ssh/sshd_config.d/t.conf
C
  podman build -q -t localhost/ecce-shlogin-sshd "$T/ctx" >/dev/null || exit 1; }

pass="pw$(od -An -N12 -tx1 /dev/urandom | tr -d ' \n')"
printf '%s\n' "$pass" > "$T/secret/password"
echo 731900000 > "$T/secret/code"
podman rm -f -t 0 ecce-shl-pw ecce-shl-code >/dev/null 2>&1
podman run -d --name ecce-shl-pw -p 127.0.0.1:$pport:22 localhost/ecce-shlogin-sshd \
  /usr/sbin/sshd -D -e >/dev/null || exit 1
podman run -d --name ecce-shl-code -p 127.0.0.1:$cport:22 localhost/ecce-shlogin-sshd \
  sh -c 'sed -i "s/^@include common-auth/&\nauth required pam_testcode.so/" /etc/pam.d/sshd; exec /usr/sbin/sshd -D -e' \
  >/dev/null || exit 1
for c in pw code; do
  printf 'nobodyreal:%s\n' "$pass" | podman exec -i ecce-shl-$c chpasswd; done
for p in $pport $cport; do
  for i in $(seq 40); do ssh-keyscan -p $p 127.0.0.1 2>/dev/null > "$T/k"; [ -s "$T/k" ] && break; sleep 0.3; done
  cat "$T/k" >> "$T/home/.ssh/known_hosts"; done
logins() { podman logs ecce-shl-$1 2>&1 | grep -c 'Accepted '; }

# passdialog without a window: what was asked, and why; never the answer.
cat > "$T/eccehome/bin/passdialog" <<D
#!/bin/bash
printf '%s\t%s\n' "\$1" "\${ECCE_PASSDIALOG_NOTE:-}" >> "$T/asked"
[ ! -e "$T/cancel" ] || exit 1
[ ! -e "$T/hang" ] || { echo \$\$ > "$T/hanging"; exec sleep 300; }
if [ "\$1" = password ]; then cat "$T/secret/password"
else n=\$(cat "$T/secret/code"); n=\$((n + 1)); echo \$n | tee "$T/secret/code"; fi
D
chmod +x "$T/eccehome/bin/passdialog"
cp "$bin/eccesshmaster" "$bin/testSharedLogin" "$T/eccehome/bin/"
mkdir -p "$T/eccehome/data/client"; cp -r "$root/siteconfig" "$T/eccehome/"
cp -r "$root/data/client/config" "$T/eccehome/data/client/"
: > "$T/asked"
# libssh finds known_hosts by the account, not by HOME: bwrap puts the test's
# home there, so that the real one is neither read nor written.
real=$(getent passwd "$(id -u)" | cut -d: -f6)
E() { bwrap --dev-bind / / --bind "$T/home" "$real" env -u DISPLAY -u SSH_AUTH_SOCK -u ECCE_SSH_MASTER_IDLE HOME="$real" \
  ECCE_HOME="$T/eccehome" ECCE_REALUSERHOME="$real" ECCE_REALUSER=nobodyreal \
  XDG_RUNTIME_DIR="$T/run" TMPDIR="$T/tmp" ECCE_TMPDIR="$T/tmp" ECCE_NO_MESSAGING=1 \
  ECCE_SSH_BACKEND=libssh ECCE_HOST=testhost ECCE_SESSION_ID=$sid "$@"; }
C() { E "$T/eccehome/bin/testSharedLogin" "$@"; }
# A window of ECCE, as the others see it: its lease.
open_window() { local d="$T/home/.ECCE/leases/testhost_$sid"; mkdir -p "$d"
  ( exec 9> "$d/organizer.$BASHPID"; flock -x 9; exec sleep 3600 ) & win=$!; }
asked() { grep -c "^$1" "$T/asked"; }
# hold NAME PORT N: a program with N streams, driven through $T/NAME.in
hold() { mkfifo "$T/$1.in"; C hold 127.0.0.1 $2 nobodyreal $3 < "$T/$1.in" > "$T/$1.out" 2>"$T/$1.err" &
  holder="$holder $!"; exec {fd}>"$T/$1.in"; eval "fd_$1=$fd"
  for i in $(seq 600); do grep -q '^held\|^login failed' "$T/$1.out" && break; sleep 0.2; done; }
ping_all() { local n; n=$(grep -c '^alive' "$T/$1.out"); eval "echo x >&\$fd_$1"
  for i in $(seq 50); do [ "$(grep -c '^alive' "$T/$1.out")" -gt "$n" ] && break; sleep 0.2; done
  sed -n "$((n + 1)),\$ s/^alive //p" <(grep '^alive' "$T/$1.out"); }
# The secrets, in every file but the test's own and in every process's
# command line and environment: only counts are printed.
secrets() { local n=0 f
  for w in "$pass" 7319000; do
    f=$(grep -rlaF --exclude-dir=secret -D skip -e "$w" "$T" 2>/dev/null | wc -l); n=$((n + f))
    for d in $(pgrep -u "$(id -u)" -f "^$T/eccehome/bin/"); do
      for x in cmdline environ; do [ -n "$(head -c 1 /proc/$d/$x 2>/dev/null)" ] || n=$((n + 1000)); grep -qaF -e "$w" /proc/$d/$x 2>/dev/null && n=$((n + 1)); done; done
    for c in pw code; do podman logs ecce-shl-$c 2>&1 | grep -qF -e "$w" && n=$((n + 1)); done
  done; echo $n; }

C rule || fail=1

if [ $part != faults ]; then
echo "=== a password"
open_window
hold a $pport 12
is "$(grep -c '^up' "$T/a.out")" 12 "12 sessions at once"
is "$(logins pw)" 2 "logins"
is "$(asked password)" 1 "questions: the second login has the password"
is "$(C run 127.0.0.1 $pport nobodyreal)" ok "one more command"
is "$(logins pw)" 2 "logins after it"
is "$(ping_all a)" 12 "nothing running was disturbed"
is "$(secrets)" 0 "secrets found while it runs"
kill $win; win=
sleep 45
is "$(masters)" 2 "ECCE closed, jobs watched: the logins stay"
is "$(ping_all a)" 12 "and the jobs run"
eval "exec $fd_a>&-"
for i in $(seq 45); do [ "$(masters)" = 0 ] && break; sleep 1; done
is "$(masters)" 0 "the last job ended: no eccesshmaster is left"

echo "=== a password and a one-time code"
: > "$T/asked"
open_window
hold b $cport 10
is "$(grep -c '^up' "$T/b.out")" 10 "10 sessions"
is "$(asked password),$(asked passcode)" 1,1 "questions"
: > "$T/cancel"
hold c $cport 2
is "$(grep -c '^failed' "$T/c.out"),$(grep -c 'was cancelled' "$T/c.out")" 2,1 "the second login is cancelled: both are refused"
is "$(asked passcode)" 2 "with one question"
is "$(tail -1 "$T/asked" | grep -c 'is full')" 1 "which says why"
rm -f "$T/cancel"
for i in 1 2 3; do ECCE_SSH_MASTER_REQUIRE=x C run 127.0.0.1 $cport nobodyreal >/dev/null 2>&1; done
is "$(asked passcode)" 2 "a job store does not ask again"
sleep 62
ECCE_SSH_MASTER_REQUIRE=x C run 127.0.0.1 $cport nobodyreal >/dev/null 2>&1
is "$(asked passcode)" 2 "nor later"
is "$(C run 127.0.0.1 $cport nobodyreal)" ok "the user's next step asks and works"
is "$(asked password),$(asked passcode)" 1,3 "questions: a code only"
is "$(logins code)" 2 "logins"
is "$(ping_all b)" 10 "nothing running was disturbed"

echo "=== the network is lost"
podman pause ecce-shl-code >/dev/null
t0=$SECONDS
C run 127.0.0.1 $cport nobodyreal > "$T/lost.out" 2>&1
[ $((SECONDS - t0)) -lt 90 ]; say $? "no answer after $((SECONDS - t0)) s, not a hang"
is "$(asked passcode)" 3 "no question while it is away"
podman unpause ecce-shl-code >/dev/null
sleep 1
is "$(C run 127.0.0.1 $cport nobodyreal)" ok "it is back"
is "$(asked password),$(asked passcode),$(ping_all b)" 1,3,10 "a short loss: no question, and the jobs run"
podman pause ecce-shl-code >/dev/null     # asked after 30 s, given up 60 s later
sleep 100
podman unpause ecce-shl-code >/dev/null
sleep 1
is "$(C run 127.0.0.1 $cport nobodyreal)" ok "back after a long loss"
is "$(asked password),$(asked passcode)" 2,4 "one more login"

is "$(secrets)" 0 "secrets found"
kill $win; win=
eval "exec $fd_b>&- $fd_c>&-"
for i in $(seq 60); do [ "$(masters)" = 0 ] && break; sleep 1; done
is "$(masters)" 0 "ECCE closed: no eccesshmaster is left"
is "$(secrets)" 0 "secrets found after the end"
fi

if [ $part != limit ]; then
store() { ECCE_SSH_MASTER_REQUIRE=x C run 127.0.0.1 $1 nobodyreal; }
refusals() { podman logs ecce-shl-pw 2>&1 | grep -c 'Authentication failure'; }
l0=$(logins pw)

echo "=== a full login and a job store"
: > "$T/asked"
open_window
hold d $pport 10
store $pport > "$T/store.out" 2>&1
is "$(grep -c 'needs your password' "$T/store.out")" 1 "a job store is told what is needed"
is "$(($(logins pw) - l0)),$(asked password)" 1,1 "logins and questions: none for it"

echo "=== the server is slow while jobs are watched"
is "$(ping_all d)" 10 "jobs"
podman pause ecce-shl-pw >/dev/null
store $pport >/dev/null 2>&1 &            # finds the session unanswered
sleep 26
podman unpause ecce-shl-pw >/dev/null
wait $!
is "$(ping_all d),$(($(logins pw) - l0))" 10,1 "a request without an answer: jobs, logins"
sleep 1
podman pause ecce-shl-pw >/dev/null
sleep 7
store $pport >/dev/null 2>&1 &            # waits for a sign of life
sleep 20
podman unpause ecce-shl-pw >/dev/null
wait $!
is "$(ping_all d),$(($(logins pw) - l0))" 10,1 "20 s without the server: jobs, logins"

echo "=== the password has changed"
pass="pw$(od -An -N12 -tx1 /dev/urandom | tr -d ' \n')"
printf '%s\n' "$pass" > "$T/secret/password"
for c in pw code; do
  printf 'nobodyreal:%s\n' "$pass" | podman exec -i ecce-shl-$c chpasswd; done
C run 127.0.0.1 $pport nobodyreal > "$T/changed.out" 2>&1
C run 127.0.0.1 $pport nobodyreal > "$T/changed.out" 2>&1
is "$(refusals),$(asked password)" 1,1 "the old one is refused once: refusals, questions"
sleep 62
is "$(C run 127.0.0.1 $pport nobodyreal)" ok "the user's next step"
is "$(refusals),$(asked password)" 1,2 "asks and does not send the old one"
hold e $pport 11
is "$(grep -c '^up' "$T/e.out")" 11 "11 more sessions"
is "$(($(logins pw) - l0)),$(refusals),$(asked password)" 3,1,2 "a third login has the new one"
is "$(secrets)" 0 "secrets found"
kill $win; win=
eval "exec $fd_d>&- $fd_e>&-"
for i in $(seq 60); do [ "$(masters)" = 0 ] && break; sleep 1; done
is "$(masters)" 0 "ECCE closed: no eccesshmaster is left"

echo "=== a key, and a further login after ECCE was closed"
ssh-keygen -q -t ed25519 -N '' -f "$T/home/.ssh/id_ed25519"
podman exec -i ecce-shl-pw sh -c 'd=/home/nobodyreal/.ssh; mkdir -p $d; cat > $d/authorized_keys; chown -R nobodyreal $d; chmod 700 $d' \
  < "$T/home/.ssh/id_ed25519.pub"
: > "$T/asked"; l0=$(logins pw)
open_window
hold f $pport 10
sleep 4
kill $win; win=
sleep 6
is "$(store $pport)" ok "a job store gets a further login with a key"
is "$(($(logins pw) - l0)),$(asked password)" 2,0 "logins, questions"
eval "exec $fd_f>&-"
for i in $(seq 50); do [ "$(masters)" = 0 ] && break; sleep 1; done
is "$(masters)" 0 "the last job ended: no eccesshmaster is left"

echo "=== a question nobody answers"
rm -f "$T/home/.ssh/id_ed25519"*
open_window
hold g $cport 10
: > "$T/hang"
C run 127.0.0.1 $cport nobodyreal >/dev/null 2>&1 &
for i in $(seq 50); do [ -s "$T/hanging" ] && break; sleep 0.2; done
[ -s "$T/hanging" ]; say $? "a dialog is open"
kill $(pgrep -u "$(id -u)" -f "^$T/eccehome/bin/testSharedLogin run") $win; win=
eval "exec $fd_g>&-"
first() { pgrep -u "$(id -u)" -af "^$T/eccehome/bin/eccesshmaster " | grep -vc -e ' -first '; }
for i in $(seq 50); do [ "$(first)" = 0 ] && break; sleep 1; done
is "$(first)" 0 "ECCE closed: the first login has ended"
fi
[ $fail = 0 ] && echo "all passed" || for f in "$T"/lost.out "$T"/*.out; do echo "-- $(basename $f)"; sort "$f" | uniq -c | head -4; done
exit $fail
