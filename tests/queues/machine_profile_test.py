#!/usr/bin/env python3
"""
The configuration file carries what Register Machines can set.

    machine_profile_test.py --build <build dir>

1. The settings of the Register Machines window (its rows, blocks and code
   lines) and the keys Queue.C reads are compared with what the file carries;
   a new one must be carried or be listed here with the reason why not.
2. Round trip: a machine with every one of them set is saved, loaded by a user
   who has nothing, and read back.
3. Nothing of the person who saved is in the file; an ECCE from before the new
   fields would accept it.

Exit status 77 (CTest SKIP) without sharedconfig.
"""

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(REPO, "tests"))
import buildtree  # noqa: E402

failures = []

# What an ECCE before revision 4 accepts under "settings"; it refuses a file
# with anything else there.  Do not extend.
FIRST = set("shell sourcefile allocationcommand frontendmachine frontendbypass "
            "perlpath pythonpath qmgrpath libpath xappspath noremoteaccess "
            "usersubmit singleconnect checkscratch issamedomain".split())

# Keys of Queue.C that no window sets: not in the file.
QUEUE_NOT_SET = set("description administrator maxSlots priority nice maxJobCPU "
                    "maxProcessCPU fileLimit coreLimit dataLimit stackLimit".split())


def check(ok, what):
    print("%s  %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)


def source(*path):
    with open(os.path.join(REPO, *path), encoding="utf-8") as h:
        return h.read()


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as h:
        h.write(text)


def compare(tool):
    out = subprocess.run([tool, "-keys"], stdout=subprocess.PIPE, text=True).stdout
    carried = [line.split() for line in out.splitlines()]
    machine = {k.lower() for kind, k in carried if kind == "machine"}
    code = {k.lower() for kind, k in carried if kind == "code"}
    # Members of the file's own objects, not in the lists.
    code |= {"", "modules", "_setup", "command", "environment"}

    gui = source("src", "apps", "machregister", "WxMachineRegister.C")
    rows = set(re.findall(r'addCfgRow\(\w+, \w+, "(\w+)"', gui))
    others = set(re.findall(r'addCfgRow\(\w+, \w+, (?!")([\w:()]+),', gui))
    check(len(rows) >= 14, "rows found in Register Machines: %d" % len(rows))
    check(others == {"ExcludeNodes::key()"}, "rows with a computed key: %s" % others)
    rows.add("excludeNodes")
    for key in sorted(rows):
        check(key.lower() in machine, "the file carries %s" % key)

    # id of a block -> what it is in CONFIG
    blocks = {"header": "requestlines", "setup": "setup", "wrapup": "wrapup",
              "csetup": "_setup", "ccmd": "command", "cenv": "environment",
              "cwrapup": "_wrapup"}
    for bid in re.findall(r'addBlock\(\w+, \w+, "(\w+)"', gui):
        key = blocks.get(bid)
        check(key in (code if bid.startswith("c") else machine),
              "the file carries the block %s (%s)" % (bid, key))
    lines = re.findall(r'addCodeLine\(\w+, \w+, beside, "\w+",\s*"[^"]*",\s*"(\w*)"', gui)
    check(len(lines) == len(re.findall(r'addCodeLine\(\w+, \w+, beside', gui)),
          "code lines found: %d" % len(lines))
    table = re.search(r'suffix\[\] = \{(.*?)\};', gui, re.S).group(1)
    known = re.search(r'per\[\] = \{(.*?)\};', gui, re.S).group(1)
    for key in sorted(set(lines) | set(re.findall(r'"(\w*)"', table + known))):
        check(key.lower() in code, "the file carries <code>%s" % key)

    keys = set(re.findall(r'keyRoot \+ "(\w+)"', source("src", "tdat", "resources", "Queue.C")))
    text = source("src", "util", "genutil", "JsonConfigurationProfile.C")
    written = {"runLimit": "maxCPU", "memLimit": "maxMemory", "scratchLimit": "minScratch"}
    check(len(keys) > 20, "queue keys found: %d" % len(keys))
    for key in sorted(keys - QUEUE_NOT_SET):
        name = written.get(key, key)
        check('\\"%s\\":' % name in text and 'entry, "%s"' % name in text,
              "the file carries the queue's %s" % key)

    tui = source("packaging", "dataserver", "tui", "ecce_server_tui", "profiles.py")
    scope = {}
    for name in ("PROFILE_SETTINGS", "MORE_SETTINGS", "MORE_CODE_SETTINGS"):
        exec(re.search(r'^%s = \{.*?\}' % name, tui, re.S | re.M).group(0), scope)
    check(scope["PROFILE_SETTINGS"] | scope["MORE_SETTINGS"] == machine and
          scope["PROFILE_SETTINGS"] == FIRST, "the server program has the same machine settings")
    check(scope["MORE_CODE_SETTINGS"] | {"", "modules", "_setup", "command", "environment"} == code,
          "the server program has the same code settings")


MACHINES = ("cluster\tcluster.example.org\tUnspecified\tUnspecified\tUnspecified\t"
            "512:16\tssh\t:NWChem:GROMACS\tMN:RD:SD:UN:PW:AA:TL\n")
CONFIG = {
    "sourceFile": "/etc/profile", "allocationCommand": "projinfo",
    "frontendMachine": "login.example.org", "frontendBypass": "example.org",
    "shell": "bash", "perlPath": "/usr/bin/perl", "pythonPath": "/usr/bin/python3",
    "qmgrPath": "/usr/bin", "libPath": "/opt/lib", "xappsPath": "/usr/bin/xterm",
    "noRemoteAccess": "true", "userSubmit": "true", "singleConnect": "true",
    "checkScratch": "true", "isSameDomain": "true",
    "excludeNodes": "b-cn[0101-0104]", "condorAllowTmp": "true",
    "Slurm": "#SBATCH -J $name\n#SBATCH -A $account\n#SBATCH --constraint=skylake",
    "setup": "ulimit -s unlimited\necho start", "wrapup": "echo done",
    "GROMACS": "/opt/gmx/bin/gmx", "GROMACSModules": "GCC/13 GROMACS/2024",
    "GROMACSGpu": "/opt/gmx-cuda/bin/gmx", "GROMACSGpuModules": "GCC/13 CUDA/12 GROMACS/2024-CUDA",
    "GROMACSCommand": "$code mdrun\necho ran", "GROMACSEnvironment": "OMP_NUM_THREADS 4",
    "GROMACSPseudoDir": "/opt/pseudo", "GROMACS_setup": "echo a\necho b",
    "GROMACS_wrapup": "echo after", "GROMACS_loophole": "echo loophole",
    "GROMACSFilesToRemove": "*.tmp", "GROMACSPrelimFilesToRemove": "*.bak",
}
QUEUE = {
    "minProcessors": "1", "maxProcessors": "128", "runLimit": "2880", "memLimit": "4000",
    "scratchLimit": "7", "defProcessors": "8", "defRun": "60", "defMemory": "1000",
    "defScratch": "9", "memUnits": "MB", "requestLines": "#SBATCH --constraint=gpu",
    "gpuTypes": "v100 a100", "maxGpus": "2", "gpuRequest": "--gpus={type}:{n},x|y%",
}


def configText(values):
    out = ""
    for key, value in values.items():
        out += "%s {\n%s\n}\n" % (key, value) if "\n" in value else "%s: %s\n" % (key, value)
    return out


class Site:
    """An installation, and a user with or without the machine."""

    def __init__(self, tmp, build, name, registered, extra=None):
        self.home = os.path.join(tmp, name, "home")
        self.prefs = os.path.join(tmp, name, "user", ".ECCE")
        os.makedirs(self.prefs)
        os.makedirs(os.path.join(self.home, "siteconfig"))
        for d in ("scripts", "data"):
            os.symlink(os.path.join(REPO, d), os.path.join(self.home, d))
        for f in ("QueueManagers", "submit.site"):
            shutil.copy(os.path.join(REPO, "siteconfig", f),
                        os.path.join(self.home, "siteconfig", f))
        write(os.path.join(self.home, "siteconfig", "Machines"), "")
        write(os.path.join(self.home, "siteconfig", "Queues"), "Queues:\n")
        if registered:
            write(os.path.join(self.prefs, "MyMachines"), MACHINES)
            write(os.path.join(self.prefs, "Queues"),
                  "Queues: cluster\n\ncluster|queueMgrName:    Slurm\n"
                  "cluster|queueMgrVersion: 2.0~\ncluster|prefFile:        cluster.Q\n")
            write(os.path.join(self.prefs, "cluster.Q"), "Queues:    batch\n\n" +
                  "".join("batch|%s: %s\n" % kv for kv in QUEUE.items()))
            write(os.path.join(self.prefs, "CONFIG.cluster"), configText(dict(CONFIG, **(extra or {}))))
        self.env = dict(os.environ, ECCE_HOME=self.home,
                        ECCE_REALUSERHOME=os.path.dirname(self.prefs))
        for k in ("ECCE_REMOTE_SERVER", "ECCE_SITECONFIG_DIRS"):
            self.env.pop(k, None)
        self.build = build

    def run(self, tool, *args):
        return subprocess.run([os.path.join(self.build, tool)] + list(args), env=self.env,
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)

    def config(self):
        out = {}
        for line in self.run("configdump", "cluster").stdout.splitlines():
            if ": " in line:
                k, v = line.split(": ", 1)
                out[k] = v.replace("\\n", "\n")
        return out

    def queue(self):
        return dict((line.split(" ", 1) + [""])[:2] for line in
                    self.run("sharedconfig", "-queue", "cluster", "batch").stdout.splitlines())


def roundtrip(tmp, build):
    path = os.path.join(tmp, "course.json")
    teacher = Site(tmp, build, "teacher", True)
    r = teacher.run("sharedconfig", "-save", path, "tteacher", "proj42",
                    "/proj/proj42/tteacher/ecce")
    check(r.returncode == 0 and "LEFT OUT" not in r.stdout, "the machine is saved: %s" % r.stdout[-300:])
    raw = json.load(open(path))
    r = teacher.run("configdump", "cluster")
    machine = raw["computeResources"][0]
    check(raw["version"] == 3 and {s["name"].lower() for s in machine["settings"]} <= FIRST,
          "an older ECCE finds only what it takes under settings")
    check(machine["runDirectory"] == "/proj/PROJECT/USER/ecce",
          "the run directory has words for user and project: %s" % machine.get("runDirectory"))

    student = Site(tmp, build, "student", False)
    r = student.run("sharedconfig", "-load", path, "merge")
    check(r.returncode == 0, "a user without machines loads it: %s" % r.stdout[-300:])
    got = student.config()
    for key, value in CONFIG.items():
        check(got.get(key.lower()) == value, "%s arrives (%r)" % (key, got.get(key.lower())))
    queue = student.queue()
    for key, value in QUEUE.items():
        check(queue.get(key) == value, "the queue's %s arrives (%r)" % (key, queue.get(key)))

    # An older file says nothing of the new settings: they stay, in both modes.
    old = json.loads(json.dumps(raw))
    del old["revision"]
    for m in old["computeResources"]:
        m.pop("moreSettings"), m.pop("runDirectory")
        for c in m["codes"]:
            c.pop("moreSettings", None)
        for q in m["queues"]:
            for k in ("maxGpus", "gpuTypes", "gpuRequest"):
                q.pop(k)
    oldpath = os.path.join(tmp, "old.json")
    json.dump(old, open(oldpath, "w"))
    for mode in ("merge", "replace"):
        r = student.run("sharedconfig", "-load", oldpath, mode)
        check(r.returncode == 0 and student.config().get("excludenodes") == CONFIG["excludeNodes"]
              and student.queue().get("maxGpus") == "2",
              "an older file loads (%s) and leaves the GPUs and excluded nodes" % mode)

    # A file of a newer ECCE: an unknown setting is passed over, a newer
    # version is refused in words.
    new = json.loads(json.dumps(raw))
    new["revision"] = 99
    new["computeResources"][0]["moreSettings"] = [{"name": "notYetKnown", "value": "1"}]
    new["computeResources"][0]["codes"][0]["moreSettings"] = [{"name": "Later", "value": "1"}]
    newpath = os.path.join(tmp, "new.json")
    json.dump(new, open(newpath, "w"))
    r = student.run("sharedconfig", "-load", newpath, "replace")
    check(r.returncode == 0, "a file with settings from a newer ECCE loads: %s" % r.stdout[-200:])
    text = open(os.path.join(student.prefs, "CONFIG.cluster")).read()
    check("excludeNodes" not in text and "Slurm" not in text,
          "Replace removes what a full file does not have, without 'key: -'")
    new["version"] = 4
    json.dump(new, open(newpath, "w"))
    r = student.run("sharedconfig", "-load", newpath, "merge")
    check(r.returncode != 0 and "newer ECCE" in r.stdout, "a newer version is refused in words")


def secrets(tmp, build):
    path = os.path.join(tmp, "secret.json")
    extra = {
        "setup": "export API_TOKEN=abc123xyz", "wrapup": "cp x /home/localname/keep",
        "Slurm": "#SBATCH -J $name\n#SBATCH -A proj42\n#SBATCH --mail-user=tteacher@example.org\n"
                 "#SBATCH --account=$account",
        "GROMACSPseudoDir": "/home/tteacher/pseudo",
        "GROMACS_setup": "login --password hunter2", "excludeNodes": "n1",
        "GROMACS_wrapup": "-----BEGIN OPENSSH PRIVATE KEY-----\nabc123xyz",
    }
    site = Site(tmp, build, "secret", True, extra)
    r = site.run("sharedconfig", "-save", path, "tteacher", "proj42", "/proj/proj42/tteacher/ecce")
    check(r.returncode == 0, "a machine with secrets is saved without them: %s" % r.stdout[-200:])
    text = open(path).read() if os.path.exists(path) else ""
    for word in ("abc123xyz", "hunter2", "tteacher", "proj42", "localname", "PRIVATE KEY"):
        check(text and word not in text, "not in the file: %s" % word)
    check(r.stdout.count("LEFT OUT") == 7, "each left out is named: %s" % r.stdout)
    check("--account=$account" in text and "n1" in text, "what is nobody's own is kept")

    # Other spellings, places and queue managers; another machine's project.
    extra = {
        "Slurm": "\n".join([
            "#SBATCH -J $name", "#SBATCH -N 1 -A zz1", "#BSUB -P zz2", "#PBS -P zz3",
            "#SBATCH --comment=other7", "#SBATCH -a 1-3", "#SBATCH -p batch",
            "#SBATCH -A $account", "#PBS -W group_list=zz4", "#PBS -M zz5@example.org"]),
        "setup": "export A=/work/Proj42-x", "wrapup": "cp x /work/TTeacher_runs",
        "libPath": "/opt/hannah-tteachers", "GROMACSModules": "GCC/13 proj42/tools",
        "GROMACS_setup": "ssh-add ~/keys/zz6.pem", "GROMACS_wrapup": "curl -H 'x: ghp_zz7abcdefghijklmnopqrstuvwxyz0123456789'",
        "excludeNodes": "n1",
    }
    site = Site(tmp, build, "secret2", True, extra)
    r = site.run("sharedconfig", "-save", path, "tteacher", "proj42", "/work/Other7/TTeacher", "other7")
    check(r.returncode == 0, "saved: %s" % r.stdout[-200:])
    text = open(path).read()
    for word in ["zz%d" % i for i in range(1, 8)] + ["other7", "proj42", "tteacher\"", "tteacher_"]:
        check(word not in text.lower(), "not in the file: %s" % word)
    for word in ("-a 1-3", "-p batch", "-A $account", "/opt/hannah-tteachers", "GCC/13"):
        check(word in text, "kept: %s" % word)
    check("GROMACS, a module" in r.stdout and "cluster: run directory" in r.stdout,
          "a module and the run directory are named: %s" % r.stdout)


def fill(build):
    def f(*a):
        return subprocess.run([os.path.join(build, "sharedconfig"), "-fill"] + list(a),
                              stdout=subprocess.PIPE, text=True).stdout.strip()
    p = "/proj/PROJECT/USER/ecce"
    check(f(p, "anna", "p7") == "/proj/p7/anna/ecce", "the pattern is filled")
    check(f(p, "", "p7") == "" and f(p, "anna", "") == "", "no path while a word is missing")
    check(f("/scratch/USERS/x", "anna", "") == "/scratch/USERS/x", "USERS is not USER")
    check(f("/scratch/user/x", "", "") == "/scratch/user/x", "a folder user is not USER")
    check(f("/p/PROJECT-x/USER", "PROJECT", "p7") == "/p/p7-x/PROJECT", "each word is filled once")


def personal(tmp, build):
    """What the file leaves to the person: asked, filled in, stored, missing."""
    path = os.path.join(tmp, "two.json")
    teacher = Site(tmp, build, "teacher2", True)
    write(os.path.join(teacher.prefs, "MyMachines"),
          MACHINES + MACHINES.replace("cluster\t", "gpu\t", 1))
    teacher.run("sharedconfig", "-save", path, "tteacher", "proj42", "/proj/proj42/tteacher/ecce")

    def ask(name, *answers, **kw):
        student = Site(tmp, build, name, False)
        student.env["USER"] = student.env["LOGNAME"] = "localname"
        r = student.run("sharedconfig", "-load", path, "merge")
        if kw.get("prefs"):
            write(os.path.join(student.prefs, "MachPrefs"), kw["prefs"])
        r = student.run("sharedconfig", "-answers", path, *answers)
        check(r.returncode == 0, "%s: %s" % (name, r.stdout[-300:]))
        return student, [l for l in r.stdout.splitlines()
                         if l.split(" ")[0] in ("ASK", "STORED", "MISSING")]

    student, got = ask("nothing")
    check("ASK cluster||||project" in got and "ASK gpu||||project" in got,
          "a new user is asked, and the local name is not assumed: %s" % got)
    check("STORED cluster|||" in got and "STORED gpu|||" in got, "empty stays empty: %s" % got)
    check("MISSING cluster: user name, project, run directory" in got, "what is missing is named: %s" % got)

    student, got = ask("one", "cluster.user=anna", "cluster.project=p7")
    check("STORED cluster|anna|p7|/proj/p7/anna/ecce" in got and "STORED gpu|||" in got,
          "the pattern is filled in, the other machine is left alone: %s" % got)
    check(not any(l.startswith("MISSING cluster") for l in got), "nothing is missing there: %s" % got)

    student, got = ask("noproject", "cluster.user=anna")
    check("STORED cluster|anna||" in got and "MISSING cluster: project, run directory" in got,
          "no path with a word of the pattern in it: %s" % got)

    student, got = ask("shared", "cluster.user=anna", "cluster.project=p7", "cluster.share=")
    check("STORED gpu|anna|p7|/proj/p7/anna/ecce" in got, "one set of answers for the host: %s" % got)

    student, got = ask("typed", "cluster.dir=/home/a|b/x ", "cluster.user=anna", "cluster.project=p7")
    check("STORED cluster|anna|p7|/home/ab/x" in got, "a typed directory stays: %s" % got)

    student, got = ask("known", prefs="cluster:\tanna|ssh||/work/anna||p1|\ngpu:\tbo|ssh||||p2|\n")
    check("ASK cluster|anna|p1|/work/anna|" in "\n".join(got) and any(l.startswith("ASK gpu|bo|p2|") for l in got),
          "what is stored is shown: %s" % got)

    student, got = ask("inuse", "known")
    names = {l.split("|")[1] for l in got if not l.startswith("MISSING")}
    check(len(names) == 1 and "" not in names,
          "a machine that was there keeps the name in use: %s" % got)

    raw = json.load(open(path))
    raw["computeResources"][0]["runDirectory"] = "/scratch/USER"
    raw["computeResources"][0]["allocationAccounts"] = 0
    first = raw["computeResources"][0]["name"]
    write(path, json.dumps(raw))
    student, got = ask("plain", first + ".user=anna")
    check("STORED %s|anna||/scratch/anna" % first in got and
          not any(l.startswith("MISSING " + first) for l in got) and "ASK %s||||" % first in got,
          "a machine without projects does not ask for one: %s" % got)


def kept(tmp, build):
    """All or nothing; and what Merge leaves alone."""
    path = os.path.join(tmp, "whole.json")
    teacher = Site(tmp, build, "teacher3", True)
    teacher.run("sharedconfig", "-save", path, "tteacher", "proj42", "")
    raw = json.load(open(path))
    one = raw["computeResources"][0]
    gpu = json.loads(json.dumps(one))
    gpu["name"] = "gpu"
    raw["computeResources"].append(gpu)
    raw["computeResources"][0]["processors"] = 77

    def files(site):
        return {f: open(os.path.join(site.prefs, f), "rb").read()
                for f in os.listdir(site.prefs) if os.path.isfile(os.path.join(site.prefs, f))}

    user = Site(tmp, build, "whole", True)
    before = files(user)
    bad = json.loads(json.dumps(raw))
    bad["computeResources"][1]["codes"][0]["command"] = "a\n}\nb"
    write(path, json.dumps(bad))
    r = user.run("sharedconfig", "-load", path, "merge")
    check(r.returncode != 0 and files(user) == before,
          "a bad value in the second machine leaves every file: %s" % r.stdout[-200:])
    write(path, json.dumps(raw))
    os.symlink(os.path.join(tmp, "no", "such"), os.path.join(user.prefs, "gpu.Q"))
    r = user.run("sharedconfig", "-load", path, "merge")
    check(r.returncode != 0 and "No machine was changed" in r.stdout and files(user) == before,
          "a file that can't be written puts the others back: %s" % r.stdout[-300:])
    os.unlink(os.path.join(user.prefs, "gpu.Q"))

    for mode in ("merge", "none", "replace"):
        user = Site(tmp, build, "queues-" + mode, True)
        lines = "".join("own|%s: %s\n" % kv for kv in dict(QUEUE, maxProcessors="64").items())
        with open(os.path.join(user.prefs, "cluster.Q")) as f:
            text = f.read()
        write(os.path.join(user.prefs, "cluster.Q"),
              text.replace("Queues:    batch", "Queues:    batch own") + lines)
        write(os.path.join(user.prefs, "MyMachines"), MACHINES.replace(":GROMACS", ":GROMACS:ORCA"))
        new = json.loads(json.dumps(raw))
        new["computeResources"] = [new["computeResources"][0]]
        if mode == "none":
            new["computeResources"][0].update(queueManager="None", queues=[])
        write(path, json.dumps(new))
        r = user.run("sharedconfig", "-load", path, "replace" if mode == "replace" else "merge")
        own = user.run("sharedconfig", "-queue", "cluster", "own").stdout
        codes = open(os.path.join(user.prefs, "MyMachines")).read()
        stays = mode != "replace"
        check(r.returncode == 0 and "77" in codes, "%s: loaded: %s" % (mode, r.stdout[-200:]))
        check(("maxProcessors 64" in own and "maxGpus 2" in own and
               "gpuRequest " + QUEUE["gpuRequest"] in own) == stays,
              "%s: the queue the file does not name: %s" % (mode, own[-300:]))
        check((":ORCA" in codes) == stays, "%s: the code the file does not name" % mode)
        check(user.queue().get("maxProcessors") == "128", "%s: the other queue" % mode)


def words():
    """The window says machines, and one line each on Merge and Replace."""
    text = source("src", "wxgui", "wxdialogs", "GlobalPrefs.C")
    check("ompute resource" not in text, "no 'compute resources' in Preferences")
    text = source("src", "wxgui", "wxdialogs", "ConfigurationReviewDialog.C")
    check('_("Merge: ' in text and '"Replace: ' in text, "Merge and Replace are explained")


def main():
    ap = argparse.ArgumentParser()
    buildtree.add_argument(ap)
    build = buildtree.find(ap.parse_args().build)
    tool = os.path.join(build or "", buildtree.exe("sharedconfig"))
    if not build or not os.path.exists(tool):
        print("SKIP: no sharedconfig")
        return 77
    compare(tool)
    words()
    fill(build)
    tmp = tempfile.mkdtemp(prefix="ecce-profile-")
    try:
        roundtrip(tmp, build)
        secrets(tmp, build)
        personal(tmp, build)
        kept(tmp, build)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print("%d failure(s)" % len(failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
