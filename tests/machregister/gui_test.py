#!/usr/bin/env python3
"""
Register Machines driven through its real window under Xvfb.

    gui_test.py --build <build dir> [--snapshots <dir>]

The window is driven by its test hook (ECCE_MACHREG_SCRIPT, see
src/apps/machregister/WxMachineRegisterScript.H): the commands call the same
handlers the buttons call, no synthetic X input.  Each scenario gets a private
ECCE_HOME (a copy of siteconfig/ plus a few fixtures) and a private home, runs
a script, and then the files are read back here, independently of the app.

--snapshots writes one PNG per tab of a fixture machine and exits.
SKIPs (77) without Xvfb or the machregister binary.
"""

import argparse
import difflib
import glob
import hashlib
import os
import re
import shutil
import stat
import subprocess
import time
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(REPO, "tests", "apps"))

passed = failed = 0


def check(cond, what):
    global passed, failed
    if cond:
        passed += 1
        print("  ok    " + what)
    else:
        failed += 1
        print("  FAIL  " + what)


def write(path, text, mode=None):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as f:
        f.write(text)
    if mode is not None:
        os.chmod(path, mode)


def read(path):
    with open(path) as f:
        return f.read()


def digest(root):
    h = hashlib.sha256()
    for d, _, files in sorted(os.walk(root)):
        for n in sorted(files):
            p = os.path.join(d, n)
            h.update(p.encode())
            h.update(open(p, "rb").read())
    return h.hexdigest()


def registration(ue):
    """What registration writes under ~/.ECCE (the app's own startup files,
    EcceGlobal and MyAppColors, are not part of it)."""
    h = hashlib.sha256()
    for n in sorted(os.listdir(ue)):
        if n in ("MyMachines", "Queues") or n.startswith("CONFIG.") \
                or n.endswith(".Q"):
            h.update(n.encode() + read(os.path.join(ue, n)).encode())
    return h.hexdigest()


def keys(path):
    """key -> value of a one-line-per-key CONFIG file, lower-cased keys."""
    out = {}
    for line in read(path).splitlines():
        if line.strip() and not line.lstrip().startswith("#"):
            k, _, v = line.partition(":")
            out[k.strip().lower()] = v.strip()
    return out


def machines(path):
    """name -> fields of a Machines/MyMachines file."""
    out = {}
    if os.path.exists(path):
        for line in read(path).splitlines():
            if line.strip() and not line.startswith("#"):
                f = line.split("\t")
                out[f[0]] = f
    return out


SITE_CLUSTER = ("cluster\tcluster.example.org\tLinux\tx86_64\tZen4\t256:4\tssh\t"
                ":NWChem\tMN:RD:SD:UN:PW:Q\n")
MINE = ("mine\tmine.example.org\tLinux\tx86_64\tZen4\t4:1\tssh\t:NWChem\t"
        "MN:RD:SD:UN:PW\n")


PNGS = None


class Env:
    """A private ECCE_HOME and home directory with the fixtures."""

    def __init__(self, tmp, name, remote=False):
        self.root = os.path.join(tmp, name)
        self.home = os.path.join(self.root, "home")
        self.user = os.path.join(self.root, "user")
        self.sc = os.path.join(self.home, "siteconfig")
        self.ue = os.path.join(self.user, ".ECCE")
        os.makedirs(self.ue)
        os.makedirs(os.path.join(self.home, "data"))
        for d in os.listdir(REPO):
            if d in ("scripts", "etc", "share"):
                os.symlink(os.path.join(REPO, d), os.path.join(self.home, d))
        os.symlink(os.path.join(REPO, "data", "client"),
                   os.path.join(self.home, "data", "client"))
        shutil.copytree(os.path.join(REPO, "siteconfig"), self.sc)
        write(os.path.join(self.sc, "Machines"),
              read(os.path.join(self.sc, "Machines")) + SITE_CLUSTER)
        write(os.path.join(self.sc, "Queues"),
              read(os.path.join(self.sc, "Queues")).replace(
                  "Queues: localhost dummy", "Queues: localhost dummy cluster")
              + "\ncluster|queueMgrName: Slurm\ncluster|prefFile: cluster.Q\n")
        write(os.path.join(self.sc, "cluster.Q"),
              "Queues: short long\n\n"
              "short|minProcessors: 1\nshort|maxProcessors: 64\n"
              "short|runLimit: 60\nshort|memLimit: 128000\n"
              "long|minProcessors: 1\nlong|maxProcessors: 256\n"
              "long|runLimit: 2880\nlong|memLimit: 512000\n")
        write(os.path.join(self.sc, "CONFIG.cluster"),
              "# the site's cluster\nNWChem: /site/nwchem\npythonPath: /site/python\n"
              "shell: tcsh\nsourceFile: /site/modules.sh\n"
              "qmgrPath: /site/slurm/bin\nnoRemoteAccess: yes\n"
              "checkScratch: no\nfrontendBypass: .site.org\n", mode=0o644)
        # only gensub reads a vendor file; the C++ view must not show it
        write(os.path.join(self.sc, "CONFIG.Linux"), "libPath: /vendor/lib\n")
        if remote:
            # a -remote client's published copy of the server's DataServers
            write(os.path.join(self.sc, "RemoteServer", "DataServers"),
                  read(os.path.join(self.sc, "DataServers")))
        write(os.path.join(self.ue, "MyMachines"), MINE)
        write(os.path.join(self.ue, "CONFIG.mine"),
              "nwchem: /opt/nwchem\n# written by hand\nfoo: bar\n")

    def env(self, display, extra=None):
        e = display.env()
        e.update(ECCE_HOME=self.home, ECCE_REALUSERHOME=self.user,
                 HOME=self.user, ECCE_MACHREG_SCRIPT=os.path.join(
                     self.root, "script"))
        e.pop("ECCE_REMOTE_SERVER", None)
        e.setdefault("ECCE_REALUSER", "tester")   # the wrappers always set it
        if e.get("ECCE_PACK_DIRS"):
            e["ECCE_PACK_DIRS"] = self.packLayers(e["ECCE_PACK_DIRS"])
        e.update(extra or {})
        return e

    def packLayers(self, dirs):
        """The build's packs laid out as an install has them: those that come
        with ECCE in the shipped layer, the rest in the user's.  The fixture
        puts all in one folder, where each would count as installed by hand
        and be listed without a tick (CodeChoice), GROMACS included."""
        base = os.path.join(self.root, "packs")
        layers = [os.path.join(base, n) for n in ("user", "system", "shipped")]
        if not os.path.isdir(base):
            with open(os.path.join(REPO, "packs", "preinstalled.txt")) as f:
                shipped = {l.strip() for l in f if l.strip() and not l.startswith("#")}
            for d in layers:
                os.makedirs(d)
            for src in [d for d in dirs.split(os.pathsep) if os.path.isdir(d)]:
                for name in os.listdir(src):
                    dest = os.path.join(layers[2] if name in shipped else layers[0], name)
                    if not name.startswith(".") and not os.path.lexists(dest):
                        os.symlink(os.path.join(src, name), dest)
        return os.pathsep.join(layers)


#  Codes that are offered only while their pack is installed (#475); a flag-ON
#  build runs the tests with its packs in ECCE_PACK_DIRS.
PACK_CODES = {"LAMMPS": "LAMMPS", "Psi4": "Psi4", "OpenMolcas": "OpenMolcas", "GPAW": "GPAW"}


def withPackCodes(script):
    """The expected code lists with the installed packs' codes in their
    places: after the codes in use (marked *), by name."""
    dirs = [d for d in os.environ.get("ECCE_PACK_DIRS", "").split(os.pathsep) if d]
    extra = [code for pack, code in PACK_CODES.items()
             if any(os.path.isdir(os.path.join(d, pack)) for d in dirs)]

    def full(m):
        codes = m.group(2).split(",")
        used = [c for c in codes if c.endswith("*")]
        rest = sorted([c for c in codes if c not in used] + extra, key=str.lower)
        return m.group(1) + ",".join(used + rest) + "'"
    return re.sub(r"(?m)^(expect field code:list ')([^']*)'", full, script) if extra else script


def run(display, build, env, script, args=(), extra=None, timeout=240):
    write(os.path.join(env.root, "script"), withPackCodes(script))
    t0 = time.time()
    first = (script.strip().splitlines() or [""])[0]
    try:
        p = subprocess.run([os.path.join(build, "machregister")] + list(args),
                           env=env.env(display, extra), cwd=env.root,
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                           text=True, timeout=timeout)
    except subprocess.TimeoutExpired:
        print("  [run TIMEOUT %ds] %s" % (timeout, first), flush=True)
        raise
    print("  [run %.1fs] %s" % (time.time() - t0, first), flush=True)
    return p


def clean(p, what, done=True):
    """No FAIL lines from the hook, and (normally) the script ran to the end."""
    fails = [l for l in p.stdout.splitlines() if "FAIL" in l]
    check(not fails and (not done or "script done failures=0" in p.stdout),
          what + (": " + "; ".join(fails[:3]) if fails else
                  "" if "script done" in p.stdout or not done else
                  ": did not finish\n" + p.stdout[-800:]))
    if fails:
        #  Which command went wrong, and what the program said around it.
        lines = p.stdout.splitlines()
        at = lines.index(fails[0])
        print("\n".join("      | " + l for l in lines[max(0, at - 15):at + 5]))


def user_mode(tmp, display, build):
    print("user mode, own machine")
    e = Env(tmp, "own")
    p = run(display, build, e, """
select mine
expect field name mine
expect field code:nwchem /opt/nwchem
expect dirty 0
expect save-enabled 1
expect title-star 0
expect delete-enabled 1
expect list mine yours
expect list cluster site
set code:orca /opt/orca
expect dirty 1
expect save-enabled 1
expect title-star 1
set code:orca ''
expect dirty 0
expect save-enabled 1
expect title-star 0
set code:orca /opt/orca
set pythonpath '/p+a&t=h%x y'
set vendor Acme
save
expect dirty 0
expect save-enabled 0
expect title-star 0
expect field pythonpath '/p+a&t=h%x y'
quit
""")
    clean(p, "own machine: edit, revert, save")
    check("binary=%s" % os.path.join(build, "machregister") in p.stdout,
          "the hook reports the binary under test")
    cfg = keys(os.path.join(e.ue, "CONFIG.mine"))
    check(cfg.get("orca") == "/opt/orca" and cfg.get("nwchem") == "/opt/nwchem"
          and cfg.get("pythonpath") == "/p+a&t=h%x y" and cfg.get("foo") == "bar",
          "CONFIG.mine has the new keys, the old ones and the hand-written one: %r"
          % cfg)
    check("# written by hand" in read(os.path.join(e.ue, "CONFIG.mine")),
          "comments in CONFIG.mine are kept")
    m = machines(os.path.join(e.ue, "MyMachines")).get("mine", [])
    check(len(m) > 7 and m[2] == "Acme" and ":ORCA" in m[7] and ":NWChem" in m[7],
          "MyMachines line has the vendor and both codes: %r" % m)
    check(os.stat(os.path.join(e.ue, "CONFIG.mine")).st_mode & stat.S_IWUSR,
          "the user's CONFIG file stays writable")

    # Close with unsaved changes: cancel keeps the window, discard writes nothing
    before = digest(e.ue)
    p = run(display, build, e, """
select mine
set vendor Other
expect dirty 1
answer cancel
close
wait 300
expect dirty 1
expect field vendor Other
answer no
close
wait 2000
""")
    clean(p, "close with unsaved changes: cancel stays, discard leaves", False)
    check("Save changes to 'mine'" in p.stdout, "the prompt names the machine")
    check(digest(e.ue) == before, "discarding writes nothing")

    # switching machine asks too, and a queue form edit counts as unsaved
    p = run(display, build, e, """
select mine
set vendor Other
answer cancel
select cluster
expect field name mine
answer no
select cluster
expect field name cluster
expect dirty 0
set vendor Linux
set vendor Linux
quit
""")
    clean(p, "switching machine asks about unsaved changes")

    # a new machine, with queues; Q9
    e = Env(tmp, "new")
    p = run(display, build, e, """
select mine
new
expect dirty 0
set fullname newhost.example.org
expect field name newhost
expect save-enabled 1
set qmgr Slurm
tab queues
set q-name short
set q-maxprocs 64
set q-maxwall 0.5
expect field q-maxwall 0.5
set q-maxmem 8
expect label queue-apply 'Add Queue'
queue-apply
expect label queue-apply 'Update Queue'
set q-name long
set q-maxprocs 128
answer yes
save
expect dirty 0
expect list newhost yours
quit
""")
    clean(p, "new machine with two queues, the second applied at Save")
    q = read(os.path.join(e.ue, "newhost.Q"))
    check("short" in q and "long" in q and "maxProcessors:" in q,
          "newhost.Q lists both queues")
    check("short|runLimit:" in q and "30" in q.split("short|runLimit:")[1].split("\n")[0],
          "0.5 h of wall time is stored as 30 minutes")
    check("newhost|queueMgrName:" in read(os.path.join(e.ue, "Queues")),
          "the user's Queues file names the queue manager")
    check("newhost" in machines(os.path.join(e.ue, "MyMachines")),
          "newhost is in MyMachines")

    # Save with the queue form discarded
    e = Env(tmp, "q9")
    p = run(display, build, e, """
select cluster
tab queues
set q-maxprocs 99
expect dirty 1
set vendor Linux2
answer no
save
quit
""")
    clean(p, "an unapplied queue form is discarded on request")
    m = machines(os.path.join(e.ue, "MyMachines")).get("cluster", [])
    q = os.path.join(e.ue, "cluster.Q")
    check(len(m) > 2 and m[2] == "Linux2" and ("99" not in read(q)
          if os.path.exists(q) else True), "the discarded queue edit is not written")


def queue_defaults(tmp, display, build):
    print("queues tab: defaults the Launcher reads")
    e = Env(tmp, "qdefaults")
    p = run(display, build, e, """
select cluster
tab queues
set queue short
expect field q-defprocs 0
expect column q-maxgpus q-maxmem
set q-defprocs 4
set q-defwall 0.5
set q-defmem 8
set q-defscratch 2
set q-request '#SBATCH --constraint=zen4, a|b'
set q-maxgpus 4
set q-gputypes 'v100, h100'
set q-gpurequest '--gres=gpu:{type}:{n}'
expect label queue-apply 'Update Queue'
queue-apply
set queue long
set q-defprocs 16
set q-defmem 32
queue-apply
expect save-enabled 1
save
expect dirty 0
quit
""")
    clean(p, "defaults of two queues entered and saved")
    q = read(os.path.join(e.ue, "cluster.Q"))
    qk = keys(os.path.join(e.ue, "cluster.Q"))
    want = {"short|defprocessors": "4", "short|defrun": "30",
            "short|defmemory": "8000", "short|defscratch": "2000",
            "long|defprocessors": "16", "long|defmemory": "32000"}
    check(all(qk.get(k) == v for k, v in want.items()),
          "cluster.Q holds the defaults in the Launcher's units "
          "(minutes, MB): %r" % {k: qk.get(k) for k in want})
    check(qk.get("short|requestlines") == "#SBATCH --constraint=zen4, a|b"
          and "long|requestlines" not in qk,
          "per-queue request lines are stored in the .Q file, commas and bars intact: %r"
          % qk.get("short|requestlines"))
    check(qk.get("short|maxgpus") == "4" and qk.get("short|gputypes") == "v100 h100"
          and qk.get("short|gpurequest") == "--gres=gpu:{type}:{n}"
          and "long|maxgpus" not in qk,
          "per-queue GPUs (#526) are stored in the .Q file: %r"
          % {k: qk.get(k) for k in ("short|maxgpus", "short|gputypes", "short|gpurequest")})
    check("long|defrun" not in qk and "long|defscratch" not in qk,
          "an unset default (0) writes no line")
    check(qk.get("short|runlimit") == "60" and qk.get("short|memlimit") == "128000",
          "the limits next to them are unchanged")

    # the same values come back, and nothing is changed by looking
    before = registration(e.ue)
    p = run(display, build, e, """
select cluster
tab queues
set queue short
expect field q-defprocs 4
expect field q-defwall 0.5
expect field q-defmem 8
expect field q-defscratch 2
expect field q-request '#SBATCH --constraint=zen4, a|b'
set queue long
expect field q-request ''
expect field q-defprocs 16
expect field q-defwall 0
expect field q-defmem 32
expect dirty 0
quit
""")
    clean(p, "the defaults round trip")
    check(registration(e.ue) == before, "reading changes no file")

    # a hand-written hh:mm:ss default shows as hours and is saved in minutes;
    # memUnits, which the form does not manage, stays
    write(os.path.join(e.ue, "cluster.Q"),
          "Queues: short\nshort|maxProcessors: 64\nshort|defRun: 1:00:00\n"
          "short|memUnits: MB\n")
    p = run(display, build, e, """
select cluster
tab queues
set queue short
expect field q-defwall 1
set q-defprocs 2
queue-apply
save
quit
""")
    clean(p, "a defRun written as H:MM shows as hours")
    qk = keys(os.path.join(e.ue, "cluster.Q"))
    check(qk.get("short|defrun") == "60" and qk.get("short|defprocessors") == "2"
          and qk.get("short|memunits") == "MB",
          "saved in minutes; memUnits, which the form does not manage, is kept: %r"
          % qk)

    # validation: the default lies within [min, max]
    e = Env(tmp, "qvalidate")
    for what, lines, text in (
            ("above the maximum processors",
             "set q-defprocs 100", "default number of processors"),
            ("below the minimum processors",
             "set q-minprocs 2\nset q-defprocs 1", "default number of processors"),
            ("above the maximum wall time",
             "set q-defwall 2", "default wall time"),
            ("above the maximum memory",
             "set q-defmem 200", "default memory")):
        p = run(display, build, e, """
select cluster
tab queues
set queue short
%s
queue-apply
expect message '%s'
expect label queue-apply 'Update Queue'
quit
""" % (lines, text))
        clean(p, "a default %s is refused" % what)
    check(not os.path.exists(os.path.join(e.ue, "cluster.Q")),
          "a refused default changes no file")
    # 0 means none, so it is always allowed; a limit of 0 bounds nothing
    p = run(display, build, e, """
select cluster
tab queues
set queue short
set q-maxmem 0
set q-defmem 500
set q-defprocs 0
queue-apply
save
quit
""")
    clean(p, "a default is not bounded by a limit of 0 (no limit)")
    qk = keys(os.path.join(e.ue, "cluster.Q"))
    check(qk.get("short|defmemory") == "500000" and qk.get("short|memlimit") == "0"
          and "short|defprocessors" not in qk,
          "saved: memory limit 0, default 500 GB, default processors none: %r" % qk)


def excluded_nodes(tmp, display, build):
    print("Excluded nodes (#1401)")
    e = Env(tmp, "exclude")
    row = ("%s\t%s.example.org\tLinux\tx86_64\tZen4\t4:1\tssh\t:NWChem\t"
           "MN:RD:SD:UN:PW:Q:TL\n")
    write(os.path.join(e.ue, "MyMachines"),
          row % ("slu", "slu") + row % ("pbm", "pbm"))
    write(os.path.join(e.ue, "Queues"),
          "Queues: slu pbm\n\nslu|queueMgrName: Slurm\nslu|prefFile: slu.Q\n"
          "pbm|queueMgrName: PBS\npbm|prefFile: pbm.Q\n")
    for m in ("slu", "pbm"):
        write(os.path.join(e.ue, "CONFIG." + m), "nwchem: /opt/nwchem\n")
        write(os.path.join(e.ue, m + ".Q"),
              "Queues: short\n\nshort|minProcessors: 1\n"
              "short|maxProcessors: 64\nshort|runLimit: 60\n")
    cfg = os.path.join(e.ue, "CONFIG.slu")
    p = run(display, build, e, """
select slu
tab job
expect enabled excludenodes 1
expect field excludenodes ''
expect contains excludenodes:note 'a range is cn[101-104]'
set excludenodes 'cn1 --account=other'
save
expect message 'must be node names separated by commas'
expect dirty 1
set excludenodes 'cn[101-104],cn200'
save
expect dirty 0
expect label tag:excludenodes 'your value'
%s
quit
""" % ("shot %s/exclude-slurm.png" % PNGS if PNGS else ""))
    clean(p, "Slurm: a bad list is refused at Save, a good one is saved")
    check("excludeNodes: cn[101-104],cn200\n" in read(cfg) and
          "--account" not in read(cfg), "CONFIG.slu has the list")
    p = run(display, build, e, """
select pbm
tab job
expect enabled excludenodes 0
expect contains excludenodes:note 'Used with Slurm only: PBS has no request for it'
%s
select slu
expect field excludenodes 'cn[101-104],cn200'
tab queues
set qmgr LSF
tab job
expect enabled excludenodes 0
expect contains excludenodes:note 'LSF has no request'
quit
""" % ("shot %s/exclude-pbs.png" % PNGS if PNGS else ""))
    clean(p, "greyed out with a note for another queue manager")

    #  Registering the machine again keeps the list.
    p = run(display, build, e, """
select slu
tab machine
set procs 8
save
expect dirty 0
quit
""")
    clean(p, "saved again with more processors")
    check("excludeNodes: cn[101-104],cn200\n" in read(cfg), "the list is still there")


def slurm_time_limit_warning(tmp, display, build):
    print("Slurm machine without the time-limit capability warns")
    e = Env(tmp, "tlwarn")
    #  A Slurm machine with no run limit on any queue has no TL capability;
    #  the second machine has one, so it does pass a time limit.
    write(os.path.join(e.ue, "MyMachines"),
          "notl\tnotl.example.org\tLinux\tx86_64\tZen4\t4:1\tssh\t:NWChem\t"
          "MN:RD:SD:UN:PW:Q\n"
          "withtl\twithtl.example.org\tLinux\tx86_64\tZen4\t4:1\tssh\t:NWChem\t"
          "MN:RD:SD:UN:PW:Q\n")
    write(os.path.join(e.ue, "CONFIG.notl"), "nwchem: /opt/nwchem\n")
    write(os.path.join(e.ue, "CONFIG.withtl"), "nwchem: /opt/nwchem\n")
    write(os.path.join(e.ue, "Queues"),
          "Queues: notl withtl\n\n"
          "notl|queueMgrName: Slurm\nnotl|prefFile: notl.Q\n"
          "withtl|queueMgrName: Slurm\nwithtl|prefFile: withtl.Q\n")
    write(os.path.join(e.ue, "notl.Q"),
          "Queues: short\n\nshort|minProcessors: 1\nshort|maxProcessors: 64\n"
          "short|runLimit: 0\n")
    write(os.path.join(e.ue, "withtl.Q"),
          "Queues: short\n\nshort|minProcessors: 1\nshort|maxProcessors: 64\n"
          "short|runLimit: 60\n")
    p = run(display, build, e, """
select notl
tab machine
expect banner 1
expect contains banner-text 'does not pass a time limit'
expect contains banner-text '#SBATCH --time'
select withtl
expect banner 0
expect field banner-text ''
quit
""")
    clean(p, "no TL on a Slurm machine warns; with a run limit it does not")

    #  The note follows the queue manager as it changes on the form.
    p = run(display, build, e, """
select notl
tab machine
expect banner 1
expect contains banner-text 'does not pass a time limit'
tab queues
set qmgr None
tab machine
expect banner 0
expect field banner-text ''
tab queues
set qmgr Slurm
tab machine
expect banner 1
expect contains banner-text 'does not pass a time limit'
quit
""")
    clean(p, "the note follows the queue manager")


def submit_site_comment():
    print("submit.site: the memory unit")
    site = read(os.path.join(REPO, "siteconfig", "submit.site"))
    check("memUnits" not in site or "(memUnits there is not read)" in site,
          "submit.site does not say the .Q file's memUnits decides the unit")
    check("whatever unit the machine's .Q file declares" not in site,
          "the old claim is gone")
    # what does decide it: -m is MB from the Launcher, the M is in the template
    gensub = read(os.path.join(REPO, "scripts", "gensub"))
    check("memunits" not in gensub.lower(),
          "gensub never reads memUnits, so the claim could not hold")
    check("$memoryM" in site, "the template spells the suffix out")


def queues_pngs(tmp, display, build, out):
    print("queues tab PNGs")
    os.makedirs(out, exist_ok=True)
    e = Env(tmp, "queues-pngs")
    write(os.path.join(e.ue, "cluster.Q"),
          "Queues: short long\n\n"
          "short|minProcessors: 1\nshort|maxProcessors: 64\n"
          "short|runLimit: 60\nshort|memLimit: 128000\n"
          "short|defProcessors: 4\nshort|defRun: 30\nshort|defMemory: 8000\n"
          "short|defScratch: 2000\n"
          "long|minProcessors: 1\nlong|maxProcessors: 256\n"
          "long|runLimit: 2880\nlong|memLimit: 512000\n")
    p = run(display, build, e, """
select cluster
tab queues
set queue short
wait 800
shot %(o)s/queues-defaults.png
set q-defprocs 100
queue-apply
wait 500
shot %(o)s/queues-default-refused.png
quit
""" % {"o": out})
    clean(p, "Queues PNGs")
    for n in sorted(os.listdir(out)):
        print("        " + os.path.join(out, n))


def site_machine(tmp, display, build, remote=False):
    label = "-remote" if remote else "user mode"
    print(label + ", site machine")
    e = Env(tmp, "site-remote" if remote else "site", remote)
    extra = {"ECCE_REMOTE_SERVER": "server.example.org"} if remote else None
    site_before = digest(e.sc)
    p = run(display, build, e, """
select cluster
expect banner 1
expect delete-enabled 0
expect list cluster %s
expect field code:nwchem /site/nwchem
expect field pythonpath /site/python
expect field qmgr Slurm
expect save-enabled 0
set code:orca /user/orca
save
expect list cluster yours
expect banner 0
expect delete-enabled 1
expect field code:nwchem /site/nwchem
quit
""" % ("server" if remote else "site"), extra=extra)
    clean(p, "site machine: shown, saved as your own copy")
    cfg = cfg_blocks(os.path.join(e.ue, "CONFIG.cluster"))
    check(cfg == {"orca": "/user/orca", "orcaenvironment": "",
                  "orcacommand": ""},
          "the user's CONFIG.cluster holds only the change (the path and "
          "its empty skeleton): %r" % cfg)
    m = machines(os.path.join(e.ue, "MyMachines")).get("cluster", [])
    check(len(m) > 7 and ":NWChem" in m[7] and ":ORCA" in m[7],
          "the Machines line lists the inherited and the new code: %r" % m)
    check(digest(e.sc) == site_before, "siteconfig is untouched")

    p = run(display, build, e, """
select cluster
set code:nwchem ''
save
expect field code:nwchem ''
select mine
select cluster
expect field code:nwchem ''
answer yes
delete
expect list cluster %s
quit
""" % ("server" if remote else "site"), extra=extra)
    clean(p, "an emptied inherited path is 'no value', delete brings the site back")
    check(digest(e.sc) == site_before, "siteconfig is still untouched")
    check(not os.path.exists(os.path.join(e.ue, "CONFIG.cluster")),
          "delete removed the user's CONFIG.cluster")
    check("cluster" not in machines(os.path.join(e.ue, "MyMachines")),
          "delete removed the MyMachines line")
    check("CONFIG.cluster" in p.stdout or "Delete the registration" in p.stdout,
          "the delete confirmation was shown")


CPP_KEYS = ["shell", "sourcefile", "frontendmachine", "frontendbypass",
            "perlpath", "pythonpath", "qmgrpath", "libpath", "xappspath", "noremoteaccess",
            "usersubmit", "singleconnect", "checkscratch",
            "allocationcommand"]
DEFAULTS = {"shell": "bash", "noremoteaccess": "false", "usersubmit": "false",
            "singleconnect": "no", "checkscratch": "true"}
BOOLS = {"noremoteaccess": "t", "usersubmit": "t", "checkscratch": "f"}


def explain(e, name, admin=False):
    """GENSUB_EXPLAIN rows for the machine, key -> row."""
    import json
    tmp = os.path.join(e.root, "explain")
    os.makedirs(tmp, exist_ok=True)
    write(os.path.join(tmp, "params"),
          " -H %s\n -Q Shell\n -c NWChem\n -d localhost\n -n 1\n -N 1\n"
          " -r %s\n -i a\n -o a\n -f %s/submit__x\n" % (name, tmp, tmp))
    user = os.path.join(e.root, "nouser") if admin else e.user
    os.makedirs(user, exist_ok=True)
    env = dict(os.environ, ECCE_HOME=e.home, ECCE_REALUSERHOME=user,
               GENSUB_EXPLAIN="1")
    p = subprocess.run([os.path.join(REPO, "scripts", "gensub"), "-p",
                        os.path.join(tmp, "params")], env=env, cwd=tmp,
                       stdout=subprocess.PIPE, text=True)
    check(p.returncode == 0, "gensub explain ran")
    return {r["key"]: r for r in map(json.loads, p.stdout.splitlines())}


def cpp_view(e, build, name, admin=False):
    user = os.path.join(e.root, "nouser") if admin else e.user
    env = dict(os.environ, ECCE_HOME=e.home, ECCE_REALUSERHOME=user)
    p = subprocess.run([os.path.join(build, "configdump"), name], env=env,
                       stdout=subprocess.PIPE, text=True)
    out = {}
    for line in p.stdout.splitlines():
        k, _, v = line.partition(": ")
        out[k.lower()] = v
    return out


def oracle(rows, edited, admin, remote):
    """key -> (effective value or None, tag) as C++ sees the key: layers only
    gensub reads (submit.site, vendor) do not count."""
    out = {}
    for k in CPP_KEYS:
        r = rows.get(k)
        layers = []
        if r:
            for o in r["overridden"] + [r]:
                if o["source"] in ("submit.site", "vendor"):
                    continue
                layers.append((o["file"], o["value"]))
        if not layers:
            out[k] = (None, "default")
            continue
        f, v = layers[-1]
        if v is None:
            out[k] = (None, "no value" if f == edited else
                      "server" if remote else "site")
        elif f == edited:
            out[k] = (v, "site (editing)" if admin else "yours")
        else:
            out[k] = (v, "server" if remote else "site")
    return out


PLAIN = {"default": "not set", "site": "from site", "server": "from server",
         "yours": "your value", "no value": "your value",
         "site (editing)": "site value"}


def plain(k, tag):
    """A choice or checkbox shows the built-in value: "default", not
    "not set"."""
    if tag == "default" and (k in BOOLS or k in ("shell", "singleconnect")):
        return "default"
    return PLAIN[tag]


def jobs_tag(want):
    """The group's tag: the user's own value first, then a layer's."""
    a, b = want["noremoteaccess"][1], want["usersubmit"][1]
    own = ("yours", "no value", "site (editing)")
    for t in (a, b):
        if t in own:
            return PLAIN[t]
    t = a if a != "default" else b
    return "default" if t == "default" else PLAIN[t]


def jobs_radio(want):
    nr = shown("noremoteaccess", want["noremoteaccess"][0]) == "1"
    us = shown("usersubmit", want["usersubmit"][0]) == "1"
    return "none" if nr else "user" if us else "copy"


def shown(k, v):
    """What the control shows for an effective value (None: the default)."""
    if v is None:
        v = DEFAULTS.get(k, "")
    low = v.lower()
    if k in BOOLS:
        if BOOLS[k] == "t":
            return "1" if low in ("true", "yes") else "0"
        return "0" if low in ("false", "no") else "1"
    if k == "singleconnect":
        return "yes" if low in ("true", "yes") else \
               "no" if low in ("false", "no") else "auto"
    return v


def connection_tab(tmp, display, build, mode):
    admin, remote = mode == "admin", mode == "remote"
    print("connection tab, " + mode)
    e = Env(tmp, "conn-" + mode, remote)
    extra = {"ECCE_REMOTE_SERVER": "server.example.org"} if remote else None
    args = ["-admin"] if admin else []
    write(os.path.join(e.ue, "CONFIG.cluster"), "foo: bar\n")
    site = "site value" if admin else "from server" if remote else "from site"
    Y = "site value" if admin else "your value"
    edited = os.path.join(e.sc if admin else e.ue, "CONFIG.cluster")
    if admin:
        os.chmod(edited, 0o644)
    site_before = digest(e.sc)
    user_before = registration(e.ue)

    pre = """
select cluster
tab connection
expect field shell tcsh
expect label tag:shell '%(site)s'
expect field sourcefile /site/modules.sh
expect label tag:sourcefile '%(site)s'
expect field frontendbypass .site.org
expect field libpath ''
expect label tag:libpath 'not set'
expect field jobs:none 1
expect field jobs:user 0
expect enabled jobs:user 0
expect label jobs:mode "Files only, not submitted"
expect shown jobs:icon 1
expect advanced 1
expect label tag:jobs '%(site)s'
expect field checkscratch 0
expect label tag:checkscratch '%(site)s'
expect field singleconnect no
expect label tag:singleconnect 'default'
expect label name:singleconnect 'Use a single ssh connection (for machines\\nthat only allow one login at a time)'
expect tooltip singleconnect 'gateway host'
expect tooltip singleconnect 'no (the default)'
expect label tag:libpath 'not set'
expect shown xappspath 0
expect dirty 0
expect save-enabled %(pend)s
""" % {"site": site, "Y": Y, "pend": "1" if admin else "0"}
    if admin:
        edits = """
set shell sh
set sourcefile ''
set frontendmachine login.example.org
set pythonpath /admin/python
set qmgrpath /admin/slurm
set libpath /admin/lib
set jobs:none 0
set jobs:user 1
set singleconnect auto
set checkscratch 1
set xappspath /admin/x
"""
    else:
        edits = """
set shell bash
expect label tag:shell '%(Y)s'
set sourcefile ''
expect label tag:sourcefile '%(Y)s'
expect field sourcefile ''
set frontendmachine login.example.org
set pythonpath /my/python
expect label tag:pythonpath '%(Y)s'
undo pythonpath
expect field pythonpath /site/python
expect label tag:pythonpath '%(site)s'
set qmgrpath ''
expect label tag:qmgrpath '%(Y)s'
set libpath /my/lib
set jobs:none 0
expect label tag:jobs '%(Y)s'
expect label jobs:mode 'ECCE submits the job'
expect shown jobs:icon 0
set jobs:user 1
expect label jobs:mode 'Interactive submission'
expect shown jobs:icon 1
set singleconnect auto
set checkscratch 1
set xappspath /my/x
expect label tag:xappspath '%(Y)s'
""" % {"site": site, "Y": Y}
    p = run(display, build, e, pre + edits + """
expect dirty 1
expect save-enabled 1
save
expect dirty 0
quit
""", args=args, extra=extra)
    clean(p, "%s: set, clear and save each Connection field" % mode)

    cfg = keys(edited)
    if not admin:
        check(cfg.get("foo") == "bar", "the hand-written key is kept")
        check(cfg.get("shell") == "bash" and cfg.get("sourcefile") == "-" and
              cfg.get("qmgrpath") == "-" and cfg.get("noremoteaccess") == "false"
              and cfg.get("pythonpath") is None and
              cfg.get("libpath") == "/my/lib" and
              cfg.get("frontendmachine") == "login.example.org" and
              cfg.get("usersubmit") == "true" and
              cfg.get("singleconnect") == "auto" and
              cfg.get("checkscratch") == "true" and
              cfg.get("xappspath") == "/my/x",
              "user CONFIG.cluster: %r" % cfg)
        check(digest(e.sc) == site_before, "siteconfig is untouched")
    else:
        check(cfg.get("shell") == "sh" and cfg.get("nwchem") == "/site/nwchem"
              and cfg.get("sourcefile") is None and
              cfg.get("noremoteaccess") is None and
              cfg.get("libpath") == "/admin/lib" and
              cfg.get("usersubmit") == "true" and
              cfg.get("singleconnect") == "auto" and
              cfg.get("checkscratch") is None,   # "yes" is the default
              "site CONFIG.cluster: %r" % cfg)
        check(registration(e.ue) == user_before,
              "the user's files are untouched")

    # gensub (explain), the C++ merged view and the window must agree
    rows = explain(e, "cluster", admin)
    want = oracle(rows, edited, admin, remote)
    cpp = cpp_view(e, build, "cluster", admin)
    bad = [(k, want[k][0], cpp.get(k)) for k in CPP_KEYS
           if (want[k][0] or "") != cpp.get(k, "")]
    check(not bad, "%s: gensub explain == configdump for the Connection "
          "keys %s" % (mode, bad))
    lines = ["select cluster", "tab connection"]
    for k in CPP_KEYS:
        v, tag = want[k]
        lines.append("expect field %s '%s'" % (k, shown(k, v)))
        if k not in ("noremoteaccess", "usersubmit"):
            lines.append("expect label tag:%s '%s'" % (k, plain(k, tag)))
    lines.append("expect field jobs:user %d" % (jobs_radio(want) == "user"))
    lines.append("expect field jobs:none %d" % (jobs_radio(want) == "none"))
    lines.append("expect label tag:jobs '%s'" % jobs_tag(want))
    lines += ["expect shown xappspath 1", "expect dirty 0", "quit"]
    p = run(display, build, e, "\n".join(lines) + "\n", args=args, extra=extra)
    clean(p, "%s: the window shows what gensub and configdump report, "
          "with their tags" % mode)

    if admin:
        return
    p = run(display, build, e, """
select cluster
tab connection
undo shell
undo sourcefile
set frontendbypass ''
set jobs:user 0
set jobs:none 1
expect label tag:shell '%(site)s'
expect label tag:sourcefile '%(site)s'
expect label tag:frontendbypass '%(Y)s'
save
quit
""" % {"site": site, "Y": Y}, args=args, extra=extra)
    clean(p, "%s: undo, emptied field and the job radios, saved" % mode)
    rows = explain(e, "cluster", admin)
    want = oracle(rows, edited, admin, remote)
    cfg = keys(edited)
    check("shell" not in cfg and "sourcefile" not in cfg and
          cfg.get("frontendbypass") == "-" and "noremoteaccess" not in cfg
          and "usersubmit" not in cfg and jobs_radio(want) == "none" and want["shell"] == ("tcsh", "server" if remote else "site") and
          want["frontendbypass"] == (None, "no value"),
          "%s: those three keys read back as site, site, no value: %r"
          % (mode, cfg))


def stage3_pngs(tmp, display, build, out):
    print("connection tab PNGs")
    os.makedirs(out, exist_ok=True)
    e = Env(tmp, "pngs")
    p = run(display, build, e, """
select cluster
tab connection
wait 800
shot %(o)s/connection-site.png
set pythonpath /my/python
wait 500
shot %(o)s/connection-yours.png
set jobs:none 0
set jobs:user 1
wait 500
shot %(o)s/connection-interactive.png
answer no
select mine
tab connection
click advanced:toggle
wait 800
shot %(o)s/connection-advanced-defaults.png
quit
""" % {"o": out})
    clean(p, "Connection PNGs")
    for n in sorted(os.listdir(out)):
        print("        " + os.path.join(out, n))


def cfg_blocks(path):
    """key -> text of a CONFIG file, lower-cased keys; blocks keep their
    inner lines, 'key {' ... '}' and one-line 'key { v }' alike."""
    out, cur, body = {}, None, []
    for line in (read(path) if os.path.exists(path) else "").splitlines():
        if cur is not None:
            if line.startswith("}"):
                out[cur] = "\n".join(body).strip()
                cur = None
            else:
                body.append(line)
            continue
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        if "{" in line and ":" not in line.split("{")[0]:
            k, _, rest = line.partition("{")
            if rest.strip().endswith("}"):
                out[k.strip().lower()] = rest.strip()[:-1].strip()
            else:
                cur, body = k.strip().lower(), [rest] if rest.strip() else []
        else:
            k, _, v = line.partition(":")
            out[k.strip().lower()] = v.strip()
    return out


def esc(text):
    """One word for the hook: single-quoted, a quote written as '"'"'."""
    return "'" + text.replace("'", "'\"'\"'").replace("\n", "\\n") + "'"


def job_script(e, user, code="NWChem"):
    """The job script gensub makes for cluster on Slurm."""
    out = os.path.join(e.root, "gen")
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out)
    write(os.path.join(out, "params"),
          " -H cluster\n -Q Slurm\n -q short\n -c %s\n -d localhost\n"
          " -n 4\n -N 1\n -T 1:00:00\n -m 8\n -r %s\n -i a.nw\n -o a.out\n"
          " -f %s/submit__x\n" % (code, out, out))
    env = dict(os.environ, ECCE_HOME=e.home, ECCE_REALUSERHOME=user)
    p = subprocess.run([os.path.join(REPO, "scripts", "gensub"), "-p",
                        os.path.join(out, "params")], env=env, cwd=out,
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                       text=True)
    made = os.path.exists(os.path.join(out, "submit__x"))
    check(p.returncode == 0 and made, "gensub made a Slurm job script" +
          ("" if p.returncode == 0 else ": " + p.stdout[-300:]))
    return read(os.path.join(out, "submit__x")) if made else ""


def job_script_tab(tmp, display, build, mode):
    admin, remote = mode == "admin", mode == "remote"
    print("job script tab, " + mode)
    e = Env(tmp, "job-" + mode, remote)
    extra = {"ECCE_REMOTE_SERVER": "server.example.org"} if remote else None
    args = ["-admin"] if admin else []
    site_setup = "module load site"
    write(os.path.join(e.sc, "CONFIG.cluster"),
          read(os.path.join(e.sc, "CONFIG.cluster")) +
          "setup {\n  %s\n}\n" % site_setup, mode=0o644)
    edited = os.path.join(e.sc if admin else e.ue, "CONFIG.cluster")
    userhome = os.path.join(e.root, "nouser") if admin else e.user
    os.makedirs(userhome, exist_ok=True)
    site_before = digest(e.sc)
    user_before = registration(e.ue)

    rows = explain(e, "cluster", admin)
    header = rows["slurm"]["value"].strip()
    check(rows["slurm"]["source"] == "submit.site" and "#SBATCH" in header,
          "the Slurm header comes from submit.site")
    src = "the ECCE server" if remote else "the site's default"
    setup_src = "the ECCE server" if remote else "the site"
    site = "from server" if remote else "from site"
    yours = "site value" if admin else "your value"
    hdr_label = "%s: #SBATCH --partition=$queue... \u2014 text in the box replaces it" % (
        "Default" if admin else "Site")

    if admin:
        setup_pre = """expect field blk:setup '%s'
expect label tag:setup 'site value'
expect shown blk:setup:site 0
expect shown undo:setup 0
set blk:setup ''
expect field blk:setup ''
expect label tag:setup 'not set'
expect shown blk:setup:none 0
set blk:setup %s
""" % (site_setup, esc(site_setup + "\nmodule load mine"))
    else:
        setup_pre = """expect field blk:setup ''
expect field blk:setup:site '%s'
expect label tag:setup '%s'
expect contains blk:setup:label 'Site: '
click blk:setup:copy
expect field blk:setup '%s'
expect label tag:setup 'your value'
set blk:setup %s
""" % (site_setup, site,
       site_setup,
       esc(site_setup + "\nmodule load mine"))
    p = run(display, build, e, """
select cluster
tab job
expect label tag:header '%(site)s'
expect field blk:header:site %(hdr)s
expect field blk:header ''
expect label blk:header:hint 'e.g. #SBATCH --qos=normal'
expect shown blk:header:hint 1
expect label blk:wrapup:hint 'e.g. cp *.log $HOME/results'
expect label blk:header:label %(hdrlabel)s
expect shown blk:header:label 1
expect shown blk:header:site 0
check-block-layout
expect enabled blk:header:copy 1
expect label tag:wrapup 'not set'
expect shown blk:wrapup:site 0
expect shown blk:wrapup:label 0
expect shown blk:wrapup:none 0
expect shown condorallowtmp 0
expect shown undo:header 0
expect dirty 0
expect save-enabled %(pend)s
click blk:header:copy
expect field blk:header %(hdr)s
expect shown blk:header:hint 0
expect label tag:header '%(yours)s'
expect shown undo:header 1
expect dirty 1
set blk:header %(hdr2)s
%(setup)sset blk:wrapup 'echo done'
expect label tag:wrapup '%(yours)s'
wait 900
expect dirty 1
save
expect dirty 0
expect field blk:header %(hdr2)s
expect field blk:wrapup 'echo done'
expect label blk:setup:csh ''
quit
""" % dict(site=site, pend="1" if admin else "0", none="Default setting: none" if admin else "Site setting: none", mine="Site setting" if admin else "User setting", hdr=esc(header), hdr2=esc(header + "\n#SBATCH --qos=normal"),
           hdrlabel=esc(hdr_label), yours=yours, setup=setup_pre),
        args=args, extra=extra)
    clean(p, "%s: copy the site text, edit three blocks, save" % mode)
    c = cfg_blocks(edited)
    check(c.get("slurm") == header + "\n#SBATCH --qos=normal" and
          c.get("setup") == site_setup + "\nmodule load mine" and
          c.get("wrapup") == "echo done" and
          (c.get("nwchem") == "/site/nwchem") == admin,
          "the file holds the three blocks and the old keys: %r" % c)
    if admin:
        check("# the site's cluster" in read(edited), "the file's comment is kept")
        check(registration(e.ue) == user_before, "the user's files are untouched")
    else:
        check(digest(e.sc) == site_before, "siteconfig is untouched")
    rows = explain(e, "cluster", admin)
    check(rows["slurm"]["value"].strip() == c["slurm"] and
          rows["slurm"]["source"] == ("site" if admin else "user") and
          rows["setup"]["value"].strip() == c["setup"],
          "gensub explain reports the edited blocks")
    script = job_script(e, userhome)
    check("#SBATCH --qos=normal" in script and
          "#SBATCH --partition=short" in script and
          script.count("--partition") == 1,
          "the job script has the replaced header, once")
    check("ecce_module load site\necce_module load mine" in script and "echo done" in script,
          "the job script has the setup and wrap-up text")

    # "no value": header and setup cleared, wrap-up changed
    clear_setup = "" if admin else "expect enabled blk:setup 0\n"
    p = run(display, build, e, """
select cluster
tab job
click blk:header:none
expect enabled blk:header 0
expect label tag:header 'your value'
click blk:setup:none
%(clear)sset blk:wrapup 'echo done2'
save
expect dirty 0
expect shown undo:header 1
quit
""" % dict(clear=clear_setup), args=args, extra=extra)
    clean(p, "%s: no text for the header and setup" % mode)
    c = cfg_blocks(edited)
    if admin:
        check(c.get("setup") == "-" or "setup" not in c, "admin setup: %r" % c)
        check(c.get("slurm") == "-" and c.get("wrapup") == "echo done2",
              "admin: header cleared, wrap-up changed: %r" % c)
    else:
        check(c.get("slurm") == "-" and c.get("setup") == "-" and
              c.get("wrapup") == "echo done2",
              "'-' is written for the cleared blocks: %r" % c)
    script = job_script(e, userhome)
    check("#SBATCH" not in script, "no scheduler header in the script")
    check("module load" not in script and "echo done2" in script,
          "no setup, new wrap-up")
    check(not [l for l in script.splitlines() if l.strip() == "-"],
          "no sentinel line in the script")

    # back to the site: undo the header; replace the setup (not add to it)
    setup_cmds = ("set blk:setup 'module load only'\n" if admin else
                  "undo setup\nclick blk:setup:copy\n"
                  "set blk:setup 'module load only'\n")
    p = run(display, build, e, """
select cluster
tab job
expect field blk:header ''
expect label tag:header 'your value'
undo header
expect label tag:header '%(site)s'
expect shown undo:header 1
expect dirty 1
%(setup)sset blk:wrapup ''
save
expect dirty 0
quit
""" % dict(site=site, setup=setup_cmds), args=args, extra=extra)
    clean(p, "%s: undo the header, replace the setup, empty the wrap-up" % mode)
    c = cfg_blocks(edited)
    check("slurm" not in c and c.get("setup") == "module load only" and
          "wrapup" not in c, "the file: header and wrap-up lines gone: %r" % c)
    script = job_script(e, userhome)
    check("#SBATCH --partition=short" in script and
          "module load only" in script and "module load site" not in script,
          "default header is back; the setup replaces the site's")
    return e, edited, userhome, args, extra


def job_script_advanced(tmp, display, build, mode, ctx):
    print("job script tab, advanced edit file, " + mode)
    e, edited, userhome, args, extra = ctx
    good = "# raw\nnwchem: /raw/nwchem\nsetup {\n  module load raw\n}\nfoo: bar\n"
    p = run(display, build, e, """
select cluster
tab job
set blk:wrapup 'echo unsaved'
answer cancel
expect enabled edit-file 1
click edit-file
expect raw-dialog 0
expect dirty 1
answer no
click edit-file
expect raw-dialog 1
expect dirty 0
expect field blk:wrapup ''
expect contains raw:text 'module load only'
set raw:text 'setup {\\nmodule load x'
click raw:check
expect contains raw:report 'Error'
click raw:save
expect raw-dialog 1
expect message 'not closed'
set raw:text 'setup {\\n  setenv A 1\\n  foreach i (a b)\\n  end\\n}\\nbogus: 1\\n'
click raw:check
expect contains raw:report 'Line 2 is csh'
expect contains raw:report 'bogus'
shot-dialog %(shot)s
click raw:cancel
expect raw-dialog 0
click edit-file
set raw:text %(good)s
click raw:save
expect raw-dialog 0
expect dirty 0
expect field blk:setup 'module load raw'
expect field code:nwchem /raw/nwchem
quit
""" % dict(good=esc(good), shot=os.path.join(e.root, "dialog.png")),
        args=args, extra=extra)
    clean(p, "%s: edit the file as text, checks, cancel, save" % mode)
    check(read(edited) == good, "the file is the text that was saved: %r"
          % read(edited))
    check(os.path.exists(os.path.join(e.root, "dialog.png")) and
          os.path.getsize(os.path.join(e.root, "dialog.png")) > 1000,
          "the dialog was captured")
    script = job_script(e, userhome)
    check("module load raw" in script, "the job script follows the file")
    p = run(display, build, e, """
select cluster
tab job
set blk:wrapup 'echo form'
answer yes
click edit-file
expect raw-dialog 1
expect contains raw:text 'echo form'
click raw:cancel
quit
""", args=args, extra=extra)
    clean(p, "%s: unsaved form changes are saved before the file opens" % mode)
    check("echo form" in read(edited), "they were saved")


def job_script_pngs(tmp, display, build, out):
    print("job script tab PNGs")
    os.makedirs(out, exist_ok=True)
    e = Env(tmp, "job-pngs")
    write(os.path.join(e.sc, "CONFIG.cluster"),
          read(os.path.join(e.sc, "CONFIG.cluster")) +
          "setup {\n  module load site\n}\n", mode=0o644)
    hdr = explain(e, "cluster")["slurm"]["value"].strip()
    p = run(display, build, e, """
select cluster
tab job
wait 1000
shot %(o)s/job-script-site.png
click blk:header:copy
set blk:header %(hdr)s
wait 1000
shot %(o)s/job-script-copied.png
words
wait 500
shot-dialog %(o)s/job-script-words.png
click words:close
quit
""" % {"o": out, "hdr": esc("#SBATCH --qos=normal\n" + hdr)})
    clean(p, "job script PNGs")
    write(os.path.join(e.ue, "CONFIG.cluster"),
          "# my settings\npythonPath: /my/python\nsetup {\n  module load mine\n"
          "  setenv A 1\n}\nbogus: 1\n")
    p = run(display, build, e, """
select cluster
tab job
click edit-file
click raw:check
wait 1000
shot-dialog %(o)s/job-script-edit-file.png
click raw:cancel
quit
""" % {"o": out})
    clean(p, "edit-file PNG")
    for n in sorted(os.listdir(out)):
        print("        " + os.path.join(out, n))


ENV_TEXT = ("g16root /opt\nGAUSS_SCRDIR /scratch\nMYTOOLPATH /my/tools")


def codes_tab(tmp, display, build, mode):
    admin, remote = mode == "admin", mode == "remote"
    print("codes tab, " + mode)
    e = Env(tmp, "codes-" + mode, remote)
    extra = {"ECCE_REMOTE_SERVER": "server.example.org"} if remote else None
    args = ["-admin"] if admin else []
    write(os.path.join(e.sc, "CONFIG.cluster"),
          read(os.path.join(e.sc, "CONFIG.cluster")) +
          "Gaussian-16: /site/g16\nGaussian-16Environment {\n"
          "  g16root /sitedir\n}\n", mode=0o644)
    edited = os.path.join(e.sc if admin else e.ue, "CONFIG.cluster")
    userhome = os.path.join(e.root, "nouser") if admin else e.user
    os.makedirs(userhome, exist_ok=True)
    site_before = digest(e.sc)
    user_before = registration(e.ue)
    site = "from server" if remote else "from site"
    yours = "site value" if admin else "your value"
    cmd = "echo gaussian on $inFile"

    if admin:
        first = """expect field blk:cenv 'g16root /sitedir'
expect shown blk:cenv:site 0
"""
    else:
        first = """expect field blk:cenv ''
expect field blk:cenv:site 'g16root /sitedir'
expect enabled blk:cenv:copy 1
expect contains blk:cenv:label 'Site: g16root /sitedir'
"""
    p = run(display, build, e, """
select cluster
tab codes
expect code-listed Gaussian-16 1
expect code-listed ORCA 1
expect code-listed Gaussian-03 0
expect code-listed Gaussian-98 0
expect code-listed GAMESS-UK 0
expect code-listed Amica 0
#  Codes nothing uses are hidden until Show hidden codes is ticked.
expect code-listed GROMACS 0
click code:showhidden
expect code-listed GROMACS 1
expect field code:list 'Gaussian-16  *,NWChem  *,CP2K,CREST,GROMACS,MLP (MACE),MOPAC,ORCA,QuantumESPRESSO,Vina,xTB'
code Gaussian-16
expect label code:title Gaussian-16
expect field code:gaussian-16 /site/g16
expect label tag:code '%(csite)s'
expect label tag:cenv '%(csite)s'
expect shown undo:code 0
expect shown undo:cenv 0
%(first)sexpect label tag:ccmd 'default'
expect label tag:files '%(fsite)s'
expect shown blk:ccmd:label 0
expect shown blk:ccmd:copy 0
expect shown blk:ccmd:none 0
expect label blk:ccmd:hint 'Empty: ECCE runs $G16 < $inFile > $outFile 2>&1'
expect shown blk:ccmd:hint 1
expect label blk:cenv:hint 'e.g. g16root /opt'
expect label blk:csetup:hint 'e.g. module load gaussian-16'
expect field blk:ccmd ''
expect dirty 0
code ORCA
expect label code:title ORCA
expect contains blk:ccmd:hint 'Empty: ECCE runs $orca $inFile > $outFile 2>&1'
expect label blk:cenv:hint 'e.g. OMP_NUM_THREADS 1'
expect label blk:csetup:hint 'e.g. module load orca'
expect field code:orca ''
set code:crest /opt/crest/crest
code CREST
expect label code:check 'CREST needs the xTB program: register xTB on this machine too'
set code:xtb /opt/xtb/xtb
expect label code:check ''
set code:xtb ''
expect label code:check 'CREST needs the xTB program: register xTB on this machine too'
set code:crest ''
expect label code:check ''
code Gaussian-16
set blk:cenv %(env)s
set blk:ccmd %(cmd)s
expect shown blk:ccmd:hint 0
expect label tag:cenv '%(yours)s'
expect shown undo:cenv 1
set code:gaussian-16 /opt/g16/g16
expect field code:list 'Gaussian-16  *,NWChem  *,CP2K,CREST,GROMACS,MLP (MACE),MOPAC,ORCA,QuantumESPRESSO,Vina,xTB'
set code:gaussian-16 ''
expect field code:list 'NWChem  *,CP2K,CREST,Gaussian-16,GROMACS,MLP (MACE),MOPAC,ORCA,QuantumESPRESSO,Vina,xTB'
set code:gaussian-16 /opt/g16/g16
set code:files '*.rwf'
set code:prelim '*.old'
set blk:csetup 'echo before g16'
expect label tag:code '%(yours)s'
expect label tag:files '%(yours)s'
code ORCA
expect field blk:cenv ''
expect field code:files ''
code Gaussian-16
expect field blk:cenv %(env)s
expect field code:files '*.rwf'
expect dirty 1
save
expect dirty 0
quit
""" % dict(site=site, yours=yours, first=first, env=esc(ENV_TEXT), cmd=esc(cmd),
           mine="Site setting" if admin else "User setting",
           fsite="from server" if remote else "from site",
           csite=yours if admin else site),
        args=args, extra=extra)
    clean(p, "%s: Gaussian-16 program, environment, command, setup and file "
          "lists; switching code keeps each code's own" % mode)
    c = cfg_blocks(edited)
    check(c.get("gaussian-16environment") == ENV_TEXT and
          c.get("gaussian-16command") == cmd and
          c.get("gaussian-16") == "/opt/g16/g16" and
          c.get("gaussian-16_setup") == "echo before g16" and
          c.get("gaussian-16filestoremove") == "*.rwf" and
          c.get("gaussian-16prelimfilestoremove") == "*.old",
          "the file has the Gaussian-16 keys: %r" % c)
    if admin:
        check(registration(e.ue) == user_before, "the user's files are untouched")
    else:
        check(digest(e.sc) == site_before, "siteconfig is untouched")
    rows = explain(e, "cluster", admin)
    src = "site" if admin else "user"
    check(rows["gaussian-16environment"]["value"].strip() == ENV_TEXT and
          rows["gaussian-16environment"]["source"] == src and
          rows["gaussian-16command"]["value"] == cmd and
          rows["gaussian-16filestoremove"]["value"] == "*.rwf",
          "gensub explain reports the environment and the command")
    script = job_script(e, userhome, "Gaussian-16")
    check('export g16root="/opt"' in script and
          'export GAUSS_SCRDIR="/scratch"' in script and
          'if [ -n "${MYTOOLPATH+set}" ]; then' in script and
          'export MYTOOLPATH="${MYTOOLPATH}:/my/tools"' in script,
          "the Gaussian-16 job script exports the variables, appending the "
          "PATH-like one")
    check("echo gaussian on a.nw" in script and "echo before g16" in script
          and "*.rwf" in script and "*.old" in script,
          "the job script has the command (placeholder replaced), setup and "
          "file lists")

    # undo: an unsaved change goes back to the saved value; a saved own value
    # goes back to the site's, only when there is one
    if admin:
        tail = "expect shown undo:cenv 0\n"
    else:
        tail = """undo cenv
expect field blk:cenv ''
expect label tag:cenv '%s'
expect dirty 1
""" % site
    p = run(display, build, e, """
select cluster
tab codes
code Gaussian-16
set blk:cenv 'g16root /other'
expect shown undo:cenv 1
undo cenv
expect field blk:cenv %(env)s
expect dirty 0
set blk:ccmd ''
expect label tag:ccmd 'default'
expect shown undo:ccmd 1
undo ccmd
expect field blk:ccmd %(cmd)s
%(tail)ssave
expect dirty 0
quit
""" % dict(env=esc(ENV_TEXT), cmd=esc(cmd), tail=tail), args=args, extra=extra)
    clean(p, "%s: undo goes to the saved value, then to the site's" % mode)
    c = cfg_blocks(edited)
    if admin:
        check(c.get("gaussian-16environment") == ENV_TEXT,
              "admin: the saved environment is unchanged")
    else:
        check(not c.get("gaussian-16environment") and
              c.get("gaussian-16command") == cmd,
              "user: the environment has no text, the command stays: %r" % c)
        script = job_script(e, userhome, "Gaussian-16")
        check('export g16root="/sitedir"' in script and
              'GAUSS_SCRDIR="/scratch"' not in script,
              "the job script uses the site's environment again")

        # "Disable" replaces the site's environment with nothing
        p = run(display, build, e, """
select cluster
tab codes
code Gaussian-16
click blk:cenv:none
expect enabled blk:cenv 0
expect label tag:cenv 'your value'
set blk:ccmd ''
save
expect dirty 0
quit
""", args=args, extra=extra)
        clean(p, "%s: no environment, empty command" % mode)
        c = cfg_blocks(edited)
        check(c.get("gaussian-16environment") == "-" and
              not c.get("gaussian-16command"),
              "'-' for the environment, the command line removed: %r" % c)
        script = job_script(e, userhome, "Gaussian-16")
        check("export g16root" not in script and
              "echo gaussian on" not in script,
              "no variables and the built-in command in the job script")

    # placeholders go at the cursor of the box last typed in
    p = run(display, build, e, """
select cluster
tab codes
code Gaussian-16
set blk:ccmd 'ab'
focus blk:ccmd
cursor blk:ccmd 1
words
wait 300
expect enabled words:insert 1
expect contains words:where 'Command line'
words-pick '$queue'
click words:insert
expect field blk:ccmd 'a$queueb'
words-activate '$nodes'
expect field blk:ccmd 'a$queue$nodesb'
click words:close
expect dirty 1
focus blk:cenv
words
words-activate '$ppn'
expect contains blk:ccmd '$ppn'
click words:close
tab job
words
words-activate '$wallTime'
expect contains blk:header '$wallTime'
click words:close
tab machine
words
expect enabled words:insert 0
expect contains words:where 'Nothing to insert'
click words:close
quit
""", args=args, extra=extra)
    clean(p, "%s: a placeholder is inserted at the cursor of the last box; "
          "never into the environment; disabled where there is no box" % mode)


G16_SKEL = ("# Gaussian-16\nGaussian-16Environment {\n}\n"
            "Gaussian-16Command {\n}\n")


def codes_skeleton(tmp, display, build):
    """A program path adds empty Environment and Command blocks to the
    edited CONFIG file; they change nothing and go with the path."""
    print("codes tab, empty skeleton blocks")
    e = Env(tmp, "codes-skel")
    cluster = os.path.join(e.ue, "CONFIG.cluster")
    write(os.path.join(e.sc, "CONFIG.cluster"),
          read(os.path.join(e.sc, "CONFIG.cluster")) +
          "Gaussian-16: /site/g16\nGaussian-16Environment {\n"
          "  g16root /sitedir\n}\n", mode=0o644)
    mine = os.path.join(e.ue, "CONFIG.mine")
    mine_before = read(mine)

    # opening and closing a machine rewrites nothing, but Save is offered
    # and the footer says what it would add
    p = run(display, build, e, """
select mine
tab codes
code NWChem
expect field code:nwchem /opt/nwchem
expect dirty 0
expect save-enabled 1
expect title-star 0
expect contains footer 'Saving adds empty sections for: NWChem'
select cluster
expect save-enabled 0
expect label footer 'Saved in ~/.ECCE/CONFIG.cluster'
quit
""")
    clean(p, "open and close a machine with a path")
    check(read(mine) == mine_before, "no skeleton is written without a save")

    # the raw editor shows the missing sections; cancel writes nothing
    p = run(display, build, e, """
select mine
tab job
click edit-file
expect raw-dialog 1
expect contains raw:text 'NWChemEnvironment {\\n}\\nNWChemCommand {\\n}'
expect contains raw:text 'foo: bar'
click raw:cancel
quit
""")
    clean(p, "the raw editor shows the sections Save would add")
    check(read(mine) == mine_before, "cancel in the raw editor writes nothing")

    # Save with nothing else changed writes only the sections
    p = run(display, build, e, """
select mine
tab codes
save
expect save-enabled 0
expect label footer 'Saved in ~/.ECCE/CONFIG.mine'
quit
""")
    clean(p, "Save adds the missing sections")
    m = read(mine)
    check(m == mine_before + "\n# NWChem\nNWChemEnvironment {\n}\n"
          "NWChemCommand {\n}\n", "only the sections were added: %r" % m)
    write(mine, mine_before)

    # a new path
    p = run(display, build, e, """
select cluster
tab codes
code Gaussian-16
set code:gaussian-16 /opt/g16/g16
save
expect dirty 0
quit
""")
    clean(p, "set a Gaussian-16 path and save")
    u = read(cluster)
    check(u == "Gaussian-16: /opt/g16/g16\n\n" + G16_SKEL,
          "the file has the path and the skeleton: %r" % u)
    rows = explain(e, "cluster")
    check(rows["gaussian-16environment"]["source"] == "site" and
          rows["gaussian-16environment"]["value"].strip() == "g16root /sitedir",
          "the site's environment still counts: %r"
          % rows["gaussian-16environment"])
    check(cpp_view(e, build, "cluster").get("gaussian-16") == "/opt/g16/g16",
          "C++ reads the path")
    script = job_script(e, e.user, "Gaussian-16")
    check('export g16root="/sitedir"' in script,
          "the job script still uses the site's environment")

    # the Codes tab does not call an empty block a setting
    p = run(display, build, e, """
select cluster
tab codes
code Gaussian-16
expect label tag:ccmd 'default'
expect field blk:ccmd ''
expect label tag:cenv 'from site'
expect field blk:cenv ''
expect dirty 0
set blk:ccmd 'echo hi'
undo ccmd
expect label tag:ccmd 'default'
expect dirty 0
quit
""")
    clean(p, "an empty command block reads as the built-in default; undo "
          "returns to it")
    check(read(cluster) == u, "nothing was written")

    # an existing file gains the skeleton on the first save, once
    p = run(display, build, e, """
select mine
tab codes
code NWChem
set code:files '*.tmp'
save
expect dirty 0
quit
""")
    clean(p, "save an existing machine")
    m = read(mine)
    check(m.count("# NWChem") == 1 and "NWChemEnvironment {\n}\n" in m
          and "NWChemCommand {\n}\n" in m and "foo: bar" in m
          and "# written by hand" in m, "existing file gained the skeleton: %r" % m)

    # removing a path removes its empty blocks, keeps one with content
    p = run(display, build, e, """
select mine
tab codes
code NWChem
set blk:ccmd 'echo mine'
set code:nwchem ''
save
expect dirty 0
quit
""")
    clean(p, "remove the path, keeping a command")
    c = read(mine)
    check("nwchem:" not in c.lower().replace("nwchem" + "filestoremove", "")
          and "echo mine" in c and "NWChemEnvironment" not in c
          and "foo: bar" in c, "empty block removed, the one with content "
          "kept: %r" % c)

    # the last path: skeletons and then the file go
    write(mine, "nwchem: /opt/nwchem\n\n# NWChem\nNWChemEnvironment {\n}\n"
          "NWChemCommand {\n}\n")
    p = run(display, build, e, """
select mine
tab codes
code NWChem
set code:nwchem ''
save
quit
""")
    clean(p, "remove the last path")
    check(not os.path.exists(mine), "last path removed: skeletons and file "
          "gone")


def codes_retired(tmp, display, build):
    print("codes tab, retired codes")
    e = Env(tmp, "codes-retired")
    write(os.path.join(e.ue, "CONFIG.mine"), "nwchem: /opt/nwchem\n"
          "Gaussian-03: /old/g03\n")
    p = run(display, build, e, """
select mine
expect code-listed Gaussian-03 1
expect code-listed Gaussian-98 0
code Gaussian-03
expect field code:gaussian-03 /old/g03
quit
""")
    clean(p, "a retired code is listed when the machine has a key for it")


def mlp_setup(tmp, display, build):
    print("codes tab: MLP (MACE) Set up... builds the environment and fills Program")
    e = Env(tmp, "mlp-setup")
    tool_machine(e)
    folder = os.path.join(tmp, "mlp setup")      # a space must survive the quoting
    # The mock creates the venv and skips the downloads.
    extra = dict(LOCALUSER, ECCE_TEST_MLP_SETUP_DIR=folder, ECCE_MLP_SETUP_MOCK="1")
    p = run(display, build, e, """
select stubm
tab codes
expect contains code:list 'MLP (MACE)'
code MLP
click code:setup
expect field code:mlp '%s/venv/bin/python'
expect dirty 1
quit
""" % folder, extra=extra)
    clean(p, "Set up runs ecce-mlp-setup on the machine and fills in its Python")
    status = read(os.path.join(folder, "setup.status")).strip()
    check(status == "done %s/venv/bin/python" % folder, "setup.status says done: %r" % status)
    log = read(os.path.join(folder, "setup.log"))
    check(log.count("ECCE-MLP-SETUP step") == 5, "the log has the five steps")
    check(os.path.exists(os.path.join(folder, "venv", "bin", "python")), "the venv exists")


def codes_find(tmp, display, build):
    print("codes tab: unavailable codes hidden, Program examples, Find")
    e = Env(tmp, "codes-find")
    tool_machine(e)
    #  GROMACS is registered but no machine uses it, so it stays hidden until
    #  Show hidden codes is ticked; the examples below need the full list.
    p = run(display, build, e, """
select stubm
tab codes
expect code-listed GROMACS 0
click code:showhidden
expect code-listed GROMACS 1
expect code-listed NWChem 1
check-program-hints
code ORCA
expect contains code:example '/opt/orca/<version>/orca'
expect contains code:example 'ORCA needs the full'
code QuantumESPRESSO
expect contains code:example '/usr/bin/pw.x'
code CP2K
expect contains code:example '/usr/bin/cp2k.psmp'
quit
""", extra=LOCALUSER)
    clean(p, "GROMACS is listed; every example ends in a name Find looks for")
    write(os.path.join(e.ue, "CONFIG.stubm"),
          "nwchem: /opt/nwchem\ngromacs: /opt/gromacs/bin/gmx\n"
          "condorAllowTmp: true\n")
    p = run(display, build, e, """
select stubm
expect code-listed GROMACS 1
quit
""", extra=LOCALUSER)
    clean(p, "a machine's own GROMACS setting still lists it")
    write(os.path.join(e.ue, "CONFIG.stubm"),
          "nwchem: /opt/nwchem\ncondorAllowTmp: true\n")

    root = os.path.join(tmp, "find-bins")
    dirs = {n: os.path.join(root, n) for n in ("a", "b", "c", "d")}
    for d in dirs.values():
        os.makedirs(d)

    def exe(path):
        write(path, "#!/bin/sh\nexit 0\n", mode=0o755)
    exe(os.path.join(dirs["a"], "nwchem"))
    exe(os.path.join(dirs["a"], "orca"))          # the screen reader
    exe(os.path.join(dirs["b"], "orca"))
    exe(os.path.join(dirs["b"], "orca_2mkl"))
    exe(os.path.join(dirs["a"], "MOPAC2016.exe"))
    exe(os.path.join(dirs["b"], "mopac"))
    exe(os.path.join(dirs["d"], "pw.x"))
    #  The machine's login setup puts the programs on the PATH.  The shell
    #  Find runs inherits machregister's PATH, so that is held to the system
    #  directories: a host's own ORCA on its PATH would add a choice.
    setup = os.path.join(tmp, "path.sh")
    write(setup, "PATH=%s:%s:$PATH; export PATH\n" % (dirs["a"], dirs["b"]))
    write(os.path.join(e.ue, "CONFIG.stubm"),
          "nwchem: /opt/nwchem\ncondorAllowTmp: true\nsourceFile: %s\n" % setup)
    extra = dict(LOCALUSER, PATH=os.defpath)
    pw =os.path.join(dirs["d"], "pw.x")
    # Check if pw.x is installed on the system (e.g., /bin/pw.x or /usr/bin/pw.x on niobium)
    system_pw_paths = ["/bin/pw.x", "/usr/bin/pw.x"]
    system_pw_installed = any(os.path.exists(p) for p in system_pw_paths)
    if system_pw_installed:
        # When pw.x is on the system, it will be found; accept it from any standard path
        pw_expectation = "expect contains code:quantumespresso pw.x"
    else:
        # When pw.x is not on the system, expect no result and a message
        pw_expectation = """expect message 'No pw.x was found'
expect field code:quantumespresso"""
    p = run(display, build, e, """
select stubm
tab codes
code NWChem
expect field code:nwchem /opt/nwchem
answer no
click code:find
expect field code:nwchem /opt/nwchem
answer yes
click code:find
expect field code:nwchem %(a)s/nwchem
expect dirty 1
code ORCA
expect field code:orca
click code:find
expect field code:orca %(b)s/orca
code MOPAC
choose 1
click code:find
expect field code:mopac %(b)s/mopac
code QuantumESPRESSO
click code:find
%(pw_expectation)s
quit
""" % {"a": dirs["a"], "b": dirs["b"], "pw_expectation": pw_expectation}, extra=extra)
    clean(p, "Find: asks before replacing, skips a same-named program without "
             "its companion, offers a choice, says plainly when none is found")

    #  The login setup runs first: a path it adds is searched.
    write(os.path.join(tmp, "setup.sh"), "PATH=%s:$PATH; export PATH\n" % dirs["d"])
    write(os.path.join(e.ue, "CONFIG.stubm"),
          "nwchem: /opt/nwchem\ncondorAllowTmp: true\nsourceFile: %s\n"
          % os.path.join(tmp, "setup.sh"))
    p = run(display, build, e, """
select stubm
tab codes
code QuantumESPRESSO
click code:find
expect field code:quantumespresso %(pw)s
quit
""" % {"pw": pw}, extra=extra)
    clean(p, "Find runs the machine's login setup first")

    #  Check looks for the code's signature in the file; it never runs it.
    fake = os.path.join(dirs["c"], "orca")
    write(fake, "#!/bin/sh\ntouch %s\n#ORCA_ signature\n"
          % os.path.join(tmp, "was-run"), mode=0o755)
    cases = """
select stubm
tab codes
code ORCA
check-program ORCA %(fake)s
expect message 'check-program: confirmed'
expect message 'Found ORCA at'
check-program ORCA %(plain)s
expect message 'check-program: unconfirmed'
expect message 'does not look like ORCA (no ORCA signature in the file)'
expect message 'If it is a wrapper script, this is expected.'
check-program ORCA %(gone)s
expect message 'check-program: notfound'
expect message 'was not found or is not executable on'
expect save-enabled 1
""" % {"fake": fake, "plain": os.path.join(dirs["a"], "orca"),
       "gone": os.path.join(tmp, "no-such-dir", "orca")}
    real = sorted(glob.glob("/opt/orca/orca_*/orca"))
    if real:
        cases += "check-program ORCA %s\nexpect message 'check-program: confirmed'\n" % real[0]
    if os.path.exists("/usr/bin/orca"):
        #  The GNOME screen reader, where installed.
        cases += "check-program ORCA /usr/bin/orca\nexpect message 'check-program: unconfirmed'\n"
    p = run(display, build, e, cases + "quit\n", extra=extra)
    clean(p, "Check: signature found, absent, no such file; save stays enabled")
    check(not os.path.exists(os.path.join(tmp, "was-run")),
          "Check does not run the program")


def codes_add(tmp, display, build):
    print("codes tab: Add code looks, checks, names the version, adds")
    e = Env(tmp, "codes-add")
    tool_machine(e)
    root = os.path.join(tmp, "add-bins")
    onpath, modbin = os.path.join(root, "path"), os.path.join(root, "module")
    os.makedirs(onpath)
    os.makedirs(modbin)
    prog = ("#!/bin/sh\n#%s signature\ntouch %s\n"
            "echo '   * %s version 9.8.7 *'\n")
    ran = os.path.join(tmp, "add-ran")
    write(os.path.join(onpath, "crest"), prog % ("crest", ran, "crest"), mode=0o755)
    #  Same name, no signature: must be reported and never run.
    alien = os.path.join(tmp, "add-alien-ran")
    write(os.path.join(root, "xtb"), "#!/bin/sh\ntouch %s\n" % alien, mode=0o755)
    write(os.path.join(modbin, "cp2k.psmp"), prog % ("CP2K", ran, "CP2K"), mode=0o755)
    setup = os.path.join(root, "setup.sh")
    write(setup, "PATH=%s:$PATH; export PATH\n" % onpath)
    write(os.path.join(e.ue, "CONFIG.stubm"),
          "nwchem: /opt/nwchem\ncondorAllowTmp: true\nsourceFile: %s\n" % setup)
    #  A module command as a site has it: the list on stderr, `load` sets PATH.
    os.makedirs(os.path.join(root, "init"))
    write(os.path.join(root, "init", "sh"), "module() { case $1$2 in "
          "-tavail|-tspider) echo '/sw/modules:' >&2; echo 'CP2K/9.8(default)' >&2; "
          "echo 'other/1.0' >&2;; loadCP2K*) PATH=%s:$PATH; export PATH;; "
          "*) echo \"no module $2\" >&2; return 1;; esac; }\n" % modbin)
    extra = dict(LOCALUSER, PATH=os.defpath, MODULESHOME=root)
    extra.update(LMOD_PKG="", LMOD_CMD="")
    system = any(os.path.exists(os.path.join(d, n)) for d in ("/bin", "/usr/bin")
                 for n in ("cp2k.psmp", "cp2k", "cp2k.popt", "cp2k.ssmp"))
    module = "" if system else """
set add:code CP2K
click add:look
wait-add
expect contains add:report 'click one to load'
expect field add:found 'module CP2K/9.8'
pick-row add:found 0
wait-add
expect field add:modules CP2K/9.8
expect field add:path %s
expect contains add:report 'CP2K version 9.8.7'
""" % os.path.join(modbin, "cp2k.psmp")
    p = run(display, build, e, """
select stubm
tab codes
click code:add
%(module)s
set add:code CREST
set add:modules ''
click add:look
wait-add
expect field add:path %(crest)s
expect contains add:report 'Found CREST at'
expect contains add:report 'crest version 9.8.7'
set add:path %(gone)s
click add:check
wait-add
expect contains add:report 'was not found or is not executable on'
set add:path %(alien)s
click add:check
wait-add
expect contains add:report 'does not look like CREST'
set add:path %(crest)s
click add:ok
wait 300
expect field code:crest %(crest)s
expect code-listed CREST 1
expect dirty 1
save
expect dirty 0
click code:add
wait 300
click add:close
expect dirty 0
quit
""" % {"module": module, "crest": os.path.join(onpath, "crest"),
       "gone": os.path.join(root, "nowhere"), "alien": os.path.join(root, "xtb")},
            extra=extra)
    clean(p, "Add code: module, look, version, missing file, wrong file, add, save")
    check(not os.path.exists(alien), "a program without the signature is not run")
    cfg = keys(os.path.join(e.ue, "CONFIG.stubm"))
    check(cfg.get("crest") == os.path.join(onpath, "crest") and
          cfg.get("nwchem") == "/opt/nwchem",
          "Save writes the new code and keeps the others")


def codes_add_cut_short(tmp, display, build):
    print("codes tab: Add code says when a search did not finish")
    if shutil.which("crest") or glob.glob("/opt/[Cc][Rr][Ee][Ss][Tt]*") or \
            glob.glob("/usr/local/[Cc][Rr][Ee][Ss][Tt]*"):
        print("  SKIP: this machine has CREST")
        return
    e = Env(tmp, "codes-add-cut")
    tool_machine(e)
    root = os.path.join(tmp, "add-cut")
    os.makedirs(os.path.join(root, "init"))
    #  A list of modules that takes longer than the window waits.
    write(os.path.join(root, "init", "sh"), "module() { sleep 90; }\n")
    write(os.path.join(e.ue, "CONFIG.stubm"), "nwchem: /opt/nwchem\n")
    extra = dict(LOCALUSER, PATH=os.defpath, MODULESHOME=root,
                 HOME=os.path.join(tmp, "add-cut"), LMOD_PKG="", LMOD_CMD="")
    p = run(display, build, e, """
select stubm
tab codes
click code:add
set add:code CREST
click add:look
wait-add
expect contains add:report 'The search of the modules did not finish'
expect contains add:report 'no answer within'
expect contains add:report 'It may still be there'
quit
""", extra=extra)
    clean(p, "Add code: a search cut short is not \"not found\"")


def codes_pngs(tmp, display, build, out):
    print("codes tab PNGs")
    os.makedirs(out, exist_ok=True)
    e = Env(tmp, "codes-pngs")
    write(os.path.join(e.sc, "CONFIG.cluster"),
          read(os.path.join(e.sc, "CONFIG.cluster")) +
          "NWChemEnvironment {\n  NWCHEM_BASIS_LIBRARY /site/libraries/\n}\n"
          "NWChemCommand {\n  mpirun -np $totalprocs $nwchem $inFile > $outFile\n}\n",
          mode=0o644)
    p = run(display, build, e, """
select cluster
tab codes
code NWChem
wait 1000
shot %(o)s/codes-site.png
code Gaussian-16
wait 800
shot %(o)s/codes-builtin.png
set code:gaussian-16 /opt/g16/g16
set blk:cenv 'g16root /opt\\nGAUSS_SCRDIR /scratch'
wait 1000
shot %(o)s/codes-gaussian-environment.png
click code:advanced
wait 800
shot %(o)s/codes-advanced.png
focus blk:ccmd
words
wait 500
shot-dialog %(o)s/placeholders-dialog.png
click words:close
quit
""" % {"o": out})
    clean(p, "Codes PNGs")
    p = run(display, build, e, """
select mine
tab codes
code NWChem
wait 1000
shot %(o)s/codes-missing-sections.png
quit
""" % {"o": out})
    clean(p, "Codes PNG, missing sections")
    p = run(display, build, e, """
select mine
tab codes
code NWChem
wait 1000
shot %(o)s/codes-program-nwchem.png
code ORCA
wait 800
shot %(o)s/codes-program-orca.png
quit
""" % {"o": out})
    clean(p, "Codes PNGs, Program field")
    for n in sorted(os.listdir(out)):
        print("        " + os.path.join(out, n))


def fixes(tmp, display, build):
    print("undo, Advanced, words")
    e = Env(tmp, "fixes")
    p = run(display, build, e, """
select mine
tab connection
expect advanced 0
mark-size
click advanced:toggle
expect advanced 1
expect size-kept 1
click advanced:toggle
expect advanced 0
expect size-kept 1
expect shown undo:pythonpath 0
set pythonpath /saved
expect shown undo:pythonpath 1
save
expect shown undo:pythonpath 0
set pythonpath /changed
expect shown undo:pythonpath 1
undo pythonpath
expect field pythonpath /saved
expect dirty 0
expect shown undo:pythonpath 0
set jobs:user 1
save
set jobs:user 0
set jobs:none 1
expect shown undo:jobs 1
undo jobs
expect field jobs:user 1
expect field jobs:none 0
expect dirty 0
tab job
expect shown header:variables 1
expect shown blk:header:site 0
expect shown blk:setup 1
set blk:setup 'echo a'
save
set blk:setup 'echo b'
expect shown undo:setup 1
undo setup
expect field blk:setup 'echo a'
expect dirty 0
expect shown undo:setup 0
quit
""")
    clean(p, "undo restores the saved value on a machine of your own; Advanced "
          "keeps the frame size; the words link needs no queue manager")
    cfg = keys(os.path.join(e.ue, "CONFIG.mine"))
    check(cfg.get("pythonpath") == "/saved", "the saved value is in the file")


def help_button(tmp, display, build, pngs=None):
    print("Help button")
    sys.path.insert(0, os.path.join(REPO, "help"))
    import render
    hd = os.path.join(tmp, "helpdir")
    render.render(os.path.join(REPO, "help", "src"), hd)
    e = Env(tmp, "help")
    shot = ("shot-help %s\n" % os.path.join(pngs, "register-machines.png")
            if pngs else "")
    p = run(display, build, e, """
click help
expect message help register-machines.html
wait 500
%squit
""" % shot, extra={"ECCE_HELP_DIR": hd})
    clean(p, "Help opens register-machines.html in the help window")
    p = run(display, build, e, """
click help
expect message help (not installed)
expect help-ref 9.0.0-alpha.6 v9.0.0-alpha.6
expect help-ref 9.0.0 v9.0.0
expect help-ref 9.0.0-rc1 main
expect help-ref 9.0.0-rc.1 main
expect help-ref 9.0.0-dev main
expect help-ref '' main
quit
""", extra={"ECCE_HELP_DIR": os.path.join(tmp, "nohelp"),
            "ECCE_BROWSER": "true",
            "ECCE_HELP": "http://localhost/EcceHelp/"})
    clean(p, "without installed help the page on GitHub is opened; help-ref picks the tag")


def delete_prompt_lists_files(tmp, display, build):
    print("delete confirmation")
    e = Env(tmp, "del")
    write(os.path.join(e.ue, "mine.Q"), "Queues: a\na|maxProcessors: 4\n")
    p = run(display, build, e, """
select mine
answer cancel
delete
expect message CONFIG.mine
expect message mine.Q
expect message MyMachines
quit
""")
    clean(p, "the confirmation lists CONFIG, .Q and the Machines file")
    check(os.path.exists(os.path.join(e.ue, "CONFIG.mine")),
          "cancel deletes nothing")


def allocation_profiles(tmp, display, build):
    """#541: the Machine tab lists the machine's profiles (Default first);
    Add/Edit/Delete work at once, Default is editable but not deletable, and
    the files keep the format the Launcher reads."""
    print("allocation profiles")
    e = Env(tmp, "profiles")
    p = run(display, build, e, """
select mine
expect field profiles Default
set default-account edu-1
save
profile-select Default
expect enabled profile-delete 0
expect enabled profile-edit 1
profile-set Default naiss-0 /proj/a /scr/a short
expect field default-account naiss-0
expect field run-dir /proj/a
expect dirty 0
profile-set Project naiss-2 /proj/b /scr/b long
expect field profiles Default,Project
profile-select Project
expect enabled profile-delete 1
answer yes
click profile-delete
expect field profiles Default
profile-set Project naiss-2 /proj/b /scr/b long
profile-set Course edu-1 /proj/c
expect field profiles Default,Project,Course
quit
""", extra=LOCALUSER)
    clean(p, "profiles are added, edited and deleted from the Machine tab")
    prefs = read(os.path.join(e.ue, "MachPrefs"))
    check("/proj/a|/scr/a|naiss-0|" in prefs and "short" in prefs,
          "Default is the MachPrefs line: %r" % prefs)
    saved = read(os.path.join(e.ue, "MachProfiles"))
    check("profile\tmine\tProject|naiss-2|/proj/b|/scr/b|long" in saved
          and "profile\tmine\tCourse|edu-1|/proj/c||" in saved,
          "the others are in MachProfiles: %r" % saved)
    p = run(display, build, e, """
select mine
expect field profiles Default,Project,Course
quit
""", extra=LOCALUSER)
    clean(p, "a new session lists the stored profiles")
    p = run(display, build, e, """
select cluster
expect enabled profile-add 0
quit
""", args=["-admin"])
    clean(p, "an admin registering a machine has no profiles to change")


def admin_mode(tmp, display, build):
    print("admin mode")
    e = Env(tmp, "admin")
    site_cfg = os.path.join(e.sc, "CONFIG.cluster")
    os.chmod(site_cfg, 0o444)
    user_before = registration(e.ue)
    p = run(display, build, e, """
select cluster
expect banner 0
expect list cluster site
expect list mine <absent>
expect delete-enabled 1
set code:orca /admin/orca
set pythonpath /admin/python
save
expect dirty 0
close
""", args=["-admin"])
    clean(p, "admin: edit a site machine, close without a quit prompt", False)
    cfg = keys(site_cfg)
    check(cfg.get("orca") == "/admin/orca" and cfg.get("pythonpath") == "/admin/python"
          and cfg.get("nwchem") == "/site/nwchem" and cfg.get("shell") == "tcsh",
          "siteconfig/CONFIG.cluster was updated: %r" % cfg)
    check("# the site's cluster" in read(site_cfg), "its comment is kept")
    mode = os.stat(site_cfg).st_mode
    check(not mode & stat.S_IWUSR, "a read-only site file is locked again")
    m = machines(os.path.join(e.sc, "Machines")).get("cluster", [])
    check(len(m) > 7 and ":ORCA" in m[7], "siteconfig/Machines lists ORCA: %r" % m)
    check(registration(e.ue) == user_before,
          "the user's registration files are untouched")
    check("Do you really want to quit" not in p.stdout and "prompt" not in
          p.stdout, "no quit prompt")


def remote_admin(tmp, display, build):
    """-admin on a -remote client: saved on the central server over the
    RCommand transport, published, and this client's copy fetched again.
    The server is simulated on this machine (tests/queues/central_server.py);
    the client never writes its own siteconfig except through
    ecce-remote-setup --refresh."""
    print("-admin on a -remote client")
    sys.path.insert(0, os.path.join(REPO, "tests", "queues"))
    from central_server import CentralServer, make_client
    if not os.access(os.path.join(build, "ecce-site-admin"), os.X_OK):
        check(False, "no ecce-site-admin in " + build)
        return
    e = Env(tmp, "radmin", remote=True)
    root = os.path.join(tmp, "radmin-server")
    os.makedirs(root)
    s = CentralServer(root, build, siteconfig=e.sc)
    try:
        s.publish()
        port = s.serve()
        make_client(e.home, port)
        canary = os.path.join(tmp, "PWNED")
        extra = s.client_env({"ECCE_REMOTE_SERVER": "1",
                              "PATH": os.environ.get("PATH", "")})
        server_cfg = os.path.join(s.sc, "CONFIG.cluster")
        client_cfg = os.path.join(e.sc, "CONFIG.cluster")
        user_before = registration(e.ue)
        orca = "/admin/orca $(touch %s)" % canary
        src = "/x'y;z `touch %s`" % canary
        p = run(display, build, e, """
select cluster
expect list cluster server
expect list mine <absent>
set code:orca '%s'
tab connection
set sourcefile "%s"
save
expect dirty 0
expect field code:orca '%s'
expect field sourcefile "%s"
quit
""" % (orca, src, orca, src), args=["-admin"], extra=extra)
        clean(p, "remote admin: a save goes to the server")
        cfg = keys(server_cfg)
        check(cfg.get("orca") == orca and cfg.get("sourcefile") == src and
              cfg.get("nwchem") == "/site/nwchem",
              "the server's CONFIG.cluster has the values as typed: %r" % cfg)
        check(not os.path.exists(canary), "no value was run by a shell")
        m = machines(os.path.join(s.sc, "Machines")).get("cluster", [])
        check(len(m) > 7 and ":ORCA" in m[7], "the server's Machines lists ORCA")
        check(read(os.path.join(s.published, "CONFIG.cluster")) == read(server_cfg),
              "the server published the new file")
        check(read(client_cfg) == read(server_cfg),
              "this client's copy was fetched again")
        check(registration(e.ue) == user_before, "the user's files are untouched")

        # a raw edit of the server's file
        good = "# raw\nnwchem: /raw/nwchem\norca: /raw/orca\n"
        p = run(display, build, e, """
select cluster
click edit-file
expect raw-dialog 1
set raw:text %s
click raw:save
expect raw-dialog 0
expect field code:orca /raw/orca
quit
""" % esc(good), args=["-admin"], extra=extra)
        clean(p, "remote admin: the file edited as text is saved on the server")
        check(read(server_cfg) == good and read(client_cfg) == good,
              "the server's file and this client's copy are the text saved")

        # not allowed to write the server's siteconfig: nothing changes
        before = (digest(s.sc), digest(s.published), digest(e.sc))
        os.chmod(s.sc, 0o555)
        try:
            p = run(display, build, e, """
select cluster
set code:orca /not/allowed
save
expect message 'cannot change the site settings'
expect dirty 1
quit
""", args=["-admin"], extra=extra)
        finally:
            os.chmod(s.sc, 0o755)
        clean(p, "remote admin without write access: refused with a reason")
        check((digest(s.sc), digest(s.published), digest(e.sc)) == before,
              "nothing changed on the server or on this client")

        # delete on the server
        p = run(display, build, e, """
select cluster
answer yes
delete
expect list cluster <absent>
quit
""", args=["-admin"], extra=extra)
        clean(p, "remote admin: delete a machine on the server")
        check("cluster" not in machines(os.path.join(s.sc, "Machines")) and
              not os.path.exists(server_cfg),
              "the server's Machines line and CONFIG.cluster are gone")
        check(not os.path.exists(client_cfg) and "cluster" not in
              machines(os.path.join(e.sc, "Machines")),
              "and this client's copies of them")
    finally:
        s.stop()


#  The least client width allowed at the default font (#658).
LEAST_WIDTH = 900


def layout(tmp, display, build):
    """No tab asks for a wide window, and at the least width every number
    box, button and field is whole and inside its tab."""
    print("layout: the window can be narrow and nothing is cut off")
    e = Env(tmp, "layout")
    write(os.path.join(e.sc, "CONFIG.cluster"),
          read(os.path.join(e.sc, "CONFIG.cluster")) +
          "Slurm {\n#SBATCH --mail-type=END,FAIL --mail-user=someone@example.org"
          " --comment=long\n}\n"
          "setup {\nmodule load GCC/13.2.0 OpenMPI/4.1.6 and/some/other/modules\n}\n"
          "nwchem_setup {\nmodule load NWChem/7.2.2 on a rather long line of "
          "text for one row\n}\n")
    write(os.path.join(e.ue, "CONFIG.cluster"),
          "NWChem: /cluster/software/NWChem/7.2.2-intel-2023a/bin/nwchem\n"
          "singleConnect: yes\n")
    tabs = ""
    for tab in ("machine", "connection", "codes", "job", "queues"):
        tabs += "tab %s\nwait 300\nexpect page-whole 1\n" % tab
        if tab == "codes":
            for code in ("MLP", "QuantumESPRESSO", "GROMACS", "NWChem"):
                tabs += "code %s\nwait 200\nexpect page-whole 1\n" % code
    p = run(display, build, e, """
expect min-width-under %(w)d
select cluster
wait 500
tab codes
click code:showhidden
expect code-listed MLP 1
expect min-width-under %(w)d
expect list-whole 1
%(tabs)s
resize 100 600
wait 300
expect list-whole 1
%(tabs)s
expect min-width-under %(w)d
resize 1200 700
wait 300
%(tabs)s
expect min-width-under %(w)d
quit
""" % {"w": LEAST_WIDTH, "tabs": tabs})
    clean(p, "at most %d wide, all five tabs whole at the least width and at "
             "1200" % LEAST_WIDTH)
    for l in sorted(set(l for l in p.stdout.splitlines() if "least client" in l)):
        print("        " + l)


def snapshots(tmp, display, build, out):
    print("snapshots")
    os.makedirs(out, exist_ok=True)
    e = Env(tmp, "snap")
    write(os.path.join(e.ue, "CONFIG.cluster"), "ORCA: /user/orca\nnwchem: -\n")
    write(os.path.join(e.ue, "MyMachines"), MINE)
    p = run(display, build, e, """
select cluster
wait 500
snapshot %s
quit
""" % out)
    clean(p, "a PNG per tab")
    for n in sorted(os.listdir(out)):
        print("        " + os.path.join(out, n))
    check(len([n for n in os.listdir(out) if n.endswith(".png")]) >= 5,
          "five PNGs written")


# ---- #212: discover queues, preview the job script, test a submission ----

#  A machine named localhost asks who "you" are (the locality note).
LOCALUSER = {"ECCE_REALUSER": "tester"}

STUB_NAMES = ("sinfo", "sbatch", "qstat", "qsub", "qdel", "qconf", "bqueues",
              "bsub", "bkill", "msub", "mjobctl", "condor_status",
              "condor_submit")


def stub_clients(tmp):
    """The stand-in schedulers of tests/queues on a directory of their own;
    returns (bin dir, spool dir)."""
    root = os.path.join(tmp, "stubs")
    if not os.path.isdir(root):
        bindir = os.path.join(root, "bin")
        os.makedirs(bindir)
        for n in STUB_NAMES:
            os.symlink(os.path.join(REPO, "tests", "queues", "stubsched.py"),
                       os.path.join(bindir, n))
    return os.path.join(root, "bin"), os.path.join(root, "spool")


def tool_machine(e):
    """A machine on this computer; its scheduler clients are put on the form's
    qmgrPath by the test, unsaved."""
    write(os.path.join(e.ue, "MyMachines"),
          "stubm\tlocalhost\tLinux\tx86_64\tZen4\t4:1\tssh\t:NWChem\t"
          "MN:RD:SD:UN:PW\n")
    #  The test home is under /tmp, which gensub refuses for HTCondor.
    write(os.path.join(e.ue, "CONFIG.stubm"),
          "nwchem: /opt/nwchem\ncondorAllowTmp: true\n")


def split_gutter(text):
    """Preview rows 'gutter | line' -> [(gutter, line)]."""
    out = []
    for row in text.splitlines():
        g, sep, line = row.partition(" | ")
        out.append((g.strip(), line) if sep else (row.strip(), ""))
    return out


def discovery(tmp, display, build, pngs=None):
    print("queue discovery against the stand-in schedulers")
    bindir, spool = stub_clients(tmp)
    e = Env(tmp, "discover")
    tool_machine(e)
    shot = (lambda n: "wait 600\nshot-dialog %s/%s\n" % (pngs, n)) if pngs \
        else (lambda n: "")
    p = run(display, build, e, """
select stubm
tab queues
set qmgr Slurm
set qmgrpath %(bin)s
click discover
expect tool-dialog 1
expect checked disc:list debug,normal,long
%(shot_slurm)spick disc:list debug long
click disc:add
expect tool-dialog 0
expect dirty 1
set queue debug
expect field q-name debug
expect field q-minprocs 1
expect field q-maxprocs 16
expect field q-maxwall 0.5
expect field q-maxmem 47
expect field q-defprocs 0
expect field q-defwall 0
expect field q-defmem 0
set queue long
expect field q-maxprocs 160
expect field q-maxwall 168
expect field q-maxmem 191

set qmgr PBS
click discover
expect checked disc:list workq,short
pick disc:list workq
click disc:add
set queue workq
expect field q-maxprocs 128
expect field q-maxwall 24
expect field q-maxmem 256

set qmgr SGE
click discover
expect checked disc:list all.q,long.q
click disc:add
set queue all.q
expect field q-maxprocs 4
expect field q-maxwall 0
expect field q-maxmem 0
set queue long.q
expect field q-maxprocs 16
expect field q-maxwall 168
expect field q-maxmem 64

set qmgr LSF
click discover
expect checked disc:list normal,priority
click disc:add
set queue normal
expect field q-maxprocs 64
expect field q-maxwall 12
set queue priority
expect field q-maxprocs 16
expect field q-maxwall 1
expect field q-maxmem 8

set qmgr HTCondor
click discover
expect checked disc:list pool
click disc:add
set queue pool
expect field q-maxprocs 8
expect field q-maxmem 48

set qmgr Slurm
set queue long
set q-defwall 4
queue-apply
click discover
pick disc:list long
expect contains disc:status '3 of these are in the list already; adding them updates their limits'
click disc:add
set queue long
expect field q-defwall 4
expect field q-maxwall 168
save
expect dirty 0
quit
""" % {"bin": bindir, "shot_slurm": shot("discover-slurm.png")},
        extra=LOCALUSER, timeout=180)
    clean(p, "Slurm, PBS, SGE, LSF and HTCondor queues discovered and filled in")
    qk = keys(os.path.join(e.ue, "stubm.Q"))
    check(qk.get("long|runlimit") == "10080" and qk.get("long|maxprocessors") == "160"
          and qk.get("long|memlimit") == "191000" and qk.get("long|defrun") == "240",
          "stubm.Q: the discovered limits in the .Q file's units, the default kept: %r"
          % {k: v for k, v in qk.items() if k.startswith("long|")})
    check(qk.get("workq|memlimit") == "256000" and qk.get("workq|runlimit") == "1440"
          and "workq|defprocessors" not in qk,
          "stubm.Q: PBS queue limits, no default written")
    check("route1" not in read(os.path.join(e.ue, "stubm.Q")),
          "a PBS route queue is not offered")
    log = read(os.path.join(spool, "slurm", "commands.log"))
    check("sinfo -h -o %R|%l|%D|%c|%m" in log,
          "the scheduler was asked with sinfo's own format string")

    # a scheduler that is not there: the error is shown, nothing can be added
    e2 = Env(tmp, "discover-fail")
    tool_machine(e2)
    p = run(display, build, e2, """
select stubm
tab queues
set qmgr LSF
set qmgrpath /nonexistent/lsf
click discover
expect tool-dialog 1
expect enabled disc:add 0
expect contains disc:error bqueues
%(shot)sclick disc:cancel
expect tool-dialog 0
expect dirty 1
set qmgr None
click discover
expect message Choose a queue manager first
quit
""" % {"shot": shot("discover-failed.png")}, extra=LOCALUSER)
    clean(p, "a missing scheduler is reported with its own words and adds nothing")
    check(not os.path.exists(os.path.join(e2.ue, "stubm.Q")),
          "nothing was written")


def preview(tmp, display, build, pngs=None):
    print("job script preview from the unsaved form")
    e = Env(tmp, "preview")
    write(os.path.join(e.sc, "CONFIG.cluster"),
          read(os.path.join(e.sc, "CONFIG.cluster")) +
          "slurm {\n#SBATCH --partition=$queue\n#SBATCH --nodes=$nodes\n"
          "#SBATCH --constraint=sitegpu\n}\nsetup {\nmodule load site-mpi\n}\n",
          mode=0o644)
    out = os.path.join(e.root, "preview.txt")
    shot = ("scroll prev:text 'request (site)'\nwait 700\n"
            "shot-dialog %s/preview-request.png\n"
            "scroll prev:text 'env (user)'\nwait 700\n"
            "shot-dialog %s/preview-env.png\n"
            "scroll prev:text 'after (user)'\nwait 700\n"
            "shot-dialog %s/preview-after.png\n" % (pngs, pngs, pngs)) \
        if pngs else ""
    edits = """tab codes
code NWChem
set blk:cenv 'OMP_NUM_THREADS 4\\nPATH /user/bin'
tab job
set blk:wrapup 'echo done >> $runDir/notes'
"""
    p = run(display, build, e, """
select cluster
""" + edits + """expect dirty 1
click preview
expect tool-dialog 1
set prev:code NWChem
set prev:queue short
set prev:nodes 1
set prev:procs 4
set prev:wall 1
set prev:mem 0
click prev:update
%(shot)ssave-field prev:text %(out)s
click prev:close
expect tool-dialog 0
expect dirty 1
quit
""" % {"out": out, "shot": shot})
    clean(p, "the preview opened from the Job script tab on an unsaved form")
    rows = split_gutter(read(out)) if os.path.exists(out) else []

    def section(part, layer=None):
        return [l for g, l in rows if g.split(" (")[0] == part and
                (layer is None or g == "%s (%s)" % (part, layer))]

    check([l for l in section("request", "site") if l] ==
          ["#SBATCH --partition=short", "#SBATCH --nodes=1",
           "#SBATCH --constraint=sitegpu"],
          "request lines: the site's header, placeholders filled: %r"
          % section("request"))
    #  gensub puts its own module-command preamble ahead of the site's text.
    check("ecce_module load site-mpi" in section("before", "site"),
          "before: the site's setup: %r" % section("before")[-3:])
    check([l for l in section("env", "user") if l] ==
          ['export OMP_NUM_THREADS="4"',
           'if [ -n "${PATH+set}" ]; then',
           '  export PATH="${PATH}:/user/bin"', 'else',
           '  export PATH="/user/bin"', 'fi'],
          "environment: the unsaved user Environment: %r"
          % section("env"))
    check([l for l in section("after", "user") if l] ==
          ["echo done >> /path/to/run/notes"],
          "after: the unsaved user wrap-up, $runDir filled: %r" % section("after"))
    check(any(l == "nwchem=/site/nwchem" for l in section("command", "built-in")),
          "command: ECCE's own command line with the site's program path")
    check(rows and rows[0][0] == "ECCE" and rows[0][1] == "#!/bin/sh",
          "the first line is ECCE's")
    check(not os.path.exists(os.path.join(e.ue, "CONFIG.cluster")),
          "the preview wrote no settings file")

    # the same script as the one gensub makes once the form is saved
    p = run(display, build, e, "select cluster\n" + edits + "save\nquit\n")
    clean(p, "the same edits saved")
    gen = os.path.join(e.root, "gen2")
    os.makedirs(gen)
    write(os.path.join(gen, "params"),
          " -H cluster\n -Q Slurm\n -q short\n -c NWChem\n -d cluster.example.org\n"
          " -n 4\n -N 1\n -T 1:00:00\n -w 1:00\n -r /path/to/run\n -i input\n"
          " -o output\n -f %s/submit__x\n" % gen)
    env = dict(os.environ, ECCE_HOME=e.home, ECCE_REALUSERHOME=e.user)
    subprocess.run([os.path.join(REPO, "scripts", "gensub"), "-p",
                    os.path.join(gen, "params")], env=env, cwd=gen, check=True)
    real = [l for l in read(os.path.join(gen, "submit__x")).splitlines()
            if not l.startswith("#  Generated")]
    shown = [l for g, l in rows if not l.startswith("#  Generated")]
    check(shown == real,
          "the preview is line for line the script gensub makes after Save "
          "(%d lines)" % len(real) if shown == real else
          "the preview differs from the saved script: %r"
          % [x for x in zip(shown, real) if x[0] != x[1]][:3])


def preview_admin(tmp, display, build):
    print("job script preview under -admin")
    e = Env(tmp, "preview-admin")
    out = os.path.join(e.root, "preview.txt")
    p = run(display, build, e, """
select cluster
tab job
set blk:header '#SBATCH --partition=$queue\\n#SBATCH --constraint=admin'
click preview
set prev:queue short
set prev:procs 2
click prev:update
save-field prev:text %s
click prev:close
quit
""" % out, args=["-admin"])
    clean(p, "-admin preview")
    rows = split_gutter(read(out)) if os.path.exists(out) else []
    check([l for g, l in rows if g == "request (site)" and l] ==
          ["#SBATCH --partition=short", "#SBATCH --constraint=admin"],
          "the draft site file takes the place of the saved one: %r"
          % [x for x in rows if x[0].startswith("request")])
    check(read(os.path.join(e.sc, "CONFIG.cluster")).count("admin") == 0,
          "nothing was saved")


def kebnekaise_roundtrip(tmp, display, build):
    print("a real Slurm machine, saved by an earlier release, round trip")
    fx = os.path.join(HERE, "fixtures", "kebnekaise")
    e = Env(tmp, "kebnekaise")
    names = ["CONFIG.kebnekaise", "kebnekaise.Q", "MyMachines", "Queues"]
    for n in names:
        shutil.copy(os.path.join(fx, n), os.path.join(e.ue, n))
    #  Only the default account is edited (it is kept in MachPrefs): the
    #  settings files must come back as they were read.
    p = run(display, build, e, """
select kebnekaise
tab job
expect contains setup:codes 'before the calculation for every code except Gaussian-16'
expect contains wrapup:codes 'after the calculation for every code.'
tab codes
code Gaussian-16
expect field code:gaussian-16 /hpc2n/eb/software/gaussian/16.C.02-AVX2/g16/g16
tab queues
expect field default-account
set default-account proj1
save
expect dirty 0
quit
""", extra=LOCALUSER, timeout=180)
    clean(p, "the Job script tab says Gaussian-16 has its own commands; save")
    for n in names:
        a, b = read(os.path.join(fx, n)), read(os.path.join(e.ue, n))
        check(a == b, "%s is unchanged by a save%s" % (n, "" if a == b else
              ":\n" + "".join(difflib.unified_diff(
                  a.splitlines(True), b.splitlines(True), "read", "saved"))[:1500]))
    check("proj1" in read(os.path.join(e.ue, "MachPrefs")),
          "the default account went to MachPrefs")
    #  An account typed as a queue, after Discover queues, is questioned.
    bindir, spool = stub_clients(tmp)
    e = Env(tmp, "discwarn")
    tool_machine(e)
    write(os.path.join(e.ue, "Queues"), "Queues: stubm\n\n"
          "stubm|queueMgrName: Slurm\nstubm|prefFile: stubm.Q\n")
    write(os.path.join(e.ue, "stubm.Q"), "Queues: x\n\nx|minProcessors: 1\n"
          "x|maxProcessors: 8\nx|runLimit: 60\n")
    p = run(display, build, e, """
select stubm
tab queues
set qmgrpath %(bin)s
click discover
click disc:add
set q-name proj1
set q-maxprocs 4
answer no
queue-apply
expect message 'is not one of the queues the scheduler reported'
quit
""" % {"bin": bindir}, extra=LOCALUSER, timeout=180)
    clean(p, "a name that is not one of the scheduler's queues is questioned")


def account_required(tmp, display, build, pngs=None):
    print("a site that requires an account on every submission")
    bindir, spool = stub_clients(tmp)
    e = Env(tmp, "account")
    tool_machine(e)
    write(os.path.join(e.ue, "stubm.Q"),
          "Queues: debug\n\ndebug|minProcessors: 1\ndebug|maxProcessors: 8\n"
          "debug|runLimit: 60\n")
    write(os.path.join(e.ue, "Queues"), "Queues: stubm\n\n"
          "stubm|queueMgrName: Slurm\nstubm|prefFile: stubm.Q\n")
    os.makedirs(os.path.join(spool, "slurm"), exist_ok=True)
    flag = os.path.join(spool, "slurm", "require_account")
    write(flag, "")
    shot = (lambda n: "wait 600\nshot-dialog %s/%s\n" % (pngs, n)) if pngs \
        else (lambda n: "")
    try:
        #  3: the refusal is shown with the command and the site's words; the
        #  account typed in the dialog gets the test through.
        p = run(display, build, e, """
select stubm
tab queues
set qmgrpath %(bin)s
click test-submission
set test:queue debug
click test:run
expect contains test:result 'sbatch --test-only'
expect contains test:result 'Invalid account or account/partition combination'
expect label test:verdict 'Slurm did not accept the script.'
%(shot1)sset test:account proj1
click test:run
expect contains test:result 'sbatch: Job 12346'
expect label test:verdict 'Slurm accepted the script; nothing was submitted (job 12346 would have started).'
%(shot2)sclick test:close
quit
""" % {"bin": bindir, "shot1": shot("test-account-refused.png"),
       "shot2": shot("test-account-accepted.png")},
            extra=LOCALUSER, timeout=180)
        clean(p, "a refused submission is shown with its command and the site's "
                 "reason; with the account it passes")

        #  5 and 4: the default account is saved for the user, ticks
        #  "Allocation accounts used", and fills the Preview and the Test.
        p = run(display, build, e, """
select stubm
tab machine
expect field aa 0
expect dirty 0
set default-account proj7
expect dirty 1
expect field aa 1
tab job
click preview
expect field prev:account proj7
click prev:update
expect contains prev:text '#SBATCH --account=proj7'
%(shot)sset prev:account proj8
click prev:update
expect contains prev:text '#SBATCH --account=proj8'
click prev:close
tab queues
click test-submission
expect field test:account proj7
click test:close
save
expect dirty 0
quit
""" % {"shot": shot("preview-account.png")},
            extra=LOCALUSER, timeout=180)
        clean(p, "the default account is editable, ticks the account box, and "
                 "is used by Preview and Test submission")
        prefs = read(os.path.join(e.ue, "MachPrefs"))
        check("proj7" in prefs, "MachPrefs (where the Launcher reads it) holds "
              "the default account: %r" % prefs[-200:])
        p = run(display, build, e, """
select stubm
tab machine
expect field default-account proj7
expect field aa 1
quit
""", extra=LOCALUSER)
        clean(p, "the saved default account is shown again")
    finally:
        if os.path.exists(flag):
            os.unlink(flag)


def test_submission(tmp, display, build, pngs=None):
    print("test submission against the stand-in schedulers")
    bindir, spool = stub_clients(tmp)
    e = Env(tmp, "testsub")
    tool_machine(e)
    write(os.path.join(e.ue, "stubm.Q"),
          "Queues: debug nosuch\n\n"
          "debug|minProcessors: 1\ndebug|maxProcessors: 8\ndebug|runLimit: 60\n"
          "nosuch|minProcessors: 1\nnosuch|maxProcessors: 8\nnosuch|runLimit: 60\n")
    write(os.path.join(e.ue, "Queues"), "Queues: stubm\n\n"
          "stubm|queueMgrName: Slurm\nstubm|prefFile: stubm.Q\n")
    shot = (lambda n: "wait 600\nshot-dialog %s/%s\n" % (pngs, n)) if pngs \
        else (lambda n: "")
    p = run(display, build, e, """
select stubm
tab queues
set qmgrpath %(bin)s
click test-submission
expect tool-dialog 1
set test:queue debug
set test:procs 4
click test:run
expect contains test:result 'sbatch --test-only'
expect contains test:result 'sbatch: Job 12346 to start at'
expect contains test:result 'in partition debug'
expect label test:verdict 'Slurm accepted the script; nothing was submitted (job 12346 would have started).'
%(shot1)sset test:queue nosuch
click test:run
expect contains test:result 'sbatch: error: invalid partition specified: nosuch'
expect label test:verdict 'Slurm did not accept the script.'
%(shot2)sclick test:close
expect tool-dialog 0

set qmgr PBS
click test-submission
expect enabled test:run 0
click test:run
expect field test:result ''
click test:hold
expect enabled test:run 1
set test:queue debug
click test:run
expect contains test:result 'qsub -h'
expect contains test:result 'qdel 12345.stubserver'
expect label test:verdict 'Job 12345.stubserver was submitted on hold and cancelled.'
%(shot3)sclick test:close

set qmgr SGE
click test-submission
click test:run
expect contains test:result 'qsub -verify'
expect contains test:result 'verification: found suitable queue(s)'
click test:close

set qmgr HTCondor
click test-submission
click test:run
expect contains test:result 'condor_submit -dry-run'
expect contains test:result 'Submitting job(s).'
click test:close
quit
""" % {"bin": bindir, "shot1": shot("test-accepted.png"),
       "shot2": shot("test-refused.png"), "shot3": shot("test-hold.png")},
        extra=LOCALUSER, timeout=180)
    clean(p, "Slurm, PBS, SGE and HTCondor test submissions")
    held = os.path.join(spool, "pbs", "12345")
    check(os.path.exists(os.path.join(held, "held")) and
          os.path.exists(os.path.join(held, "cancelled")) and
          not os.path.exists(os.path.join(held, "stdout")),
          "PBS: the script was held, then cancelled, and never started")
    log = read(os.path.join(spool, "pbs", "commands.log"))
    check("qsub -h " in log and "qdel 12345.stubserver" in log,
          "PBS: the commands the scheduler saw")
    slog = read(os.path.join(spool, "slurm", "commands.log"))
    check(slog.count("sbatch --test-only") == 2 and
          slog.count("sbatch") == 2,
          "Slurm: only --test-only was ever used")
    check(not [n for n in os.listdir(e.user) if n.startswith("ecce-testsub")],
          "the script copied to the machine was removed again")
    check(not os.path.exists(os.path.join(e.ue, "Queues.new")) and
          read(os.path.join(e.ue, "CONFIG.stubm")) ==
          "nwchem: /opt/nwchem\ncondorAllowTmp: true\n",
          "nothing was saved by testing")


def machine_tab_and_modules(tmp, display, build):
    print("Machine tab: per-user fields; Codes tab: Modules, More")
    e = Env(tmp, "machprefs")
    write(os.path.join(e.ue, "CONFIG.mine"), "nwchem: /opt/nwchem\n")
    p = run(display, build, e, """
select mine
tab machine
set run-dir /work/me/runs
set scratch-dir /scratch/me
set default-account proj9
set username me42
expect dirty 1
tab codes
code NWChem
check-block-layout
set code:modules 'GCC/13.2.0 OpenMPI/4.1.6'
expect field code:modules 'GCC/13.2.0 OpenMPI/4.1.6'
set blk:csetup 'echo before'
click code:more
set code:files '*.tmp'
save
expect dirty 0
quit
""", extra=LOCALUSER, timeout=180)
    clean(p, "Machine-tab fields, Modules and a More field are accepted and saved")
    cfg = read(os.path.join(e.ue, "CONFIG.mine"))
    check("NWChemModules: GCC/13.2.0 OpenMPI/4.1.6" in cfg,
          "the machine file holds NWChemModules: %r" % cfg)
    check("NWChemModules" not in "".join(
              read(os.path.join(e.ue, "MachPrefs"))
              if os.path.exists(os.path.join(e.ue, "MachPrefs")) else ""),
          "Modules is a machine-file key, not a preference")
    prefs = read(os.path.join(e.ue, "MachPrefs"))
    for v in ("/work/me/runs", "/scratch/me", "proj9", "me42"):
        check(v in prefs, "MachPrefs (per user) holds %s" % v)
    p = run(display, build, e, """
select mine
tab machine
expect field run-dir /work/me/runs
expect field scratch-dir /scratch/me
expect field default-account proj9
expect field username me42
tab codes
code NWChem
expect field code:modules 'GCC/13.2.0 OpenMPI/4.1.6'
expect dirty 0
quit
""", extra=LOCALUSER, timeout=180)
    clean(p, "the Machine-tab fields and Modules are shown again")


def program_paths_survive_machine_tab(tmp, display, build):
    print("Machine-tab fields leave every code's program path alone")
    e = Env(tmp, "progpaths")
    write(os.path.join(e.ue, "CONFIG.mine"),
          "Gaussian-16: /opt/g16/g16\nGROMACS: /opt/gmx/bin/gmx\n")
    p = run(display, build, e, """
select mine
tab codes
code Gaussian-16
expect field code:gaussian-16 /opt/g16/g16
tab machine
set default-account proj5
set run-dir /work/me/runs
save
quit
""", extra=LOCALUSER, timeout=180)
    clean(p, "Account and Run directory saved")
    cfg = read(os.path.join(e.ue, "CONFIG.mine"))
    check("Gaussian-16: /opt/g16/g16" in cfg and "proj5" not in cfg,
          "the Gaussian-16 program is unchanged: %r" % cfg)


def find_before_save_with_stale_prefs(tmp, display, build):
    print("Find on a new machine whose name has an old MachPrefs line")
    e = Env(tmp, "staleprefs")
    write(os.path.join(e.ue, "MachPrefs"),
          "stalebox:\tandy|||/home/andy/jobs|/home/andy/scratch||0|1|0|0|0|0\n")
    p = run(display, build, e, """
new
set name stalebox
set fullname stalebox.invalid
set username tester
tab codes
code CP2K
click code:find
quit
""", extra=LOCALUSER)
    check(p.returncode == 0, "no crash (exit %d)" % p.returncode)
    clean(p, "Find before the machine is saved")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--build", required=True)
    ap.add_argument("--snapshots")
    ap.add_argument("--job-pngs")
    ap.add_argument("--codes-pngs")
    ap.add_argument("--help-pngs")
    ap.add_argument("--queues-pngs")
    ap.add_argument("--tools-pngs")
    ap.add_argument("--only", help="run just this scenario function")
    ap.add_argument("--exclude-pngs", help="folder for excluded_nodes' pictures")
    a = ap.parse_args()
    global PNGS
    PNGS = a.exclude_pngs and os.path.abspath(a.exclude_pngs)
    build = os.path.abspath(a.build)
    if not os.access(os.path.join(build, "machregister"), os.X_OK):
        print("SKIP  no machregister in " + build)
        return 77
    try:
        from xdisplay import Display, DisplayUnavailable
        disp = Display()
        disp.__enter__()
    except Exception as exc:   # no Xvfb
        print("SKIP  " + str(exc))
        return 77
    tmp = tempfile.mkdtemp(prefix="ecce-machreg-")
    try:
        if a.only:
            globals()[a.only](tmp, disp, build)
        elif a.tools_pngs:
            out = os.path.abspath(a.tools_pngs)
            os.makedirs(out, exist_ok=True)
            discovery(tmp, disp, build, out)
            preview(tmp, disp, build, out)
            test_submission(tmp, disp, build, out)
            account_required(tmp, disp, build, out)
            for n in sorted(os.listdir(out)):
                print("        " + os.path.join(out, n))
        elif a.help_pngs:
            out = os.path.abspath(a.help_pngs)
            os.makedirs(out, exist_ok=True)
            help_button(tmp, disp, build, out)
        elif a.queues_pngs:
            queues_pngs(tmp, disp, build, os.path.abspath(a.queues_pngs))
        elif a.codes_pngs:
            codes_pngs(tmp, disp, build, os.path.abspath(a.codes_pngs))
            job_script_pngs(tmp, disp, build, os.path.abspath(a.codes_pngs))
        elif a.job_pngs:
            job_script_pngs(tmp, disp, build, os.path.abspath(a.job_pngs))
        elif a.snapshots:
            snapshots(tmp, disp, build, os.path.abspath(a.snapshots))
            stage3_pngs(tmp, disp, build, os.path.abspath(a.snapshots))
        else:
            user_mode(tmp, disp, build)
            site_machine(tmp, disp, build)
            site_machine(tmp, disp, build, remote=True)
            delete_prompt_lists_files(tmp, disp, build)
            allocation_profiles(tmp, disp, build)
            fixes(tmp, disp, build)
            help_button(tmp, disp, build)
            queue_defaults(tmp, disp, build)
            slurm_time_limit_warning(tmp, disp, build)
            excluded_nodes(tmp, disp, build)
            submit_site_comment()
            admin_mode(tmp, disp, build)
            remote_admin(tmp, disp, build)
            for m in ("user", "remote", "admin"):
                connection_tab(tmp, disp, build, m)
            for m in ("user", "remote", "admin"):
                ctx = job_script_tab(tmp, disp, build, m)
                job_script_advanced(tmp, disp, build, m, ctx)
            for m in ("user", "remote", "admin"):
                codes_tab(tmp, disp, build, m)
            codes_retired(tmp, disp, build)
            codes_skeleton(tmp, disp, build)
            codes_find(tmp, disp, build)
            codes_add(tmp, disp, build)
            codes_add_cut_short(tmp, disp, build)
            mlp_setup(tmp, disp, build)
            find_before_save_with_stale_prefs(tmp, disp, build)
            discovery(tmp, disp, build)
            preview(tmp, disp, build)
            preview_admin(tmp, disp, build)
            test_submission(tmp, disp, build)
            account_required(tmp, disp, build)
            machine_tab_and_modules(tmp, disp, build)
            layout(tmp, disp, build)
            kebnekaise_roundtrip(tmp, disp, build)
    finally:
        disp.__exit__(None, None, None)
        shutil.rmtree(tmp, ignore_errors=True)
    print("%d passed, %d failed" % (passed, failed))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
