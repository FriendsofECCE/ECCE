#!/usr/bin/env python3
"""[PROGRESS] entries of each code's .desc (#284), replayed through the real
eccejobmonitor over genuine output of that code.

    tests/progress/codes_test.py                 all cases
    tests/progress/codes_test.py --case orca     cases whose name contains "orca"
    tests/progress/codes_test.py --show <desc> <output-file> [parseType] [--file2 stdout]
                                                 print the last snapshot of any run

Post mode reads the file at once, so the monitor sends the first line's
snapshot and the last one; the checks are on the last, which holds every
stage's final fields and history.  Fixtures are real outputs (scratch paths
sanitised) in tests/progress/fixtures/<code>/ or tests/parsers/fixtures/.
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
MONITOR = os.path.join(ROOT, "scripts", "eccejobmonitor")
PARSERS = os.path.join(ROOT, "scripts", "parsers")
OWN = os.path.join(HERE, "fixtures")
SHARED = os.path.join(ROOT, "tests", "parsers", "fixtures")

failures = []


def check(ok, what):
    print("%s %s" % ("ok   " if ok else "FAIL ", what))
    if not ok:
        failures.append(what)


def replay(desc, out, parse_types="ALL", out2=None):
    """-> (number of jmPROG messages, {stage: text of its line}, history lines)."""
    work = tempfile.mkdtemp(prefix="ecce-progress-")
    try:
        results = os.path.join(work, "results.out")
        cmd = [sys.executable, MONITOR, "-commType", "stdio", "-monitoringMode", "post",
               "-jobOutputFile", out, "-parseDescriptorFile", desc,
               "-parseTypes", parse_types, "-outputFile", results,
               "-calcName", "p", "-logFile", os.path.join(work, "monitor.log"),
               "-filesToTransfer", "", "-importDir", work + os.sep,
               "-progress", "1"]
        if out2:
            cmd += ["-jobOutputFile2", out2]
        proc = subprocess.run(cmd, cwd=work, stdin=subprocess.DEVNULL,
                              capture_output=True, text=True, timeout=300)
        if proc.returncode != 0:
            return None, {}, proc.stderr[-400:]
        raw = open(results, "rb").read().decode("utf-8", "replace")
        texts, i = [], 0
        while True:
            i = raw.find("\001", i)
            if i < 0:
                break
            length = int(raw[i + 2:i + 6])
            payload = raw[i + 6:i + 6 + length].replace("\002", "\n")
            i += 6 + length
            if payload.startswith("jmPROG\0"):
                texts.append(payload.split("\0", 1)[1])
        stages = {}
        for line in (texts[-1].splitlines()[1:] if texts else []):
            name, _, rest = line.partition(" ")
            stages[name] = rest
        return len(texts), stages, texts[-1] if texts else ""
    finally:
        shutil.rmtree(work, ignore_errors=True)


def fields(stage_text):
    return dict(w.split("=", 1) for w in stage_text.split() if "=" in w)


def hist_len(stages, name):
    h = fields(stages.get(name + "~", ""))
    return len(next(iter(h.values())).split(",")) if h else 0


# name, desc, output file, expectations: {stage: {key: value-or-callable}},
# history lengths {stage: (min, max)}
CASES = []


def case(name, desc, out, want, hist=None, out2=None, until=None, before=""):
    CASES.append((name, desc, out, want, hist or {}, out2, until, before))


def running(name, desc, out, until, want, hist=None, nth=1, before=""):
    """The same output as a running job has it: it ends with the nth line that
    matches `until`."""
    case(name + " (running)", desc, out, want, hist, None, (until, nth), before)


def cut(out, until, before, work):
    """A copy of `out` in `work`, cut off as `running` says."""
    pattern, nth = until
    path = os.path.join(work, "cut" + os.path.splitext(out)[1])
    with open(out, "rb") as fh, open(path, "wb") as to:
        to.write(before.encode())
        for line in fh:
            to.write(line)
            if re.search(pattern.encode(), line):
                nth -= 1
                if nth == 0:
                    return path
    raise SystemExit("%s: no line matches %r" % (out, pattern))


def fx(code, name):
    own = os.path.join(OWN, code, name)
    return own if os.path.exists(own) else os.path.join(SHARED, code, name)


def has(prefix):
    return lambda v: v.startswith(prefix)


def target(v):
    return "/" in v


case("orca opt+freq (analytic, HF)", "orca.desc", fx("orca", "h2o_optfreq.out"),
     {"opt": {"step": "4", "converged": "yes", "energy": has("-74.9659"),
              "maxgrad": target, "rmsstep": target, "dE": target},
      "freq": {"done": "yes", "zpe": has("0.0243"), "kind": "analytic",
              "point": "9/9", "last": lambda v: v != ""},
      "scf": {"cycle": lambda v: int(v) >= 1, "dE": target}},
     {"opt": (4, 4)})
# What the final energy contains comes from the code's own output (#826):
# D3BJ prints "DFTD3" and the dispersion correction; r2SCAN-3c prints D4 and gCP.
EX = os.path.join(ROOT, "data", "client", "examples")
case("orca freq-only with D3BJ: the final energy includes D3", "orca.desc",
     os.path.join(EX, "spectroscopy", "carbonyl-compounds", "orca-formaldehyde",
                  "formaldehyde.out"),
     {"result": {"disp": "D3"},
      "scf": {"cycle": "12", "converged": "yes"}})
case("orca r2SCAN-3c opt+freq: D4 and gCP", "orca.desc",
     os.path.join(EX, "workflows", "aminopyridine-protonation",
                  "orca-ap_ring_n", "stored", "ap_ring_n", "Outputs",
                  "ap_ring_n.out"),
     {"result": {"disp": "D4", "gcp": "gCP"}})
case("orca without dispersion names nothing", "orca.desc",
     fx("orca", "h2o_optfreq.out"), {"!result": {}})
# Mode counts from the printed frequencies (#611): the translations and
# rotations are skipped, a negative frequency is imaginary.
case("orca frequency count", "orca.desc", fx("orca", "h2o_freq_raman.out"),
     {"freq": {"done": "yes", "real": "3", "imaginary": "0"}})
case("orca frequency count with an imaginary mode", "orca.desc",
     fx("orca", "ethanol_sym_optfreq.out"),
     {"freq": {"done": "yes", "real": "20", "imaginary": "1"}})
case("gaussian-16 frequency count", "gaussian-16.desc",
     fx("gaussian-16", "h2o_optfreq.log"),
     {"freq": {"done": "yes", "real": "3", "imaginary": "0"}})
case("gaussian-16 frequency count with an imaginary mode", "gaussian-16.desc",
     fx("gaussian-16", "hcn_irc.log"),
     {"freq": {"done": "yes", "real": "2", "imaginary": "1"}})
case("nwchem frequency count", "nwchem.desc",
     fx("nwchem", "h2o_freq_thermo.nwout"),
     {"freq": {"done": "yes", "real": "3", "imaginary": "0"}})
case("mopac frequency count (CH4, degenerate modes)", "mopac.desc",
     fx("mopac", "ch4_force.out"),
     {"freq": {"done": "yes", "real": "9", "imaginary": "0"}})

case("orca opt, not converged", "orca.desc", fx("orca", "optmax.out"),
     {"opt": {"step": "2", "converged": "no", "maxgrad": target}})
case("orca numerical frequencies", "orca.desc", fx("orca", "numfreq.out"),
     {"freq": {"point": "12/12", "kind": "numerical", "done": "yes",
               "zpe": has("0.0229")}})
# The CP-SCF solver also runs for NMR; that must not make a Frequencies stage.
case("orca NMR has no frequency stage", "orca.desc",
     fx("orca", "h2o_nmr_chelpg.out"), {"!freq": {}})

# A relaxed scan: one record per scan point; the optimisation's history is
# the whole job's, one descent per point (5 points, 39 steps).
case("orca relaxed scan (ethane dihedral, HF/STO-3G, 5 points)", "orca.desc",
     fx("orca", "scan.out"),
     {"scan": {"point": "5/5"}, "opt": {"converged": "yes", "step": "6"}},
     {"opt": (39, 39)})
# NEB-TS (HCN -> HNC, HF/3-21G, 4 images): 16 L-BFGS iterations 0..15, then the
# TS optimisation on the climbing image.  The thresholds are the NEB settings'.
case("orca NEB-TS (HCN -> HNC, HF/3-21G)", "orca.desc", fx("orca", "nebts.out"),
     {"neb": {"iter": "15", "erel": "0.097436", "maxforce": "0.004704/2.00e-02",
              "rmsforce": "0.001211/1.00e-02", "maxcforce": "0.000999/2.00e-03",
              "rmscforce": "0.000530/1.00e-03"},
      "opt": {"converged": "yes", "step": "3"}},
     {"neb": (16, 16)})
# ECCE-QM (made by the engine of this tree): an analytic RHF Hessian has no
# count, finite differences count displaced geometries.
case("ecceqm opt+freq (analytic RHF Hessian)", "ecceqm.desc",
     fx("ecceqm", "h2o_optfreq.qmout"),
     {"freq": {"kind": "analytic", "done": "yes", "real": "3", "zpe": has("0.0243")}})
# The CPHF solves all perturbations together; the engine reports how many
# have converged, so the box can show "k of n perturbations".
case("ecceqm analytic Hessian counts perturbations", "ecceqm.desc",
     fx("ecceqm", "h2o_freq.qmout"),
     {"freq": {"kind": "analytic", "point": "9/9", "done": "yes", "real": "3"}})
case("ecceqm numerical frequencies (Raman input)", "ecceqm.desc",
     fx("ecceqm", "h2o_numfreq.qmout"),
     {"freq": {"kind": "numerical", "point": "18/18", "done": "yes"}})
case("ecceqm TS from reactant and product (HCN to HNC)", "ecceqm.desc",
     fx("ecceqm", "hcn_ts_ends.qmout"),
     {"path": {"point": "9/9"}, "ts": {"connects": "yes", "overlap": "0.98"},
      "freq": {"done": "yes", "imaginary": "1"}})

# CREST 3.0.2 conformer search (#810): 14 MTDs run in parallel and finish out
# of order, twice; the tally restarts with each iteration.
case("crest conformer search (butane, 2 iterations)", "crest.desc",
     fx("crest", "conformation.crestout"),
     {"crest": {"stage": "tight", "mtd": "14/14", "iter": "2", "nopt": "261",
                "remain": "255", "window": "6.00", "emin": "-20.88735",
                "est": "31", "estunit": "sec"}})

# CREST quantum cluster growth (#862): three waters around deprotonated
# cysteine; the stage, the solvents added and the last cluster energy.
case("crest quantum cluster growth (3 waters)", "crest.desc",
     fx("crest", "qcg_3water.crestout"),
     {"crest": {"stage": "qcg", "qcgstep": "GROW", "solv": "3/3",
                "ecluster": "-38.944717"}})

case("gaussian-16 relaxed scan (H2O2 dihedral, 7 points)", "gaussian-16.desc",
     fx("gaussian-16", "h2o2_dihedral_scan.log"),
     {"scan": {"point": "7/7"}, "opt": {"converged": "yes"}},
     {"opt": (13, 20)})

case("gaussian-16 opt+freq (B3LYP/6-31G*, #P)", "gaussian-16.desc", fx("gaussian-16", "nh3_optfreq.log"),
     {"opt": {"step": "4", "converged": "yes", "maxgrad": target, "rmsgrad": target,
              "maxstep": target, "rmsstep": target, "dE": lambda v: "e-" in v},
      "freq": {"done": "yes", "zpe": has("0.0345"), "kind": "analytic"},
      "scf": {"cycle": lambda v: int(v) >= 1, "converged": "yes"}},
     {"opt": (3, 4)})
case("gaussian-16 opt, not converged", "gaussian-16.desc", fx("gaussian-16", "nh3_optmax.log"),
     {"opt": {"step": "3", "converged": "no", "maxgrad": target}})
case("gaussian-09 desc on g16 output", "gaussian-09.desc", fx("gaussian-16", "nh3_optfreq.log"),
     {"opt": {"step": "4", "converged": "yes"}, "freq": {"done": "yes"}})

case("nwchem SCF geovib (stdout + trace)", "nwchem.desc", fx("nwchem", "h2o_scf_geovib.eprint"),
     {"opt": {"step": "3", "converged": "yes", "maxgrad": target, "rmsgrad": target,
              "maxstep": target, "rmsstep": target},
      "scf": {"cycle": lambda v: int(v) >= 1, "grad": target},
      "freq": {"done": "yes", "kind": "analytic", "zpe": has("0.0")}},
     {"opt": (4, 4)}, out2=fx("nwchem", "h2o_scf_geovib.nwout"))
case("nwchem DFT geovib (stdout + trace)", "nwchem.desc", fx("nwchem", "h2o_dft_geovib.eprint"),
     {"opt": {"converged": "yes", "maxgrad": target},
      "scf": {"dE": target, "energy": has("-75.")},
      "freq": {"done": "yes", "kind": "analytic", "zpe": has("0.022")}},
     out2=fx("nwchem", "h2o_dft_geovib.nwout"))
case("nwchem opt, not converged", "nwchem.desc", fx("nwchem", "h2o_scf_opt_capped.eprint"),
     {"opt": {"converged": "no", "step": "2"}},
     out2=fx("nwchem", "h2o_scf_opt_capped.nwout"))

case("mopac geovib (PM7 EF, then FORCE)", "mopac.desc", fx("mopac", "gv.out"),
     {"opt": {"step": "8", "converged": "yes",
              "grad": lambda v: v.endswith("/0.05000") and float(v.split("/")[0]) < 0.05},
      "scf": {"converged": "yes"},
      "freq": {"point": "9/9", "done": "yes"}},       # 3 atoms, 3 steps each
     {"opt": (8, 8)})
case("mopac opt, not converged", "mopac.desc", fx("mopac", "capped.out"),
     {"opt": {"step": "3", "converged": "no"}})
case("mopac 1SCF", "mopac.desc", fx("mopac", "o2_sp.out"),
     {"scf": {"converged": "yes"}})
case("mopac 1SCF with PL (SCF iterations printed)", "mopac.desc",
     fx("mopac", "o2_sp_pl.out"),
     {"scf": {"cycle": "8", "converged": "yes"}})

case("xtb opt (methane, normal)", "xtb.desc", fx("xtb", "ch4_opt.out"),
     {"opt": {"step": "12", "converged": "yes",
              "grad": lambda v: v.endswith("/0.1000000E-02")},
      "scf": {"converged": "yes"}},
     {"opt": (12, 12)})
case("xtb opt, not converged", "xtb.desc", fx("xtb", "capped.out"),
     {"opt": {"step": "3", "converged": "no"}})

case("vina docking (18-crown-6 + ethanol)", "vina.desc", fx("vina", "crown_ethanol.out"),
     {"vina": {"stage": "done", "best": has("-")}})

# MLP (MACE medium-mpa-0, water, ecce-mlp-driver): energies in Eh (the
# output prints eV and Eh), MD keeps its time and temperature at the end.
case("mlp geometry (water, BFGS)", "mlp.desc", fx("mlp", "water_opt.mlpout"),
     {"opt": {"step": "4", "converged": "yes", "energy": has("-0.506629"),
              "grad": "0.00220/0.01"}},
     {"opt": (5, 5)})
case("mlp md (water, NVT, 40 steps)", "mlp.desc", fx("mlp", "water_md.mlpout"),
     {"md": {"point": "40/40", "time": "0.0200", "temp": "248.45",
             "energy": has("-0.5039"), "done": "yes"}},
     {"md": (5, 5)})
# An Energy or Vibration run has no steps, so no Optimisation block.
case("mlp energy: no optimisation", "mlp.desc", fx("mlp", "water_energy.mlpout"),
     {"!opt": {}, "!md": {}, "!freq": {},
      "energy": {"energy": "-0.50645811", "done": "yes"}})
case("mlp vibration: no optimisation", "mlp.desc", fx("mlp", "water_vib.mlpout"),
     {"!opt": {}, "!energy": {},
      "freq": {"kind": "numerical", "point": "9/9", "real": "3", "imaginary": "0",
               "done": "yes"}})
G16_IRC = os.path.join(ROOT, "data", "client", "examples", "workflows", "sn2-cl-ch3br",
                       "g16-irc", "sn2_irc.out")
running("orca irc, forward", "orca.desc", fx("orca", "hcn_irc4.out"), r"^    2 .*0\.017262",
        {"irc": {"point": "2/4", "direction": "forward", "energy": "-92.256136",
                 "maxgrad": "0.033659/0.002000", "rmsgrad": "0.017262/0.000500"}})
running("orca irc, backward", "orca.desc", fx("orca", "hcn_irc4.out"), r"BACKWARD IRC",
        {"irc": {"point": "0/4", "direction": "backward"}})
case("orca irc", "orca.desc", fx("orca", "hcn_irc4.out"),
     {"irc": {"point": "3/4", "done": "yes"}})
running("gaussian-16 irc, forward", "gaussian-16.desc", G16_IRC, r"Point Number  3 in FORWARD",
        {"irc": {"point": "3/12", "direction": "forward"}, "!opt": {}})
running("gaussian-16 irc, second direction", "gaussian-16.desc", G16_IRC,
        r"Beginning calculation of the REVERSE", {"irc": {"point": "0/12"}})
case("gaussian-16 irc", "gaussian-16.desc", G16_IRC, {"irc": {"point": "24", "done": "yes"}})
running("gaussian-16 frequencies", "gaussian-16.desc", fx("gaussian-16", "nh3_optfreq.log"),
        r"vectors produced by pass\s+3 ", {"freq": {"kind": "analytic", "pass": "3"}})
running("orca numerical frequencies", "orca.desc", fx("orca", "numfreq.out"),
        r"displaced geometry\s+4 ", {"freq": {"kind": "numerical", "point": has("4/")}})
running("xtb hessian", "xtb.desc", fx("xtb", "ch4_ohess.out"), r"^RMS gradient",
        {"freq": {"kind": "numerical"}, "opt": {"converged": "yes"}})
case("xtb hessian", "xtb.desc", fx("xtb", "ch4_ohess.out"),
     {"freq": {"done": "yes", "real": "9", "imaginary": "0", "zpe": has("0.0448")}})
running("cp2k neb", "cp2k.desc", fx("cp2k", "neb_nh3/cp2k.cp2kout"),
        r"BAND TOTAL ENERGY", {"neb": {"iter": "1", "eband": has("-58.2998")}}, nth=2)
running("gromacs md", "gromacs.desc", fx("gromacs", "water_md.log"), r"^\s+\d+\s+\d+\.\d{5}\s*$",
        {"md": {"point": lambda v: v.endswith("/500") and v != "500/500"}}, nth=3)
LOADING = "Loading the model medium-mpa-0\n"
running("mlp loading the model", "mlp.desc", fx("mlp", "water_vib.mlpout"),
        r"UserWarning", {"load": {"running": "yes"}, "!freq": {}}, before=LOADING)
running("mlp energy", "mlp.desc", fx("mlp", "water_energy.mlpout"), r"^Run type:",
        {"load": {"done": "yes"}, "energy": {"running": "yes"}}, before=LOADING)
running("mlp vibration, before the first displacement", "mlp.desc",
        fx("mlp", "water_vib.mlpout"), r"^Hessian:",
        {"freq": {"kind": "numerical", "point": "0/9"}})
running("mlp vibration", "mlp.desc", fx("mlp", "water_vib.mlpout"), r"^Displacement 5 of",
        {"freq": {"kind": "numerical", "point": "5/9"}, "!opt": {}})
running("mlp geometry", "mlp.desc", fx("mlp", "water_opt.mlpout"), r"^  Fmax", {
        "opt": {"step": "2", "energy": has("-0.5"), "grad": lambda v: v.endswith("/0.01")}},
        {"opt": (3, 3)}, nth=3)
running("mlp md", "mlp.desc", fx("mlp", "water_md.mlpout"), r"^MD step ",
        {"md": {"point": "20/40", "time": "0.0100"}}, nth=3)

case("qe relax (pw.x 6.7)", "qe.desc", fx("qe", "h2o_relax.pwout"),
     {"opt": {"istep": "3", "converged": "yes", "maxgrad": lambda v: "/" not in v},
      "scf": {"cycle": lambda v: int(v) >= 1, "converged": "yes", "scferr": target}},
     {"opt": (4, 4)})
case("qe vc-relax", "qe.desc", fx("qe", "si_vcrelax.pwout"),
     {"opt": {"istep": "4", "converged": "yes"}})
case("qe scf only", "qe.desc", fx("qe", "si_scf.pwout"),
     {"scf": {"converged": "yes", "scferr": target}})
case("qe relax, step limit", "qe.desc", fx("qe", "capped.pwout"),
     {"opt": {"istep": "1", "converged": "no"}})
# An md run ends on the step limit line a relax also uses, so it leaves an
# "opt" stage with converged=no and no step; known, see qe.desc.
case("qe md (pw.x 6.7)", "qe.desc", fx("qe", "si_md.pwout"),
     {"md": {"point": "5/5"}})

case("cp2k geometry optimisation (NiO+U, UKS, OT, 3 steps)", "cp2k.desc",
     fx("cp2k", "nio_u_opt.cp2kout"),
     {"opt": {"step": "3", "converged": "no", "energy": has("-184.9534"),
              "maxgrad": target, "rmsgrad": target, "maxstep": target,
              "rmsstep": target},
      "scf": {"cycle": lambda v: int(v) >= 1, "converged": "yes", "scferr": target,
              "energy": has("-184.")}},
     {"opt": (3, 3)})
# CP2K 2023 prints the step summary as "Informations at step", the value
# before its limit (the step blocks of a real LBFGS run).
case("cp2k geometry optimisation, CP2K 2023 step blocks", "cp2k.desc",
     fx("cp2k", "opt_2023_steps.cp2kout"),
     {"opt": {"step": "3", "energy": has("-4863.8079"),
              "maxgrad": target, "rmsgrad": target, "maxstep": target,
              "rmsstep": target}},
     {"opt": (3, 3)})
case("cp2k energy (silicon, OT)", "cp2k.desc", fx("cp2k", "si_scf.cp2kout"),
     {"scf": {"cycle": "35", "converged": "yes", "scferr": target,
              "energy": has("-7.2446")}},
     {"scf": (35, 35)})
case("cp2k energy, diagonalisation", "cp2k.desc", fx("cp2k", "si_diag.cp2kout"),
     {"scf": {"cycle": "8", "converged": "yes", "scferr": target}})

case("gromacs md (2025.2)", "gromacs.desc", fx("gromacs", "water_md.log"),
     {"md": {"point": "500/500"}})
# NWChem MD writes its frames to the .prp; the step and time head each frame.
case("nwchem md dynamics (7.2.3)", "nwchemmd.desc", fx("nwchem", "md_dynamics.prp"),
     {"md": {"step": lambda v: float(v) == 500, "time": lambda v: float(v) == 0.5}})
running("nwchem md dynamics", "nwchemmd.desc", fx("nwchem", "md_dynamics.prp"),
        r"^frame", {"md": {"step": lambda v: float(v) == 200}}, nth=3)
case("gromacs minimisation", "gromacs.desc", fx("gromacs", "water_em.log"),
     {"steep": {"point": "4/200", "converged": "yes"}})
case("gromacs prepare (Trp-cage, 2025.2)", "gromacs.desc",
     fx("gromacs", "prepare.gmxlog"),
     {"prepare": {"point": "4/4", "tool": "genion", "done": "yes",
                  "atoms": "5913", "residues": "20", "waters": "1866",
                  "pos": "5", "neg": "6", "posname": "NA", "negname": "CL",
                  "charge0": "1.000000", "charge1": "0", "box": "dodecahedron",
                  "a": "4.392", "alpha": "60.00", "gamma": "90.00"}})

# Psi4 (a pack, #1052).  The outputs are those of its own test.
PSI4 = "packs/Psi4/parsers/psi4.desc"


def psi4(name):
    return os.path.join(ROOT, "tests", "packs", "psi4", name + ".psi4out")


case("psi4 optimisation (B3LYP)", PSI4, psi4("water_b3lyp_opt"),
     {"scf": {"cycle": "6", "energy": has("-76.420645"), "dE": has("-4.97380e-13/1.00e-08"),
              "grad": has("3.54909e-09/1.00e-08"), "converged": "yes"},
      "opt": {"step": "3", "energy": "-76.42064537", "maxgrad": "1.03e-04/4.50e-04",
              "rmsgrad": "1.01e-04/3.00e-04", "maxstep": "5.62e-04/1.80e-03",
              "rmsstep": "3.52e-04/1.20e-03", "converged": "yes"},
      "!SAPT0": {}, "!freq": {}},
     {"opt": (3, 3), "scf": (6, 6)})
running("psi4 optimisation, in the second SCF", PSI4, psi4("water_b3lyp_opt"),
        r"@DF-RKS iter   4:.*e-08",
        {"scf": {"cycle": "4", "converged": None},
         "opt": {"step": "1", "maxgrad": "9.96e-03/4.50e-04",
                 "converged": None}},
        {"opt": (1, 1), "scf": (4, 4)})
running("psi4, the first SCF guess", PSI4, psi4("water_hf"), r"iter SAD:", {"!scf": {}, "!opt": {}})
case("psi4 SCF not converged", PSI4, psi4("unconverged"),
     {"scf": {"cycle": "3", "converged": "no"}, "!opt": {}})
case("psi4 stopped after the first SCF", PSI4, psi4("stopped"),
     {"scf": {"cycle": "8", "converged": "yes"}, "!opt": {}})
case("psi4 UHF", PSI4, psi4("hydroxyl_uhf"), {"scf": {"cycle": "9", "converged": "yes"}})
case("psi4 MP2", PSI4, psi4("ammonia_mp2"), {"scf": {"cycle": "10", "converged": "yes"}})
case("psi4 SAPT0", PSI4, psi4("water_dimer_sapt0"),
     {"SAPT0": {"point": "7/7", "part": "dispersion", "done": "yes"}, "!opt": {}})
for until, nth, point, part in (
        (r"@DF-RHF iter   3:", 1, "1/7", "dimer"),
        (r"@DF-RHF iter   3:", 2, "2/7", "monomer-A"),
        (r"@DF-RHF iter   3:", 3, "3/7", "monomer-B"),
        (r"NVIR B", 1, "4/7", "electrostatics"),
        (r"Elst10,r  ", 1, "5/7", "exchange"),
        (r"CHF Iterations converged", 1, "6/7", "induction"),
        (r"Disp20  ", 1, "7/7", "dispersion")):
    running("psi4 SAPT0, " + part, PSI4, psi4("water_dimer_sapt0"), until,
            {"SAPT0": {"point": point, "part": part, "done": None}}, nth=nth)


# OpenMolcas (a pack, #1540).  The output is that of its own test.
case("openmolcas optimisation (RHF)", "packs/OpenMolcas/parsers/openmolcas.desc",
     os.path.join(ROOT, "tests", "packs", "openmolcas", "water_rhf_opt.molcasout"),
     {"scf": {"cycle": "3", "energy": has("-75.936178")},
      "opt": {"step": "4", "energy": "-75.93617814", "maxgrad": "0.000056", "converged": "yes"}})

# GPAW (a pack, #1545).  The logs are those of its own test.
case("gpaw optimisation (LCAO)", "packs/GPAW/parsers/gpaw.desc",
     os.path.join(ROOT, "tests", "packs", "gpaw", "h2o_lcao_opt.gpawout"),
     {"scf": {"cycle": "5", "converged": "yes"},
      "opt": {"step": "2", "energy": "-12.989608", "maxgrad": "0.047941", "converged": "yes"}})
case("gpaw plane-wave energy", "packs/GPAW/parsers/gpaw.desc",
     os.path.join(ROOT, "tests", "packs", "gpaw", "si_pw.gpawout"),
     {"scf": {"cycle": "13", "converged": "yes"}, "!opt": {}})


def run_case(name, desc, out, want, hist, out2, until, before):
    with tempfile.TemporaryDirectory(prefix="ecce-progress-cut-") as work:
        if until:
            out = cut(out, until, before, work)
        # a pack's descriptor is named with its folder
        path = os.path.join(ROOT if desc.startswith("packs/") else PARSERS, desc)
        n, stages, text = replay(path, out, "ALL", out2)
    # A case that only forbids stages may rightly produce no snapshot.
    absent_only = all(st.startswith("!") for st in want) and not hist
    check(n is not None and (n >= 1 or absent_only),
          "%s: monitor ran, %s snapshot(s)" % (name, n))
    if not n:
        return
    for stage, keys in want.items():
        if stage.startswith("!"):          # "!freq": the stage must not exist
            check(stage[1:] not in stages, "%s: no %s stage" % (name, stage[1:]))
            continue
        got = fields(stages.get(stage, ""))
        check(stage in stages, "%s: stage %s present" % (name, stage))
        for key, expect in keys.items():
            v = got.get(key)
            # None: the key must not be there yet
            ok = v is None if expect is None else v is not None and (
                expect(v) if callable(expect) else v == expect)
            check(ok, "%s: %s %s = %s" % (name, stage, key, v))
    for stage, (lo, hi) in hist.items():
        n = hist_len(stages, stage)
        check(lo <= n <= hi, "%s: %s history has %d values" % (name, stage, n))
    print("  last snapshot:\n    " + text.replace("\n", "\n    "))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--case", action="append", default=[])
    ap.add_argument("--show", nargs="+")
    ap.add_argument("--file2", help="with --show: the stdout file (jobOutputFile2)")
    a = ap.parse_args()
    if a.show:
        n, stages, text = replay(os.path.abspath(a.show[0]),
                                 os.path.abspath(a.show[1]),
                                 a.show[2] if len(a.show) > 2 else "ALL",
                                 os.path.abspath(a.file2) if a.file2 else None)
        print("%s snapshot(s)\n%s" % (n, text))
        return 0
    for c in CASES:
        if a.case and not any(s in c[0] for s in a.case):
            continue
        run_case(*c)
    print("FAILED: %s" % "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
