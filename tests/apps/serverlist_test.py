#!/usr/bin/env python3
"""The user's server list (#767), through `ecce-localdata servers`.

    serverlist_test.py <ecce-localdata binary> <scratch dir>

No display, no services: add, list, duplicate and bad entries, remove, and
the plain one-line-per-server file.
"""
import os
import shutil
import subprocess
import sys

localdata, scratch = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
failures = []


def check(ok, what):
    print(("PASS  " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        failures.append(what)


shutil.rmtree(scratch, ignore_errors=True)
os.makedirs(scratch + "/.ECCE")
env = {k: v for k, v in os.environ.items() if not k.startswith("ECCE_")}
env["ECCE_REALUSERHOME"] = scratch
fileName = scratch + "/.ECCE/AddedServers"


def run(*a):
    r = subprocess.run([localdata, "servers", *a], env=env, capture_output=True, text=True)
    return r.returncode, r.stdout.strip(), r.stderr.strip()


check(run("list") == (0, "", ""), "no list yet: empty")
rc, out, err = run("add", "ecce", "Course server", "https://ecce.example.edu")
check(rc == 0, "add an ECCE server (%s)" % err)
rc, out, err = run("add", "ssh", "Cluster storage", "sftp://me@hpc.example.edu/home/me/ecce")
check(rc == 0, "add an SSH folder (%s)" % err)
check(open(fileName).read() ==
      "ecce\tCourse server\thttps://ecce.example.edu\t0\n"
      "ssh\tCluster storage\tsftp://me@hpc.example.edu/home/me/ecce\t0\n",
      "the file is one line per server: type, name, address")
rc, out, err = run("list")
check(rc == 0 and out.splitlines() == [
    "ecce\tCourse server\thttps://ecce.example.edu",
    "ssh\tCluster storage\tsftp://me@hpc.example.edu/home/me/ecce"], "list returns both in order")
check(run("add", "ecce", "Course server", "https://other.example.edu")[0] == 1, "a duplicate name is refused")
check(run("add", "ecce", "x", "http://plain.example.edu")[0] == 1, "an ECCE server must be https")
# The per-user data server is added as a tree to copy its projects out (#1455).
for i, local in enumerate(("http://localhost:8096", "http://127.0.0.1:8096/Ecce")):
    check(run("add", "ecce", "Mine%d" % i, local)[0] == 0,
          "plain http to this computer is allowed: " + local)
    check(run("remove", "Mine%d" % i)[0] == 0, "and removed again")
check(run("add", "ecce", "x", "http://localhost.example.edu:8096")[0] == 1,
      "a host that only starts with localhost is not this computer")
for other in ("http://localhost:pass@evil.example.com:8096",
              "http://127.0.0.1:80@evil.example.com",
              "http://[::1]:8096", "http://[::1]@evil.example.com:8096",
              "http://localhost:99999", "http://localhost:80x"):
    check(run("add", "ecce", "x", other)[0] == 1, "refused as not this computer: " + other)
check(run("add", "ssh", "y", "sftp://hpc/home")[0] == 1, "an SSH folder needs a user")
check(run("add", "ftp", "z", "ftp://a")[0] == 1, "an unknown type is refused")
check(run("add", "ecce", "", "https://a.example.edu")[0] == 1, "an empty name is refused")
check(len(run("list")[1].splitlines()) == 2, "refused entries are not stored")
check(run("remove", "Course server")[0] == 0 and
      run("list")[1] == "ssh\tCluster storage\tsftp://me@hpc.example.edu/home/me/ecce",
      "remove takes one out")
check(run("remove", "Course server")[0] == 1, "removing an unknown name fails")
with open(fileName, "a") as f:
    f.write("garbage line\nssh\tbroken\tnot-an-address\n")
check(len(run("list")[1].splitlines()) == 1, "damaged lines are skipped on load")
with open(fileName, "w") as f:
    f.write("ssh\tLegacy\tsftp://me@hpc.example.edu/home/me/ecce\n")
check(run("add", "ecce", "New", "https://ecce.example.edu")[0] == 0,
      "a legacy list can be extended")
check(open(fileName).read().splitlines() == [
    "ssh\tLegacy\tsftp://me@hpc.example.edu/home/me/ecce\t1",
    "ecce\tNew\thttps://ecce.example.edu\t0"],
    "legacy entries connect at start; new entries wait to be chosen")
with open(fileName, "w") as f:
    f.write("ecce\tCourse server\thttps://ecce.example.edu\t0\tcourseuser\n")
check(run("add", "ssh", "Cluster storage", "sftp://me@hpc.example.edu/home/me/ecce")[0] == 0 and
      open(fileName).read().splitlines()[0] ==
      "ecce\tCourse server\thttps://ecce.example.edu\t0\tcourseuser",
      "a saved data-server username survives later server-list updates")
sys.exit(1 if failures else 0)
