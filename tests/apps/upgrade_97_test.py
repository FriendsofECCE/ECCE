#!/usr/bin/env python3
"""A user of ECCE 9.7.0 starts this version, headless.

    tests/apps/upgrade_97_test.py            (ECCE_TEST_HOME, ECCE_TEST_WRAPPERS)

The user's state is made from the commit of 9.7.0 (tests/packs/old_97.py): a
~/.ECCE with a registered machine, its paths and queue, and local data with one
stored calculation of every code; those of codes 9.7.0 had no example of
(CP2K, MLP, Gaussian 09 and 03) are another one relabelled.  Not GROMACS: its
calculations are studies of several runs.

  offered      the codes in New: a new user gets ECCE's own programs, also at
               the next start; a user of 9.7.0 who never chose gets the codes
               9.7.0 offered, ticked in Preferences > Codes once (LAMMPS, new
               here, is not among them), and an untick then stays; a pack
               installed by hand after that (LAMMPS) is offered at once and
               goes with the pack; a choice made in 9.7.0 or in this version
               stays as it was
  open         every calculation has its summary, and its code is there
  properties   the Viewer lists its results
  untouched    looking changes nothing in the user's folder or data
  back         with ECCE_TEST_OLD_HOME and ECCE_TEST_OLD_WRAPPERS (an installed
               9.7.0) that version then reads the same, listing the same results

ECCE_UPGRADE_ONLY="orca mopac" takes these calculations only.
What needs no program (inputs, job scripts, types) is in
tests/packs/upgrade_97_test.py.  Exit 77 (skip) without an install, Xvfb or
the history of the repository.
"""
import hashlib
import os
import re
import shutil
import socket
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "..", "packs"))

import apps       # noqa: E402
import isolate    # noqa: E402
import old_97     # noqa: E402
import run_tests  # noqa: E402

EX = old_97.EXAMPLES + "/"
CALCS = [   # name, stored calculation, the code it is made to be
    ("orca", EX + "getting-started/orca-benzene/stored/benzene", ""),
    ("ecceqm", EX + "getting-started/ecceqm-water/stored/water", ""),
    ("nwchem", EX + "getting-started/nwchem-methane/stored/methane", ""),
    ("mopac", EX + "getting-started/mopac-ammonia/stored/ammonia", ""),
    ("xtb", EX + "getting-started/xtb-water/stored/water_xtb", ""),
    ("qe", EX + "genchem/diffraction/qe-kcl/stored/kcl", ""),
    ("crest", EX + "test/code-icons/crest-zinc-aqua/stored/zinc_aqua_topology", ""),
    ("vina", EX + "docking/acetylcholinesterase-huprine/stored/ache_huprine", ""),
    ("g16", EX + "workflows/sn2-cl-ch3br/g16-irc/stored/sn2_irc", ""),
    ("g09", EX + "workflows/sn2-cl-ch3br/g16-product/stored/sn2_product", "Gaussian-09"),
    ("g03", EX + "workflows/sn2-cl-ch3br/g16-product/stored/sn2_product", "Gaussian-03"),
    ("cp2k", EX + "genchem/diffraction/qe-kcl/stored/kcl", "CP2K"),
    ("mlp", EX + "getting-started/xtb-water/stored/water_xtb", "MLP"),
]
REGISTERED = ("ORCA", "Gaussian-16", "MOPAC", "GROMACS", "Gaussian-09")
THIS = socket.gethostname().split(".")[0]
FILES = {   # with this computer, or the first start registers it and what is on the PATH
    "MyMachines": "%s\t%s\tUnspecified\tUnspecified\tUnspecified\t4:1\tssh\t:ORCA\tMN:RD:SD:UN:PW\n" % (THIS, THIS) +
                  "clusterbox\tclusterbox.invalid\tUnspecified\tUnspecified\tUnspecified\t8:2\tssh\t:%s\t"
                  "MN:RD:SD:UN:PW:Q:TL:MM\n" % ":".join(REGISTERED),
    "CONFIG.clusterbox": "".join("%s: /opt/codes/%s/exe\n" % (c, c) for c in REGISTERED) +
                         "ORCAModules: GCC/12 ORCA/6\n",
    "Queues": "Queues: clusterbox\nclusterbox|queueMgrName: Slurm\nclusterbox|queueMgrVersion: 2.0~\n"
              "clusterbox|prefFile: clusterbox.Q\n",
    "clusterbox.Q": "Queues: batch\nbatch|minProcessors: 1\nbatch|maxProcessors: 16\nbatch|runLimit: 600\n"
                    "batch|memLimit: 0\nbatch|scratchLimit: 0\n",
}
failures = []


def check(ok, what, detail=""):
    print("%s  %s" % ("ok  " if ok else "FAIL", what), flush=True)
    if not ok:
        failures.append(what)
        if detail:
            print("      " + str(detail)[-1500:].replace("\n", "\n      "))
    return ok


def answer(log, command):
    tag = "ECCE_TEST_ORGANIZER: %s: " % command
    hits = [l.split(tag, 1)[1] for l in log.splitlines() if tag in l]
    return hits[-1] if hits else None


def digest(root):
    found = {}
    for base, _dirs, names in os.walk(root):
        for name in names:
            #  Two notes of open programs; the Viewer adds ECCE's own NPA charges
            #  to the results file when they are shown first, as 9.7.0 did.
            if name in (".ecce-in-use", ".ecce-meta.lock", "results.h5"):
                continue
            path = os.path.join(base, name)
            with open(path, "rb") as handle:
                data = handle.read()
            if name == ".ecce-meta":        # the Viewer notes that it was looked at
                data = re.sub(rb"(?m)^\.\t\S*:reviewed(Date)?\t.*\n", b"", data)
            found[os.path.relpath(path, root)] = hashlib.sha1(data).hexdigest()
    return found


def changes(before, after):
    return sorted(set(before.items()) ^ set(after.items()))[:12]


def organizer(display, work, data, commands, env=None):
    cmds = os.path.join(work, "commands")
    with open(cmds, "w") as handle:
        handle.write("\n".join(commands + ["probe"]) + "\n")
    env = dict(env or {}, ECCE_TEST_ORGANIZER=cmds, ECCE_LOCAL_DATA=data, ECCE_PACK_NO_NETWORK="1")
    result = apps.run(display, "organizer", windowTimeout=90, settle=90, env=env)
    log = result.log or ""
    check(not result.crashed and answer(log, "probe") is not None, "the Organizer ran through",
          "%s\n%s" % (result.signalName if result.crashed else result.note, log[-2500:]))
    return log


def results(display, work, data, url):
    """The rows of the Viewer's Properties list."""
    script = os.path.join(work, "viewer")
    with open(script, "w") as handle:
        handle.write("wait 4000\nplist\nquit\n")
    result = apps.run(display, "builder", ["-context", url], windowTimeout=60, settle=150,
                      env={"ECCE_BUILDER_SCRIPT": script, "ECCE_PANEL_MODE": "detail", "ECCE_LOCAL_DATA": data})
    rows = re.findall(r"^BUILDER: entry (.*)$", result.log or "", re.M)
    return sorted(set(r.strip() for r in rows)), result


# Unasked, New offers only the programs that come with ECCE, also to a user
# of 9.7.0 who never chose (CodeChoice::defaultShown).
OWN = {"ECCE-QM", "ECCE-SE", "ECCE-MD", "ECCE-PW", "MLP"}


def offered_unasked():
    return OWN & (set(old_97.CODES) | {"LAMMPS", "Gaussian-09", "Gaussian-03"})


def offered_by_970():
    """Without a choice: ECCE-QM and the codes of a machine of the site or user."""
    names = set(REGISTERED) | {"ECCE-QM"}
    for line in old_97.text("siteconfig/Machines").split("\n"):
        if line and not line.startswith("#"):
            names |= set(line.split("\t")[7].split(":"))
    return names & set(old_97.CODES)


def _codes_list(value):
    """A string list as Preferences stores it: a backslash, the separator, the items."""
    value = value.strip()
    if len(value) >= 2 and value[0] == "\\":
        return [w for w in value[2:].split(value[1]) if w]
    return value.split()


def choice(user):
    """The codes ticked in Preferences > Codes, None when the user never chose."""
    path = os.path.join(user, "EcceGlobal")
    if not os.path.exists(path):
        return None
    for line in open(path):
        if line.upper().startswith("CODES.SHOWN:"):  # saved in capitals
            words = _codes_list(line.split(":", 1)[1])
            return words[1:] if words[:1] == ["chosen"] else None
    return None


def set_choice(user, codes, keep_others=False, offered_rows=None):
    """Store CODES as the choice (None: no choice); drops the other Codes.*
    lines unless KEEP_OTHERS, and writes the rows of this version's
    Preferences when OFFERED_ROWS is given."""
    path = os.path.join(user, "EcceGlobal")
    lines = open(path).read().splitlines(True) if os.path.exists(path) else []
    drop = ("CODES.SHOWN:",) if keep_others else ("CODES.",)
    lines = [l for l in lines if not l.upper().startswith(drop)]
    if codes is not None:
        lines.append("Codes.Shown:\t\\ chosen %s\n" % " ".join(codes))
    if offered_rows is not None:
        lines.append("Codes.Offered:\t\\ %s\n" % " ".join(offered_rows))
    with open(path, "w") as handle:
        handle.write("".join(lines))


def hand_installed_after_upgrade(display, work, data, before):
    """Install a newer LAMMPS pack into a user layer, start, remove it, start."""
    shipped = os.path.join(apps.INSTALL, "data", "client", "packs", "LAMMPS", "manifest.json")
    if not os.path.isfile(shipped):
        print("--    a pack installed by hand after the upgrade: the install has no LAMMPS pack")
        return
    import make_fixture  # noqa: E402  (puts tools/packs on sys.path)
    import build_pack    # noqa: E402
    layer = os.path.join(work, "packs-user")
    os.makedirs(layer, exist_ok=True)
    dirs = os.pathsep.join([layer] + [d for d in os.environ.get("ECCE_PACK_DIRS", "").split(os.pathsep) if d])
    env = {"ECCE_PACK_DIRS": dirs}

    def ecce_pack(args):
        proc = subprocess.run([sys.executable, os.path.join(str(make_fixture.REPO), "scripts", "ecce-pack")] + args,
                              env=dict(os.environ, ECCE_PACK_DIRS=dirs, ECCE_HOME=apps.INSTALL,
                                       ECCE_PACK_NO_NETWORK="1"),
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
        return proc.returncode, proc.stdout

    spec = build_pack.read_spec(os.path.join(str(make_fixture.REPO), "packs", "LAMMPS", "pack.txt"))
    spec["version"] = "99.0.0"
    rc, out = ecce_pack(["install", str(build_pack.build(spec, os.path.join(work, "zip")))])
    if not check(rc == 0 and os.path.isfile(os.path.join(layer, "LAMMPS", "manifest.json")),
                 "after the upgrade, a newer LAMMPS pack installs by hand", out):
        return
    got = offered(organizer(display, work, data, ["packs codes"], env))
    check(got == before | {"LAMMPS"},
          "after the upgrade, LAMMPS installed by hand: offered at once, the untick of ORCA stays",
          (got, before | {"LAMMPS"}))
    rc, out = ecce_pack(["remove", "LAMMPS"])
    check(rc == 0, "the hand-installed LAMMPS is removed", out)
    got = offered(organizer(display, work, data, ["packs codes"], env))
    check(got == before, "after the upgrade, hand-installed LAMMPS removed: the tick went with it",
          (got, before))


def offered(log):
    codes = answer(log, "packs codes")
    return None if codes is None else set(codes.split(",")) & (set(old_97.CODES) | {"LAMMPS", "Gaussian-09", "Gaussian-03"})


def looked_at(display, work, data, urls, who):
    seen = {}
    log = organizer(display, work, data, ["packs codes"] + [c + " " + u for u in urls.values()
                                                            for c in ("summary", "packs missing")])
    for name, url in urls.items():
        rows, result = results(display, work, data, url)
        seen[name] = (answer(log, "summary " + url) or "", rows)
        check(seen[name][0].startswith("ok") and "Formula=<none>" not in seen[name][0],
              "%s: %s: the summary shows it" % (who, name), seen[name][0] or log[-1500:])
        check(rows and not result.crashed, "%s: %s: %d results in the Viewer" % (who, name, len(rows)),
              (result.log or "")[-1500:])
    return log, seen


def run(display):
    state = os.environ["ECCE_REALUSERHOME"]
    user = os.path.join(state, ".ECCE")
    work = tempfile.mkdtemp(prefix="ecce-upg97-")
    try:
        data = os.path.join(work, "data")
        os.makedirs(data)
        #  A new user first: ECCE's own programs, and still at the next start,
        #  when the first start has imported the examples.
        fresh = offered(organizer(display, work, data, ["packs codes"]))
        check(fresh == offered_unasked(), "a new user: ECCE's own programs", fresh)
        check(choice(user) is None, "a new user: no choice is stored for them", choice(user))
        with open(os.path.join(user, "Organizer"), "a") as handle:
            handle.write("Organizer.ExampleSet:\t59\n")
        fresh = offered(organizer(display, work, data, ["packs codes"]))
        check(fresh == offered_unasked(), "a new user's next start: still ECCE's own programs", fresh)

        #  Now the user of 9.7.0, whose first start there imported its examples.
        set_choice(user, None)
        with open(os.path.join(user, "Organizer"), "w") as handle:
            handle.write("Organizer.ExampleSet:\t52\n")
        for name, text in FILES.items():
            with open(os.path.join(user, name), "w") as handle:
                handle.write(text)
        project = os.path.join(data, "users", "local", "MyWork")
        os.makedirs(project, exist_ok=True)
        with open(os.path.join(project, ".ecce-meta"), "w") as handle:
            handle.write(".\t%scontenttype\t\tecceProject\n" % old_97.NAMESPACE)
        urls = {}
        only = os.environ.get("ECCE_UPGRADE_ONLY", "").split()
        for name, stored, code in CALCS:
            if only and name not in only:
                continue
            folder = old_97.write_stored(stored, os.path.join(project, name))
            if code:
                old_97.become(folder, code)
            urls[name] = "file://" + str(folder)
        before = digest(data)

        log, seen = looked_at(display, work, data, urls, "9.7.0's data")
        want = offered_by_970()
        check(offered(log) == want, "no choice made in 9.7.0: the codes it offered (LAMMPS is new)",
              (offered(log), want))
        check(want <= set(choice(user) or ()), "no choice made in 9.7.0: those codes are ticked in Preferences",
              choice(user))
        for name, url in urls.items():
            got = answer(log, "packs missing " + url)
            check(got == "none", "%s: its code came with ECCE" % name, got or log[-1500:])
        check(digest(data) == before, "looking at them changed no calculation", changes(before, digest(data)))
        now = {n: open(os.path.join(user, n)).read() for n in FILES}
        check(now == FILES, "the registered machine is as it was", [n for n in FILES if now[n] != FILES[n]])

        #  The user unticks ORCA: the next start ticks nothing again.
        ticked = choice(user) or []
        set_choice(user, [c for c in ticked if c != "ORCA"], keep_others=True)
        got = offered(organizer(display, work, data, ["packs codes"]))
        check(got == want - {"ORCA"}, "unticked after the upgrade: stays unticked at the next start",
              (got, want - {"ORCA"}))

        #  After the upgrade the user installs LAMMPS by hand (not a 9.7.0 code):
        #  the stored upgrade choice does not hide it, the untick stays, and the
        #  tick goes with the pack.
        hand_installed_after_upgrade(display, work, data, want - {"ORCA"})

        #  A choice made in this version, by a user of 9.7.0, is left alone.
        set_choice(user, ["ORCA"], offered_rows=sorted(set(old_97.CODES) | {"LAMMPS"}))
        got = offered(organizer(display, work, data, ["packs codes"]))
        check(got == {"ORCA"}, "a choice made in this version stays as it was", got)

        #  The line as 9.7.0 stores a choice: a marker, then the codes.
        set_choice(user, ["ORCA", "xTB", "CP2K"])
        log = organizer(display, work, data, ["packs codes"])
        check(offered(log) == {"ORCA", "xTB", "CP2K"}, "a choice made in 9.7.0 stays as it was",
              offered(log))

        old = [os.environ.get("ECCE_TEST_OLD_HOME"), os.environ.get("ECCE_TEST_OLD_WRAPPERS")]
        if not all(old):
            print("--    going back to 9.7.0: ECCE_TEST_OLD_HOME and ECCE_TEST_OLD_WRAPPERS not set")
            return
        keep = (apps.INSTALL, apps.WRAPPERS, dict(os.environ))
        apps.stopServices(display)
        try:
            apps.INSTALL, apps.WRAPPERS = old
            os.environ["ECCE_TEST_ANY_VERSION"] = os.environ["ECCE_TEST_ANY_BUILD"] = "1"
            for port in ("ECCE_DATASERVER_PORT", "ECCE_BROKER_PORT"):
                os.environ.pop(port, None)
            isolate.apply(old[0], state)
            #  9.7.0 has no type for the older Gaussians: plain documents there.
            urls = {n: u for n, u in urls.items() if n not in ("g09", "g03")}
            _log, back = looked_at(display, work, data, urls, "back in 9.7.0")
            lost = {n: sorted(set(back[n][1]) - set(seen[n][1])) for n in urls if set(back[n][1]) - set(seen[n][1])}
            check(not lost, "this version lists every result 9.7.0 lists", lost)
        finally:
            apps.INSTALL, apps.WRAPPERS = keep[:2]
            os.environ.clear()
            os.environ.update(keep[2])
    finally:
        shutil.rmtree(work, ignore_errors=True)


def main():
    if not old_97.available():
        print("SKIP: the commit of 9.7.0 is not in this clone")
        return 77

    def checkApp(display, name, results_, verbose=False):
        run(display)
        if failures:
            results_.fail("upgrade-97", "; ".join(failures))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "organizer"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
