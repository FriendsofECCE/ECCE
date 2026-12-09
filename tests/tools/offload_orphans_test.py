#!/usr/bin/env python3
"""#1302: stopping run-offload.sh must not leave the remote job running.

The "host" is this machine: a stub ssh runs the remote command in a child
shell, and the repository is a local one.  Checks that
  1. SIGTERM to the wrapper kills the job's process group and frees the slot,
  2. a lost connection (wrapper and ssh killed with -9) does the same through
     the host-side watchdog,
  3. a slot whose holder is dead is reclaimed instead of waited for.
The job is a `runraw` of a sleep, so no ECCE build is needed.
"""
import os, signal, subprocess, sys, tempfile, time, glob

root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
wrapper = os.path.join(root, "tools/offload/run-offload.sh")
for tool in ("git", "cmake", "ninja", "setsid", "flock"):
    if subprocess.run(["which", tool], capture_output=True).returncode:
        print("SKIP: no " + tool); sys.exit(77)


def alive(pid):
    try:
        os.kill(pid, 0)
    except ProcessLookupError:
        return False
    try:  # a zombie is gone for our purposes
        return open("/proc/%d/stat" % pid).read().rsplit(")", 1)[1].split()[0] != "Z"
    except OSError:
        return False


def wait_for(cond, secs, what):
    end = time.time() + secs
    while time.time() < end:
        if cond():
            return
        time.sleep(0.2)
    fail("timeout: " + what)


def fail(msg):
    print("FAIL: " + msg)
    for l in glob.glob(off + "/logs/*.log"):
        print("--- " + l + "\n" + open(l).read()[-1500:])
    os.system("pkill -KILL -f " + tmp)
    sys.exit(1)


def slot_free():
    return subprocess.run(["flock", "-n", off + "/locks/slot1", "true"]).returncode == 0


def read_pid(f):
    try:
        return int(open(f).read().split()[0])
    except (OSError, ValueError, IndexError):
        return 0


tmp = tempfile.mkdtemp(prefix="offload1302-")
off = tmp + "/off"
repo = tmp + "/repo"
os.makedirs(repo)
def sh(*a, **k):
    subprocess.run(a, check=True, capture_output=True, **k)
open(repo + "/CMakeLists.txt", "w").write("cmake_minimum_required(VERSION 3.19)\nproject(t NONE)\n")
sh("git", "init", "-q", "-b", "main", repo)
sh("git", "-C", repo, "add", ".")
sh("git", "-C", repo, "-c", "user.name=t", "-c", "user.email=t@t", "commit", "-qm", "x")

stub = tmp + "/ssh"
# ssh exits 255 when the connection fails, whatever the command was doing.
open(stub, "w").write("""#!/bin/bash
echo $$ > %s/ssh.pid
trap 'exit 255' TERM
cmd=${@: -1}
exec 4<&0            # a background job would otherwise read /dev/null
bash -c "$cmd" <&4 &
wait $!
""" % tmp)
os.chmod(stub, 0o755)

env = dict(os.environ, ECCE_OFFLOAD_SSH=stub, ECCE_OFFLOAD_TEST_OFF=off,
           REPO_URL="file://" + repo, MINFREE_G="0", WATCH_INTERVAL="1",
           CANCEL_GRACE="3", SLOT_POLL="1", RECONNECT_WINDOW="4", FOLLOW_POLL="1", HOME=tmp)
env.pop("DISPLAY", None)
# A job: record the pid of a grandchild sleeping in the job's process group.
dummy = "sh -c 'sleep 300 & echo $! > %s/sleep.pid; wait'"


def start_job(tag, command):
    return subprocess.Popen([wrapper, "--host", "localtest", "main", "runraw", "bash", "-c", command],
                            env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)


def begin(tag):
    for f in ("sleep.pid", "ssh.pid"):
        try: os.unlink(tmp + "/" + f)
        except OSError: pass
    p = start_job(tag, dummy % tmp)
    wait_for(lambda: read_pid(tmp + "/sleep.pid") and alive(read_pid(tmp + "/sleep.pid")), 90, "job start")
    return p, read_pid(tmp + "/sleep.pid")


# 1: SIGTERM to the wrapper
p, sp = begin("term")
if slot_free():
    fail("slot not held while job runs")
p.send_signal(signal.SIGTERM)
p.communicate(timeout=60)
wait_for(lambda: not alive(sp), 15, "sleep still alive after wrapper TERM")
wait_for(slot_free, 5, "slot not freed after wrapper TERM")
print("ok: wrapper TERM kills the job")

# 2: abrupt loss of the connection
p, sp = begin("loss")
sshpid = read_pid(tmp + "/ssh.pid")
os.kill(p.pid, signal.SIGKILL)
os.kill(sshpid, signal.SIGKILL)
p.communicate()
wait_for(lambda: not alive(sp), 30, "sleep still alive after lost connection")
wait_for(slot_free, 10, "slot not freed after lost connection")
print("ok: lost connection kills the job")

# 3: a client that reconnects keeps the job alive past the watcher's window
p, sp = begin("reconnect")
jobid = [l[4:] for l in open(off + "/locks/slot1.holder").read().splitlines()
         if l.startswith("job=")][0]
os.kill(p.pid, signal.SIGKILL)
os.kill(read_pid(tmp + "/ssh.pid"), signal.SIGKILL)
# No communicate() here: it would wait for the pipe the job still holds, and
# the touching below has to start before the watcher's window runs out.
alive_f = off + "/locks/alive-" + jobid
deadline = time.time() + 12          # 3x RECONNECT_WINDOW
while time.time() < deadline:
    open(alive_f, "w").close()       # what --follow does for a reconnected client
    time.sleep(0.5)
if not alive(sp):
    fail("job cancelled although a client kept following it")
wait_for(lambda: not alive(sp), 20, "job not cancelled once the client stopped")
wait_for(slot_free, 10, "slot not freed after the client stopped")
p.stdout.close()
print("ok: a reconnected client keeps the job, and only then is it cancelled")

# 4: the wrapper follows its job through a lost connection, end to end
os.unlink(tmp + "/ssh.pid")                 # not the connection of an earlier test
p = start_job("follow", "sh -c 'sleep 6; echo done-marker'")
wait_for(lambda: not slot_free(), 90, "job start")
wait_for(lambda: read_pid(tmp + "/ssh.pid"), 20, "no connection to lose")
os.kill(read_pid(tmp + "/ssh.pid"), signal.SIGTERM)   # the connection, not the job
out, _ = p.communicate(timeout=180)
if p.returncode != 0 or "done-marker" not in out or "following job" not in out:
    fail("the wrapper did not follow its job home: rc=%s\n%s" % (p.returncode, out))
wait_for(slot_free, 20, "slot not freed after the followed job")
print("ok: a lost connection is followed, not thrown away")

# 5: a dead holder with leftover processes
env["WATCH_INTERVAL"] = "0"
p, sp = begin("stale")
holder = open(off + "/locks/slot1.holder").read()
drv = int([l for l in holder.splitlines() if l.startswith("pid=")][0][4:])
os.kill(p.pid, signal.SIGKILL)
os.kill(read_pid(tmp + "/ssh.pid"), signal.SIGKILL)
os.kill(drv, signal.SIGKILL)
p.communicate()
time.sleep(1)
if not alive(sp) or slot_free():
    fail("setup: orphan should still hold the slot")
q = subprocess.run([wrapper, "--host", "localtest", "main", "runraw", "true"], env=env,
                   capture_output=True, text=True, timeout=120)
if q.returncode != 0 or "reclaiming slot1" not in q.stderr + q.stdout:
    fail("stale holder not reclaimed: rc=%d\n%s%s" % (q.returncode, q.stdout, q.stderr))
if alive(sp):
    fail("orphan survived the reclaim")
print("ok: stale slot reclaimed")

subprocess.run(["rm", "-rf", "--", tmp])
print("PASS")
