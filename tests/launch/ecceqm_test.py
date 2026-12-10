#!/usr/bin/env python3
"""ECCE-QM, the bundled engine, end to end in local-data mode.

For water (B3LYP/6-31G*, closed shell) and O2 (triplet, restricted open-shell
B3LYP/6-31G*, ROKS) it does what a user's Calculation Editor and Launcher do,
without the windows:

  1. writes the calculation's molecule, basis and theory as ECCE stores them
     and generates the input deck with the real ai.ecceqm / std2ECCEQM;
  2. runs the bundled ecce-qm once on that deck and imports the output with
     the real ECCE-QM.expt (the import path), which gives the calculation its
     molecule, basis and theory;
  3. creates the calculation in a local data folder (ECCE_LOCAL_DATA, no data
     server), launches it on `localhost` through Launch, gensub and
     eccejobmonitor, and waits for it to complete;
  4. checks the stored total energy against the ORCA energy in
     tests/qm/oracle.json, and the properties the Builder needs;
  5. checks the orbitals as ECCE reads them back: ecce-mocomp rebuilds the
     overlap matrix from the stored basis and the code's MOOrdering, and every
     orbital must have c.S.c = 1, so trace(P S) is the electron count;
  6. checks that the MO correlation diagram is not offered for the code
     (ECCE-QM.edml SupportsMODiagram) and still is for another code;
  7. for the GeoVib run, records the ecce_url_progress messages the job store
     relays (#284) as the Organizer receives them: several, numbered in
     order, at most one a second, steps and frequency points never going
     back, the last one complete and the same as the snapshot stored with
     the calculation.

    tests/launch/ecceqm_test.py [--build build-cmake] [--keep] [-v]

Exit status 77 (CTest SKIP) when a prerequisite is missing.
"""

import argparse
import glob
import json
import os
import re
import shutil
import subprocess
import sys
import time
import types

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(REPO, "tests", "apps"))
sys.path.insert(0, os.path.join(REPO, "tests", "qm"))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tests"))

import isolate        # noqa: E402
import run_tests as launch   # noqa: E402  (tests/launch/run_tests.py)
import buildtree  # noqa: E402
from molecules import MOLECULES   # noqa: E402

CODE = "ECCE-QM"
RESOURCE = "ecceqm_es"
BASIS = "6-31G*"
FUNCTIONAL = "B3LYP"
ORACLE = os.path.join(REPO, "tests", "qm", "oracle.json")
BASIS_DIR = os.path.join(REPO, "data", "admin", "basissets")
PARSERS = os.path.join(REPO, "scripts", "parsers")

#  (name, molecule, oracle case, multiplicity, tolerance in hartree, run type).
#  ORCA's DefGrid3 and ours are different grids: the oracle tests allow 1e-5.
#  Energy runs are checked against ORCA's energy at the stored geometry; the
#  others only for the properties they must produce (their energies are at
#  other geometries), and GeoVib also for the B3LYP water frequencies
#  (tests/qm/freq_oracle.json, ORCA at its own optimum).
CASES = [
    ("water", "h2o", "h2o_6-31gs_b3lyp_r", 1, 1e-5, "Energy"),
    ("o2-triplet-roks", "o2", "o2_6-31gs_b3lyp_ro", 3, 1e-5, "Energy"),
    ("water-geometry", "h2o", None, 1, None, "Geometry"),
    ("water-vibration", "h2o", None, 1, None, "Vibration"),
    ("water-geovib", "h2o", None, 1, None, "GeoVib"),
]
RUN_PROPS = {
    "Geometry": ("GEOMTRACE", "TEVEC", "EGRAD", "EGRADVEC"),
    "Vibration": ("VIBFREQ", "VIBIR", "VIB", "EZEROPT", "ETHERM", "ENTHALPY", "ENTROPY", "EGIBBS",
                  "THERMOTEMP", "THERMOPRES"),
    "GeoVib": ("GEOMTRACE", "TEVEC", "VIBFREQ", "VIBIR", "VIB", "EZEROPT", "ETHERM",
               "ENTHALPY", "ENTROPY", "EGIBBS", "THERMOTEMP", "THERMOPRES"),
}
FREQ_ORACLE = os.path.join(REPO, "tests", "qm", "freq_oracle.json")

say = launch.say
failures = []


def check(ok, what):
    say("  %s %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)
    return ok


# --- the calculation's files, as ECCE stores them -----------------------------

def libraryShells(basis):
    """{element: [(shell letters, [(exponent, [coefficients])])]} from the
    library file(s) a name such as 6-31G* stands for."""
    files = [basis.rstrip("*")]
    if basis.endswith("*"):
        files.append(basis.rstrip("*") + "S" * (len(basis) - len(basis.rstrip("*"))))
    table = {}
    for name in files:
        path = os.path.join(BASIS_DIR, name + ".BAS")
        element = None
        with open(path) as handle:
            lines = handle.read().splitlines()
        i = 0
        while i < len(lines):
            line = lines[i]
            m = re.match(r"atom=(\w+)", line)
            if m:
                element = m.group(1)
                table.setdefault(element, [])
            m = re.match(r"contraction shell=(\w+) num_primitives=(\d+)", line)
            if m and element:
                rows = []
                for k in range(int(m.group(2))):
                    i += 1
                    rows.append(lines[i].split())
                table[element].append((m.group(1), rows))
            i += 1
    return table


def writeGbs(path, elements, basis):
    """The .gbs in the form TGBSConfig::dump() writes: names, then numbers."""
    table = libraryShells(basis)
    with open(path, "w") as out:
        out.write('NameBasis\nbasis "ao basis" spherical print\n')
        for el in elements:
            out.write('%s library "%s"\n' % (el, basis))
        out.write("END\nEndNameBasis\n\nNumericalBasis\n"
                  'basis "ao basis" spherical print\n')
        for el in elements:
            for shell, rows in table[el]:
                out.write("%s %s\n" % (el, shell))
                for row in rows:
                    out.write("  " + "  ".join(row) + "\n")
        out.write("END\nEndNumericalBasis\n")


def writeCalcFiles(work, name, mol, mult, runtype="Energy"):
    charge, _mult, atoms = MOLECULES[mol]
    with open(os.path.join(work, name + ".frag"), "w") as out:
        out.write("fragment\ntitle: %s\nnum_atoms: %d\natom_info: symbol\n"
                  "atom_list:\n" % (name, len(atoms)))
        for a in atoms:
            out.write("%s %.10f %.10f %.10f\n" % a)
    with open(os.path.join(work, name + ".param"), "w") as out:
        out.write("Category: DFT\nTheory: DFT\nRunType: %s\n"
                  "Charge: %d\nChemSys.Multiplicity: %d\n"
                  "ES.Theory.DFT.XCFunctionals: %s\n" % (runtype, charge, mult, FUNCTIONAL))
    elements = sorted({a[0] for a in atoms})
    writeGbs(os.path.join(work, name + ".gbs"), elements, BASIS)


def perl(env, script, *args, stdin=None):
    with open(stdin) if stdin else open(os.devnull) as handle:
        interpreter = sys.executable if script == "std2ECCEQM" else "perl"
        result = subprocess.run([interpreter, os.path.join(PARSERS, script)] + list(args),
                                stdin=handle, env=env, stdout=subprocess.PIPE,
                                stderr=subprocess.STDOUT)
    return result.returncode, result.stdout.decode("utf-8", "replace")


def generateDeck(env, work, name):
    """The input deck as the Calculation Editor makes it."""
    rc, out = perl(env, "std2ECCEQM", stdin=os.path.join(work, name + ".gbs"))
    with open(os.path.join(work, name + ".basis"), "w") as handle:
        handle.write(out)
    check(rc == 0 and out.startswith("basis "), "std2ECCEQM wrote the basis (rc=%d)" % rc)
    shutil.copy(os.path.join(PARSERS, "ecceqm.tpl"), os.path.join(work, name + ".tpl"))
    rc, out = subprocess.run(
        [sys.executable, os.path.join(PARSERS, "ai.ecceqm"), "-p", "-f", "-b", "-n", name,
         "-t", name + ".tpl"], cwd=work, env=env, stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT).returncode, ""
    check(rc == 0, "ai.ecceqm wrote the deck (rc=%d)" % rc)
    deck = os.path.join(work, name + ".tpl")
    with open(deck) as handle:
        text = handle.read()
    check("method b3lyp\n" in text and "shell O S\n" in text and "geometry\n" in text,
          "the deck names the method, carries the basis and the geometry")
    final = os.path.join(work, "ecceqm.qmin")
    shutil.move(deck, final)
    return final


def importFromOutput(env, work, name, qm, deck):
    """Run ecce-qm once on the deck and import its output, as Import
    Calculation would: ECCE-QM.expt writes molecule, theory and basis."""
    out = os.path.join(work, name + ".qmout")
    with open(out, "w") as handle:
        # The deck says write_orbitals ecceqm.qmorb; run in work so the
        # orbital file lands there, not in the test's own directory.
        rc = subprocess.run([qm, deck], stdout=handle, stderr=subprocess.STDOUT,
                            env=env, cwd=work).returncode
    check(rc == 0, "ecce-qm ran on the deck (rc=%d)" % rc)
    rc, text = perl(env, "ECCE-QM.expt", out)
    check(rc == 0, "ECCE-QM.expt imported the output (rc=%d) %s" % (rc, text.strip()))
    return out


# --- reading the results back -----------------------------------------------

def propertyValue(calc, key):
    path = os.path.join(calc, "Props", key)
    with open(path, errors="replace") as handle:
        text = handle.read()
    m = re.search(r"<value[^>]*>\s*([-+0-9.eE]+)\s*</value>", text) or \
        re.search(r">\s*([-+]?\d+\.\d+(?:[eE][-+]?\d+)?)\s*<", text)
    return float(m.group(1)) if m else None


def mocomp(env, build, calc, *args):
    exe = os.path.join(build, "mocomp")
    result = subprocess.run([exe, calc] + list(args), env=env,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    return result.returncode, result.stdout.decode("utf-8", "replace")


def checkOrbitals(env, build, calc, nelectrons):
    rc, out = mocomp(env, build, calc, "--list")
    rows = [l.split("\t") for l in out.splitlines() if l and l[0].isdigit()]
    if not check(rc == 0 and rows, "ecce-mocomp lists the orbitals (%d)" % len(rows)):
        say(out)
        return
    occupations = [float(r[2]) for r in rows]
    check(abs(sum(occupations) - nelectrons) < 1e-6,
          "the occupations add up to %d electrons (%.6f)" % (nelectrons, sum(occupations)))
    norms = []
    for n in range(1, len(rows) + 1):
        rc, out = mocomp(env, build, calc, "--mo", str(n), "--by", "atom")
        m = re.search(r"c\.S\.c = ([-0-9.]+)", out)
        norms.append(float(m.group(1)) if m else float("nan"))
    worst = max(abs(x - 1.0) for x in norms)
    check(worst < 2e-3, "c.S.c = 1 for every one of %d orbitals, worst %.5f"
          % (len(norms), worst))
    trace = sum(o * x for o, x in zip(occupations, norms))
    check(abs(trace - nelectrons) < 5e-3,
          "trace(P S) = %.4f for %d electrons" % (trace, nelectrons))


def checkResultsFile(env, build, calc):
    """results.h5 written by the job store at the end of the run (#690): in
    Outputs/, checks passed (run log and the file's own attribute), and the
    density field of the Density Map's evaluator is the same from the file
    and from the properties."""
    cli = os.path.join(build, "ecce-results")
    field = os.path.join(build, "ecce-density-field")
    if not (os.access(cli, os.X_OK) and os.access(field, os.X_OK)):
        say("  (ecce-results / ecce-density-field not built: results.h5 not checked)")
        return
    h5 = os.path.join(calc, "Outputs", "results.h5")
    if not check(os.path.exists(h5), "the job store stored Outputs/results.h5"):
        return
    with open(os.path.join(calc, "Outputs", "eccejobstorelog.ecce_run_log"), errors="replace") as handle:
        # The result message only: the copy-back logs its own results.h5 line.
        log = [l for l in handle.read().splitlines() if 'name="results.h5"' in l]
    say("  run log: " + (log[-1].strip() if log else "(no results.h5 line)"))
    check(len(log) == 1 and "checks passed" in log[0],
          "the run log has one results.h5 line, checks passed")
    shown = subprocess.run([cli, "show", h5], env=env, stdout=subprocess.PIPE,
                           stderr=subprocess.STDOUT).stdout.decode("utf-8", "replace")
    check(re.search(r"^checks ok: ", shown, re.M) is not None, "the file says checks ok")
    points = ["--at", "0.3,-0.2,0.45", "--at", "-0.6,0.25,0.3", "--at", "0.1,0.8,-0.4"]
    got = {}
    for label, value in (("file", "1"), ("props", "0")):
        run = subprocess.run([field, calc] + points, env=dict(env, ECCE_RESULTS_H5=value),
                             stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        got[label] = (run.stdout.decode(), run.stderr.decode())
    check("from results.h5" in got["file"][1], "the density field reads results.h5")
    check("stored properties" in got["props"][1], "ECCE_RESULTS_H5=0 reads the properties")
    rows = {k: [[float(x) for x in l.split()] for l in v[0].splitlines() if l and l[0] != "#"]
            for k, v in got.items()}
    worst = 0.0
    for a, b in zip(rows["file"], rows["props"]):
        for x, y in zip(a[3:7], b[3:7]):   # rho and its gradient
            worst = max(worst, abs(x - y) / max(abs(x), abs(y), 1e-12))
    check(len(rows["file"]) == 3 and len(rows["props"]) == 3 and worst < 1e-6,
          "density and gradient at 3 points agree between the two paths (worst %.1e)" % worst)


def checkDiagramNotOffered(build):
    """The panel's isRelevant() asks JCode::supportsMODiagram(); the .edml
    carries the flag, per code."""
    with open(os.path.join(REPO, "data", "client", "cap", "ECCE-QM.edml")) as handle:
        mine = handle.read()
    with open(os.path.join(REPO, "data", "client", "cap", "ORCA.edml")) as handle:
        other = handle.read()
    check(re.search(r"<SupportsMODiagram>\s*false\s*</SupportsMODiagram>", mine)
          is not None, "ECCE-QM.edml turns the MO diagram off")
    check("SupportsMODiagram" not in other,
          "ORCA.edml does not (the flag defaults to on)")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--build", help="the build tree (default: $ECCE_TEST_BUILD, else build-cmake)")
    parser.add_argument("--keep", action="store_true")
    parser.add_argument("--only", metavar="CASE", help="run just this case")
    parser.add_argument("--export", metavar="DIR",
                        help="copy each finished calculation folder to DIR "
                        "(how tests/ecceqm/fixtures was made)")
    parser.add_argument("-v", "--verbose", action="store_true")
    opts = parser.parse_args()
    build = buildtree.find(opts.build)

    qm = os.path.join(build, "src", "qm", "ecce-qm")
    for exe in ("launchjob", "eccejobstore", "eccejobmaster", "ecmd", "mocomp"):
        if not os.access(buildtree.exe(os.path.join(build, exe)), os.X_OK):
            buildtree.missing("%s is not built in %s" % (exe, build))
    if not os.access(buildtree.exe(qm), os.X_OK):
        buildtree.missing("ecce-qm is not built (cmake -DECCE_BUILD_QM=ON)")
    for tool in ("mosquitto", "perl"):
        if not shutil.which(tool, path=os.environ.get("PATH", "") + os.pathsep + "/usr/sbin"):
            launch.skip("%s is not installed" % tool)
    if not os.path.exists(os.path.join(build, "siteconfig-local", "DataServers")):
        buildtree.missing("%s/siteconfig-local is missing (run cmake)" % build)
    with open(ORACLE) as handle:
        oracle = json.load(handle)

    state = isolate.resolveStateDir(isolate.runState("ecceqm", keep=opts.keep))
    os.makedirs(state, exist_ok=True)
    launch.sweep(state)
    for sub in ("jobs", "tmp", "folder", "localdata", "work"):
        shutil.rmtree(os.path.join(state, sub), ignore_errors=True)
    os.makedirs(os.path.join(state, "tmp"))
    os.makedirs(os.path.join(state, "work"))
    os.environ["ECCE_TMPDIR"] = os.path.join(state, "tmp")
    install = launch.treeInstall(state, build)
    #  The bundled engine sits next to the other programs, as in a package.
    launch.link(qm, os.path.join(install, "bin", "ecce-qm"))
    launch.link(os.path.join(build, "mocomp"), os.path.join(install, "bin", "ecce-mocomp"))
    settings = isolate.apply(install, state)
    home = settings["ECCE_HOME"]
    os.unlink(os.path.join(home, "siteconfig", "DataServers"))
    os.environ["ECCE_TEST_HOME"] = install
    say(isolate.describe(settings))

    #  No CONFIG.localhost and no path for the code: the engine is found where
    #  ECCE put it.
    args = types.SimpleNamespace(
        local=True, folder=False, machine="localhost", cwd=None,
        legacy_transport=None, job_comms=None, shared_connection=False,
        hold=False, drop=False, remote_user="", expect_keepalive=False)
    suite = launch.Suite(args, build, state, home)
    for name in ("eccejobmaster", "eccejobstore", "launchjob"):
        path = os.path.realpath(os.path.join(home, "bin", name))
        check(path == os.path.join(build, name), "%s -> %s" % (name, path))
    check(os.path.realpath(os.path.join(home, "bin", "ecce-qm")) == os.path.realpath(qm),
          "ecce-qm is the one in the build tree")

    env = suite.env()
    env["ECCE_HOME"] = REPO
    try:
        if not suite.services(True):
            check(False, "services started")
        else:
            rc, out = suite.driver("machines", CODE)
            check("localhost" in out.split(),
                  "the Launcher offers localhost for %s with nothing registered (%s)"
                  % (CODE, " ".join(out.split())))
            for name, mol, key, mult, tol, runtype in CASES:
                if opts.only and opts.only != name:
                    continue
                runCase(suite, env, build, state, oracle, name, mol, key, mult, tol, qm,
                        opts.export, runtype)
            checkDiagramNotOffered(build)
    finally:
        if not opts.keep:
            suite.services(False)
            note, n = launch.sweep(state)
            left = launch.procsUnder(state)
            say("cleanup: %d extra process(es) stopped, %d left" % (n, len(left)))
            if left:
                failures.append("processes left running: %r" % left)

    say("")
    if failures:
        say("FAILED (%d): %s" % (len(failures), "; ".join(failures)))
        return 1
    say("PASSED")
    return 0


def vectorValues(calc, key):
    """The numbers of a vector property file, in order."""
    with open(os.path.join(calc, "Props", key), errors="replace") as handle:
        text = handle.read()
    body = text.split(">", 2)[2]   # after the XML declaration and the root's start tag
    return [float(v) for v in re.findall(r"[-+]?\d+\.\d+(?:[eE][-+]?\d+)?", body)]


def startListener(suite, state, name):
    """launchjob listen, subscribed as the Organizer is, in the background."""
    path = os.path.join(state, "progress-%s.tsv" % name)
    proc = subprocess.Popen(
        [os.path.join(suite.home, "bin", "launchjob"), "-pipe", os.devnull,
         "listen", "ecce_url_progress", "900", path],
        env=suite.env(), cwd=os.path.join(suite.home, "bin"),
        stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT)
    for _ in range(50):
        if os.path.exists(path) and "# listening" in open(path).read():
            break
        time.sleep(0.2)
    return proc, path


def checkProgress(suite, url, proc, path):
    time.sleep(3)
    proc.terminate()
    proc.wait(timeout=30)
    msgs = []
    for line in open(path).read().splitlines():
        if line.startswith("#"):
            continue
        at, murl, text = line.split("\t", 2)
        if murl.rstrip("/") == url.rstrip("/") and text:
            msgs.append((float(at), text.replace("\\n", "\n")))
    say("  progress messages: %d" % len(msgs))
    if not check(len(msgs) >= 3, "the Organizer's topic carried progress (%d messages)" % len(msgs)):
        return
    heads, steps, points = [], [], []
    for _, text in msgs:
        lines = text.splitlines()
        heads.append(dict(w.split("=", 1) for w in lines[0][2:].split()))
        stages = dict(l.split(" ", 1) for l in lines[1:] if " " in l)
        m = re.search(r"\bstep=(\d+)", stages.get("opt", ""))
        steps.append(int(m.group(1)) if m else 0)
        m = re.search(r"\bpoint=(\d+)/(\d+)", stages.get("freq", ""))
        points.append(int(m.group(1)) if m else -1)
    seqs = [int(h["seq"]) for h in heads]
    check(seqs == sorted(seqs) and len(set(seqs)) == len(seqs),
          "numbered in order: %s" % seqs)
    sent = [float(h["sent"]) for h in heads]
    gaps = [b - a for a, b in zip(sent, sent[1:])]
    check(min(gaps) >= 1.0, "at most one a second at the monitor (smallest gap %.3f s)" % min(gaps))
    check(all("at" in h for h in heads), "each stamped by the job store")
    check(steps == sorted(steps) and points == sorted(points),
          "optimisation steps %s and frequency points %s never go back" % (steps, points))
    last = msgs[-1][1]
    check(re.search(r"^opt step=\d+ .*converged=yes", last, re.M) is not None,
          "the last snapshot has the converged optimisation")
    # a finished analytic Hessian keeps its point but not its pass= or phase=
    check(re.search(r"^freq (?:kind=\w+ )?(?:point=(\d+)/\1 )?done=yes real=3 imaginary=0 zpe=", last, re.M)
          is not None, "the last snapshot has all frequency points, 3 real, 0 imaginary")
    check(re.search(r"^scf~ dE=", last, re.M) is not None,
          "the last snapshot keeps the SCF history")
    rc, stored = suite.driver("progress", url)
    check(rc == 0 and stored.strip() == last.strip(),
          "the stored snapshot is the last one relayed")


def runCase(suite, env, build, state, oracle, name, mol, key, mult, tol, qm,
            export=None, runtype="Energy"):
    say("--- %s" % name)
    work = os.path.join(state, "work", name)
    os.makedirs(work)
    writeCalcFiles(work, name, mol, mult, runtype)
    deck = generateDeck(env, work, name)
    output = importFromOutput(env, work, name, qm, deck)

    rundir = os.path.join(state, "jobs")
    os.makedirs(rundir, exist_ok=True)
    calcName = "ecceqm-%s-%d" % (name, int(time.time()))
    rc, out = suite.driver("create", suite.userUrl(), calcName, RESOURCE, deck,
                           "ecceqm.qmin", "localhost", rundir, suite.user())
    if not check(rc == 0, "calculation created"):
        say(out)
        return
    url = out.strip().splitlines()[-1]
    #  The import reads <dir>/<root>.frag/.param/.gbs, written by ECCE-QM.expt.
    rc, out = suite.driver("setup", url, work, os.path.basename(output))
    if not check(rc == 0, "molecule, basis and theory stored (setup)"):
        say(out)
        return
    listener = None
    if runtype == "GeoVib":
        listener = startListener(suite, state, name)
    rc, out = suite.driver("launch", url)
    say("\n".join("  | " + l for l in out.strip().splitlines()[-8:]))
    if not check(rc == 0, "Launch ran to the end"):
        return
    state_ = suite.waitState(url)
    check(state_ == "completed", "the run reached completed (last: %s)" % state_)
    if listener:
        checkProgress(suite, url, *listener)
    if state_ != "completed":
        suite.diagnose(url)
        return
    time.sleep(2)
    #  The job monitor removes the staging folder once the job is stored (#924).
    pat = os.path.join(state, "tmp", "*", "jobs", calcName + "__*")
    end = time.time() + 60
    while glob.glob(pat) and time.time() < end:
        time.sleep(1)
    check(not glob.glob(pat), "no staging folder left: %s" % glob.glob(pat))
    props = suite.props(url)
    say("  properties: " + " ".join(props))
    for prop in ("TE", "MO", "ORBENG", "ORBOCC", "MULLIKEN", "DIPOLE", "NNREPUL",
                 "ONEELEC", "COULOMB", "EXCORR"):
        check(prop in props, "%s present in Props/" % prop)

    calc = url[len("file://"):] if url.startswith("file://") else url
    calc = calc.rstrip("/")
    outputs = os.listdir(os.path.join(calc, "Outputs"))
    check("ecceqm.qmout" in outputs, "the output file was stored in Outputs/")
    energy = propertyValue(calc, "TE")
    if key:
        want = oracle[key]["orca"]["energy"]
        check(energy is not None and abs(energy - want) < tol,
              "total energy %.8f against ORCA %.8f (%s, tolerance %g)"
              % (energy if energy is not None else float("nan"), want,
                 oracle[key]["orca"]["keywords"].split()[0], tol))
    for prop in RUN_PROPS.get(runtype, ()):
        check(prop in props, "%s present in Props/" % prop)
    if runtype in ("Vibration", "GeoVib"):
        freqs = vectorValues(calc, "VIBFREQ")
        irs = vectorValues(calc, "VIBIR")
        check(len(freqs) == 9 and len(irs) == 9 and freqs[:6] == [0.0] * 6,
              "VIBFREQ and VIBIR list all 9 modes, six zeros first (%d, %d)" % (len(freqs), len(irs)))
        check(all(f > 1000 for f in freqs[6:]) and all(i > 1.0 for i in irs[6:]),
              "three real vibrations with IR intensities: %s / %s" % (freqs[6:], irs[6:]))
        modes = vectorValues(calc, "VIB")
        check(len(modes) >= 81, "VIB holds a displacement vector for every mode (%d numbers)" % len(modes))
    if runtype == "GeoVib":
        with open(FREQ_ORACLE) as handle:
            ref = json.load(handle)["h2o_b3lyp_r"]
        worst = max(abs(a - b) for a, b in zip(freqs[6:], ref["freq"]))
        check(worst < 3.0, "B3LYP/6-31G* water frequencies %s against ORCA %s (worst %.2f cm-1)"
              % (freqs[6:], ref["freq"], worst))
        zpe = propertyValue(calc, "EZEROPT")
        check(zpe is not None and abs(zpe - ref["zpe"]) < 2e-5,
              "zero-point energy %s against ORCA %s" % (zpe, ref["zpe"]))
    if runtype == "Geometry":
        check(len(vectorValues(calc, "TEVEC")) >= 3, "the energy trace has several steps")
    if export:
        target = os.path.join(export, name)
        shutil.rmtree(target, ignore_errors=True)
        shutil.copytree(calc, target, symlinks=True)
    checkOrbitals(suite.env(), build, calc,
                  sum(Z for Z in [{"O": 8, "H": 1}[a[0]] for a in MOLECULES[mol][2]]))
    checkResultsFile(suite.env(), build, calc)


if __name__ == "__main__":
    sys.exit(main())
