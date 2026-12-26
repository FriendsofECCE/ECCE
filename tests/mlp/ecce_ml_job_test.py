#!/usr/bin/env python3
"""The program choice of MLP (MACE), from ai.mlp through gensub to a run (#955).

    tests/mlp/ecce_ml_job_test.py [--driver ecce-mlp-driver]

ai.mlp: "ECCE-ML (included)" gives engine=ecce-ml, the Python environment and a
calculation without the setting give the line they always gave.  gensub: a job
with ECCE-ML needs no registered Python and says what is missing on a machine
without the program.  With --driver the job script is run, with a small model.
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile

REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
DATA = os.path.join(REPO, "src", "ml", "tests", "data")
failed = 0


def check(good, what):
    global failed
    print("%-4s %s" % ("ok" if good else "FAIL", what))
    failed += not good


def deck(work, settings):
    d = tempfile.mkdtemp(dir=work)
    with open(os.path.join(d, "x.param"), "w") as f:
        f.write("title:\tx\nTheory:\tMACE\nCategory:\tSE\nRunType:\tEnergy\n" + settings)
    with open(os.path.join(d, "x.frag"), "w") as f:
        f.write("\n".join(["x", "title:\tx", "type:\tmolecule", "lattice_vectors:", "0 2.75 2.75",
                           "2.75 0 2.75", "2.75 2.75 0", "num_atoms:\t2", "atom_info:\tsymbol cart",
                           "atom_list:", " Si 0 0 0", " Si 1.42 1.35 1.40", ""]))
    name = os.path.join(d, "mlp.mlpin")
    with open(name, "w") as f:
        f.write("##MlpHeader##\n##chemsys##\n")
    subprocess.run([sys.executable, os.path.join(REPO, "scripts", "parsers", "ai.mlp"), "-p", "-f", "-n", "x",
                    "-t", "mlp.mlpin"], cwd=d, env=dict(os.environ, ECCE_HOME=REPO), check=True)
    with open(name) as f:
        return f.read()


def script(work, text, config=""):
    """gensub's return code, messages and job script, in a folder of its own."""
    d = tempfile.mkdtemp(dir=work)
    for sub in ("home/siteconfig", "home/data/client/config", "home/scripts", "home/bin", "user/.ECCE", "run"):
        os.makedirs(os.path.join(d, sub))
    files = {"home/siteconfig/CONFIG.host": config, "home/siteconfig/Machines": "host\thost.example\t\t\n", "home/data/client/config/Version": "9\n",
             "params": "\n".join(["-H host", "-Q Shell", "-c MLP", "-n 2", "-N 1", "-r " + d + "/run",
                                  "-i mlp.mlpin", "-o mlp.mlpout", "-f submit__x", ""]),
             "mlp.mlpin": text, "run/mlp.mlpin": text}
    for name, data in files.items():
        with open(os.path.join(d, name), "w") as f:
            f.write(data)
    shutil.copy(os.path.join(REPO, "scripts", "ecce-mlp"), os.path.join(d, "home", "scripts"))
    env = {k: v for k, v in os.environ.items() if not k.startswith("ECCE_") or k.startswith("ECCE_PACK")}
    env.update(HOME=d + "/user", ECCE_HOME=d + "/home", ECCE_REALUSERHOME=d + "/user", OMP_NUM_THREADS="2")
    p = subprocess.run([sys.executable, os.path.join(REPO, "scripts", "gensub"), "-v", "-p", "params"], cwd=d, env=env,
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    job = os.path.join(d, "submit__x")
    return d, env, p.returncode, p.stdout.decode(), open(job).read() if os.path.exists(job) else ""


def run(d, env):
    shutil.copy(os.path.join(d, "submit__x"), os.path.join(d, "run"))
    subprocess.run(["sh", "submit__x"], cwd=os.path.join(d, "run"), env=env, stdout=subprocess.DEVNULL,
                   stderr=subprocess.DEVNULL, timeout=120)
    out = os.path.join(d, "run", "mlp.mlpout")
    return open(out).read() if os.path.exists(out) else ""


parser = argparse.ArgumentParser()
parser.add_argument("--driver")
args = parser.parse_args()
work = tempfile.mkdtemp(prefix="ecceml-")
try:
    old = "mlp runtype=Energy model=medium-mpa-0 dtype=float32 dispersion=off"
    key = "ES.Theory.MLP.Program:\t"
    native = deck(work, key + "ECCE-ML (included)\nES.Theory.MLP.Dispersion:\t1\n")
    check(deck(work, "").splitlines()[0] == old, "no setting: the line of an earlier calculation")
    check(deck(work, key + "Python environment\n").splitlines()[0] == old, "Python environment")
    check(native.splitlines()[0] == old.replace("dispersion=off", "dispersion=on") + " engine=ecce-ml", "ECCE-ML: " + native.splitlines()[0])

    for choice, word in (("Automatic", "auto"), ("Processor", "cpu"), ("Graphics card (NVIDIA)", "card")):
        value = "ES.Theory.MLP.Device:\t" + choice + "\n"
        check(deck(work, key + "ECCE-ML (included)\n" + value).splitlines()[0] == old + " engine=ecce-ml device=" + word, "Compute on: " + choice)
        check(deck(work, key + "Python environment\n" + value).splitlines()[0] == old, "not for the Python environment: " + choice)

    d, env, rc, said, job = script(work, deck(work, ""))
    check(rc != 0 and "ML Potential Python not found" in said, "the Python environment needs its registration")
    d, env, rc, said, job = script(work, native)
    check(rc == 0 and "ecce-mlp.py" not in job and "python" not in job.lower().replace("python environment", ""),
          "ECCE-ML: a job script without Python %s" % said[-200:])
    out = run(d, env)
    check("ECCE-ML is not installed on this machine" in out and "CONFIG.host" in out and "terminated normally" not in out,
          "a machine without the program: " + out.split("\n")[0])
    if args.driver:
        models = os.path.join(work, "models")
        os.mkdir(models)
        shutil.copy(os.path.join(DATA, "density.model"), os.path.join(models, "own.model"))
        own = native.replace("model=medium-mpa-0", "model=" + os.path.join(models, "own.model") + " functional=pbe")
        d, env, rc, said, job = script(work, own, "ecce-mlp-driver: " + os.path.abspath(args.driver) + "\n")
        out = run(d, dict(env, ECCE_ML_MODELS=models))
        check("ECCE-ML 1.0" in out and "parameters of PBE" in out and "ecce-mlp terminated normally" in out, "the job runs, with D3")
        d, env, rc, said, job = script(work, native, "ecce-mlp-driver: " + os.path.abspath(args.driver) + "\n")
        out = run(d, dict(env, XDG_CACHE_HOME=models + "/none"))
        check("mace-mpa-0-medium.model" in out and "releases/tag/mace_mpa_0" in out, "a missing model is named with its page")
finally:
    shutil.rmtree(work, ignore_errors=True)
sys.exit(1 if failed else 0)
