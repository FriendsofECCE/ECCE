#!/usr/bin/env python3
"""The compute nodes a machine's jobs must not run on (#1401).

excludeNodes in CONFIG.<machine> becomes #SBATCH --exclude in the job script,
joined to one the request lines already have; a value that is not a node list
never reaches the script; other queue managers get nothing. gensub's check and
the C++ one (include/tdat/ExcludeNodes.H) are run on the same lists. With
--build also the ecce-exclude-nodes command. Generated scripts only: nothing
is submitted anywhere.

    tests/queues/exclude_nodes_test.py [--build build]
"""

import argparse
import importlib.machinery
import importlib.util
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import run_tests as q   # noqa: E402

GOOD = {
    "cn1": "cn1",
    "b-cn[1706-1708]": "b-cn[1706-1708]",
    "b-cn[1706-1708], b-cn1801": "b-cn[1706-1708],b-cn1801",
    " a ,\tb": "a,b",
    "cn[001-010,017].site.org": "cn[001-010,017].site.org",
    "r[1-2]n[3,5]": "r[1-2]n[3,5]",
}
BAD = ["", " ", ",", "a,", ",a", "a,,b", "a b", "cn[", "cn[]", "cn]", "cn[1-]",
       "cn[-3]", "cn[5-2]", "cn[1-2-3]", "cn[a-b]", "cn[1,]", "[1-3]", "-x",
       "cn1 --account=other", "cn1\n#SBATCH --account=other", "cn1\nrm -rf x",
       "cn1\n", "cn1;reboot", "$(reboot)", "`reboot`", "cn$account", "/etc/passwd",
       "./list", "cn*", "cn1#", "cn'1'", 'cn"1"', "cn\\1", "cnå1",
       "cn[1234567890]"]

DRIVER = r"""
#include <cstdio>
#include <fstream>
#include <iostream>
#include <iterator>
#include "%s/include/tdat/ExcludeNodes.H"
int main(int c, char** v)
{
  for (int i = 1; i < c; i++) {
    std::ifstream f(v[i], std::ios::binary);
    std::string s((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>()), o;
    std::map<std::string, std::string> cfg;
    cfg["excludenodes"] = s;
    bool ok = ExcludeNodes::parse(s, o);
    std::cout << (ok ? "+" + o : "-") << "|"
              << (ExcludeNodes::warning(cfg, "Slurm").empty() ? "quiet" : "warns") << "|"
              << (ExcludeNodes::warning(cfg, "PBS").empty() ? "quiet" : "warns") << "|"
              << (ExcludeNodes::refusal(cfg, "Slurm", "x: Invalid node name specified").empty()
                  ? "" : "explains")
              << (ExcludeNodes::refusal(cfg, "Slurm", "x: Invalid account").empty() ? "" : "wrong")
              << "\n";
  }
}
"""

failures = []


def check(ok, what):
    print("  %s %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)
    return ok


def gensubModule():
    path = os.path.join(REPO, "scripts", "gensub")
    sys.dont_write_bytecode = True
    sys.path.insert(0, os.path.dirname(path))
    loader = importlib.machinery.SourceFileLoader("gensub_mod", path)
    spec = importlib.util.spec_from_loader("gensub_mod", loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


def lists(tmp):
    """The same answer from gensub and from C++, and the right one."""
    host = gensubModule().hostList
    cases = [(t, w) for t, w in GOOD.items()] + [(t, None) for t in BAD]
    wrong = [t for t, w in cases if host(t) != w]
    check(not wrong, "gensub: %d lists taken, %d refused %s" % (len(GOOD), len(BAD), wrong or ""))
    if not shutil.which("g++"):
        print("  SKIP no g++: the C++ check is not compared")
        return
    src, exe = os.path.join(tmp, "x.C"), os.path.join(tmp, "x")
    with open(src, "w") as h:
        h.write(DRIVER % REPO)
    subprocess.run(["g++", "-O0", "-Wall", "-Werror", "-o", exe, src], check=True)
    files = []
    for i, (t, _) in enumerate(cases):
        files.append(os.path.join(tmp, "case%d" % i))
        with open(files[-1], "w", encoding="utf-8") as h:
            h.write(t)
    out = subprocess.run([exe] + files, stdout=subprocess.PIPE, text=True,
                         check=True).stdout.splitlines()
    want = ["%s|%s|quiet|%s" % ("-" if w is None else "+" + w,
                                "warns" if w is None and t else "quiet",
                                "explains" if w else "") for t, w in cases]
    wrong = [(c[0], o) for c, o, w in zip(cases, out, want) if o != w]
    check(len(out) == len(want) and not wrong,
          "C++: the same, and the launch warns about a list it cannot use %s" % (wrong or ""))


def scripts():
    g = q.Gensub()
    p = q.PROFILES["basic"]

    def directives(text):
        return [l for l in text.splitlines() if l.startswith("#SBATCH")]

    def make(cfg, mgr="slurm", **kw):
        g.config(cfg)
        return g.normalise(g.script(mgr, "nwchem", p, **kw))
    try:
        plain = make("")
        check("--exclude" not in plain, "no list: no --exclude")
        text = make("excludeNodes: b-cn[1706-1708], b-cn1801\n")
        new = [l for l in text.splitlines() if l not in plain.splitlines()]
        check(new == ["#SBATCH --exclude=b-cn[1706-1708],b-cn1801"],
              "one line added: %s" % new)
        body = text.splitlines()
        first = next((i for i, l in enumerate(body) if l.strip() and not l.startswith("#")), 0)
        at = [i for i, l in enumerate(body) if "--exclude" in l]
        check(at and at[0] < first, "above the first command, where sbatch reads it")

        head = "Slurm {\n#SBATCH --partition=$queue\n%s\n}\nexcludeNodes: cn9\n"
        for own in ("#SBATCH --exclude=cn[1-3]", "#SBATCH -x cn[1-3]",
                    '#SBATCH --qos=low --exclude "cn[1-3]"'):
            text = make(head % own)
            check(directives(text)[-1] == "#SBATCH --exclude=cn[1-3],cn9",
                  "joined to the request lines' own: %s" % own)
        text = make("excludeNodes: cn9\n", request="#SBATCH --exclude=cn4")
        check(directives(text)[-1] == "#SBATCH --exclude=cn4,cn9", "joined to the queue's own")
        text = make(head % "#SBATCH --exclude=/etc/bad-nodes")
        check(directives(text)[-1] == "#SBATCH --exclude=/etc/bad-nodes" and
              "excludeNodes is not used" in text, "a node file keeps its line; the script says so")
        text = make(head % "#SBATCH --exclusive")
        check(directives(text)[-1] == "#SBATCH --exclude=cn9", "--exclusive is another option")

        for bad in ("cn1 --account=other", "cn1;reboot", "$(reboot)", "/etc/passwd"):
            text = make("excludeNodes: %s\n" % bad)
            check(directives(text) == directives(plain) and bad not in text and
                  "no node is excluded" in text, "never in the script: %s" % bad)
        text = make("excludeNodes {\ncn1\n#SBATCH --account=other\nreboot\n}\n")
        check(directives(text) == directives(plain) and "reboot" not in text,
              "never in the script: a block with more lines")

        for mgr in ("pbs", "lsf", "moab", "sge", "htcondor", "shell"):
            check(make("excludeNodes: cn1\n", mgr) == make("", mgr),
                  "%s: the script is unchanged" % mgr)
    finally:
        g.close()


def command(build, tmp):
    exe = os.path.join(build, "ecce-exclude-nodes")
    if not os.access(exe, os.X_OK):
        check(False, "ecce-exclude-nodes is built")
        return
    home, user = os.path.join(tmp, "home"), os.path.join(tmp, "user")
    ue, sc = os.path.join(user, ".ECCE"), os.path.join(home, "siteconfig")
    os.makedirs(ue)
    os.makedirs(os.path.join(home, "data"))
    os.symlink(os.path.join(REPO, "data", "client"), os.path.join(home, "data", "client"))
    shutil.copytree(os.path.join(REPO, "siteconfig"), sc)
    row = "%s\t%s.example.org\tLinux\tx86_64\tZen4\t32:4\tssh\t:NWChem\tMN:RD:SD:UN:PW:Q:TL\n"

    def put(path, text):
        with open(path, "w") as h:
            h.write(text)
    put(os.path.join(ue, "MyMachines"), row % ("keb", "keb") + row % ("old", "old"))
    put(os.path.join(ue, "Queues"), "Queues: keb old\nkeb|queueMgrName: Slurm\n"
        "keb|prefFile: keb.Q\nold|queueMgrName: PBS\nold|prefFile: old.Q\n")
    for m in ("keb", "old"):
        put(os.path.join(ue, m + ".Q"), "Queues: batch\n\nbatch|minProcessors: 1\n"
            "batch|maxProcessors: 28\nbatch|runLimit: 10080\n")
    cfg = os.path.join(ue, "CONFIG.keb")
    kept = "# mine\nNWChem: /opt/nwchem\n"
    put(cfg, kept)
    env = dict(os.environ, ECCE_HOME=home, ECCE_REALUSERHOME=user, HOME=user,
               ECCE_REALUSER="tester")
    env.pop("ECCE_REMOTE_SERVER", None)

    def run(*args):
        r = subprocess.run([exe] + list(args), env=env, cwd=tmp, text=True,
                           stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=60)
        return r.returncode, r.stdout.strip(), r.stderr.strip()

    def text():
        with open(cfg) as h:
            return h.read()
    r = run("keb")
    check(r[:2] == (0, "keb: none"), "show: none %s" % (r,))
    r = run("keb", "cn[1-3], cn9")
    check(r[:2] == (0, "keb: cn[1-3],cn9") and "excludeNodes: cn[1-3],cn9\n" in text() and
          all(l in text() for l in kept.splitlines()), "set, the rest of the file kept %s" % (r,))
    before = text()
    r = run("keb", "cn1 --account=x")
    check(r[0] == 1 and "separated by commas" in r[2] and text() == before,
          "a bad list is refused and nothing is written")
    r = run("keb", "--none")
    check(r[:2] == (0, "keb: none") and "xcludeNodes" not in text(), "--none removes it %s" % (r,))
    put(os.path.join(sc, "CONFIG.keb"), "excludeNodes: site[1-2]\n")
    check(run("keb")[1] == "keb: site[1-2]", "the site's list applies")
    r = run("keb", "--none")
    check(r[1] == "keb: none" and "excludeNodes: -" in text(), "--none switches the site's off")
    check(run("keb", "--site")[1] == "keb: site[1-2]", "--site goes back to it")
    r = run("old", "cn1")
    check(r[0] == 1 and "Slurm" in r[2] and not os.path.exists(os.path.join(ue, "CONFIG.old")),
          "PBS: refused, no file written %s" % (r,))
    check(run("nosuch")[0] == 2 and run()[0] == 64 and run("keb", "--help")[0] == 64,
          "unknown machine 2, usage 64")


def refused(build):
    """A launch that Slurm refuses for a node it does not know shows the list.
    sbatch is a stand-in giving the real one's answer (Slurm 24.11)."""
    q.harness.prerequisites(build, ())
    s = q.harness.Session(build, "exclude", {"MOPAC": "/bin/true"})
    try:
        bindir = os.path.join(s.state, "standin")
        os.makedirs(bindir, exist_ok=True)
        got = os.path.join(bindir, "script")
        sbatch = os.path.join(bindir, "sbatch")
        with open(sbatch, "w") as h:
            h.write('#!/bin/sh\ncat "$1" > %s\nif grep -q "^#SBATCH --exclude=.*gone" "$1"; then\n'
                    '  echo "sbatch: error: Batch job submission failed: Invalid node name specified" >&2\n'
                    'else\n  echo "sbatch: error: Batch job submission failed: Invalid account" >&2\n'
                    'fi\nexit 1\n' % got)
        os.chmod(sbatch, 0o755)
        for name, nodes in (("exgone", "gone[1-2],cn9"), ("exother", "cn9")):
            s.registerMachine(name, "Slurm", {"MOPAC": "/bin/true"}, queues=("normal",),
                              config={"qmgrPath": bindir, "excludeNodes": nodes})
        if not check(s.services(True), "services came up"):
            return
        rundir = os.path.join(s.state, "jobs")
        os.makedirs(rundir, exist_ok=True)
        for name, nodes, says in (("exgone", "gone[1-2],cn9", True), ("exother", "cn9", False)):
            url, out = s.create("on-" + name, "mopac_es", q.MOPAC_DECK, "mopac.mop", rundir,
                                machine=name, extra=["queue=normal"])
            if not check(url is not None, "%s: calculation created" % name):
                continue
            rc, out = s.driver("launch", url)
            with open(got) as h:
                check("#SBATCH --exclude=%s\n" % nodes in h.read(), "%s: the list was submitted" % name)
            line = "The excluded nodes of this machine are %s." % nodes
            check(rc != 0 and (line in out) == says and "Batch job submission failed" in out,
                  "%s: the failed launch %s the list: %s" % (
                      name, "shows" if says else "does not show", out.strip()[-300:]))
    finally:
        left = s.stop()
        if left:
            print("processes left running: %r" % left)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--build")
    a = ap.parse_args()
    tmp = tempfile.mkdtemp(prefix="ecce-exclude-")
    try:
        lists(tmp)
        scripts()
        if a.build:
            command(os.path.abspath(a.build), tmp)
            refused(os.path.abspath(a.build))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print("%d failure(s)" % len(failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
