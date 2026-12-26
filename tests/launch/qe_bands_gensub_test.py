#!/usr/bin/env python3
"""QE bands: the generated job script runs pw.x again only after a good SCF (#153).

A stand-in pw.x copies the stored outputs, so neither the code nor a build is
needed.  The input is written by ai.qe and the whole script is run by sh.
"""

import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(REPO, "tests", "queues"))
import run_tests as q   # noqa: E402

PARSERS = os.path.join(REPO, "scripts", "parsers")
STORED = os.path.join(REPO, "tests", "parsers", "fixtures", "qe", "si_bands.pwout")
HEADER = "ECCE band structure: L 1 G 11 X 21 W 31 K 41 G 51"

DOS = "! ecce-dos 4 4 4 0\n&CONTROL\n  calculation = 'nscf'\n/\n"

PWX = r"""#!/bin/sh
# pw.x -in <deck>; FAKE says how the run ends.
deck=$2
kind=scf
grep -q "calculation = 'bands'" "$deck" && kind=bands
grep -q "calculation = 'nscf'" "$deck" && kind=dos
echo "$kind $(grep -c '^&CONTROL' "$deck")" >> "$CALLS"
mkdir -p qe.scratch/ecce.save
if [ $kind = scf ]; then
  case "$FAKE" in
  crash) sed -n 1,60p "$STORED_SCF"; exit 1;;
  silent) sed -n 1,60p "$STORED_SCF"; exit 0;;
  unconverged*) sed 's/convergence has been achieved in.*/convergence NOT achieved after 100 iterations: stopping/' "$STORED_SCF"
    exit ${FAKE#unconverged};;
  esac
  cat "$STORED_SCF"
else
  test -s "$SAVE/charge-density.dat" || exit 9
  echo second > "$SAVE/data-file-schema.xml"
  case "$FAKE" in
  bandcrash) sed -n 1,60p "$STORED_BANDS"; exit 3;;
  bandsilent) sed -n 1,60p "$STORED_BANDS"; exit 0;;
  esac
  cat "$STORED_BANDS"
  exit 0
fi
mkdir -p "$SAVE"
echo rho > "$SAVE/charge-density.dat"
echo first > "$SAVE/data-file-schema.xml"
"""
# projwfc.x -in <input>; the stored file is that of projwfc.x 6.7 for MgO, 3 k-points and 8 bands.
PROJWFC = r"""#!/bin/sh
echo "projwfc $(grep -c "prefix = '" "$2")" >> "$CALLS"
[ "$FAKE" = noproj ] && exit 2
cp "$STORED_PROJ" qe.scratch/ecce.projwfc_up
echo '   JOB DONE.'
"""
STORED_PROJ = os.path.join(REPO, "tests", "parsers", "fixtures", "qe", "pdos", "mgo_222.projwfc_up")
MPIRUN = r"""#!/bin/sh
# mpirun -np N program ...
echo "mpirun $2" >> "$CALLS"
shift 2
exec "$@"
"""
USER = "QuantumESPRESSOCommand: runpw -in $inFile > $outFile 2>&1\n"
USER_LINES = "QuantumESPRESSOCommand {\nexport PWOPT=1\nrunpw -in $inFile > $outFile\n}\n"

failures = []


def check(ok, what):
    print("  %s %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)
    return ok


def write(path, text, mode=0o644):
    with open(path, "w") as h:
        h.write(text)
    os.chmod(path, mode)
    return path


def makeDeck(folder, bands):
    pseudo = os.path.join(folder, "pseudo")
    os.makedirs(pseudo, exist_ok=True)
    write(os.path.join(pseudo, "Si.upf"), '<PP_HEADER z_valence="4.00"/>\n')
    write(os.path.join(folder, "w.param"),
          "title: Si\nCategory: PW\nTheory: PW\nRunType: Energy\nCharge: 0\n"
          "ChemSys.Multiplicity: 1\nES.Theory.PW.EcutWfc: 15\n"
          "ES.Theory.PW.PseudoDir: %s\nES.Runtype.PW.Bands: %d\n"
          "ES.Runtype.PW.BandSteps: 10\n" % (pseudo, bands))
    write(os.path.join(folder, "w.frag"),
          "fragment\ntitle: Si\nnum_atoms: 2\natom_info: symbol cart\nlattice_vectors:\n"
          "0 2.715 2.715\n2.715 0 2.715\n2.715 2.715 0\natom_list:\n"
          "Si 0 0 0\nSi 1.3575 1.3575 1.3575\n")
    deck = os.path.join(folder, "deck")
    shutil.copy(os.path.join(PARSERS, "qe.tpl"), deck)
    subprocess.run([sys.executable, os.path.join(PARSERS, "ai.qe"), "-n", "w", "-p", "-f", "-t", deck],
                   cwd=folder, env=dict(os.environ, ECCE_HOME=REPO), check=True, capture_output=True)
    return open(deck).read()


class Bench:
    def __init__(self, g):
        self.g = g
        self.bin = os.path.join(g.tmp, "bin")
        os.makedirs(self.bin)
        for name, text in (("pw.x", PWX), ("projwfc.x", PROJWFC), ("mpirun", MPIRUN), ("runpw", PWX)):
            write(os.path.join(self.bin, name), text, 0o755)
        lines = open(STORED, errors="replace").read().splitlines(True)
        cut = next(i for i, l in enumerate(lines) if l.startswith("ECCE band structure:"))
        self.scf = write(os.path.join(g.tmp, "scf.out"), "".join(lines[:cut]))
        self.second = write(os.path.join(g.tmp, "bands.out"), "".join(lines[cut + 1:]))
        self.count = 0

    def run(self, deck, fake="", procs=1, config=""):
        """(status, calls, output, log, folder) of one whole job."""
        self.count += 1
        run = os.path.join(self.g.tmp, "run%d" % self.count)
        os.makedirs(run)
        q.CODES["quantumespresso"] = ("QuantumESPRESSO", "qe.pwin", "qe.pwout")
        self.g.config("QuantumESPRESSO: %s\n%s" % (os.path.join(self.bin, "pw.x"), config))
        write(os.path.join(self.g.tmp, "qe.pwin"), deck)
        write(os.path.join(run, "qe.pwin"), deck)
        profile = dict(q.PROFILES["bare"], procs=procs)
        script = self.g.script("shell", "quantumespresso", profile, rundir=run, name="job%d" % self.count)
        path = write(os.path.join(run, "submit"), script)
        calls = os.path.join(self.g.tmp, "calls%d" % self.count)
        open(calls, "w").close()
        env = dict(os.environ, PATH=self.bin + os.pathsep + os.environ["PATH"], CALLS=calls, FAKE=fake,
                   STORED_SCF=self.scf, STORED_BANDS=self.second, STORED_PROJ=STORED_PROJ,
                   SAVE=os.path.join(run, "qe.scratch", self.prefix(deck) + ".save"))
        done = subprocess.run(["sh", path], cwd=run, env=env, stdin=subprocess.DEVNULL,
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        # The script appends its log to the output and leaves the status in a file.
        out = os.path.join(run, "qe.pwout")
        output = open(out, errors="replace").read() if os.path.exists(out) else ""
        output, _, text = output.partition("\n-----ECCE Log Information-----")
        path = os.path.join(run, ".ecce.status")
        status = int(open(path).read()) if os.path.exists(path) else None
        text += done.stdout.decode("utf-8", "replace")
        return status, open(calls).read().splitlines(), output, text, run

    @staticmethod
    def prefix(deck):
        line = next(l for l in deck.splitlines() if l.strip().startswith("prefix"))
        return line.split("'")[1]


def main():
    g = q.Gensub()
    try:
        bench = Bench(g)
        folder = os.path.join(g.tmp, "decks")
        os.makedirs(folder)
        plain, deck = makeDeck(folder, 0), makeDeck(folder, 1)
        joined = open(STORED, errors="replace").read()

        status, calls, output, text, run = bench.run(plain)
        check(status == 0 and calls == ["scf 1"] and not os.path.exists(os.path.join(run, "qe.scf.in")),
              "without bands: one run of the whole input (%s, %s)" % (status, calls))

        good = ["scf 1", "bands 1"]
        for what, kw, want in (("serial", {}, good),
                               ("mpirun", {"procs": 4}, ["mpirun 4", "scf 1", "mpirun 4", "bands 1"]),
                               ("a user's command", {"config": USER}, good),
                               ("a user's command of several lines", {"config": USER_LINES}, good)):
            status, calls, output, text, run = bench.run(deck, **kw)
            if not check(status == 0 and calls == want, "%s: SCF, then bands (%s, %s)" % (what, status, calls)):
                print(text[-1500:])
            check(output == joined, "%s: the output holds both runs and the header line" % what)
            kept = subprocess.run(["tar", "-xOf", "qe.qesave", "data-file-schema.xml"], cwd=run,
                                  stdout=subprocess.PIPE, stderr=subprocess.DEVNULL).stdout
            check(kept == b"first\n", "%s: the density kept is the SCF's" % what)

        # A density of states, alone and behind the bands.
        header = "ECCE density of states: 4 4 4 0"
        for text, names in ((deck.replace("! ecce-bands L 1 G 11 X 21 W 31 K 41 G 51", "! ecce-dos 4 4 4 0")
                             .replace("'bands'", "'nscf'"), ["dos"]), (None, ["bands", "dos"])):
            both = text or deck.rstrip("\n") + "\n" + DOS
            for config in ("", USER, USER_LINES):
                status, calls, output, log, run = bench.run(both, config=config)
                check(status == 0 and calls == ["scf 1"] + [n + " 1" for n in names] and header in output and
                      (HEADER in output) == ("bands" in names), "SCF, %s (%s, %s)" % (", ".join(names), status, calls))
        # By element (#704): projwfc.x beside pw.x, its projections summed per species.
        pdos = deck.replace("! ecce-bands L 1 G 11 X 21 W 31 K 41 G 51", "! ecce-pdos 4 4 4 0").replace("'bands'", "'nscf'")
        rows = open(STORED_PROJ).read().splitlines()
        first = float(rows[14].split()[2]) + sum(
            float(rows[i + 1].split()[2]) for i, l in enumerate(rows) if len(l.split()) == 7 and l.split()[2:4] == ["Mg", "2P"])
        command = 'QuantumESPRESSOCommand: "$pw" -in $inFile > $outFile 2>&1\n'
        for config, procs in (("", 1), ("", 4), (command, 1)):
            status, calls, output, log, run = bench.run(pdos, procs=procs, config=config)
            mpi = ["mpirun 4"] if procs > 1 else []
            check(status == 0 and calls == mpi + ["scf 1"] + mpi + ["dos 1"] + mpi + ["projwfc 1"],
                  "by element: SCF, levels, projwfc.x (%s, %s)" % (status, calls))
            tail = output[output.find("ECCE projections"):].splitlines()
            heads = [l for l in tail if l.startswith("ECCE")]
            check(heads == ["ECCE projections up Mg 3 8", "ECCE projections up O 3 8", "ECCE projections end"],
                  "by element: one block per element, then the end (%s)" % heads)
            check(abs(float(tail[1].split()[0]) - first) < 1e-5, "by element: the orbitals of Mg are summed (%s, %s)" % (tail[1][:8], first))
            check("ECCE projected density of states: 4 4 4 0" in output and "ECCE density of states" not in output, "by element: the header")
        # The deck's site labels: a block per site and shell, the same sums as by species.
        named = pdos.replace("! ecce-pdos 4 4 4 0\n", "! ecce-pdos 4 4 4 0\n! ecce-sites Mg/Mg1\n! ecce-sites O/O9\n")
        check(named != pdos, "the deck names its sites")
        sites = bench.run(named, procs=procs, config=config)[2]
        sites = sites[sites.find("ECCE projections"):].splitlines()
        blocks, now = {}, None
        for line in sites:
            if line.startswith("ECCE"):
                now = blocks.setdefault(line, [])
            else:
                now.extend(float(v) for v in line.split())
        check(list(blocks) == ["ECCE projections up %s 3 8" % s for s in ("Mg/Mg1/s", "Mg/Mg1/p", "O/O9/s", "O/O9/p")] +
              ["ECCE projections end"], "projections per site and shell %s" % list(blocks))
        species = [float(v) for v in tail[1:tail.index(heads[1])] for v in v.split()]
        check(max(abs(a + b - c) for a, b, c in zip(*list(blocks.values())[:2], species)) < 3e-5, "s and p of Mg add up to Mg")
        status, calls, output, log, run = bench.run(pdos, "noproj")
        check(status == 0 and "projwfc.x failed" in log and output.rstrip().endswith("ECCE projections end") and
              "ECCE projections up" not in output, "projwfc.x fails: the job does not, and the log says so (%s)" % status)
        status, calls, output, log, run = bench.run(deck.rstrip("\n") + "\n" + DOS, "bandcrash")
        check(status == 3 and calls == good and "no density of states" in log, "failed bands: no density of states, the job fails")

        for config in ("", USER, USER_LINES):
            how = "user's command" if config else "serial"
            for fake, want, why in (("crash", 1, "a failed SCF"), ("silent", None, "an SCF that stops with status 0"),
                                    ("unconverged0", 241, "an unconverged SCF, status 0"),
                                    ("unconverged2", 2, "an unconverged SCF, status 2")):
                status, calls, output, text, run = bench.run(deck, fake, config=config)
                right = status not in (0, None) if want is None else status == want
                check(right and calls == ["scf 1"] and "ECCE band structure" not in output,
                      "%s, %s: no second run (%s, %s)" % (how, why, status, calls))
                check("no band structure" in text, "%s, %s: the log says why" % (how, why))
            for fake, want in (("bandcrash", 3), ("bandsilent", 1)):
                status, calls, output, text, run = bench.run(deck, fake, config=config)
                check(status == want and calls == good and HEADER in output,
                      "%s, bands run ends early (%s): the job fails (%s)" % (how, fake, status))
    finally:
        g.close()
    print("FAILED: %s" % "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
