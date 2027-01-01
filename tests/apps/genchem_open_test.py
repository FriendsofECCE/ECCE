#!/usr/bin/env python3
"""Every General Chemistry example opens in the Viewer, headless.

    tests/apps/genchem_open_test.py --arm fresh|upgrade [--untouched]   (ECCE_TEST_HOME, ECCE_TEST_WRAPPERS)

The students of the Foundations lab open these examples and look at them;
they do not run them.

fresh    a new user: File > Open Example Calculations > General Chemistry
         (the `examples genchem` hook); every calculation with results is
         opened.
upgrade  a user of 9.7.x (v9.7.4 by its commit; ECCE_UPGRADE_FROM=<commit>
         for another; --from REV for that one only, the 9.6 arm):
         Examples/General_Chemistry as that version copied it
         (its stored copies, topics, exampleSet and preference), then the
         first start tops it up (#1434).  Every copy still of the old
         version is opened, and one current copy per topic: the other current
         ones are the files the fresh arm opens.  --untouched: no copy was
         changed, the common case: all six Lewis copies and their topic
         folder go.

Per calculation one Viewer tab with one ECCE_BUILDER_SCRIPT.  The tab must be
up within ECCE_GENCHEM_OPEN_LIMIT s (30), every row of its Properties list
must open (`list`; for the first FULL_WALKS calculations of each set of
property files), MOs must draw orbital 1 (`mopick`, `mosurf`), Vibrational
Frequencies must export its spectrum (`spectrumcsv`), Band Structure its
picture (`bandpng`); no script line may fail, the log may have no error,
assertion or crash line, and the tab must close without a question.  The rows
are learnt per set of property files, so the first calculation of each set is
opened once more.  The Organizer is started anew every RESTART_EVERY
calculations: a student opens a handful, not a hundred.

ECCE_GENCHEM_ONLY=<regex> takes the calculations whose path matches.  Exit 77
without an install or Xvfb; the upgrade arm also without the history of the
repository.
"""
import argparse
import gzip
import io
import os
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import time
import traceback

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tests", "releaseround"))

import apps                  # noqa: E402
import run_tests             # noqa: E402
import run_round as rr       # noqa: E402
import examples_test as ex   # noqa: E402
from examples_topup_test import asCopied, folder, exampleSetVersion   # noqa: E402

SKIP = 77
PROJECT = "Examples/General_Chemistry"
SHIPPED = os.path.join(REPO, "data", "client", "examples", "genchem")
LEWIS = "Lewis_structures_and_resonance"
CHANGED = "CH2_triplet"
# v9.7.4; 9.7.0 (tests/packs/old_97.py) when a clone lacks it
OLD = [os.environ.get("ECCE_UPGRADE_FROM"),
       "a1c8062849fc56bec7cf15b16b8f15e60bddd44c",
       "9446b406c4bf3e38b2a8efa3d97355e3f7bf42d8"]
OPEN_LIMIT = float(os.environ.get("ECCE_GENCHEM_OPEN_LIMIT", "30"))
PANEL_WAIT = 500       # ms after each row is opened
MO_WAIT = 6000         # ms for orbital 1's surface
RESTART_EVERY = 40
FROM = None         # --from: that release only
UNTOUCHED = False   # --untouched: no copy changed before the first 9.8 start
# Every row is walked for the first calculations of a set of property files;
# the later ones of the set (same panels, other data) only draw orbital 1 and
# export their spectrum or bands.  A full walk is ~45 s a tab, and 149 of
# them do not fit the test's time.
FULL_WALKS = 2
ERRORS = re.compile(r"Gtk-CRITICAL|GLib-[\w-]*CRITICAL|[Aa]ssertion|Traceback|"
                    r"Segmentation|Aborted|terminate called|what\(\):|"
                    r"BUILDER: message:|^\S*(?:Error|ERROR)[: ]")
# BUILDER messages that describe what is shown, not a fault
INFO = re.compile(r"BUILDER: message: (?:Virtual orbitals: |Water is hidden |"
                  r"The structure is stored now)")

failures = []
opened = []            # (seconds to open, calculation)


def fail(what, detail=""):
    failures.append(what)
    print("FAIL  %s%s" % (what, ("\n      " + detail.replace("\n", "\n      "))
                          if detail else ""), flush=True)


def props(calc):
    d = os.path.join(calc, "Props")
    return tuple(sorted(p for p in os.listdir(d) if not p.startswith("."))) \
        if os.path.isdir(d) else ()


def viewable(top):
    only = os.environ.get("ECCE_GENCHEM_ONLY")
    return [c[0] for c in rr.calcsUnder(top)
            if props(c[0]) and (not only or re.search(only, c[0]))]


def meta(calc, key):
    try:
        text = open(os.path.join(calc, ".ecce-meta"), errors="replace").read()
    except OSError:
        return None
    found = re.findall(r"ecce:%s\t+([^\n]*)" % key, text)
    return found[-1].strip() if found else None


class Opener(object):
    """One Organizer, restarted when it dies or has opened RESTART_EVERY."""

    def __init__(self, display, root, data, extra=None):
        self.display, self.root, self.data = display, root, data
        self.extra = extra
        self.org, self.count, self.n, self.starts = None, 0, 0, 0
        self.known = {}      # property files -> rows of the Properties list
        self.walked = {}     # property files -> full walks done

    def resync(self, timeout=60):
        """Reads past answers that came after send() gave up on them.  The
        hook answers each command in one line, in order, and send() takes
        the next unread one: an answer that comes late (a Viewer busy
        closing) would be taken for the next command's, and every answer
        after it for the one before."""
        org = self.org
        end = time.time() + timeout

        def count(path):
            try:
                with open(path, errors="replace") as h:
                    return len(h.read().splitlines())
            except OSError:
                return 0
        while time.time() < end and org.alive():
            sent, got = count(org.cmds), count(org.answers)
            if got >= sent:
                org.seen = got
                return True
            time.sleep(0.5)
        return False

    def closeViewer(self):
        """(asked a question, tabs after); waits for a slow close instead of
        taking it for a question."""
        org = self.org
        self.resync()
        tabs = org.send("tabs") or ""
        i = rr.tabIndex(tabs, "Viewer")
        if i is None:
            return False, tabs
        before = len(rr.tabPages(tabs))
        org.send("tabclose %d" % i)
        asked, tried, after = False, False, tabs
        end = time.time() + 60
        while time.time() < end:
            time.sleep(2)
            got = org.send("tabs")
            if got is None:
                self.resync()
                continue
            after = got
            if len(rr.tabPages(after)) < before:
                return asked, after
            if not tried and time.time() > end - 50:
                tried = True
                ans = org.send("answer no", 60)
                if ans is None:
                    self.resync()
                asked = ans is not None and ans != "no dialog"
        self.resync()
        return asked, org.send("tabs") or after

    def organizer(self, timeout=120):
        if self.org and self.org.alive() and self.count < RESTART_EVERY:
            return self.org
        self.stop()
        self.starts += 1
        work = os.path.join(self.root, "org%d" % self.starts)
        os.makedirs(work, exist_ok=True)
        self.org = rr.Organizer(self.display, work, self.data, self.extra)
        ans, secs = self.org.start(timeout)
        self.count = 0
        if ans is None:
            fail("the Organizer did not answer (start %d)" % self.starts,
                 self.org.logText()[-1500:])
            return None
        return self.org

    def stop(self):
        if self.org:
            self.org.quit()
            self.org.kill()
            self.org = None

    def barrier(self, name, timeout):
        ready = os.path.join(self.org.work, name + ".ready")
        end = time.time() + timeout
        while time.time() < end and self.org.alive():
            if os.path.exists(ready):
                open(os.path.join(self.org.work, name + ".go"), "w").close()
                return True
            time.sleep(0.2)
        return False

    def once(self, calc, rows, full=True):
        """One Viewer tab on calc running the script for rows (None: only
        the list; not full: only MOs, spectrum and bands); (Properties list,
        problems)."""
        org = self.organizer()
        if org is None:
            return None, ["no Organizer"]
        self.count += 1
        self.n += 1
        n, work = self.n, org.work
        lines = ["wait 1500", "plist"]
        spec = os.path.join(work, "spectrum%d.csv" % n)
        band = os.path.join(work, "band%d.png" % n)
        for r in (rows or ()) if full else ():
            lines += ["list " + r, "wait %d" % PANEL_WAIT]
        rows = rows or ()
        if "MOs" in rows:
            lines += ["list MOs", "wait 1000", "mopick 1", "wait %d" % MO_WAIT, "mosurf"]
        if "Vibrational Frequencies" in rows:
            lines += ["list Vibrational Frequencies", "wait 1000", "spectrumcsv " + spec]
        if "Band Structure" in rows:
            lines += ["list Band Structure", "wait 1000", "bandpng " + band]
        with open(org.script, "w") as h:
            h.write("\n".join(["shot open%d" % n] + lines + ["shot done%d" % n]) + "\n")
        m = org.mark()
        t0 = time.time()
        self.resync()
        org.send("start CalculationViewer file://" + calc)
        up = self.barrier("open%d" % n, 120)
        secs = time.time() - t0
        open(org.script, "w").close()
        problems = []
        if not up:
            problems.append("no Viewer tab within 120 s")
        elif secs > OPEN_LIMIT:
            problems.append("the Viewer took %.0f s to open" % secs)
        done = up and self.barrier("done%d" % n, 90 + 3 * len(lines))
        if up and not done:
            problems.append("the script did not finish")
        opened.append((secs, calc))
        text = org.logText(m)
        outs, info = org.scriptOut(m)
        listed = [i[len("BUILDER: entry "):].split("/", 1)[-1] for i in info
                  if i.startswith("BUILDER: entry ")]
        if done and not listed:
            problems.append("the Properties list is empty")
        for o in outs:
            if ": ok" in o or o.startswith("shot "):
                continue
            # a row learnt from another calculation with the same files
            gone = re.match(r"list (.*): not in the Properties list", o)
            if gone and gone.group(1) not in listed:
                continue
            if re.search(r"no (MOs|Vibrational Frequencies|Band Structure) panel", o) and \
                    not set(("MOs", "Vibrational Frequencies", "Band Structure")) & set(listed):
                continue
            problems.append("script: " + o)
        for line in text.splitlines():
            if ERRORS.search(line) and not INFO.search(line) \
                    and "ECCE_BUILDER_SCRIPT" not in line \
                    and "ECCE_TEST_ORGANIZER" not in line:
                problems.append("log: " + line.strip()[:200])
        if "MOs" in rows and "MOs" in listed:
            st = [dict((l.split(" ", 1) + [""])[:2] for l in part.splitlines() if l)
                  for part in re.findall(r"^BUILDER: mosurf\n(.*?)^BUILDER: mosurf end",
                                         text, re.S | re.M)]
            if not st or int(st[-1].get("surface_nodes", "0") or 0) <= 0:
                problems.append("MOs: orbital 1 not drawn within %d s: %s"
                                % (MO_WAIT // 1000, st[-1] if st else "no mosurf"))
        if "Vibrational Frequencies" in rows and "Vibrational Frequencies" in listed:
            ok = os.path.exists(spec) and len(open(spec).read().splitlines()) > 2
            if not ok:
                problems.append("Vibrational Frequencies: no spectrum exported")
        if "Band Structure" in rows and "Band Structure" in listed:
            if not (os.path.exists(band) and os.path.getsize(band) > 0):
                problems.append("Band Structure: no picture written")
        if not org.alive():
            problems.append("the Organizer died: " + text[-800:].replace("\n", " | "))
            self.stop()
            return listed, problems
        asked, tabs = self.closeViewer()
        if asked:
            problems.append("closing the Viewer asked a question")
        if rr.tabIndex(tabs, "Viewer") is not None:
            problems.append("the Viewer tab did not close: " + tabs)
            self.stop()
        return listed, problems

    def check(self, calc, label):
        sig = props(calc)
        problems = []
        if sig not in self.known:
            listed, problems = self.once(calc, None)
            if listed is None:
                fail("%s: %s" % (label, "; ".join(problems)))
                return
            self.known[sig] = listed
        full = self.walked.get(sig, 0) < FULL_WALKS
        if full:
            self.walked[sig] = self.walked.get(sig, 0) + 1
        listed, more = self.once(calc, self.known[sig], full)
        problems += more
        extra = [r for r in listed or () if r not in self.known[sig]]
        if extra:
            self.known[sig] = listed
            listed, more = self.once(calc, listed)
            problems += more
        if problems:
            fail("%s (%s)" % (label, os.path.basename(calc)), "\n".join(problems[:12]))
        else:
            print("ok    %s: %d rows, %s" % (label, len(listed or ()), ", ".join(listed or ())),
                  flush=True)


def label(calc, proj):
    return os.path.relpath(calc, proj)


def fresh(display, root, data):
    local = os.path.join(data, "users", "local")
    op = Opener(display, root, data)
    try:
        fillAndOpen(op, local)
    finally:
        op.stop()


def fillAndOpen(op, local):
    org = op.organizer()
    if org is None:
        return
    ans = org.send("examples genchem", 1200) or ""
    if not ans.startswith("ok "):
        fail("examples genchem answered %r" % ans, org.logText()[-1500:])
        return
    got = ex.waitImported(local, [PROJECT], ex.GENCHEM, 900)[PROJECT]
    short = sorted(c for c, n in ex.GENCHEM.items() if not set(n) <= got.get(c, set()))
    if short:
        fail("the import is incomplete", ", ".join(short))
    proj = os.path.join(local, PROJECT)
    calcs = viewable(proj)
    print("opening %d calculations" % len(calcs), flush=True)
    for calc in calcs:
        op.check(calc, label(calc, proj))


THUMB = os.path.join(HERE, "fixtures", "calc-water-vib", "Parameters", "Thumbnail.jpeg")


def oldRelease():
    for rev in [FROM] if FROM else OLD:
        if rev and subprocess.run(["git", "cat-file", "-e", rev + "^{commit}"], cwd=REPO,
                                  stderr=subprocess.DEVNULL).returncode == 0:
            return rev
    return None


def git(*args):
    return subprocess.run(["git"] + list(args), cwd=REPO, stdout=subprocess.PIPE,
                          stderr=subprocess.DEVNULL, check=True).stdout


NOTE = re.compile(r'\{\s*"((?:[^"\\]|\\.)*)"\s*,\s*((?:"(?:[^"\\]|\\.)*"\s*)+)\}')
LITERAL = re.compile(r'"((?:[^"\\]|\\.)*)"')


def oldNotes(calcmgr):
    """{name: text} of a CalcMgr.C's kNotes, adjacent literals joined."""
    start = calcmgr.find("kNotes[] = {")
    if start < 0:
        return {}
    body = calcmgr[start + len("kNotes[] = {"):calcmgr.find("\n};", start)]

    def text(s):
        return re.sub(r"\\(.)", lambda m: {"n": "\n", "t": "\t"}.get(m.group(1), m.group(1)), s)
    return dict((text(m.group(1)), "".join(text(p) for p in LITERAL.findall(m.group(2))))
                for m in NOTE.finditer(body))


def oldProject(rev, local, work):
    """Examples/General_Chemistry as rev's File > Open Example Calculations
    left it; the names of the calculations made."""
    with tarfile.open(fileobj=io.BytesIO(git("archive", rev, "--",
                                             "data/client/examples/genchem"))) as tar:
        if hasattr(tarfile, "data_filter"):
            tar.extractall(work, filter="data")
        else:
            tar.extractall(work)
    src = os.path.join(work, "data", "client", "examples", "genchem")
    calcmgr = git("show", rev + ":src/apps/organizer/CalcMgr.C").decode("utf-8", "replace")
    version = re.search(r'kExampleSetVersion = "(\d+)"', calcmgr).group(1)
    # What rev's import added to each copy: createChild's version stamps
    # (without createdWith a calculation is read in the layout before 4.0
    # and shows no structure) and the Organizer's note as its annotation.
    release = git("show", rev + ":data/client/config/Version").decode().split()[0]
    # 9.6 and earlier did not stamp their copies
    stamped = "exampleStamp" in git("show", rev + ":src/dsm/edsiimpl/StoredCalcCopy.C").decode(
        "utf-8", "replace") + calcmgr
    notes = oldNotes(calcmgr)
    proj = os.path.join(local, PROJECT)
    folder(os.path.join(local, "Examples"))
    folder(proj, version)
    made = []
    for line in open(os.path.join(src, "set.txt")).read().splitlines()[2:]:
        if "|" not in line or line.startswith("#"):
            continue
        tdir, title = line.split("|", 1)
        topic = os.path.join(proj, title.replace(" ", "_"))
        folder(topic)
        for example in sorted(os.listdir(os.path.join(src, tdir))):
            stored = os.path.join(src, tdir, example, "stored")
            if not os.path.isdir(stored):
                continue      # GROMACS: parsed at each import
            stamp = open(os.path.join(stored, "stamp")).readline().strip()
            for calc in sorted(os.listdir(stored)):
                if os.path.isdir(os.path.join(stored, calc)):
                    shutil.copytree(os.path.join(stored, calc), os.path.join(topic, calc),
                                    symlinks=True)
                    # rev's copy unpacked a shipped X.gz to X (StoredCalcCopy copy)
                    for d, _, files in os.walk(os.path.join(topic, calc)):
                        for f in files:
                            if f.endswith(".gz"):
                                with gzip.open(os.path.join(d, f)) as packed, \
                                        open(os.path.join(d, f[:-3]), "wb") as out:
                                    shutil.copyfileobj(packed, out)
                                os.remove(os.path.join(d, f))
                    # the picture the Viewer rendered after the copy
                    params = os.path.join(topic, calc, "Parameters")
                    if os.path.isdir(params):
                        shutil.copyfile(THUMB, os.path.join(params, "Thumbnail.jpeg"))
                    extra = [("createdWith", release), ("currentVersion", release)]
                    if stamped:
                        extra.append(("exampleStamp", stamp))
                    note = notes.get(os.path.basename(topic) + "/" + calc, notes.get(calc))
                    # 9.8 drops the Lewis topic (#577): its untouched copies go with
                    # the top-up, this one, a student's annotation on it, stays.
                    if os.path.basename(topic) == LEWIS and calc == CHANGED \
                            and not UNTOUCHED:
                        note = "my own note"
                    if note is not None:
                        extra.append(("annotation", note.replace("\\", "\\\\")
                                      .replace("\n", "\\n").replace("\t", "\\t")))
                    asCopied(os.path.join(topic, calc), *extra)
                    made.append(calc)
    return version, made


def currentStamps():
    found = {}
    for topic in os.listdir(SHIPPED):
        tdir = os.path.join(SHIPPED, topic)
        for example in os.listdir(tdir) if os.path.isdir(tdir) else ():
            stored = os.path.join(tdir, example, "stored")
            if not os.path.isdir(stored):
                continue
            stamp = open(os.path.join(stored, "stamp")).readline().strip()
            for calc in os.listdir(stored):
                found.setdefault(calc, set()).add(stamp)
    return found


def shippedPlaces():
    """"<Topic>/<calc>" of every stored example the set ships now."""
    found = set()
    for line in open(os.path.join(SHIPPED, "set.txt")).read().splitlines()[2:]:
        if "|" not in line or line.startswith("#"):
            continue
        tdir, title = line.split("|", 1)
        for example in os.listdir(os.path.join(SHIPPED, tdir)):
            stored = os.path.join(SHIPPED, tdir, example, "stored")
            for calc in os.listdir(stored) if os.path.isdir(stored) else ():
                if os.path.isdir(os.path.join(stored, calc)):
                    found.add(title.replace(" ", "_") + "/" + calc)
    return found


def upgrade(display, root, data):
    rev = oldRelease()
    if rev is None:
        print("SKIP: no %s in this clone" % (FROM or "9.7 commit (ECCE_UPGRADE_FROM)"))
        return SKIP
    local = os.path.join(data, "users", "local")
    version, made = oldProject(rev, local, os.path.join(root, "old"))
    print("old project from %s: exampleSet %s, %d calculations" % (rev[:9], version, len(made)))
    lewis = os.path.join(local, PROJECT, LEWIS)
    prefs = os.path.join(os.environ["ECCE_REALUSERHOME"], ".ECCE")
    os.makedirs(prefs, exist_ok=True)
    with open(os.path.join(prefs, "Organizer"), "a") as f:
        f.write("Organizer.ExampleSet:\t%s\n" % version)
    proj = os.path.join(local, PROJECT)
    # ECCE_DIAG: the top-up names each copy it keeps and why; the opens
    # after it run as a student's do.
    op = Opener(display, root, data, {"ECCE_NO_EXAMPLE_IMPORT": "", "ECCE_DIAG": "1"})
    try:
        if op.organizer(900) is None:
            return None
        op.extra = {"ECCE_NO_EXAMPLE_IMPORT": ""}
        end = time.time() + 900
        while time.time() < end and meta(proj, "exampleSet") != exampleSetVersion():
            time.sleep(3)
        if meta(proj, "exampleSet") != exampleSetVersion():
            fail("the top-up did not finish: exampleSet is %r" % meta(proj, "exampleSet"),
                 op.org.logText()[-1500:])
        got = ex.waitImported(local, [PROJECT], ex.GENCHEM, 900)[PROJECT]
        short = sorted(c for c, n in ex.GENCHEM.items() if not set(n) <= got.get(c, set()))
        if short:
            fail("the top-up left examples incomplete", ", ".join(short))
        left = sorted(c for c in os.listdir(lewis) if not c.startswith(".")) \
            if os.path.isdir(lewis) else None
        want = None if UNTOUCHED else [CHANGED]
        if left != want:
            fail("the top-up left %r in the dropped Lewis topic, expected %r" % (left, want),
                 op.org.logText()[-1500:])
        log = op.org.logText() if op.org else ""
        gone = ("BH3", "CN_anion", "N2O", "NO3_anion", "O3") + \
            (("CH2_triplet",) if UNTOUCHED else ())
        for calc in gone:
            if "Organizer: example removed: %s (no longer shipped)" % calc not in log:
                fail("the log does not say that %s was removed" % calc)
        if UNTOUCHED:
            if "Organizer: example topic removed: %s" % LEWIS not in log:
                fail("the log does not say that the %s topic was removed" % LEWIS)
        elif "example kept: %s" % CHANGED not in log:
            fail("the log does not say that %s was kept" % CHANGED)
        now = currentStamps()
        pick, topics, counts = [], set(), {"old": 0, "current": 0, "parsed": 0}
        for calc in viewable(proj):
            stamp = meta(calc, "exampleStamp")
            kind = "parsed" if not stamp else \
                "current" if stamp in now.get(os.path.basename(calc), ()) else "old"
            counts[kind] += 1
            topic = label(calc, proj).split(os.sep)[0]
            if kind == "old" or topic not in topics:
                pick.append(calc)
                topics.add(topic)
        print("after the top-up: %(current)d current copies, %(old)d of 9.7 kept, "
              "%(parsed)d parsed" % counts, flush=True)
        log = op.org.logText() if op.org else ""
        for line in re.findall(r"^Organizer: example (?:kept|not refreshed).*$", log, re.M):
            print("      " + line, flush=True)
        # A copy 9.7 made and nobody touched is replaced where the set still
        # ships that example; the copies of dropped examples went above.
        places = shippedPlaces()
        # Unstamped: a copy of 9.6 or earlier, which made no stamp.
        stale = sorted(label(c, proj) for c in viewable(proj)
                       if label(c, proj) in places
                       and meta(c, "exampleStamp") not in now.get(os.path.basename(c), ()))
        if stale:
            fail("the top-up kept untouched old copies of examples it ships", ", ".join(stale))
        print("opening %d calculations" % len(pick), flush=True)
        for calc in pick:
            op.check(calc, label(calc, proj))
    finally:
        op.stop()
    return None


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--arm", choices=("fresh", "upgrade"), default="fresh")
    parser.add_argument("--untouched", action="store_true",
                        help="upgrade arm: no copy changed before the first start")
    parser.add_argument("--keep", action="store_true")
    parser.add_argument("--from", dest="rev", help="the old release, only that one")
    args, rest = parser.parse_known_args()
    global FROM, UNTOUCHED
    FROM = args.rev
    UNTOUCHED = args.untouched
    box = {}

    def checkApp(display, name, results, verbose=False):
        import one_process_test as op
        op.setLayout(display, "normal")
        root = tempfile.mkdtemp(prefix="ecce-genchem-open-")
        data = os.path.join(root, "data")
        os.makedirs(os.path.join(data, "users", "local"))
        print("work folder: %s" % root, flush=True)
        try:
            box["rc"] = (fresh if args.arm == "fresh" else upgrade)(display, root, data)
        except Exception as e:     # a runner error is a failure, not a pass
            traceback.print_exc()
            fail("runner error: %r" % e)
        finally:
            if not args.keep:
                shutil.rmtree(root, ignore_errors=True)
        slow = sorted(opened, reverse=True)[:5]
        print("slowest opens: " + "; ".join("%.1f s %s" % (s, os.path.basename(c))
                                             for s, c in slow))
        print("%d Viewer tabs opened, %d problems" % (len(opened), len(failures)))
        if failures:
            results.fail("genchem_open_" + args.arm + ("_untouched" if UNTOUCHED else ""), "; ".join(failures[:30]))

    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "organizer", "--budget", "6600"] + rest
    rc = run_tests.main()
    if box.get("rc") == SKIP and not failures:
        return SKIP
    if rc == 0 and not opened and not failures:
        print("FAIL  nothing was opened")
        return 1
    return rc


if __name__ == "__main__":
    sys.exit(main())
