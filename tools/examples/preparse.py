#!/usr/bin/env python3
"""Regenerate the pre-parsed copies of the shipped examples.

    tools/examples/preparse.py          (needs the installed tree of this
                                         checkout, as tests/apps/run_tests.py:
                                         ECCE_TEST_HOME=<DESTDIR>/usr/local)

Runs the Organizer's import of each file-output example set with
ECCE_NO_PREPARSED=1, i.e. through the real parsers, in a fresh isolated state,
and stores each resulting calculation as
data/client/examples/<set>/[<topic>/]<example>/stored/<calc>/ with a `stamp` naming
the output it came from (StoredCalcCopy::stampOf).  Run it when an example
or a parser changes; tests/apps/examples_preparsed_test.py fails when a stored
copy no longer agrees with a parse.

    preparse.py [--wait SECONDS] [--allow-loss] [SET ...]

--wait: how long a set's import may take (default 3600).  A calculation that
would lose a file its stored copy has is reported and its set is left as it
was, unless --allow-loss is given.  The other sets go on; exit 1 at the end.

It may regenerate only the sets whose stored copy IS a parse of the output:
every set except Docking.  A Docking example's stored/ is a copy of a real
launched run (Inputs/vina.vinain, Inputs/vina.vinafrag, Outputs/vina.vinaout
and launch metadata in .ecce-meta); a parse would replace the run with an
import and delete those files.  The tool exits 1 before touching anything
when such a set is named, and skips it with a warning in a run over all
sets.  Regenerate those by launching the calculation through ECCE and
storing the result (#1393).
"""
import argparse
import gzip
import os
import re
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(
    os.path.dirname(os.path.abspath(__file__)))), "tests", "apps"))
from examples_preparsed_test import calcDirs, h5content
import apps

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
EXAMPLES = os.path.join(ROOT, "data", "client", "examples")

def setsOnDisk():
    """{set folder: Organizer project path}, as CalcMgr's exampleSets() makes
    it: Examples/<set name with _ for spaces>.  Sets without a stored copy
    (a GROMACS-only one) have no example here."""
    found = {}
    for setId in sorted(os.listdir(EXAMPLES)):
        text = os.path.join(EXAMPLES, setId, "set.txt")
        if os.path.exists(text):
            title = open(text).readline().strip()
            if examplesOf(setId):
                found[setId] = "Examples/" + title.replace(" ", "_")
    return found


def topicsOf(setId):
    """{topic folder: topic project name} from the set's set.txt."""
    topics = {}
    for line in open(os.path.join(EXAMPLES, setId, "set.txt")).read().splitlines()[2:]:
        if "|" in line and not line.startswith("#"):
            folder, name = line.split("|", 1)
            topics[folder] = name.replace(" ", "_")
    return topics
EXTENSIONS = (".qmout", ".eprint", ".pwout", ".out")   # the output of an example folder


def outputOf(folder):
    """The output file, also gzip-compressed (<name>.gz)."""
    for ext in EXTENSIONS:
        for name in sorted(os.listdir(folder)):
            plain = name[:-3] if name.endswith(".gz") else name
            if plain.endswith(ext) and plain != "g98.out":   # xtb companion
                return name
    return None


def gzipStoredOutput(calcDir, name):
    """A compressed example keeps its stored copy of the output compressed
    too (StoredCalcCopy writes X.gz as X); mtime 0 keeps the bytes stable."""
    for base, _dirs, files in os.walk(calcDir):
        if name in files:
            path = os.path.join(base, name)
            with open(path, "rb") as src, open(path + ".gz", "wb") as raw:
                with gzip.GzipFile(filename="", mode="wb", fileobj=raw,
                                   compresslevel=9, mtime=0) as dst:
                    shutil.copyfileobj(src, dst)
            os.remove(path)


def examplesOf(setId):
    """{example folder relative to the set: output file}; a GROMACS directory
    is never stored."""
    base = os.path.join(EXAMPLES, setId)
    topics = topicsOf(setId) if os.path.exists(
        os.path.join(base, "set.txt")) else {}
    found = {}
    for entry in sorted(os.listdir(base)):
        folder = os.path.join(base, entry)
        if not os.path.isdir(folder):
            continue
        group = ([entry + "/" + e for e in sorted(os.listdir(folder))
                  if os.path.isdir(os.path.join(folder, e))]
                 if entry in topics else [entry])
        for example in group:
            name = os.path.basename(example)
            if name.startswith("gromacs-") or (
                    entry in topics and example == entry):
                continue
            out = outputOf(os.path.join(base, example))
            if out:
                found[example] = out
    return found


# The preparsing machine's paths must not ship in a stored copy (#888):
# the run directory of the import and the home of its user.
PATHS = ((re.compile(r"/tmp/ecce_[^/\s\"'<>]+(/[^\s\"'<>]*)?"), "<rundir>"),
         (re.compile(r"/home/[^/\s\"'<>]+/\.cache/ecce-[^/\s\"'<>]+/[^/\s\"'<>]+"),
          "<rundir>"),
         (re.compile(r"/home/[^/\s\"'<>]+"), "<home>"))


def neutralPaths(calcDir):
    """Rewrite those paths in the sidecars and the run log.  Nothing reads
    them back: StoredCalcCopy skips job_path and the run log is only shown.
    The run log is XML, so its placeholders are escaped there."""
    for base, _dirs, names in os.walk(calcDir):
        for n in names:
            if n != ".ecce-meta" and not n.endswith(".ecce_run_log"):
                continue
            path = os.path.join(base, n)
            text = open(path, encoding="utf-8", errors="surrogateescape").read()
            for rx, to in PATHS:
                if n != ".ecce-meta":
                    to = to.replace("<", "&lt;").replace(">", "&gt;")
                text = rx.sub(to, text)
            with open(path, "w", encoding="utf-8", errors="surrogateescape") as f:
                f.write(text)


def shortenMO(calcDir):
    """The MO table check example shows the warning for a table with values
    missing (#719): its stored MO lacks the last line of the parse."""
    path = os.path.join(calcDir, "Props", "MO")
    with open(path) as f:
        text = f.read()
    end = text.rindex("</table>")
    with open(path, "w") as f:
        f.write(text[:text.rindex("\n", 0, end)] + text[end:])


FNV = 1469598103934665603


def stamp(path):
    with open(path, "rb") as f:
        data = f.read()
    h = FNV
    for b in data:
        h = ((h ^ b) * 1099511628211) & 0xFFFFFFFFFFFFFFFF
    return "1 %x %d" % (h, len(data))


def wrongVersion(calcDir):
    """The createdWith of a calculation when it is not this tree's version:
    the import then ran another ECCE than this tree's build (#1323)."""
    with open(os.path.join(calcDir, ".ecce-meta"), errors="replace") as fh:
        for line in fh:
            f = line.rstrip("\n").split("\t", 3)
            if len(f) == 4 and f[0] == "." and f[1].endswith(":createdWith"):
                return None if f[3] == apps.treeVersion() else f[3]
    return None


def importFailed(calcDir):
    """The import's own state says it did not end well."""
    with open(os.path.join(calcDir, ".ecce-meta"), errors="replace") as fh:
        for line in fh:
            f = line.rstrip("\n").split("\t", 3)
            if len(f) == 4 and f[0] == "." and f[1].endswith(":state"):
                return f[3] in ("Failed", "Killed", "Unsuccessful")
    return False


def runArms(setId):
    """Examples whose stored copy is a launched run, not a parse: it carries
    files in Inputs/ or a non-zero launch_nodes (a parse has neither), and the generic
    copy below would delete them."""
    found = []
    for example in examplesOf(setId):
        stored = os.path.join(EXAMPLES, setId, example, "stored")
        for dirpath, dirs, files in os.walk(stored):
            meta = os.path.join(dirpath, ".ecce-meta")
            launched = False
            if os.path.exists(meta):
                with open(meta, errors="replace") as fh:
                    for line in fh:
                        f = line.rstrip("\n").split("\t")
                        #  Latch: one launched resource makes the copy a run,
                        #  whatever a later line says.  A line is path, key,
                        #  an empty field, value: the value is f[3].
                        if len(f) >= 4 and f[1].endswith(":launch_nodes") \
                                and f[3].strip() not in ("", "0"):
                            launched = True
            #  An empty Inputs/ is what a parse leaves (ECCE-QM); only launch
            #  inputs in it make the copy a run.
            if (os.path.basename(dirpath) == "Inputs" and files) or launched:
                found.append(example)
                break
    return found


def filesOf(calcDir):
    """Files of a stored calculation, a compressed output by its plain name."""
    found = set()
    for base, _dirs, names in os.walk(calcDir):
        for n in names:
            if n.startswith("Thumbnail") or n.endswith(".lock"):
                continue
            rel = os.path.relpath(os.path.join(base, n), calcDir)
            found.add(rel[:-3] if rel.endswith(".gz") else rel)
    return found


def main():
    SETS = setsOnDisk()
    # PREPARSE_SETS: for runners that cannot pass arguments (run-offload apptest)
    args = argparse.ArgumentParser(description="Regenerate the pre-parsed "
                                   "copies of the shipped examples.")
    args.add_argument("--wait", type=int, default=3600, metavar="SECONDS")
    args.add_argument("--allow-loss", action="store_true")
    args.add_argument("sets", nargs="*", metavar="SET")
    args = args.parse_args()
    named = args.sets or os.environ.get("PREPARSE_SETS", "").split()
    #  A named set may arrive with the trailing slash shell completion adds;
    #  without this it misses SETS and walks past the refusal below.
    named = [n.rstrip("/") for n in named]
    sets = named or sorted(SETS)
    arm = os.path.join(ROOT, "tests", "apps", "examples_arm.py")
    env = dict(os.environ, ECCE_NO_PREPARSED="1", ECCE_ARM_WAIT=str(args.wait))
    failed = []
    refused = False
    #  Iterate a copy: the loop drops skipped sets from `sets` itself, and
    #  removing from the list being walked would step over the next entry --
    #  which here would mean failing to check a set and then destroying it.
    for setId in list(sets):
        runs = runArms(setId) if setId in SETS else []
        if runs:
            print("preparse.py: refusing set %r: the stored copy of %s is a "
                  "launched run (Inputs/ or launch metadata), which a parse "
                  "would overwrite.  Regenerate it by launching through ECCE "
                  "(see #1393)." % (setId, ", ".join(runs)), file=sys.stderr)
            if setId in named:
                refused = True
            else:
                print("preparse.py: skipping %r (not named)" % setId,
                      file=sys.stderr)
                sets.remove(setId)
    if refused:
        return 1
    #  Without ECCE_TEST_HOME the arm runs /opt/ecce: another version would
    #  parse with its own parsers and stamp the copies with its version.
    mismatch = apps.versionMismatch()
    if mismatch:
        print("preparse.py: " + mismatch.replace("SKIP: ", ""), file=sys.stderr)
        return 1
    for setId in sets:
        outputs = examplesOf(setId)
        cache = os.path.expanduser("~/.cache")
        os.makedirs(cache, exist_ok=True)
        out = tempfile.mkdtemp(prefix="preparse-", dir=cache)
        rc = subprocess.run([sys.executable, arm, out, setId, SETS[setId],
                             str(len(outputs))], env=env).returncode
        if rc != 0:
            failed.append(setId)
            continue
        project = os.path.join(out, SETS[setId])

        def places(example, output):
            """(calculation name, its import, its stored/ folder)"""
            plain = output[:-3] if output.endswith(".gz") else output
            calc = os.path.splitext(plain)[0]
            topic = topicsOf(setId).get(example.split("/")[0], "")
            return (calc, os.path.join(project, topic if "/" in example else "",
                                       calc),
                    os.path.join(EXAMPLES, setId, example, "stored"))
        #  Checked before anything is stored, so a refused set is left whole.
        for calc, path in sorted(calcDirs(project).items()):
            other = wrongVersion(path)
            if other:
                print("preparse.py: %s was imported by ECCE %s, not this "
                      "tree's %s; set %r not stored"
                      % (calc, other, apps.treeVersion(), setId),
                      file=sys.stderr)
                return 1
        lost = {}
        for example, output in outputs.items():
            calc, parsed, dest = places(example, output)
            gone = filesOf(os.path.join(dest, calc)) - filesOf(parsed)
            if importFailed(parsed):
                gone.add("successful end (its state is Failed)")
            if gone:
                lost[example] = sorted(gone)
        for example in sorted(lost):
            print("preparse.py: %s %s: the parse has no %s"
                  % (setId, example, ", ".join(lost[example])), file=sys.stderr)
        if lost and not args.allow_loss:
            print("preparse.py: set %r not stored" % setId, file=sys.stderr)
            failed.append(setId)
            continue
        for example, output in outputs.items():
            plain = output[:-3] if output.endswith(".gz") else output
            calc, parsed, dest = places(example, output)
            oldH5 = os.path.join(dest, calc, "Outputs", "results.h5")
            kept = open(oldH5, "rb").read() if os.path.exists(oldH5) else None
            shutil.rmtree(dest, ignore_errors=True)
            shutil.copytree(parsed,
                            os.path.join(dest, calc), symlinks=True,
                            ignore=shutil.ignore_patterns("Thumbnail*", "*.lock"))
            neutralPaths(os.path.join(dest, calc))
            if example.startswith("mo-table-check/"):
                shortenMO(os.path.join(dest, calc))
            if output.endswith(".gz"):
                gzipStoredOutput(os.path.join(dest, calc), calc + os.path.splitext(plain)[1])
            # HDF5 lays out equal content differently from run to run; keep
            # the old bytes when the content is the same, so git sees no change
            if kept is not None and os.path.exists(oldH5):
                fresh = oldH5 + ".fresh"
                os.rename(oldH5, fresh)
                with open(oldH5, "wb") as f:
                    f.write(kept)
                if h5content(oldH5) == h5content(fresh):
                    os.remove(fresh)
                else:
                    os.replace(fresh, oldH5)
            #  The account and the machine it was made with are nobody's business.
            meta = os.path.join(dest, calc, ".ecce-meta")
            text = open(meta, encoding="utf-8").read()
            text = re.sub(r"(ecce:owner\t\t).*", r"\1ecce", text)
            text = re.sub(r"(ecce:(?:launch_machine|job_clienthost)\t\t).+", r"\1localhost", text)
            with open(meta, "w", encoding="utf-8") as f:
                f.write(text)
            with open(os.path.join(dest, "stamp"), "w") as f:
                f.write(stamp(os.path.join(EXAMPLES, setId, example, output))
                        + "\n")
            print("stored", setId, example)
        shutil.rmtree(out, ignore_errors=True)
    if failed:
        print("preparse.py: not stored: " + ", ".join(failed), file=sys.stderr)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
