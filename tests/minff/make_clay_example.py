#!/usr/bin/env python3
"""Run a MINFF clay example through ECCE's own job scripts (#1017).

    make_clay_example.py MINERAL_DIR NAME WATER_NM OUTDIR [NTOMP]

MINERAL_DIR is what `minff_topology.py build` wrote (the substituted layer).
Prepare (md.gmxprep, launchpp, gensub: water layer WATER_NM thick, Na+ to
neutralise), Optimize, Equilibrate and Dynamics are run as Launch and the Shell
queue run them; OUTDIR/NAME/<n>-<task> keeps the files of each task.
Needs gmx and, for the MD analysis step, ECCE_MDANALYSIS.
"""
import importlib.util
import os
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TESTS = os.path.dirname(HERE)


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


prep = load("prepare_tests", os.path.join(HERE, "prepare_tests.py"))
gmd = load("gromacs_md_run_tests", os.path.join(TESTS, "gromacs_md", "run_tests.py"))

# Interaction settings the Optimize/Equilibrate/Dynamics editors store for a
# mineral cell: bonds across the box, and a barostat that lets c change alone.
INTERACTION = ("    <PeriodicMolecules>1</PeriodicMolecules>\n"
               "    <GmxPcoupltype>1</GmxPcoupltype>\n")

OPTIMIZE = """    <UseSD>1</UseSD>
    <SDMaxIterations>2000</SDMaxIterations>
    <SDInitialStepSize>0.01</SDInitialStepSize>
    <SDTolerance>100</SDTolerance>
    <UseCG>0</UseCG>
    <CGMaxIterations>100</CGMaxIterations>
"""


def dyn(steps, resume, temp=300):
    d = gmd.dyn(steps, resume, npt=True, temp=temp)
    return d.replace("<NPTRxTime> 1<", "<NPTRxTime> 2<")


def task(home, tmp, num, label, calc, spec, start_gro, prep_dir, nprocs):
    spec = dict(spec, interaction=INTERACTION)
    name = "%d-%s" % (num, label)
    rundir = os.path.join(tmp, "run-" + name)
    os.makedirs(rundir)
    xml = gmd.model(calc, **spec)
    rc, out = gmd.run([os.path.join(gmd.PARSERS, "md.gmxtask")], input=xml.encode(), cwd=rundir)
    assert rc == 0, out
    open(os.path.join(rundir, "gromacs.mdp"), "w").write(out)
    shutil.copy(os.path.join(prep_dir, "topol.top"), rundir)
    shutil.copy(start_gro, os.path.join(rundir, "conf.gro"))
    for f in os.listdir(prep_dir):
        p = os.path.join(prep_dir, f)
        if f == "min.ff" and os.path.isdir(p):
            shutil.copytree(p, os.path.join(rundir, f))
        elif f.endswith(".itp") and os.path.isfile(p):
            shutil.copy(p, rundir)
    open(os.path.join(rundir, "postParams"), "w").write(
        "inputFile: gromacs.mdp\nnumProcs: %d\nrunDir: %s\n" % (nprocs, rundir))
    rc, out = gmd.run([os.path.join(gmd.PARSERS, "gromacs.launchpp"), "-p", "postParams"], cwd=rundir)
    assert rc == 0 and "accepted" in out, out
    open(os.path.join(rundir, "subParams"), "w").write(
        " -Q Shell\n -H localtest\n -d localhost\n -c GROMACS\n -n %d\n -N 1\n -r %s\n"
        " -i gromacs.mdp\n -o gromacs.gmxlog\n -f %s/submit__%s\n -S ecceSession\n -C %s\n"
        % (nprocs, rundir, rundir, name, calc))
    rc, out = gmd.run([os.path.join(home.home, "scripts", "gensub"), "-v", "-p",
                       os.path.join(rundir, "subParams")], env=home.env, cwd=rundir)
    assert rc == 0, out
    rc, out = gmd.run(["sh", os.path.join(rundir, "submit__" + name)], cwd=rundir, timeout=14400)
    status = open(os.path.join(rundir, ".ecce.status")).read().strip()
    assert status == "0", "%s exit %s\n%s" % (name, status, open(os.path.join(rundir, "gromacs.gmxlog"), errors="replace").read()[-1500:])
    print("done", name, flush=True)
    return rundir, os.path.join(rundir, "ecceSession_%s.gro" % calc)


def main():
    mineral, name, water, outdir = sys.argv[1:5]
    nprocs = int(sys.argv[5]) if len(sys.argv) > 5 else 4
    gmx = shutil.which("gmx")
    tmp = tempfile.mkdtemp(prefix="minffclay-")
    home = gmd.Home(tmp, gmx)
    prep.HOME.update(home=home.home, env=home.env)
    os.environ["ECCE_REALUSERHOME"] = home.user
    pdir = prep.prepare(gmx, tmp, "prepare",
                        mineral, "SOURCE=minff\nWATER=opc3\nDIST=%s\nCONC=0\nPNAME=Na\nRMIN=%s\n" % (water, os.environ.get("RMIN", "0.3")), 1, -3)
    assert pdir, "Prepare failed"
    if os.environ.get("PREPARE_ONLY"):
        print("PREPARED", pdir)
        return
    gro = os.path.join(pdir, "ecceSession_prepare.gro")
    runs = [(1, "prepare", pdir)]
    r, gro = task(home, tmp, 2, "optimize", "ecceMdOptimize", dict(optimize=OPTIMIZE), gro, pdir, nprocs)
    runs.append((2, "optimize", r))
    r, gro = task(home, tmp, 3, "equilibrate", "ecceMdEquilibrate", dict(dynamics=dyn(50000, False)), gro, pdir, nprocs)
    runs.append((3, "equilibrate", r))
    spec = dict(dynamics=dyn(100000, True),
                files="    <WriteTrajectory> 1</WriteTrajectory>\n"
                      "    <CoordinatesSoluteFreq> 1000</CoordinatesSoluteFreq>\n"
                      "    <CoordinatesSolutePrint> 1</CoordinatesSolutePrint>\n")
    r, gro = task(home, tmp, 4, "dynamics", "ecceMdDynamics", spec, gro, pdir, nprocs)
    runs.append((4, "dynamics", r))
    for num, label, rd in runs:
        dst = os.path.join(outdir, name, "%d-%s" % (num, label))
        shutil.copytree(rd, dst, ignore=shutil.ignore_patterns("traj.xtc", "*.tpr", "*.trr", "*.edr", "*.cpt", "#*", "submit__*", "subParams", "postParams", "ener.edr", "mdout.mdp"))
    print("OUT", os.path.join(outdir, name))


if __name__ == "__main__":
    main()
